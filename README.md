# Kuku AI Pet

An open-source AI desk pet: a small touch-screen robot with a face, a voice and a phone-friendly website to control it.
You run everything yourself, on your own free Cloudflare account, with your own keys. **No keys, passwords or accounts
of anyone else are in this repository.**

| | |
|---|---|
| **Pet** | Talk to it (tap, speak, it answers aloud), 18 expressive faces, touch and shake reactions, a Fun bar with Play and Pat |
| **Widgets** | Timer, three alarms, an offline Dino game, a pet page (12-hour clock, AM/PM) |
| **Music** | Play MP3 songs you upload and live internet radio through the pet's speaker |
| **Website** | Send text, voice or pictures to the pet's screen, control volume, brightness, Wi-Fi and widgets, installable on your phone as an app |
| **Security** | Sign-in key, a second *pet key*, signed over-the-air updates (only your own signature is accepted), no secrets in the code |
| **Updates** | Update the pet over Wi-Fi from the website, with progress, rollback and history |

```
 phone / browser ──► Cloudflare Worker (website + API, free tier) ◄──► the pet (ESP32-S3, over Wi-Fi)
                       │  chat + voice via Workers AI / Groq / ...
                       └─ KV + Durable Objects (pairing, state, songs)
```

## What is here

| Folder | Contents |
|---|---|
| [`worker/`](worker) | The Cloudflare Worker: React website, chat and voice API, pairing, widgets, music, updates. Has tests. |
| [`firmware/`](firmware) | Kuku OS, the pet's software (ESP-IDF 6.1, LVGL 9), based on [xiaozhi-esp32](https://github.com/78/xiaozhi-esp32) v2.6.0. The pet board is in `firmware/main/boards/kuku-gotchi`. |
| [`tools/`](tools) | `sign_update.py`: signs firmware for over-the-air updates. |
| [`docs/`](docs) | [`SETUP.md`](docs/SETUP.md) (step by step) and project notes. |

## Personality and About you

The pet talks as a playful, cheeky companion (in English). Change its character in `DEVICE_PROMPT` in
`worker/device-session.js`. On the website, **My AI Pet → Settings → About you** holds optional notes about the owner
(`worker/profile.js`); they are added to the pet's instructions. The pet pages have light and dark themes.

## What you need

- **The pet:** built and tested on the *Cheeko Gotchi* board (ESP32-S3R8, 296x240 round-cornered screen, JD9853, CST810 touch). Other boards need their own board folder (see `firmware/docs`).
- A free [Cloudflare](https://dash.cloudflare.com/sign-up) account.
- Node.js 20+, and for the firmware ESP-IDF 6.1.
- Optional: a free [Groq](https://console.groq.com/) key for faster chat and speech recognition.

## Quick start

Full instructions with every command are in **[docs/SETUP.md](docs/SETUP.md)**. In short:

1. **Deploy the website and API** (10 minutes): `cd worker && npm ci`, create a KV namespace, set your own `API_KEY` and `PET_KEY` with `npx wrangler secret put`, then `npm run deploy`.
2. **Build and flash the pet**: put your Worker address in `firmware/main/boards/kuku-gotchi/sdkconfig.kuku`, build, back up the original flash, flash.
3. **Pair**: the pet shows a 6-digit code; enter it on the website's My AI Pet tab.
4. **Update later over Wi-Fi**: create your own signing key, build, sign, upload on the website, press Update.

## Your keys, not mine

Nothing secret is stored here. You create and keep your own:

| Secret | Needed? | Where it lives |
|---|---|---|
| `API_KEY` | yes: the website sign-in key | Cloudflare secret |
| `PET_KEY` | recommended: second key for the pet and music pages | Cloudflare secret |
| `GROQ_API_KEY` | optional: faster chat and speech | Cloudflare secret |
| `EXA_API_KEY`, `TAVILY_API_KEY`, `OPENROUTER_API_KEY`, `NVIDIA_API_KEY`, `DEEPGRAM_API_KEY`, `WIKIPEDIA_CONTACT` | optional extras | Cloudflare secrets |
| Firmware signing key | needed for over-the-air updates | `~/.kuku/firmware-signing.pem` on your computer only |

`.gitignore` excludes `.dev.vars`, `*.pem`, `*.kfw` and build output. The public half of the update key is built into the
firmware (`firmware/main/ota_public_key.h`); the one in this repo is only a placeholder, so **generate your own** (see SETUP).

## Tests

```bash
cd worker && npm ci && for t in device-api models search voice-api; do node $t.test.mjs; done
```

## Safety and privacy

- During a conversation the pet sends audio to your own Worker, which passes it to the speech and chat providers you enabled. Check those providers' privacy terms.
- Anything saved under **About you** is kept in your Worker and sent to the chat providers with each question. Do not enter passwords, IDs, or bank or health details. You can delete it on the website.
- Flashing replaces the pet's software. Read the backup step in SETUP first.
- If children will use it, review replies yourself; this project has no child-safety certification.

## Credits and licence

MIT, see [LICENSE](LICENSE). The firmware is based on [xiaozhi-esp32](https://github.com/78/xiaozhi-esp32) (MIT); the
JD9853 screen driver is adapted from ALTIO CGotchi (Apache-2.0). Third-party components keep their own licences.
