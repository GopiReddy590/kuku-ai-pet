# Kuku OS: new firmware plan for the Cheeko Gotchi

Date: 30 November 2026, updated 1 December. Status: **Phases 0 and 1 done (restore test skipped by the owner). Kuku OS
is flashed, paired and talking; Phase 4 is in progress. The original 0.9.8 firmware is no longer on the
device. The Phase 3 Worker is deployed.**

## Feature list for the owner to review (1 December)

Requested: a pull-down panel like a phone (volume, brightness, other Wi-Fi networks), a cancel option, and repeat.
The owner chose items 1 to 13. **They are built and checked on this Mac (1 December); not flashed, Worker change not
deployed.** Panel: driven with simulated taps, including typing on the keyboard. Not yet tried on
the device: touch screen mapping (worked out, logged on each press), switching, scanning and joining Wi-Fi, cancel,
repeat, restart and power off. Finding networks pauses Wi-Fi for a few seconds. Wi-Fi switching needs two small
changes in a local copy of `esp-wifi-connect` (`Kuku_OS/third_party`). "Old" means a matching label was found in the original 0.9.8 app. Size: S, M, L.

| No. | Item | Old | Size |
|---|---|---|---|
| 1 | Swipe down from the top edge opens a control panel; swipe up or a close button shuts it | - | M |
| 2 | Volume slider and mute | yes | S |
| 3 | Brightness slider | yes | S |
| 4 | Wi-Fi: current network and signal; saved networks, tap to switch | yes | M |
| 5 | Wi-Fi: scan and join a new network with an on-screen keyboard (2.4 GHz only) | yes | L |
| 6 | Wi-Fi: "set up from phone" button (existing hotspot page) | - | S |
| 7 | Forget a saved network | yes | S |
| 8 | Battery level (charging cannot be detected) | - | S |
| 9 | Restart and power off buttons (stays on while USB is connected) | restart | S |
| 10 | Choose how long before it dozes | yes | S |
| 11 | Cancel button while listening, thinking or speaking | yes | S |
| 12 | Say "repeat" or "say that again" for an exact replay (Worker only; owner asked for it) | - | S |
| 13 | Repeat button on screen after a reply | - | S |
| 14 | Optional: theme or face colour choice | yes | S |
| 15 | Optional: power off automatically when idle on battery | yes | S |
| 16 | Optional: reset the device (forget Wi-Fi and pairing), with confirmation | yes | S |
| 17 | Optional: Bluetooth Low Energy remote or keyboard (no Bluetooth audio on this chip) | yes | L |
| 18 | Finish Phase 4: motion direction check and face-down sleep | - | S |
| 19 | Finish Phase 4: wake word tuning | - | M |
| 20 | Finish Phase 4: interrupt Kuku by speaking (echo cancellation) | - | L |
| 21 | Finish Phase 4: loud-sound startle and battery moods | - | S |
| 22 | Later: games, timers, alarms, clock | - | L |
| 23 | Later: control from the website, music | - | L |
| 24 | Later: updates over Wi-Fi with rollback, battery life, 24-hour soak | - | M |

The original app also had labels for an app store, language choice and extra storage; these are not planned.
Suggested first batch: 1 to 13.

## 1 December, 02:31: crash found and fixed

Corner taps showed the touch controller already reports screen coordinates; the first mapping was wrong, so the panel
and Cancel did not respond where expected. The same log showed one crash and restart: a tap during startup opened Wi-Fi
setup, a second tap started the audio test, a write to the microphone chip failed on the shared bus, and the audio code
aborted. A second bus timeout followed. Fixed in the source: correct mapping, screen taps ignored during startup and
setup, longer bus time limits, and codec failures retried instead of aborting.

**Owner test after the fix (1 December, 02:35 to 02:37, USB log):** no crash, restart or bus error.

| Checked | Result |
|---|---|
| Swipe-down panel | Opened 4 times |
| Volume slider, mute and unmute | Worked |
| Find networks | Run twice, 4 networks each; Wi-Fi reconnected by itself |
| Cancel | Worked while listening and while speaking |
| Repeat button | Replayed the same reply at once |
| Conversation, hold-finger reaction | Worked |
| Volume up | Confirmed cause: pressing it also pulls the BOOT line low. The guard ignored every such press |

Not yet seen on the device: brightness (not logged), saved-network switching, forgetting, joining with the keyboard,
phone setup, restart, power off, doze setting, spoken "repeat", slide and shake reactions, motion directions.

## Motion sensor (1 December)

The accelerometer stopped updating shortly before the 02:31 crash and stayed frozen through processor restarts and a
software reset. A full power-off and on (owner) restored it. Cause unknown; the code now resets the sensor if readings
freeze (this did not cure that occurrence). Measured: standing x = -0.95 g, screen up z = -1.0 g, screen down
z = +1.04 g. Left/right was inferred from the right-hand rule. Face-down sleep is enabled in the source.

## Premium face (1 December)

The owner asked for a more premium face. `face.cc` now draws its own picture: gradient eyes with a soft halo and
glints, eyelids that morph between expressions, a glowing mouth, dithered background, three colour styles (Aurora,
Ember, Pearl) chosen on the control panel and saved. Built and reviewed on a Mac; not flashed. The cost on the device
is unmeasured: the firmware logs drawing time, longest frame and pixels every 20 s (`KukuFace`).

## Robo look (1 December)

Measured on the device with the glossy face: 32 to 52% of one core, longest frame 127 to 163 ms; after a first speed
change 25 to 59% and 120 to 171 ms, so that change did not solve it. The owner then asked for an EMO-robot-like look:
added "Robo" (two large electric-blue eyes on black, no mouth, idle antics, eyes bounce while speaking), now the default,
and eye interiors are filled without per-pixel edge arithmetic. Original drawing, not Living.AI artwork. **Flashed 1 December:** over about a minute with a
conversation and reactions, drawing used 15, 31 and 19% of one core, longest frames 104, 119 and 61 ms; no crash, bus
error or watchdog warning. The owner liked the shape and asked for EMO colours:
electric blue flashed 1 December (22% of one core, longest frames 112 and 117 ms over 40 s, no crash).

