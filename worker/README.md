# Kuku Cloudflare Worker

Kuku provides a responsive React chat website and JSON API from one Cloudflare Worker. The website uses the existing access key to sign in. The frontend uses Vite, Tailwind CSS, shadcn/ui component patterns, and Hugeicons. There is no Android APK in this project.

## Files

- `worker.js`: routes, security headers, static frontend assets
- `auth.js`: access key login, signed session cookie, bearer authentication
- `chat-api.js`: existing chat and live search/weather handling
- `voice-api.js`: `/v1` API, daily quota, speech transcription and synthesis
- `models.js`: Workers AI LLM, then Groq, then OpenRouter
- `search-rules.js`, `search.js`, `free-sources.js`, `weather.js`: when to search, live search, free sources and weather
- `src/main.jsx`: React login, chat, voice, history, and theme interface
- `src/style.css`: Tailwind theme and responsive Kuku styling
- `src/components/ui`: reusable shadcn-style button and textarea components
- `src/lib/utils.js`: shared class-name utilities
- `components.json`: shadcn/ui project setup
- `index.html`, `vite.config.js`: frontend entry point and build configuration
- `dist/`: production assets served by the Worker
- `package.json`, `package-lock.json`: frontend/build dependencies
- `voice-api.test.mjs`: local integration checks with mocked providers
- `wrangler.jsonc`: Worker AI and KV bindings

## Frontend development

Install dependencies with `npm install`, start the local UI with `npm run dev`, and create production assets with `npm run build`. `npm run deploy` builds the UI before deploying the Worker. Wrangler serves the generated `dist/` files through the `ASSETS` binding while the Worker protects `/` and `/login` and handles API routes. shadcn/ui components live in the project and are styled with Tailwind CSS; Hugeicons are imported from the free Stroke Rounded React package.

## Configuration

Required bindings/secrets: `API_KEY`, `AI`, `SEARCH_KV`, `GROQ_API_KEY`. The production `SEARCH_KV` binding uses the `KUKU_SEARCH_CACHE` namespace. Optional keys: `EXA_API_KEY`, `TAVILY_API_KEY`, `OPENROUTER_API_KEY`, `NVIDIA_API_KEY`, `DEEPGRAM_API_KEY`. Keep all key values in Cloudflare secrets, never source files.

Groq Whisper Turbo is the primary STT provider. Workers AI `@cf/openai/whisper-large-v3-turbo` is the backup. Both are instructed to transcribe English (`language: en`), and Kuku replies in English. Chat uses Workers AI GLM 4.7 Flash, then Groq GPT-OSS 20B, NVIDIA Nemotron 3.5 Super (see NVIDIA below), OpenRouter free router, and finally Groq GPT-OSS 120B. Website TTS uses Workers AI `@cf/deepgram/aura-1` (half the per-character price of Aura 2), then Groq `canopylabs/orpheus-v1-english`, then Workers AI `@cf/deepgram/aura-2-en`. Both Cloudflare voices share one daily allowance with the AI Pet's voice. MeloTTS is unavailable as of November 20, 2026. If all TTS options fail, Kuku returns text without `audio_url`.

### NVIDIA

Deployed 1 December 2026 at the owner's request, after being told the following. To remove it, delete the `nvidia`
entry in `models.js` (or the `NVIDIA_API_KEY` secret) and deploy. NVIDIA's API Trial Terms allow testing and evaluation only, not production (1.2, 1.4), ask users not to
send personal or confidential data (2.6a, 4.3), and say prompts and answers are collected to improve NVIDIA products,
including AI models (3.3). Thinking is switched off (`enable_thinking: false`); with it on, replies were slow or empty.
Tested with the real key: short replies in about 0.4 to 0.9 s; a long detailed answer ran past 700 tokens and was
passed to the next backup. It does no web search, so search limits are unchanged.

## Search

`search-rules.js` searches only for questions that need current information; everyday chat does not. It is a set of
word rules, so some current questions are still missed and answered without a search. Saying "search for ..." always
searches.

