# Kuku Gotchi

Kuku OS board for the Cheeko Gotchi (OSTB_XIAOZHI_V1.2, ESP32-S3R8). Hardware findings and the project plan are in
`../../../../docs/PROJECT_NOTES.md`.

| Part | Notes |
|---|---|
| Screen | JD9853, 296x240 landscape, SPI 40 MHz, software reset, RGB order (BGR showed blue as yellow) |
| Touch | CST810; a short tap acts like BOOT. It reports screen coordinates directly (confirmed from corner taps). A screen tap never starts Wi-Fi setup |
| Talking | Tap or BOOT to start, again to send; tap during a reply to stop it |
| Face | Glowing eyes and mouth drawn by `face.cc` (gradients, halo, smooth morphing), for neutral, listening, thinking, speaking and the server's emotions. The device uses the robot style (two electric-blue eyes and a small mouth that smiles, frowns, opens when it laughs or talks), with extra faces cool, shy, excited, bored and confused (the server's emotion names map to them; at rest it also tries cool and shy for a moment now and then) |
| Play | Slide a finger: heart eyes. Hold a finger: laughs. Shake: dizzy. Tilt: eyes follow. Left 2 minutes: dozes and dims |
| Widgets | Swipe up from the bottom edge (or left/right) opens a list: Timer, Alarms (3), and offline toys Dino run (best score saved, touch only) and Pet (the pet's own face and a Fun bar that runs down with time, Play and Pat; `pet.h`, tests in `tests/pet_test.cc`; the face on the main screen looks bored or sad when fun is low). Times show in 12-hour AM/PM; an alarm or finished timer shows a shaking wide-eyed face until tapped. Press and hold the screen 1.5 s to lock widgets (only faces) or unlock. Website Widgets tab controls all of it. Rules in `games.h`, tests in `tests/games_test.cc` |
| Control panel | Swipe down from the top: volume, mute, brightness, Wi-Fi (saved, scan with keyboard, phone setup, forget), doze time, restart, power off. Swipe up or the cross closes it |
| Messages | A long website message scrolls by itself and can be dragged (`message_card.cc`). A picture from the website is fetched from `/device/picture`, decoded and shown (`picture_card.cc`); a tap closes it |
| Music | The website's Music tab can play MP3 songs through the AI Pet: the page streams the file through the Worker (`/api/devices/music` to `/device/music`), `music_player.cc` decodes it with the MP3 decoder from esp_audio_codec and plays it at 16 kHz mono. Songs live in the Worker, not the device; internet radio (MP3 streams) is relayed live the same way. They play in a loop (one song repeats). Say "play music", "next song" or "stop the music" (handled by the Worker, no AI). The screen dims after 20 s while music plays to save battery. The Music page no longer opens by itself. A music note shows beside the eyes. A double tap (or BOOT) starts a conversation and the song waits, then goes on; an alarm or timer stops it |
| Buttons | Cancel while listening, waiting or talking; Repeat for 20 s after a reply |
| Web control | Off until "Web" is switched on in the panel (remembered). A second connection (`web_control.cc`) reports settings and takes commands from the website |
| Motion | Accelerometer at 0x19. Axes measured on the device (`config.h`). The sensor once stopped updating and needed a full power cycle; the code resets it when readings freeze, which did not help that time |
| Audio | ES8311 out, ES7210 in; MIC3 is the speaker loopback |
| Keys | BOOT talk, volume keys, power key: hold 2 s and release to switch off on battery |
| Battery | GPIO17 through a 1:2 divider; no charge detection |

## Server

The device asks the Kuku Worker (`/device/ota`) for its settings, shows a 6-digit pairing code until the owner enters
it on the website's Pet control page, then talks over a WebSocket. A turn is sent when the talker pauses for 1.5 seconds
after speaking (`kuku::SpeechEnd` in `gestures.h`), or at once with a tap; the server stops listening at 20 seconds.

If the Gotchi is removed on the website, it shows a new code by itself: within seconds when Web is on or on the next
talk attempt, and within 5 minutes otherwise (`Application::CheckPairing`).

## Updating over Wi-Fi

Updates need no cable. Build, then sign on your computer (the private key lives in `~/.kuku/firmware-signing.pem`, outside the project; back it up, because without it only a USB cable can update the pet):

```bash
python3 tools/sign_update.py sign <build folder>/xiaozhi.bin     # writes kuku-update-<version>.kfw
```

Raise `PROJECT_VER` in `firmware/CMakeLists.txt` first: the AI Pet only accepts a newer version. On the website open My AI Pet, Settings, Software update, upload the `.kfw` file and press Update. The AI Pet restarts, downloads the file (a short-lived signed link, offered once after you press the button), checks the signature with the public key built into it (`ota_public_key.h`) and only then switches to the new software. It refuses an update below 25% battery. A new version that cannot reach the server is rolled back by the bootloader on the next restart. The first version with this feature has to be installed by USB. Changing the key means a USB install too (`sign_update.py pubkey` rewrites the header and prints the key for `PUBLIC_KEY_HEX` in `worker/firmware.js`).

## Website messages

With Web on, the website can send a message as text (large letters, scrolling if long, tap to close; no AI) or as
voice (read aloud by the text-to-speech service). Test the screen with `tests/message_card_test.cc`.

## Build

```bash
idf.py -B /tmp/kuku-os -DSDKCONFIG=/tmp/kuku-os/sdkconfig -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.esp32s3;main/boards/kuku-gotchi/sdkconfig.kuku" -DIDF_TARGET=esp32s3 build
```

The JD9853 driver is copied from ALTIO CGotchi (Apache-2.0).

## Microphone levels

Add `CONFIG_KUKU_MIC_METER=y` to the build configuration to log microphone and echo reference levels once a second
(`MicMeter` lines on USB). It is off by default.

## Rounded corners

The screen's corners are rounded (radius about 58 px, measured with the corner ruler on 6 December 2026: 2.25 of 7 squares showed along the edge row). `safe_area.h` gives `SafeInset(top, bottom, height)`, the distance from the side edges that keeps a row of items on screen; the panel, message card and status icons use it. Add `CONFIG_KUKU_CORNER_TEST=y` to draw the ruler again. `tests/safe_area_test.cc` checks the maths (`c++ -std=c++17 safe_area_test.cc`).

## Checks on a computer

`tests/gestures_test.cc` checks touch and motion recognition, `tests/panel_test.cc` drives the control panel with
simulated taps (host LVGL needs the keyboard and Montserrat 20). `tests/face_preview.cc` draws every expression to an
image using a Mac build of LVGL. For accelerometer calibration, build with `CONFIG_KUKU_MOTION_LOG=y`.