## Screen colours (1 December)

The owner saw the electric-blue eyes as yellow. The board set the panel to BGR order (taken from the CGotchi source,
never checked visually), which swaps red and blue; changed to RGB. All earlier colours on the device were swapped too.
The Face style button was removed from the panel at the owner's request; Robo is the only look used. Flashed 1 December; the
owner confirmed the eyes are blue and look right.

## Website control (1 December)

The owner asked for website items 1 to 8 (volume and mute, brightness, doze, online status and battery, saved Wi-Fi
switching, forget, cancel and repeat, restart), with a "Web" switch and status on the Gotchi's panel. Built; a sign-in
attempt limit was added. Server tests pass; on a local copy with a stand-in device the page showed status and its
mute, volume, brightness and Wi-Fi switch commands arrived and updated the page. Firmware builds. Deployed
(`79d9ce1f`) and flashed. On the device, brightness, mute, volume, repeat and cancel commands arrived; switching and
forgetting Wi-Fi and restart are not yet tried. Free internal memory about 131 KB without and 117 KB with the web
connection. Battery cost unmeasured. Website and Gotchi need not share Wi-Fi.

### Pairing again after Remove (1 December)

Removing the Gotchi on the website left it showing "unable to connect to service" until a restart. Now a refused
connection makes it ask the server whether it is still paired and, if not, show a new code (read aloud once per code).
It also asks every 5 minutes while idle, so removal is noticed with Web off. No Worker change.

First device test (Web off): no code for about 3 minutes. The check ran while the owner was tapping again, so it
could not leave the connecting state and gave up; later failures fell inside the 20-second minimum. A later single
attempt showed the code. Fixed so that it waits for the attempt to end and ignores taps and the wake word while a
code is shown. **Fix flashed and confirmed on the
device:** removed on the website with Web off, one tap, new code about 3 seconds after the connection was refused,
paired again 15 seconds later. Not yet observed: removal with Web on, and the 5-minute idle check.

Seen in the log of the earlier build: two task watchdog warnings (processor core 1 busy over 5 seconds, once while
drawing the face and once while opening a secure connection). The device carried on; cause not investigated.

## Website messages and the new control page (1 December)

The owner asked to type a message on the website and choose **Text** or **Voice**, large slowly scrolling text on the
Gotchi, and a richer control page that works on phones.

- Text: shown over the face in 30 pixel letters; long text scrolls about 25 pixels a second and repeats; a tap closes
  it (the first tap on a dimmed screen only wakes it). No AI is used.
- Voice: the text-to-speech model only (no chat, no speech-to-text). Cloudflare lists Aura 1 at 1,363.64 neurons per
  1,000 characters, so the free 10,000 a day is about 7,300 characters, shared with conversations. Limit: 30 spoken
  messages a day.
- 400 characters, 12 lines, English and Western European letters; no emoji or other scripts.
- Needs Web on. The page's **My Gotchi** tab replaces the old panel; Remove is folded away at the bottom.
- Checked on this Mac: Worker tests, message screen test, phone and wide layouts against a stand-in device.
  Firmware builds (about 245 KB larger for the large font, 12% of the app partition free).
  Deployed (`cfa3af49-e63e-489b-bf86-1e99a9810fff`) and flashed (1 December): live files match the build, signed-out
  requests are refused, earlier secrets remain; the Gotchi starts cleanly and connects for website control.
  First use after release: the page said the Gotchi needed an update although it had the new firmware. Restarting the
  Gotchi cleared it; the cause was not established (the connection in use was made about a minute after the deploy).
  Then, in the device log, one text and two voice messages arrived and both voice ones went to speaking, with no
  errors. The owner has not yet confirmed how they looked and sounded, and a long scrolling message is unconfirmed.

## Name and limits (1 December)

The website calls the device "AI Pet 1" (and "AI Pet" elsewhere), as do the device's restart and power-off questions.
Daily limits: 250 AI Pet conversations and 250 website requests per browser. Deployed and flashed; the device starts
cleanly. Cloudflare's free voice allowance is likely to run out well before 250 spoken replies.

## Auto-send and faster replies (1 December)

The owner asked for both. The pet sends when speech is followed by 1.5 s of quiet (tap still sends at once, Cancel
discards); the server puts Groq first for spoken turns. Timing logic and server tests pass; firmware builds.
**Deployed (`cb2c55bd`) and flashed.** First voice test: all three turns sent by themselves with complete
transcripts and no errors; about 1.8 s from sending to speaking. One wake word turn listened for 16.5 s for a short
question (pause by the owner or room noise: not known). Tap turns took about 3 s to connect before listening.
The owner confirmed it waited too long. Fix: sound 14 dB or more below the talker's own voice, and bursts under
0.12 s, now count as quiet; the log records what is heard once a second. Tests pass; **flashed; not yet retried by voice.**

## Phase 4 progress

Started 1 December. First part **built and checked on this Mac; not flashed, Worker change not deployed.**

| Part | State |
|---|---|
| Animated face (10 expressions, listening, speaking, blinking) | Drawn and reviewed on a Mac build of LVGL; under 3% of the screen redrawn per frame on average. Device frame rate not measured |
| Touch: tap talks, slide gives heart eyes, hold gives laughing | Recognition tests pass; not tried on the device |
| Motion: shake dizzy, tilt moves the eyes, pick-up wakes | Recognition tests pass; sensor directions not yet measured (calibration log is on in this build); face-down sleep off until then |
| Dozing after 2 minutes, dimmed screen | Built |
| Volume up also acting as talk | BOOT is now ignored while a volume key is in use, and BOOT presses are logged to find the cause |
| Taps while waiting to pair | Ignored |
| Kuku describing itself wrongly | Device-only facts added to the Worker; tests pass |

