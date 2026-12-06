# Setup guide

Everything below uses your own accounts and keys. Allow about an hour the first time.

## 1. The website and API (Cloudflare Worker)

```bash
cd worker
npm ci
npx wrangler login
```

Create the storage the Worker uses and put its id into `wrangler.jsonc` (replace `REPLACE_WITH_YOUR_KV_NAMESPACE_ID`):

```bash
npx wrangler kv namespace create KUKU_SEARCH_CACHE
```

Set your own keys. Wrangler asks you to type each value; it is stored only in your Cloudflare account:

```bash
npx wrangler secret put API_KEY      # the website sign-in key: choose a long random value
npx wrangler secret put PET_KEY      # a different long random value: unlocks the pet and music pages
npx wrangler secret put GROQ_API_KEY # optional: free key from console.groq.com
```

Deploy, then open the address it prints and sign in with your `API_KEY`:

```bash
npm run deploy
```

Optional extras (`EXA_API_KEY`, `TAVILY_API_KEY`, `OPENROUTER_API_KEY`, `DEEPGRAM_API_KEY`, `NVIDIA_API_KEY`, `WIKIPEDIA_CONTACT`) are set the same way; see `worker/README.md`.

To try it on your computer first, copy `.dev.vars.example` to `.dev.vars`, fill it in and run `npx wrangler dev`.

## 2. The pet's software

Install [ESP-IDF 6.1](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32s3/get-started/index.html), then:

1. Open `firmware/main/boards/kuku-gotchi/sdkconfig.kuku` and set `CONFIG_OTA_URL` to your Worker address plus `/device/ota`, for example `https://kuku-ai-pet.yourname.workers.dev/device/ota`.
2. **Generate your own update key** (once). The signing key never leaves your computer:

   ```bash
   mkdir -p ~/.kuku && chmod 700 ~/.kuku
   openssl ecparam -name prime256v1 -genkey -noout -out ~/.kuku/firmware-signing.pem
   chmod 600 ~/.kuku/firmware-signing.pem
   python3 tools/sign_update.py pubkey
   ```

   This rewrites `firmware/main/ota_public_key.h` and prints a hex key. Tell the Worker the same key: `npx wrangler secret put FIRMWARE_PUBLIC_KEY` and paste the hex. **Back up `firmware-signing.pem` somewhere private.** Without it, updates need a USB cable.
3. Build:

   ```bash
   cd firmware
   idf.py -B build -DSDKCONFIG=build/sdkconfig \
     -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.esp32s3;main/boards/kuku-gotchi/sdkconfig.kuku" \
     -DIDF_TARGET=esp32s3 build
   ```

4. **Back up the pet's original flash before flashing** (16 MB), so you can always go back:

   ```bash
   python -m esptool --chip esp32s3 --port /dev/cu.usbmodemXXXX read-flash 0 0x1000000 original-flash.bin
   ```

5. Flash: `idf.py -B build -p /dev/cu.usbmodemXXXX flash`. The first flash replaces the partition table, so it must be a full flash.

## 3. Pair the pet

1. On the pet, swipe down from the top, join Wi-Fi (the first time it opens a hotspot you join from your phone) and switch **Web** on.
2. The pet shows a 6-digit code. On the website open **My AI Pet**, enter your `PET_KEY` if asked, then the code.
3. Install the website on your phone from the **Guide** tab (Install button).

## 4. Update the pet over Wi-Fi

1. Raise `PROJECT_VER` in `firmware/CMakeLists.txt` (the pet only accepts a newer version).
2. Build as above, then sign: `python3 tools/sign_update.py sign firmware/build/xiaozhi.bin` writes `kuku-update-<version>.kfw`.
3. Website, **My AI Pet**, **Settings**, **Software update**: upload the `.kfw` and press **Update**. The pet restarts, downloads, checks your signature and installs. It stays on the old software if anything is wrong.

## Troubleshooting

- **Website says "Login is not configured":** the `API_KEY` secret is not set.
- **Pet shows a code again:** it was removed on the website; enter the new code.
- **Pet is "Not connected" on the website:** switch Web on in the pet's control panel and check Wi-Fi.
- **Update rejected:** the Worker's `FIRMWARE_PUBLIC_KEY` or the firmware's `ota_public_key.h` does not match your signing key, or the version is not higher.
- **Flashing fails with "No serial data received":** unplug and replug USB.
