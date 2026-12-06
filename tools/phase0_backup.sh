#!/usr/bin/env bash
# Phase 0: read security settings and back up the whole flash of the Cheeko Gotchi.
# Read-only: this script never writes or erases flash and never burns eFuses.
#
# Put the device in download mode first (see "Phase 0 results" in KUKU_OS_PLAN.md), then:
#   bash tools/phase0_backup.sh [/dev/cu.usbmodemXXXX]
set -euo pipefail
umask 077

PY="${IDF_PYTHON:-$HOME/.espressif/python_env/idf6.1_py3.12_env/bin/python}"
BACKUP_ROOT="${KUKU_BACKUP_DIR:-$HOME/Kuku_Device_Backup}"
FLASH_BYTES=16777216

fail() { echo "STOP: $*" >&2; exit 1; }

[ -x "$PY" ] || fail "ESP-IDF Python not found at $PY (set IDF_PYTHON)"

PORT="${1:-}"
if [ -z "$PORT" ]; then
    ports=(/dev/cu.usbmodem*)
    [ -e "${ports[0]}" ] || fail "no USB serial port found"
    [ "${#ports[@]}" -eq 1 ] || fail "several ports found, pass one: ${ports[*]}"
    PORT="${ports[0]}"
fi

# no-reset on both sides keeps the chip in download mode between commands.
esp() { "$PY" -m esptool --chip esp32s3 --port "$PORT" --before no-reset --after no-reset "$@"; }

OUT="$BACKUP_ROOT/$(date +%Y%m%d-%H%M%S)"
mkdir -p "$OUT"
chmod 700 "$BACKUP_ROOT" "$OUT"

echo "== 1/5 security info (also proves download mode works)"
esp --no-stub get-security-info 2>&1 | tee "$OUT/security-info.txt" ||
    fail "cannot talk to the bootloader; the device is probably not in download mode"

echo "== 2/5 eFuse summary (read only)"
"$PY" -m espefuse --chip esp32s3 --port "$PORT" --before no-reset summary >"$OUT/efuse-summary.txt" 2>&1 ||
    fail "could not read eFuses, see $OUT/efuse-summary.txt"
grep -E 'SECURE_BOOT_EN|SPI_BOOT_CRYPT_CNT|DIS_DOWNLOAD_MODE|ENABLE_SECURITY_DOWNLOAD|DIS_USB_SERIAL_JTAG' \
    "$OUT/efuse-summary.txt" || true

echo "== 3/5 flash chip"
esp flash-id 2>&1 | tee "$OUT/flash-id.txt"
grep -q 'flash size: 16MB' "$OUT/flash-id.txt" || fail "expected 16MB flash, see $OUT/flash-id.txt"

echo "== 4/5 reading 16 MB twice"
for pass in 1 2; do
    esp read-flash 0 "$FLASH_BYTES" "$OUT/flash-$pass.bin"
    size="$(wc -c <"$OUT/flash-$pass.bin" | tr -d ' ')"
    [ "$size" -eq "$FLASH_BYTES" ] || fail "read $pass is $size bytes, expected $FLASH_BYTES"
done

echo "== 5/5 comparing"
(cd "$OUT" && shasum -a 256 flash-1.bin flash-2.bin | tee SHA256SUMS)
cmp -s "$OUT/flash-1.bin" "$OUT/flash-2.bin" || fail "the two reads differ; do not rely on this backup"

echo "OK: matching backup saved in $OUT"
echo "It contains the Wi-Fi password and device keys. Do not share, upload or commit it."
echo "To restart normally: python -m esptool --chip esp32s3 --port $PORT --before no-reset --after watchdog-reset flash-id"