Order: saved result, then free sources, then Exa, then Tavily. Free sources are Frankfurter exchange rates
(https://frankfurter.dev/, no key) and, **only if the `WIKIPEDIA_CONTACT` variable is set**, Wikipedia for
"who is the ... of ..." office holders and "population of ...". Wikipedia asks automated callers to give a contact
(web address or email), which is sent in the User-Agent. No free news source is used: Google News RSS terms allow only
personal feed readers, and GDELT was slow and rate limited in a test.

Cache: scores and market prices 5 minutes, news 15, other prices 30, general 1 hour, exchange rates 6 hours, office
holders and population 12 hours. If every source fails, Kuku still answers, begins with "I couldn't check live
information, so this may be out of date.", and the response carries `search_unavailable: true`.

## AI Pet voice

The AI Pet's replies and spoken messages use Workers AI Aura 1 (Luna), then, if `DEEPGRAM_API_KEY` is set, Deepgram's
own API with the same voice (`aura-luna-en`, Ogg Opus, `mip_opt_out=true`), then Workers AI Aura 2. If all fail the
reply is shown as text. Deepgram spends the account's credit; the AI Pet's 250 daily turns bound the use. The website's
voice order is unchanged. Tested 1 December 2026 with the real key in a private preview: about 1.2 to 1.3 s for 53 and
379 characters (Cloudflare 0.7 s for the short one), 60 ms mono packets, and speech-to-text heard the words correctly.
Deployed as `14b8404e`; a switch to Deepgram on the live site has not been observed. The price effect of the opt-out was not found in Deepgram's pages that were read.

## Chat page

Conversations (saved in the browser only) can be renamed or deleted from the list. While a reply is coming the send
button stops it; the server may still finish the work and count the request. The latest answer has **Try again**.

## AI Pet replies

For the AI Pet's spoken turns, chat tries Groq GPT-OSS 20B first (4 s limit), then Cloudflare, then the other backups.
In a private test on 1 December with ten made-up questions, Groq answered all ten (median 0.4 s) and Cloudflare seven
(median 1.0 s), the other three reaching its 3.5 s limit. This sends every AI Pet turn to Groq, whose free limits are
shared with the other Groq uses. A device whose hello has `features.auto_send` may speak for 20 s in a hands-free
turn; others are cut off at 8 s.

## Authentication and quota

The website signs in at `/login` using the existing access key and receives a seven-day HttpOnly, Secure, SameSite=Strict cookie. API clients may use `Authorization: Bearer <API_KEY>`. Every `/v1` call also needs `X-Device-Id`, an 8–100 character identifier containing only letters, digits, `_`, or `-`. The website creates a random ID in localStorage. API clients should persist their own random ID per installation. This is an honest-client identifier, not tamper-resistant device identity.

Each `/v1` request consumes one of **250 requests per device per UTC day**. The counter is stored in `SEARCH_KV` and expires after midnight UTC. A daily limit response is HTTP 429 with JSON `text_out`, `emotion`, `error: "daily_limit"`, and `remaining: 0`. Cloudflare KV is eventually consistent and has a per-key write rate limit, so this cap is approximate under concurrent or rapid requests. A strict cap requires a Durable Object or database transaction. Other existing routes are not counted.

## API

All `/v1` responses are JSON and contain `text_out` and `emotion` (one of `neutral`, `happy`, `sad`, `surprised`, `sleepy`, `playful`, `caring`, `concerned`, or `curious`, chosen by simple rules rather than emotion detection). Successful voice or TTS responses may also contain `audio_url`, currently an MP3 data URI from Cloudflare or WAV data URI from Groq rather than a stored file URL. A data URI increases JSON response size and should not be saved in chat history indefinitely. The website shows a playback control.

| Route | Request | Response |
| --- | --- | --- |
| `GET /v1/usage` | `X-Device-Id` header; no request quota consumed | `limit`, `remaining`, `reset_at` |
| `POST /v1/chat` | JSON `{ "prompt": "Hello", "history": [] }` | `text_out`, `emotion`, `provider`, `model`, `searched`, `sources`, `remaining` |
| `POST /v1/stt` | multipart `audio` file; optional `duration_ms` | transcript in `text_out`, `emotion`, `remaining` |
| `POST /v1/tts` | JSON `{ "text": "Hello" }` | input in `text_out`, `emotion`, optional `audio_url`, `tts_available`, `remaining` |
| `POST /v1/voice` | multipart `audio` file; optional `duration_ms` and `history` JSON array | answer in `text_out`, transcript in `text_in`, `emotion`, optional `audio_url`, `tts_available`, `remaining` |

Audio is limited to 10 MB, with no fixed recording timer. API clients may send `duration_ms` for information; if supplied, it must be positive. STT tries Groq and then Workers AI. If both fail, it returns HTTP 502 with a message the client can display. If all LLM providers fail, the v1 API returns a canned reply. If TTS fails, the response still contains text. A standard `/v1/voice` request counts once against the daily cap.

The primary Workers AI chat model has a 3.5-second response deadline before Groq is tried; Each Groq, NVIDIA or OpenRouter attempt has an 8-second request deadline. Cloudflare TTS has a 6-second deadline before Groq TTS is tried (10 seconds). These deadlines keep slow providers from leaving the pet in a thinking or speaking state indefinitely. A timed-out Workers AI operation may continue at the provider even after Kuku has moved to a backup.
Groq GPT-OSS uses low reasoning effort and reserves at least 400 output tokens so short voice answers are less likely to end mid-sentence.

The website shows replies as text only: spoken replies are for the AI Pet. Its microphone buttons call `/v1/voice?text_only=1` (one daily request) and it never calls `/v1/tts`. The **My AI Pet** tab still offers Text or Voice messages; Voice is spoken by the device. The ordinary `/v1/voice` response still includes audio when TTS succeeds. Kuku routes weather questions directly to Open-Meteo, other time-sensitive questions through live Exa/Tavily search and then the LLM, and general questions directly to the LLM. Routing uses fast text rules; it does not call a separate classifier model.
Weather requests can name an area and city (for example, Madhapur in Hyderabad). Kuku resolves the area near the city; if it cannot pinpoint the area, it states that it used the city instead. An immediate location clarification after a weather question stays in the weather route. Voice clients should send recent conversation messages in `history` to preserve that context.

To reduce waiting, spoken answers are limited to about 220 model tokens, Groq STT receives `language=en`, and each live search provider has an eight-second timeout. Text chat keeps the longer response limit. The UI shows text before the separate TTS request finishes; actual latency still depends on the upstream providers and network.

For API clients, voice replies synthesize up to 2,000 characters; `audio_truncated` indicates when a longer voice answer was shortened. The full answer remains in `text_out`. The recording panel has a timer, waveform, Cancel and Done controls. Pending answers show an animated loading state.

When Aura fails, Groq Orpheus receives chunks of at most 200 characters. Multi-part results include `audio_urls` in playback order; `audio_url` remains the first part for compatibility. Clients should play all parts. The full answer remains in `text_out`. Groq TTS has its own account limits and pricing; check the account plan before relying on the backup for high volume.

Example text request:

```sh
curl -X POST 'https://YOUR-WORKER.YOUR-SUBDOMAIN.workers.dev/v1/chat' \
  -H 'Authorization: Bearer YOUR_ACCESS_KEY' \
  -H 'X-Device-Id: my-device-12345' \
  -H 'Content-Type: application/json' \
  -d '{"prompt":"Hello","history":[]}'
```

The existing `POST /api/chat` and legacy `POST /` remain available with their original response shape. `GET /` serves the chat website, `GET /login` serves the login page, and `POST /api/login` and `/api/logout` manage the session. Text chat on the new website uses `/v1/chat`, so it shares the daily cap with voice.

## Deployment and checks

Deploy all source files together with Wrangler or Cloudflare Workers Quick Edit. Do not paste secret values into code. After deployment, check login, text chat, voice recording, dark mode, and a phone-width layout. For live weather, ask “what is the weater in hyderabad” and confirm the response identifies Open-Meteo and a timestamp. Conversations live in the browser's localStorage and are not synced across devices. Rotating `API_KEY` invalidates existing website sessions.

Run `node voice-api.test.mjs` to check API routing, quota responses, STT fallback, TTS fallback, and text-only TTS failure with local mocks. The test does not use live providers.

Search results are cached by kind of question (see Search below). Weather follow-ups such as “what about tomorrow?” reuse the location from the recent weather question. Audio clients may send recent messages in the `history` form field. Error fallbacks return an HTTP error and `fallback: true`; clients should display `text_out`. Generated emotion labels are approximate interface cues, not detection of a user’s emotional state. Voice audio may require multiple clips and a maximum of 2,000 characters. AI Elements suggestion controls are installed from the AI Elements registry.

Kuku supports happy, sad, surprised, and sleepy face expressions. The `emotion` field is chosen with simple phrase rules and is only a presentation cue; it is not a reliable assessment of a person’s emotions. Clients must fall back to neutral for unknown labels.

Backup model availability and quotas depend on the provider account. GPT-OSS 120B is used only after the other chat options fail; it shares the same Groq account and may not help with organization-wide limits. Its billing follows that account plan. Cloudflare Aura 2 is tried after Aura 1 and Groq TTS; it shares Cloudflare neurons, so it cannot avoid an exhausted account-wide quota. Responses explicitly marked as cut off by a provider are rejected and a backup is tried instead. These changes do not increase Kuku’s existing 250-request daily device cap.

The website displays approximate requests remaining for this device in the navigation. It reads `GET /v1/usage` on load and refreshes it while visible. This read does not consume the daily cap. Cloudflare KV is eventually consistent, so the counter and enforcement are approximate across simultaneous requests. Provider quotas and costs are separate.


## CGotchi pet response mode

Pet mode is optional and does not change default website responses. Send `"mode":"pet"` in the JSON body of `POST /v1/chat`, or a multipart text field named `mode` with the value `pet` to `POST /v1/voice`. The existing `text_only=1` query still works. Mode is not used by `/v1/stt` or `/v1/tts`.

```sh
curl -X POST 'https://YOUR-WORKER.YOUR-SUBDOMAIN.workers.dev/v1/voice' \
  -H 'Authorization: Bearer YOUR_ACCESS_KEY' \
  -H 'X-Device-Id: my-cgotchi-12345' \
  -F 'mode=pet' \
  -F 'audio=@question.wav;type=audio/wav'
```

Successful pet responses retain `text_out`, `emotion`, provider/source metadata, and voice audio fields. They additionally include `mode: "pet"`, `display_text` (up to 48 Unicode code points), and `response_truncated`. `text_out` is the exact text passed to speech generation. General answers aim for one or two sentences, with a maximum of 45 words; explicit requests for more detail allow up to 80 words. Short answers are kept intact even when they have more sentences. These are practical bounds, not an AI guarantee. If text was shortened, `response_truncated` is true and `full_text` contains the original answer; clients must not assume the short version contains every detail. Weather display and speech are generated directly from Open-Meteo's data; source metadata remains available. Location clarifications and provider failures use short text and existing error statuses.

Example response (audio omitted):

```json
{"mode":"pet","text_in":"What is the weather in Madhapur?","text_out":"In Madhapur, it is 24 degrees Celsius and cloudy.","display_text":"Madhapur: 24°C · cloudy","emotion":"neutral","response_truncated":false,"tts_available":true,"audio_url":"data:audio/mpeg;base64,..."}
```

Expressions are approximate text-rule cues: `neutral`, `happy`, `sad`, `surprised`, `sleepy`, `playful`, `caring`, `concerned`, and `curious`. Unknown labels should render neutral. `audio_url` is the first data URI, not a hosted URL; when `audio_urls` is present, play every element in order. Audio may be MP3 or WAV depending on the provider. The CGotchi's actual playback support must be checked with the real device. On TTS failure, show `display_text` and use `text_out`; no audio field is guaranteed. The existing authentication, quota and 10 MB audio limit still apply.

## Pet control browser prototype

Open `/pet` after signing in, or select Pet control in the chat sidebar. The **My AI Pet** tab controls a paired AI Pet (see Website control below). The **Browser Kuku** tab is a browser-only simulation: it does not connect to or control a physical device. The face, Copy Kuku, and rock-paper-scissors run in the browser. Microphone permission is needed for voice, which sends audio to `/v1/voice` in pet mode. Typed questions use `/v1/chat` and voice uses `/v1/voice?text_only=1`, one request each; replies are shown as text, not spoken. Cancel stops recording or waiting on a request; upstream work may continue and quota may already be consumed. Recorded audio and recent history remain in page memory for the session; audio and prompts are sent to the existing Kuku API and its providers.

The official CGotchi app runtime documentation currently says its guest apps do not have microphone or network access. Actual on-device voice and Wi-Fi phone control therefore require compatible firmware changes or future runtime support, a device-specific authenticated pairing protocol, and hardware testing. Do not interpret the browser preview as installed or paired firmware.

The pet control page also has a local music player. It plays a user-selected audio file using the phone or computer's browser; the file stays on that device and is not sent to Kuku's API. Playback formats depend on the browser. It does not yet play on the physical pet. The page pauses music when its voice interaction starts.

## Physical device (Kuku OS)

Kuku OS devices use the xiaozhi WebSocket protocol. `device-api.js` routes requests, `device-registry.js` and
`device-session.js` are two SQLite-backed Durable Objects (bindings `KUKU_REGISTRY`, `KUKU_DEVICE`; migration
`kuku-devices-v1`), and `ogg-opus.js` repacks audio without re-encoding it.

| Route | Use | Authentication |
|---|---|---|
| `POST /device/ota` | Server time, socket address, pairing code or device token | `Device-Id` and `Client-Id` headers |
| `POST /device/ota/activate` | 202 while waiting to be paired, then 200 | Same headers |
| `GET /device/ws` | Voice session | Same headers and the device's bearer token |
| `GET /api/devices`, `POST /api/devices/claim`, `POST /api/devices/revoke` | Pair, list and remove devices | Website sign-in |

- Pairing: the device shows a 6-digit code, valid 10 minutes; the signed-in owner enters it under Pet control. Five
  wrong codes block claiming for 10 minutes. At most 5 paired and 10 waiting devices.
- Only token hashes and a hash of the device identifiers are stored. The website access key never goes to a device.
  Anyone who can reach the Worker can request a pairing code, which can fill the waiting slots; a code does nothing
  until the owner enters it.
- A turn: microphone packets are wrapped in Ogg for speech-to-text (Groq, then Workers AI), answered by the pet-mode
  chat, and spoken with Aura 1, then Aura 2, as Opus. If neither voice works the reply is shown as text. There is no
  Groq voice for devices because it returns WAV.
- Recordings under 0.6 s are ignored. Tap-to-talk turns end with a second tap (20 s limit). Wake word turns end after 8 s because end of speech is not
  detected yet. Each device has 250 turns a day, and shares the Workers AI daily allowance with the website.
- "Repeat" or "say that again", or a `{"type":"repeat"}` message from the device, replays the last reply without
  asking the AI or the voice service again.
- The last three exchanges and the last spoken reply are kept per device and deleted when the device is removed.

Run `node device-api.test.mjs` for pairing, authentication, audio packing and turn handling with local fakes.

## Website control

While "Web" is on in the AI Pet's panel, it holds a second socket (`GET /device/control`, same authentication as the
voice socket) and reports `{"type":"state", ...}` on changes and every 20 s. The device counts as online while a report
is under 60 s old. The website reads `GET /api/devices` every 2 s and sends `POST /api/devices/command` with
`{id, name, value}`: `volume`, `mute`, `brightness`, `doze`, `wifi_connect`, `wifi_forget` (not the network in use),
`cancel`, `repeat`, `restart`. `device-control.js` checks both directions. Commands to an offline device are refused,
not queued. Saved network names are sent to the Worker; Wi-Fi passwords are not. Five wrong access keys from one
address block website sign-in from it for 10 minutes (the bearer-token API is not limited).

### Messages

`POST /api/devices/command` with `name: "message"` and `value: {mode, text}`. `mode: "text"` is passed to the device to
show, with no AI call. `mode: "voice"` calls the text-to-speech model only, stores the audio for two minutes, and the
device fetches it over its voice socket with `{"type":"message"}`. Limits: 400 characters, 12 lines, ASCII and Latin-1
(typographic quotes, dashes and ellipses are converted), 30 spoken messages a day; voice is refused while the device is
busy or muted. Older firmware, which does not report `messages: true`, is refused.