Still in Phase 4: wake word tuning, interrupting by voice (echo cancellation), startle at loud sounds, battery moods,
frame rate measurement.

## Phase 3 progress

**Worker deployed on 1 December** (version `3c3e41f9`, after `df9e86e6`); firmware flashed and paired the same day. Details: "Physical device" in
[`Kuku_Worker_Source/README.md`](Kuku_Worker_Source/README.md).

| Part | State |
|---|---|
| Worker: device settings, pairing, device socket, voice turn, remove device | Written; `device-api.test.mjs` and the three earlier tests pass |
| Local runtime check (`wrangler dev`, stand-in AI) | Passed: pairing, wrong token refused, two turns 15 s apart, paced 1.8 s reply, interrupt, remove |
| Website pairing panel on `/pet` | Builds; not viewed in a browser |
| Firmware: server address, tap to start and tap to send | Builds (level logging off, wake threshold 0.15); not flashed |
| Live site comparison (1 December) | Latest live version is `a1ab86ea`, the one recorded in the handoff. Live script identical to the local source's build; stylesheet differs by one unused style rule |
| Live checks after deploy | Settings reply with pairing code and correct clock offset; activation waits (202); wrong token, signed-out and missing-identity requests refused; website serves the new pairing panel; all earlier secrets and bindings still present |
| Real voice models (local harness on the owner's account) | Aura 1 returns Ogg Opus in 20 ms packets; our 60 ms regrouping and Ogg packing worked, and Workers AI Whisper transcribed the result correctly at the default bit rate. The voice is narrowband (phone-like) |
| Not verified | Groq speech-to-text with our Ogg files, a paired conversation, the pairing panel in a browser, anything on the real device |

The new firmware expects the deployed server.

**First real conversations (1 December, USB log):** pairing worked from the website, then spoken questions were
transcribed and answered aloud, including a web-search question and a follow-up "repeat". About 2 to 7 s from the end
of a question to the reply. No audio decode errors or crashes. Cloudflare's chat model timed out twice (3.5 s limit)
and the backup answered.

Found in that session:
- The device could stay stuck in "speaking" when a new recording crossed with a reply; wake word turns could keep
  listening after the reply; a very short recording was transcribed as invented words. **Fixed and deployed** (version
  `1b604041`, also adds a thinking face while waiting).
- Tapping again while waiting for a reply drops that reply.
- Volume up presses often also started or stopped talking (log shows both within 20 ms). Cause not known.
- Volume keys otherwise work.

**Recheck after the fix (1 December, 01:42 to 01:44):** 5 questions, 5 spoken replies, 2.4 to 7.1 s after sending; one
reply interrupted (by a volume up press) and the device returned to standby; reconnected by itself after the old
connection timed out; pairing survived a restart (caused by the Mac's log recorder reopening USB). No decode errors or
crashes. The owner reports the answers as correct. One answer about Kuku itself was wrong (claimed to run on OpenAI
without web access). The thinking face, short-recording and hands-free fixes were not observed on the device.

**Phase 3's check is met** (spoken question, spoken answer, cancel, reconnect). Removing a device from the live website
is not yet tested. Hands-free turns last a fixed 8 s
until the device detects the end of speech.

## Phase 2 progress

Source: [`Kuku_OS`](Kuku_OS/main/boards/kuku-gotchi/README.md), xiaozhi-esp32 v2.6.0, branch `kuku-gotchi-board`
(changes uncommitted). Build with ESP-IDF 6.1 succeeded: app about 3.3 MB (20% of the slot free), assets 4.1 MB.

| Change | Detail |
|---|---|
| `kuku-gotchi` board | Screen (JD9853 driver from CGotchi, software reset, GPIO17 left for battery), tap-to-talk touch, ES8311/ES7210 audio at 16 kHz with echo reference, volume keys, power key (hold 2 s, release), battery level |
| Wake phrases | "hey kuku" and "kuku" packaged with English MultiNet 7 (second phrase is a new build option) |
| No vendor cloud | Server address empty; the update check is skipped. No vendor web address found in the app image apart from a help link in a log message |
| Wi-Fi setup | Hotspot name begins `Kuku` |

**First boot (flashed and verified):** no crash; 8 MB PSRAM found; display driver started; codec created (ES8311 and
ES7210 in TDM); speech models loaded from assets; Wi-Fi setup hotspot and web page started; about 160 KB internal RAM
free. The old CGotchi app area was overwritten by the assets.

**Owner check:** the screen is readable and Wi-Fi setup succeeded.

**Live log check (1 December):** clean boot, Wi-Fi reconnected from saved settings, standby reached, "hey kuku" and
"kuku" registered, microphone input opened with no read errors. Screen taps are detected. The screen logs "System
time not set" every second because no server supplies the clock yet.

**Microphone and wake word, first measurement (18 dB gain, `CONFIG_KUKU_MIC_METER`):** quiet room about 40 to 80
RMS, echo reference follows the speaker. The owner's own voice was not detected. Phrases spoken by the Mac's
speakers raised the microphone only to about 130 to 180 RMS (peaks near 800 of 32767), yet "kuku" was detected 5
times (scores 0.20 to 0.37), four of them from the four "kuku" phrases the Gotchi's own sound did not cover. "Hey
Kuku" registered once in four, as "kuku". Distance was not controlled, so this is not a pass or fail result.
Microphone gain was then raised to 30 dB (was 18 dB). The speaker clips the
microphone during loud playback even at 18 dB.

**Owner voice at 30 dB gain, threshold 0.20 (flashed):** quiet room about 150 to 230 RMS. In about one minute the
Gotchi detected 7 wakes (5 "hey kuku", 2 "kuku", scores 0.20 to 0.32). Roughly as many voice-like sounds did not
trigger; attempts and distance were not counted exactly, and the offline error sound covered some. Below the pass
mark so far. Loud sounds clip the microphone. The threshold was then lowered to 0.15. False wakes are unmeasured at either
value.

**Threshold 0.15 (flashed):** the owner was asked for 10 "Hey Kuku" attempts at 1 m. 4 wakes were logged (1 "hey
kuku" 0.19, 3 "kuku" 0.21 to 0.28), so about 4 of 10: fail. The first came just after startup and may not be an
attempt. Attempts came about 2 to 3 s apart, so the offline error sound covered some, but several clear, loud ones
were also missed. A lower threshold alone is unlikely to reach the pass mark. To try: log each attempt's score, add
pronunciation variants, and retest once the error sound is gone.

**Owner decision (1 December):** the microphone is accepted as working; stop testing it and move forward. Wake word
tuning moves to Phase 4. Tap-to-talk is the way to start a conversation until then.

Not verified on the device: volume keys, power key off, battery level on battery, the wake pass mark and false wakes.
Device echo cancellation is not enabled yet. The flashed app still logs microphone levels on USB
(`CONFIG_KUKU_MIC_METER`); the next app flash turns that off.

Wake word test method: record the USB log while saying each phrase 10 times from 1 m (record each heard, with its
score), then leave it in normal room sound and count false wakes. Pass mark as in the wake word section.

## Phase 1 results

Flashed `hardware-test-v1.0.0` at `0x0`: SHA-256 matched, same chip as the backup, flash verified, booted after a
watchdog reset.

| Part | Startup log | Checked by the owner |
|---|---|---|
| I2C: CST810 `0x15`, ES8311 `0x18`, accelerometer `0x19`, ES7210 `0x40` | All found | - |
| Audio codecs and accelerometer start-up | OK | Worked (speaker tones, mic level, tilt) |
| Touch | Three calibration points accepted | Worked |
| Screen | Driver started | Worked |
| Keys BOOT, power, volume down, volume up | Not logged | Worked |
| Charge detect (GPIO37) | Not logged | Reported working; levels not recorded, see below |

The owner reported "All worked". Charge detect needs care: on ESP32-S3R8, GPIO33-37 are wired to the octal PSRAM
([Espressif GPIO notes](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/peripherals/gpio.html)),
and the vendor test runs without PSRAM. Kuku OS needs PSRAM, so it should not use GPIO37 unless proven otherwise.

Second test, our own: [`Kuku_OS_bringup`](Kuku_OS_bringup/README.md), flashed and running.

| Check | Result |
|---|---|
| **Microphones** | **Working** after a fix: 0% empty samples, smooth waveform, both react to the speaker |
| Microphone fault found and fixed | ES7210 register `0x08` bit 4 must stay set. Writing `0x00` (as our first test and the vendor test did) zeroes about 7 of every 8 samples. Espressif's `esp_codec_dev` keeps the bit |
| TDM slot map | 0 = MIC1, 1 = MIC3 echo reference, 2 = MIC2, 3 = unused |
| **Echo reference** | **Working**: clean 1 kHz sine, follows its gain and playback volume, independent of the amplifier |
| Gains | With a 1 kHz tone at DAC -8 dB and about -12 dBFS, microphones clip from 12 dB up; reference at 37.5 dB peaks near 9,600. Tune microphone gain (0-6 dB) or limit volume before echo cancellation tests |
| Audio clocks | TDM in both directions at 16 kHz. Standard-mode TX with TDM RX timed out |
| GPIO17 | 2.094 V (about 4.19 V doubled) on USB; high resistance source, consistent with a battery divider. Not yet seen tracking the battery |
| GPIO37 | Follows the internal pull-up and pull-down on USB: nothing was driving it. Inconclusive |
| Unplug test, first attempt | Inconclusive: only 2 samples without USB (2.083 V against 2.100 V on USB), GPIO37 unchanged; counters had been reset, suggesting a power loss. Test updated to keep records in flash and beep on battery; to be repeated |
| Unplug test, second attempt | No beeps heard. Saved records: it ran without USB for up to 20 s, then lost power completely (power-on resets), and needed the power key to start. Cause not yet known |
| Battery readings without USB | GPIO17 2.084-2.087 V against 2.095 V on USB (supports a battery divider); GPIO37 still undriven |
| Unplug test, third attempt | Two runs without USB recorded at 12 s each, short of the 30 s needed for battery beeps (the beeps heard were probably start-up beeps). One power-on reset since flashing. Open fault: our firmware does not stay running on battery |
| Power-off latch | Not yet tested |
| Original 0.9.8 start-up code (disassembled from the backup) | Drives GPIO2 low as the power latch, as our test does; no extra hold pin found in board start-up. Battery code reads only GPIO17. Not every part of the firmware was examined |
| Differences still suspected | Our tests configure or probe GPIO3 and GPIO37, and draw less power (screen light off, no Wi-Fi) |
| Power probe, first run | Owner saw the light stay on; record shows one 15 s run and no restart. Not conclusive (early reconnection or a stalled program). The earlier "loses power" conclusion is unconfirmed: pressing the power key may itself have caused some restarts |
| **Power probe, second run** ([`Kuku_OS_powerprobe`](Kuku_OS_powerprobe/main/main.c)) | **Stayed running on battery**: 98 s with the screen light blinking, longest pause 77 ms, no restart. Power latch, battery and power circuit work with this firmware |
| Conclusion so far | The short runs came from something in the bring-up test, not a hardware fault. Not isolated; suspects are its probing of GPIO37, GPIO3 or GPIO17, its audio activity, or a stall. Kuku OS must be rechecked on battery as each of these is added; it will not use GPIO37 |
| Power probe, low-power run | **Passed**: 74 s with the screen light mostly off, longest pause 75 ms, no restart |

**Phase 1 closed on 30 November 2026.** Carried into Phase 2: echo cancellation, power-off by the power key, power
key and battery reading in our own firmware (rechecked on battery as each is added), speech quality. Dropped: charge
detect on GPIO37. The device currently runs the power probe.

Not yet tested: echo cancellation itself, wake word, and recorded speech quality.

## Phase 1 preparation

- Vendor test image: `cheeko-gotchi-hardware-test_merged.bin`, release
  [hardware-test-v1.0.0](https://github.com/ALTIO-AI-PRIVATE-LIMITED/cheeko-gotchi/releases/tag/hardware-test-v1.0.0),
  643,200 bytes, SHA-256 `38992f3aa181a03022e169d7678fba64dd18e295c7e9958b3c8a55de3e1948d2`. Built with ESP-IDF 5.5.2.
- It covers screen, touch, microphone level, speaker tones, motion, keys and the charge-detect pin. It uses no network.
- It does **not** cover battery level, power-off, microphone recording or the echo reference. A second test of our own
  is needed for those.
- Writing it at `0x0` replaces the bootloader, partition table, saved settings (including Wi-Fi) and the start of the
  0.9.8 firmware. Restoring means writing the Phase 0 backup, which is **untested**.
- GPIO17: the test drives it as the LCD reset. The 0.9.8 code searches for a battery sense pin and its log chose
  GPIO17 (about 2.1 V, doubled to 4.2 V). Still unresolved; a resistor divider there would make brief driving low risk,
  but that is an inference without a schematic.

## Phase 0 results (30 November 2026)

| Check | Result |
|---|---|
| Secure boot, flash encryption | Disabled |
| Download mode, including over USB | Enabled; secure download mode off; no eFuse write protection |
| Flash chip | 16 MB, quad, 3.3 V |
| Chip | ESP32-S3 revision v0.2, 8 MB PSRAM |
| Partition layout | Same as the public `partitions.s3.csv` |
| Running firmware | `micropixel` 0.9.8 in `ota_0`, built 4 November 2026; `ota_1` empty |
| Backup | Two 16 MB reads, identical, in `~/Kuku_Device_Backup/20261130-220437` |
| Backup SHA-256 | `a703e8c02a1a0de6a64e19b08c67da1266f563d991a9e91486d4972df6ce7775` |
| Device afterwards | Restarted normally on 0.9.8 with all 5 apps |
| Restore test | **Not done** (it writes to the device) |

- Enter download mode from the Mac: run esptool's `USBJTAGSerialReset` sequence on the port, wait for
  "waiting for download", then use esptool with `--before no-reset --after no-reset`. A single `esptool` command with
  its default reset failed to connect.
- Leave download mode: `esptool --before no-reset --after watchdog-reset flash-id`.
- Read-only backup script: `bash tools/phase0_backup.sh` (device already in download mode). Backups stay outside this
  folder because they contain secrets.

## 1. Goal

Replace the OEM CGotchi firmware with our own firmware ("Kuku OS") that boots straight into Kuku, talks through
our existing Cloudflare Worker, reacts playfully to touch, motion and sound, and uses all the hardware on the board.

## 2. Recommendation

Build new firmware on **[xiaozhi-esp32](https://github.com/78/xiaozhi-esp32) v2.6.0 (MIT)** as the audio and
network engine, with our own board support, our own UI and pet logic, and only our own cloud.

| Option | For | Against |
|---|---|---|
| **A. xiaozhi base + Kuku UI (recommended)** | Already has ES8311+ES7210 codec support, echo cancellation, wake word, Opus over WebSocket, OTA, emotions, device tools | Must write the board support; default cloud must be replaced; no app or game framework |
| B. Extend CGotchi (Apache-2.0) | Board display, touch, motion code exists; keeps WebAssembly apps | Mic and network support must be added; device runs 0.9.8 but public source is 0.9.6; still the OEM base |
| C. From scratch on ESP-IDF | Full control | We would rebuild the audio pipeline, protocol and OTA ourselves; longest and riskiest |

Cost of option A, accepted by the owner: the CGotchi App Store, cgotchi.com linking and all installed apps stop
working. Games are rewritten natively.

## 3. Hardware: what is on the board

Evidence key: **Log** = this device's startup log (firmware 0.9.8). **Test** = vendor
[hardware test firmware](https://github.com/ALTIO-AI-PRIVATE-LIMITED/cheeko-gotchi) (MIT). **Repo** =
[CGotchi board code](https://github.com/ALTIO-AI-PRIVATE-LIMITED/Cgotchi/tree/main/firmware/espressif/main/platform/boards/cheeko-gotchi) (0.9.6).
**Site** = cgotchi.com marketing text.

| Part | Details | Pins | Evidence |
|---|---|---|---|
| ESP32-S3R8 | Wi-Fi 2.4 GHz, BLE 5, native USB, 16 MB flash, 8 MB PSRAM | - | Repo |
| Display | JD9853, 296x240 landscape, SPI 40 MHz | CLK 9, MOSI 10, CS 14, DC 8, RST 17 (see conflicts), backlight 13 | Log, Repo, Test |
| Touch | CST810, I2C 0x15 | SDA 12, SCL 11, IRQ 1 (see conflicts) | Log, Test |
| Speaker | ES8311 (I2C 0x18) + NS4150B amp | MCLK 5, BCLK 15, WS 16, DOUT 6, amp enable 4 | Log, Repo, Test |
| Microphones | 2 mics on ES7210 (I2C 0x40); third input loops back the speaker for echo cancellation | DIN 7 | Log (chip found), Test |
| Motion | SC7A20 / LIS2DH12-compatible accelerometer, I2C 0x19 | no interrupt pin known | Log, Test |
| Keys | BOOT, power, volume down, volume up | 0, 3, 39, 40 | Log, Test |
| Power | Soft power latch, charge detect, 600 mAh battery | latch 2, charge 37 | Test, Repo, Site |
| Battery level | 4.20 V read while on USB | GPIO17 per log (see conflicts) | Log |

No camera, vibration motor, status LEDs or SD card appears in any source read. No gyroscope or magnetometer either.

### Conflicts to resolve on the bench (Phase 1)

1. **GPIO17**: both code sources call it the LCD reset; the 0.9.8 log reads battery voltage on it. Confirm with a
   schematic or measurement before driving it. It is also on ADC2, which shares with Wi-Fi.
2. **Touch interrupt**: the test firmware defines GPIO1 but polls; the 0.9.8 log says there is no interrupt line.
3. **Audio format**: the test firmware records 16 kHz standard stereo; board metadata says 24 kHz. Reading the speaker
   loopback probably needs 4-slot TDM. This is the biggest technical unknown.
4. Charge-detect polarity, accelerometer interrupt wiring and the power controller part are undocumented.

## 4. Findings that affect the plan

- **Bootloader access and security fuses are now confirmed** (see Phase 0 results). The earlier failed `esptool`
  attempts had left the device waiting without answering normal USB commands until it was reset.
- **The public source does not match the device.** The 0.9.8 firmware has mic, battery and Bluetooth keyboard support;
  public 0.9.6 does not. A full flash backup is the only restore path we control.
- **The installed Kuku app is not in the handoff.** The device has `local.kuku` 1.0.0; the handoff holds a 0.1.0
  "Hello World" scaffold that also requires a 320x320 screen. Losing the installed apps is accepted; they survive only
  in the Phase 0 backup.
- **Handoff firmware files** (`capture_session.hpp`, `pairing_gate.hpp`) are not needed with option A: audio is
  streamed, and pairing is replaced by server-issued device tokens.
- **Worker tests pass** (voice API, weather, models; mocked providers). The Worker is request/response and returns
  base64 MP3/WAV in JSON, which is a poor fit for a microcontroller. Add a streaming device channel beside it.
- **No Bluetooth speaker mode**: the ESP32-S3 has no Bluetooth Classic, so no A2DP audio.

## 5. Architecture

```text
Kuku OS (ESP32-S3)                       Cloudflare Worker "aidesktopbot"
  Face and scenes (LVGL)                   existing website and /v1 API (unchanged)
  Pet brain: mood, energy, memory          /device/ota        version, socket URL, pairing code
  Inputs: touch, keys, motion, sound       /device/ws  ----> Durable Object, one per device
  Audio: wake word, echo cancel, Opus <-->                    speech-to-text, chat, weather, search,
  Offline: games, clock, timers                               text-to-speech, quota, phone commands
  Power, settings, OTA with rollback     Phone/website ---> same Durable Object ---> pet
```

Phone control goes through the cloud, which avoids the browser's block on HTTPS pages calling a local HTTP device.

Voice path, to be proven by a short spike:

- Uplink: wrap the device's Opus packets in an Ogg container and send to Groq Whisper, falling back to Workers AI.
- Downlink: request Opus from Aura, unpack to frames. `opus` and `ogg` are each listed by
  [Cloudflare](https://developers.cloudflare.com/workers-ai/models/aura-2-en/), but the combination is not confirmed.
  Fallback: raw 16 kHz PCM. The Groq WAV fallback needs conversion or PCM playback support.
- End of speech: tap to stop first; then silence detection on the device.

## 6. Capabilities and playful behaviour

| Input | Behaviour |
|---|---|
| Tap face / hold | Talk to Kuku (listening, thinking, speaking animations) |
| Stroke, poke, swipe | Purr and heart eyes, giggle, change scene |
| "Hey Kuku" or "Kuku" | Hands-free wake (see below); tap-to-talk always works too |
| Speak while Kuku talks | Interrupt (needs echo cancellation to work) |
| Shake | Dizzy face; throw in rock-paper-scissors |
| Tilt | Eyes follow; tilt maze |
| Pick up / face down | Wake and greet / mute and sleep |
| Loud sound or clap | Startled, turns attention |
| Volume keys | Volume; menu navigation; mute combination |
| Power key | Short: screen off. Long: shut down |
| Charging, low battery | Eating animation, sleepy face |

Also: offline games (Copy Kuku, rock-paper-scissors, reaction, maze), clock, alarms, timers, weather, live questions,
repeat and cancel, volume and brightness, music clips streamed to the speaker, Bluetooth remote/keyboard mode,
Wi-Fi setup from a phone, device tools so Kuku can change its own volume, face or timers by voice.

### Wake word: "Hey Kuku" and "Kuku"

Detection runs on the device, so it costs no cloud allowance.

- First try: ESP-SR MultiNet 7 English, which xiaozhi supports for custom phrases on ESP32-S3. It needs about 2.9 MB
  PSRAM and 18 KB internal RAM, and about 11 ms of each 32 ms audio frame
  ([benchmark](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/benchmark/README.html)).
- Register both phrases through the assets `index.json` command list (the menu setting holds only one). Ship only the
  English model, otherwise the code picks the Chinese one. Add phoneme spellings for accuracy, which may need a small
  code change.
- Risk: Espressif documents MultiNet as a command recogniser used **after** a wake word. Using it as the always-on wake
  word is untested here, and no false-trigger figure exists. "Kuku" alone is likely to trigger falsely more often.
- Proposed pass mark: heard at least 9 of 10 times at 1 m, and under 1 false wake in 8 hours of normal room sound.
  Measure each phrase separately; offer a setting to turn off "Kuku" if it fails.
- Fallback if both fail: train a dedicated wake model (for example microWakeWord), which needs extra integration work,
  or order a custom Espressif model, which has a fee.

### Screen speed and frame rate

**Decision: keep the factory 40 MHz screen clock; no overclocking.** One 296x240 RGB565 frame (about 142 KB) then takes
at least 28.4 ms to send. These are calculations, not measurements.

- Face animation target: 60 fps, redrawing only changed areas (about 59% of the screen at most per frame; stay well
  below that).
- Scene changes and full-screen games target: 30 fps (ceiling about 35 fps).
- Keep audio on one core and drawing on the other; use flat shapes and sprites.
- No signal for syncing to the panel refresh was found, so avoid fast full-screen motion that can show tearing.
- Measure both targets on the device with wake word listening switched on.

## 7. Security and privacy

- Pairing: the pet shows a 6-digit code; the signed-in website claims it; the Worker issues a per-device token that
  can be revoked. The website access key never goes on the device. Rate-limit code claims and `/api/login`.
- TLS only. No calls to the OEM or xiaozhi cloud; verify by checking build settings and network traffic.
- Audio leaves the device only after a tap or wake word, with a visible mic indicator and a mute gesture.
- Do **not** enable secure boot or flash encryption: they are irreversible.
- Flash backups hold the Wi-Fi password and device keys. Keep them local; never commit or upload them.

## 8. Running cost

Free Workers AI allowance: 10,000 neurons a day ([pricing](https://developers.cloudflare.com/workers-ai/platform/pricing/)).
Assuming about 150 characters per spoken reply:

| Voice | Approximate free spoken replies per day |
|---|---|
| Aura 2 (current primary) | about 23 |
| Aura 1 | about 45 |

Today's 200-requests-per-device cap is far above this. **Decision: stay on the free plan.** For the device:

- Voice order: Aura 1, then Groq Orpheus (its own account limits, not checked), then text on screen with a chirp.
- Store fixed phrases (greetings, errors, timer alerts) on the device so they cost nothing.
- Keep games, reactions, clock, timers and wake word detection offline.
- Keep replies short, and show how much voice allowance is left.
- The website draws on the same daily allowance, so heavy website use leaves fewer replies for the pet.

Durable Objects are available on the
[free plan](https://developers.cloudflare.com/durable-objects/platform/pricing/); use WebSocket hibernation. Check
that audio packing fits the free plan's processing limits during the voice spike.

## 9. Phases

Each phase ends with a check on the real device. Size: S, M, L.

| Phase | Work | Done when | Size |
|---|---|---|---|
| **0. Safety gate** | Enter download mode by hand; read security info and fuses; back up all 16 MB twice and compare hashes; ask ALTIO for the 0.9.8 image and schematic | Fuses allow custom firmware, hashes match, restore of the backup proven | S |
| **1. Bring-up** | Flash the vendor hardware test; check every part; resolve section 3 conflicts; spike TDM echo reference | Screen, touch, both mics, speaker, motion, keys, battery and power-off all confirmed | M |
| **2. Kuku base** | Fork xiaozhi into a new Kuku OS repo; `kuku-gotchi` board (display, touch, audio, keys, power); own server URL; early test of both wake phrases | Boots, joins Wi-Fi, records and plays audio, survives power cycle, no third-party cloud, wake test results recorded | L |
| **3. Voice cloud** | Durable Object, device socket, pairing, streaming speech; website revoke; tests | Spoken question gets a spoken answer; cancel and reconnect work | L |
| **4. Personality** | Face engine, nine emotions, touch and motion reactions, mood and sleep, tune wake word, interrupt | Reactions feel immediate; wake pass mark met; face 60 fps and full screen 30 fps measured | L |
| **5. Features** | Games, timers, phone control on `/pet`, music, Bluetooth remote | Each feature checked on device; games use no AI quota | L |
| **6. Hardening** | OTA with rollback, battery life, 24-hour soak, recovery notes | Failed update rolls back; no crash in soak | M |

Phase 0 did not need the BOOT key: a reset from the Mac entered download mode.

**Stop conditions:** locked fuses; no reliable backup; hardware that cannot be confirmed. In those cases, keep the
current firmware and improve Kuku through the website, or ask ALTIO for supported access.

## 10. Tools

Present on this Mac: ESP-IDF 6.1 (esp32s3 target), esptool 5.7.0, WASI SDK 33, Node 24.16.0.
xiaozhi needs ESP-IDF 6.0.1 or later and recommends `release/v6.1`. Build in a path without spaces.
Reusable drivers: JD9853 and CST810 from the CGotchi and test repos (check each file's licence and keep notices).
The accelerometer driver is ours to write or port.

## 11. Decisions (30 November 2026)

1. Losing the CGotchi apps and app store is fine.
2. Wake phrases: "Hey Kuku" or "Kuku", with tap-to-talk also available.
3. Stay on the free Cloudflare plan for now.
4. Keep the factory 40 MHz screen clock.

## Not verified

Restoring the backup, schematic, microphone audio quality, echo cancellation on this enclosure, touch driver
compatibility with xiaozhi, Opus format from Aura, custom wake word quality, battery life, warranty terms.

## Sources

- <https://github.com/ALTIO-AI-PRIVATE-LIMITED/Cgotchi>
- <https://github.com/ALTIO-AI-PRIVATE-LIMITED/cheeko-gotchi>
- <https://cgotchi.com>
- <https://github.com/78/xiaozhi-esp32> ([protocol](https://github.com/78/xiaozhi-esp32/blob/main/docs/websocket.md), [OTA](https://github.com/78/xiaozhi-esp32/blob/main/docs/ota.md))
- <https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/wake_word_engine/ESP_Wake_Words_Customization.html>
- <https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/speech_command_recognition/README.html>
- <https://developers.cloudflare.com/workers-ai/platform/pricing/>
- <https://developers.cloudflare.com/durable-objects/platform/pricing/>

## Rounded corners (6 December 2026)

The corner ruler showed 2.25 of 7 squares along the edge row, a radius of about 58 px. Panel buttons and title, the bottom button rows, the password keyboard, the message card and the status icons were moved inward (`safe_area.h`); no behaviour changed. Flashed, and the owner confirmed it looks right. `tests/panel_test.cc` tap positions were updated but the test was not re-run (it needs a computer build of LVGL).

## Look polish (6 December 2026)

Appearance only, no behaviour change: rounder outlined panel buttons, ringed slider knobs, a page that fades darker towards the bottom, a reddish Power off button, a line under the message header, an outlined Cancel button. Flashed; the owner confirmed it looks good.

## Widget screen (6 December 2026)

Swipe up from the bottom edge opens a widget screen (`widgets.cc`): clock with date and a countdown timer (+1/+5/+10 min, Start/Pause, Reset, up to 99 minutes; `timer.h`, checked by `tests/timer_test.cc`). When the timer ends the face turns happy, "Time is up!" shows and a tone plays every 2 s for 30 s; a tap on the face silences it. Swipe down or the cross closes it. Flashed; the owner confirmed it works. Not done: alarms at a time of day, voice and website control of the timer, more widgets (weather, battery, message history, music).

## Alarms and website timer (6 December 2026)

Deployed (`f56341ac-b573-4657-b42c-0042a56a2df9`, live script matches the build) and flashed; not yet tried by the owner. Device: a second widget page with three alarms (`alarm.h`: Off / Once / Daily, steps of 5 minutes, saved in NVS key `alarms`, rung by the input task each second; a tap on the face stops it). The report now has `widgets`, `timer {state,left,v}` (described only when it changes) and `alarms`; commands `timer` {action set/add/start/pause/reset, seconds} and `alarm` {slot,time,mode}. Worker: `device-control.js` (readState, checkCommand, `withTimerNow`), the session stamps the timer when its version changes. Website: Timer and Alarms cards on My AI Pet (checked in a browser with a fake device). All Worker tests pass; `tests/alarm_test.cc` and `timer_test.cc` pass.


## Widgets menu, offline toys and lock (built 6 December 2026, not yet installed)
Widget list (Timer, Alarms, Ball pit, Dino run, Ring maze, Lock). Long press 1.5 s toggles lock; unlocked allows swipe up/left/right. Toys use tilt and need no Wi-Fi. Worker: commands `widgets_lock`, `widget`; state `widgets_locked`, `scores`. Website: My AI Pet now has Pet / Widgets / Settings views, plus a Music tab (files, links, playlist, plays in the browser only). Music is never on the device. Later ideas: stopwatch, pomodoro, breathing guide, dice, bubble level, more toys.

### Change after first trial (6 December 2026)
The tilt games (Ball pit, Ring maze) were removed because the tilt did not work well; Pop it and Spinner (touch) replace them. Timer page is now one big Start button with +1/+5/+10 min; alarm rows are time, +1h, +5m and Off/Once/Daily; the header shows the time. Ringing shows a shaking wide-eyed face (`Expression::kRinging`) instead of a notification. Worker widget names: list, timer, alarms, dino, pop, spin, close.

## Live music relay (built 6 December 2026)
Website Music tab, option "My AI Pet": the page reads the song and sends it in 16 KB pieces over a WebSocket to the Worker (Durable Object role `feed`), which passes it to the device's `music` socket. The device keeps about 190 KB in a PSRAM ring buffer, decodes MP3, averages down to 16 kHz mono and plays it. The page sends only while less than 150 KB is unacknowledged. Pause/next/previous work; no seeking. Needs Web on. Stops for conversations, alarms and timers. Only MP3 decoders are in the firmware. Speaker output is 16 kHz so music sounds telephone-like (the codec rate is fixed by the board). Not yet tested on the device.

### Change: music plays from online storage, not through the page (6 December 2026)
The live relay stopped when the page was minimised, so songs are now uploaded once (MP3 only, 15 MB each, 30 songs, 60 MB) into the device's own Durable Object storage (`device-music.js`; no R2, nothing on the AI Pet) and the Worker streams them to the AI Pet itself, paced by the AI Pet's acknowledgements. The page only sends commands (`music`: play, pause, resume, next, prev, stop), so it can be closed. The AI Pet firmware is unchanged. The music library card is on the website's Widgets view and Music tab; browser playback was removed. Playback stops when a conversation, alarm or timer takes the speaker.

## Stopwatch, Pomodoro, music loop and voice (6 Dec 2026)
- Widgets: Stopwatch and Pomodoro on the device (3x3 list) and as website cards. The Music page no longer pops up when a song starts.
- Music plays in a loop (one song repeats itself); next/previous wrap round. "Play music", "next song", "stop the music" are caught in the Worker before the chat model (`MUSIC_REQUEST` in `device-session.js`).
- Battery: the screen dims after 20 s while music plays. Wi-Fi streaming and the 240 MHz CPU remain the other drains; a real current measurement is still to do.

## Clean-up (6 Dec 2026)
- Pop it, Stopwatch and Pomodoro removed (device and website). Widgets now: Timer, Alarms, Dino run, Music, Lock.
- A touch while music plays only wakes the screen (BOOT talks), so music is no longer cut off by accident.
- Low battery: the screen wakes with a warning at 15% (every 5 min) and 5% (every 2 min).
- Panel Power off now runs on its own task, stops music, shows "Switching off..." and holds the latch 3 s. Not yet confirmed on the device; the unit stays on while USB is connected.

- Music: a music note bobs beside the eyes; a double tap starts a conversation while music plays (a single touch only wakes the screen); the song pauses during the conversation and resumes after it.

## Radio, pet, drawing, pictures (6 Dec 2026)
- Radio: stations (name + MP3 stream link, up to 10) are kept in the Worker; `startRadio` in `device-session.js` fetches the stream and relays it on the music socket with the same acknowledgements as a song. Only MP3 streams.
- Pet care widget (`pet.h`): fun falls 1 point per 120 s; Play and Pat refill (feeding was removed on 6 December). Saved every 5 minutes. Website card plays and pats.
- Draw widget: a canvas in PSRAM, six colours, Clear.
- Picture message: the site shrinks an image to 296x240 JPEG (under 90 KB) and posts it; the AI Pet is told, fetches `/device/picture`, decodes with `jpeg_to_image_fit` and shows it.
- Long messages can be dragged on the device; the website's preview scrolls.
- Not yet tried on the device: all of the above.
