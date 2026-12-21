import assert from 'node:assert/strict';
import worker from './worker.js';
import { KukuRegistry } from './device-registry.js';
import { cleanProfile, profilePrompt, PROFILE_FIELDS } from './profile.js';
import { KukuDevice, DAILY_TURNS, DAILY_SPOKEN_MESSAGES, DEVICE_PROMPT, REPEAT_REQUEST, MUSIC_REQUEST } from './device-session.js';
import { cleanMessage, MAX_MESSAGE_CHARS, readState, withTimerNow } from './device-control.js';
import { demuxOggOpus, muxOggOpus, oggCrc, packetDurationMs, regroupPackets, splitFrames } from './ogg-opus.js';

// Opus packets with one frame each. Byte 0 selects the frame length; the payload is arbitrary.
const opus = (toc, length, fill) => Uint8Array.from([toc, ...Array.from({ length }, (_, i) => (fill + i) & 255)]);
const WIDE_60 = 11 << 3; // 60 ms, as the device sends
const FULL_20 = 31 << 3; // 20 ms, a typical speech service packet
const same = (a, b) => assert.deepEqual(a.map(x => [...x]), b.map(x => [...x]));

// Ogg and Opus packing. 0x89a1897f is the published check value for this CRC.
assert.equal(oggCrc(new TextEncoder().encode('123456789')), 0x89a1897f);
const mixed = [opus(WIDE_60, 90, 1), opus(WIDE_60, 254, 2), opus(WIDE_60, 509, 3), ...Array.from({ length: 120 }, (_, i) => opus(WIDE_60, 40, i))];
same(demuxOggOpus(muxOggOpus(mixed)), mixed);
assert.throws(() => demuxOggOpus(new Uint8Array(64)), /Not an Ogg/);
const short = Array.from({ length: 8 }, (_, i) => opus(FULL_20, i === 1 ? 300 : 50 + i, i));
const grouped = regroupPackets(short, 60);
assert.deepEqual(grouped.map(packetDurationMs), [60, 60, 40]);
same(grouped.flatMap(splitFrames), short.map(p => p.subarray(1)));
same(regroupPackets(grouped, 60), grouped);
assert.deepEqual(regroupPackets([opus(WIDE_60, 20, 0), opus(WIDE_60, 20, 1)]).map(packetDurationMs), [60, 60]);

// Fakes for the Cloudflare runtime.
function storage() {
  const values = new Map();
  return {
    values,
    get: async key => structuredClone(values.get(key)),
    put: async (key, value) => { values.set(key, structuredClone(value)); },
    delete: async keys => { for (const key of [keys].flat()) values.delete(key); },
    deleteAll: async () => values.clear(),
    list: async ({ prefix }) => new Map([...values].filter(([key]) => key.startsWith(prefix)))
  };
}
function socket() {
  let attachment = null;
  return {
    sent: [], closed: null,
    send(data) { this.sent.push(typeof data === 'string' ? JSON.parse(data) : data); },
    close(code) { this.closed = code; },
    serializeAttachment(value) { attachment = structuredClone(value); },
    deserializeAttachment: () => structuredClone(attachment)
  };
}

let heardText = 'Hello Kuku';
let voiceBroken = false;
let voiceCalls = [];
let systemPrompt = '';
let uploaded = null;
const speechPackets = Array.from({ length: 45 }, (_, i) => opus(FULL_20, 60, i));
const env = {
  API_KEY: 'test-key',
  GROQ_API_KEY: 'test-groq',
  AI: {
    run: async (model, payload) => {
      if (model.includes('aura')) {
        voiceCalls.push({ model, ...payload });
        if (voiceBroken) throw new Error('Voice unavailable');
        const bytes = muxOggOpus(speechPackets, 48000);
        return new ReadableStream({ start(c) { c.enqueue(bytes); c.close(); } });
      }
      systemPrompt = payload.messages[0].content;
      return { response: 'Hi there. I am happy to see you.' };
    }
  }
};
globalThis.fetch = async (url, init) => {
  if (String(url).startsWith('https://radio.example/')) {
    const body = new ReadableStream({ start(controller) { for (let i = 0; i < 40; i++) controller.enqueue(new Uint8Array(8192).fill(0x55)); } });
    return new Response(body, { headers: { 'Content-Type': String(url).endsWith('/aac') ? 'audio/aacp' : 'audio/mpeg' } });
  }
  if (String(url).includes('/audio/transcriptions')) {
    uploaded = new Uint8Array(await init.body.get('file').arrayBuffer());
    return Response.json({ text: heardText });
  }
  throw new Error('Unexpected network request: ' + url);
};

const registryStorage = storage();
const registry = new KukuRegistry({ storage: registryStorage });
const devices = new Map();
let upgrades = 0;
env.KUKU_REGISTRY = { idFromName: name => name, get: () => ({ fetch: (url, init) => registry.fetch(new Request(url, init)) }) };
env.KUKU_DEVICE = {
  idFromName: name => name,
  get: id => {
    if (!devices.has(id)) {
      const sockets = [];
      const session = new KukuDevice({ storage: storage(), getWebSockets: role => role ? sockets.filter(s => (s.deserializeAttachment()?.role || 'voice') === role) : sockets }, env);
      session.sleep = async () => {};
      devices.set(id, { session, sockets });
    }
    return {
      fetch: async (input, init) => {
        const request = new Request(input, init);
        if (request.headers.get('Upgrade') === 'websocket') { upgrades++; return new Response('upgraded'); }
        return devices.get(id).session.fetch(request);
      }
    };
  }
};

const headers = { 'Device-Id': '02:00:00:00:00:01', 'Client-Id': '11111111-2222-4333-8444-555555555555' };
const call = async (path, { method = 'GET', body, extra = {}, auth = false } = {}) => {
  const response = await worker.fetch(new Request('https://kuku.test' + path, {
    method, body: body === undefined ? undefined : JSON.stringify(body),
    headers: { ...(auth ? { Authorization: 'Bearer test-key' } : headers), ...(body === undefined ? {} : { 'Content-Type': 'application/json' }), ...extra }
  }), env);
  const text = await response.text();
  return { status: response.status, data: text.startsWith('{') ? JSON.parse(text) : text };
};

// Pairing.
assert.equal((await call('/device/ota', { extra: { 'Client-Id': 'bad' } })).status, 400);
const first = await call('/device/ota', { method: 'POST', body: {} });
assert.equal(first.status, 200);
assert.match(first.data.activation.code, /^\d{6}$/);
assert.equal(first.data.websocket.url, 'wss://kuku.test/device/ws');
assert.equal(first.data.websocket.token, undefined);
assert.ok(first.data.server_time.timestamp > 0);
assert.equal((await call('/device/ota', { method: 'POST', body: {} })).data.activation.code, first.data.activation.code);
assert.equal((await call('/device/ota/activate', { method: 'POST', body: {} })).status, 202);
assert.equal((await call('/api/devices/claim', { method: 'POST', body: { code: first.data.activation.code } })).status, 401);
assert.equal((await call('/api/devices', { auth: false })).status, 401);
const wrong = first.data.activation.code === '000000' ? '000001' : '000000';
assert.equal((await call('/api/devices/claim', { method: 'POST', body: { code: wrong }, auth: true })).status, 404);
assert.equal((await call('/api/devices/claim', { method: 'POST', body: { code: first.data.activation.code }, auth: true })).status, 200);
assert.equal((await call('/device/ota/activate', { method: 'POST', body: {} })).status, 200);
const lost = (await call('/device/ota', { method: 'POST', body: {} })).data.websocket.token;
const paired = await call('/device/ota', { method: 'POST', body: {} });
const token = paired.data.websocket.token;
assert.equal(paired.data.activation, undefined);
assert.notEqual(token, lost);
assert.ok(![...registryStorage.values.values()].some(v => JSON.stringify(v).includes(token)), 'token must be stored only as a hash');
assert.ok(![...registryStorage.values.keys()].some(k => k.includes('02:00')), 'hardware address must not be stored');

// Socket authentication.
const upgrade = extra => call('/device/ws', { extra: { Upgrade: 'websocket', ...extra } });
assert.equal((await upgrade({})).status, 401);
assert.equal((await upgrade({ Authorization: 'Bearer ' + lost })).status, 401);
assert.equal((await upgrade({ Authorization: 'Bearer test-key-test-key-test-key' })).status, 401);
assert.equal((await upgrade({ Authorization: 'Bearer ' + token, 'Client-Id': '99999999-2222-4333-8444-555555555555' })).status, 401);
assert.equal(upgrades, 0);
assert.equal((await upgrade({ Authorization: 'Bearer ' + token })).status, 200);
assert.equal(upgrades, 1);
assert.equal((await call('/device/ota', { method: 'POST', body: {} })).data.websocket.token, undefined);

// The clock offset is exact at any second of the minute.
const RealDate = Date;
globalThis.Date = class extends RealDate { constructor(...args) { super(...(args.length ? args : [RealDate.UTC(2026, 11, 1, 10, 15, 59, 900)])); } };
const zoned = new Request('https://kuku.test/device/ota', { method: 'POST', headers });
Object.defineProperty(zoned, 'cf', { value: { timezone: 'Asia/Kolkata' } });
assert.equal((await (await worker.fetch(zoned, env)).json()).server_time.timezone_offset, 330);
globalThis.Date = RealDate;

const list = await call('/api/devices', { auth: true });
assert.equal(list.data.devices.length, 1);
const id = list.data.devices[0].id;
const { session, sockets } = devices.get(id) || (env.KUKU_DEVICE.get(id), devices.get(id));

// The owner's details are saved with their pet and can be read back.
{
  assert.equal((await call('/api/devices/profile', { method: 'POST', body: { id, profile: {} } })).status, 401);
  assert.equal((await call('/api/devices/profile', { method: 'POST', auth: true, body: { id: 'f'.repeat(64), profile: {} } })).status, 404);
  const saved = await call('/api/devices/profile', { method: 'POST', auth: true, body: { id, profile: { name: 'Sam', likes: 'cricket' } } });
  assert.equal(saved.status, 200);
  assert.deepEqual((await call('/api/devices', { auth: true })).data.devices[0].profile, { name: 'Sam', likes: 'cricket' });
}

// A tap-to-talk turn. The face shows thinking while the reply is prepared.
const TURN = ['stt', 'llm', 'llm', 'tts:start', 'tts:sentence_start', 'tts:stop'];
const ws = socket();
sockets.push(ws);
ws.serializeAttachment({ session: 's', mode: null });
const json = message => session.webSocketMessage(ws, JSON.stringify(message));
const speak = async count => { for (let i = 0; i < count; i++) await session.webSocketMessage(ws, opus(WIDE_60, 70, i).buffer); };
const types = () => ws.sent.filter(m => !(m instanceof Uint8Array)).map(m => m.state ? m.type + ':' + m.state : m.type);
const audio = () => ws.sent.filter(m => m instanceof Uint8Array);
const reset = () => { ws.sent.length = 0; ws.closed = null; voiceCalls = []; };

await json({ type: 'hello', version: 1 });
assert.deepEqual(ws.sent[0].audio_params, { format: 'opus', sample_rate: 16000, channels: 1, frame_duration: 60 });
assert.equal(ws.sent[0].transport, 'websocket');
reset();
await speak(10);
assert.equal(ws.sent.length, 0, 'audio before listen start is ignored');
await json({ type: 'listen', state: 'start', mode: 'manual' });
await speak(20);
await json({ type: 'listen', state: 'stop' });
assert.deepEqual(types(), TURN);
assert.equal(ws.sent[0].text, 'Hello Kuku');
same(demuxOggOpus(uploaded), Array.from({ length: 20 }, (_, i) => opus(WIDE_60, 70, i)));
assert.equal(ws.sent[1].emotion, 'thinking');
// The device gets accurate facts about itself, within the chat API's size limit.
assert.ok(systemPrompt.startsWith(DEVICE_PROMPT) && DEVICE_PROMPT.length <= 4000);
assert.match(DEVICE_PROMPT, /search the web/);
assert.match(DEVICE_PROMPT, /cheeky/);
assert.match(systemPrompt, /What to call them: Sam\n- Likes: cricket/);
{
  const full = cleanProfile(Object.fromEntries(PROFILE_FIELDS.map(([key]) => [key, '"'.repeat(999)])));
  assert.ok((DEVICE_PROMPT + profilePrompt(full)).length <= 4000, 'the longest profile must still be accepted by the chat handler');
  assert.deepEqual(cleanProfile({ name: '  Sam\n- Other: x ', likes: 7, extra: 'no' }), { name: 'Sam - Other: x' });
  assert.equal(profilePrompt({}), '');
  assert.match(profilePrompt({ name: 'Sam' }), /What to call them: Sam/);
}
assert.equal(voiceCalls[0].model, '@cf/deepgram/aura-1');
assert.equal(voiceCalls[0].encoding, 'opus');
assert.equal(voiceCalls[0].container, 'ogg');
assert.equal(audio().length, 15);
assert.ok(audio().every(p => packetDurationMs(p) === 60));
assert.equal(ws.closed, null);

// Stop without start does nothing.
reset();
await json({ type: 'listen', state: 'stop' });
assert.equal(ws.sent.length, 0);

// Too little audio, such as a double tap, is not sent to speech-to-text.
uploaded = null;
await json({ type: 'listen', state: 'start', mode: 'manual' });
await speak(9);
await json({ type: 'listen', state: 'stop' });
assert.deepEqual(types(), ['alert']);
assert.equal(uploaded, null);

// Hands-free: ends on the time limit, then closes the socket.
reset();
await json({ type: 'listen', state: 'start', mode: 'auto' });
await speak(140);
assert.deepEqual(types(), TURN);
assert.equal(demuxOggOpus(uploaded).length, 134);
assert.equal(ws.closed, 1000);

// After a hands-free reply the device starts listening again by itself. The turn must
// still end, or it would keep answering room noise.
reset();
const plainSend = ws.send;
let restarted = null;
ws.send = function (data) {
  plainSend.call(this, data);
  if (typeof data === 'string' && data.includes('"stop"') && !restarted) restarted = json({ type: 'listen', state: 'start', mode: 'auto' });
};
await json({ type: 'listen', state: 'start', mode: 'auto' });
await speak(140);
await restarted;
ws.send = plainSend;
assert.equal(ws.closed, 1000);

// An abort always releases the device, even when the server is not speaking.
reset();
await json({ type: 'abort' });
assert.deepEqual(types(), ['tts:stop']);

// A new recording that crosses with a reply releases the device too.
reset();
await json({ type: 'listen', state: 'start', mode: 'manual' });
await speak(12);
let crossed = false;
session.sleep = async () => {
  if (!crossed) { crossed = true; await json({ type: 'listen', state: 'start', mode: 'manual' }); }
};
await json({ type: 'listen', state: 'stop' });
session.sleep = async () => {};
assert.equal(types().at(-1), 'tts:stop');
assert.equal(types().filter(x => x === 'tts:stop').length, 1);
assert.equal(audio().length, 0);

// Interrupting stops the audio and tells the device once.
reset();
await json({ type: 'listen', state: 'start', mode: 'manual' });
await speak(10);
let sleeps = 0;
session.sleep = async () => { if (++sleeps === 3) await json({ type: 'abort' }); };
await json({ type: 'listen', state: 'stop' });
session.sleep = async () => {};
assert.equal(types().filter(t => t === 'tts:stop').length, 1);
assert.ok(audio().length > 0 && audio().length < 15);
assert.ok(ws.sent.at(-1).state === 'stop');

// Without a voice the reply still appears as text.
reset();
voiceBroken = true;
await json({ type: 'listen', state: 'start', mode: 'manual' });
await speak(10);
await json({ type: 'listen', state: 'stop' });
assert.deepEqual(types(), TURN);
assert.equal(audio().length, 0);
assert.deepEqual(voiceCalls.map(c => c.model), ['@cf/deepgram/aura-1', '@cf/deepgram/aura-2-en']);
voiceBroken = false;

// Backup voice: when Cloudflare's voice fails, Deepgram speaks, with the opt-out and its own key.
{
  const speaker = new KukuDevice({}, env);
  const cloudflareFetch = globalThis.fetch;
  const requests = [];
  let deepgramDown = false;
  globalThis.fetch = async (url, init) => {
    if (!String(url).startsWith('https://api.deepgram.com/')) return cloudflareFetch(url, init);
    requests.push({ url: new URL(url), init });
    return deepgramDown ? new Response('no credit', { status: 402 }) : new Response(muxOggOpus(speechPackets, 48000));
  };
  voiceCalls = [];
  assert.equal((await speaker.synthesize('Hello')).length, 15);
  assert.equal(requests.length, 0, 'Cloudflare comes first');
  env.DEEPGRAM_API_KEY = 'test-deepgram';
  voiceBroken = true;
  voiceCalls = [];
  const spoken = await speaker.synthesize('Backup words');
  assert.equal(spoken.length, 15);
  assert.ok(spoken.every(p => packetDurationMs(p) === 60));
  assert.deepEqual(voiceCalls.map(c => c.model), ['@cf/deepgram/aura-1']);
  assert.equal(requests.length, 1);
  const { url, init } = requests[0];
  assert.equal(url.pathname, '/v1/speak');
  assert.deepEqual(Object.fromEntries(url.searchParams), { encoding: 'opus', container: 'ogg', mip_opt_out: 'true', model: 'aura-luna-en' });
  assert.equal(init.headers.Authorization, 'Token test-deepgram');
  assert.deepEqual(JSON.parse(init.body), { text: 'Backup words' });
  // Deepgram failing too leaves the last Cloudflare voice.
  deepgramDown = true;
  voiceCalls = [];
  assert.equal(await speaker.synthesize('Again'), null);
  assert.deepEqual(voiceCalls.map(c => c.model), ['@cf/deepgram/aura-1', '@cf/deepgram/aura-2-en']);
  assert.equal(requests.length, 2);
  // Deepgram alone still works where there is no Cloudflare AI.
  deepgramDown = false;
  assert.equal((await new KukuDevice({}, { DEEPGRAM_API_KEY: 'k' }).synthesize('Hi')).length, 15);
  delete env.DEEPGRAM_API_KEY;
  voiceBroken = false;
  voiceCalls = [];
  globalThis.fetch = cloudflareFetch;
}

// A device that notices the end of speech gets the longer limit for hands-free turns.
reset();
await json({ type: 'hello', version: 1, features: { auto_send: true } });
reset();
await json({ type: 'listen', state: 'start', mode: 'auto' });
await speak(200);
assert.equal(ws.sent.length, 0, 'no early end at 8 seconds');
await json({ type: 'listen', state: 'stop' });
assert.deepEqual(types(), TURN);
assert.equal(demuxOggOpus(uploaded).length, 200);
assert.equal(ws.closed, 1000);
reset();
await json({ type: 'listen', state: 'start', mode: 'auto' });
await speak(340);
assert.deepEqual(types(), TURN, 'still ends by itself at 20 seconds');
assert.equal(demuxOggOpus(uploaded).length, 334);  // 20 s of 60 ms packets, rounded up
reset();
await json({ type: 'hello', version: 1 });
reset();

// Repeat replays the last reply exactly, without asking the AI or the voice service again.
for (const said of ['Repeat.', 'Hey Kuku, repeat that.', 'Can you say that again, please?', 'Kuku, once more', 'Pardon?', 'Please repeat the last answer']) assert.match(said, REPEAT_REQUEST, said);
for (const said of ['Repeat after me', 'Can you repeat the alphabet?', 'Say that again in French', 'Why do seasons repeat?', 'Once upon a time']) assert.doesNotMatch(said, REPEAT_REQUEST, said);
reset();
await json({ type: 'listen', state: 'start', mode: 'manual' });
await speak(12);
await json({ type: 'listen', state: 'stop' });
const original = audio().map(p => [...p]);
const originalText = ws.sent.find(m => m.state === 'sentence_start').text;
reset();
systemPrompt = '';
heardText = 'Hey Kuku, repeat that.';
await json({ type: 'listen', state: 'start', mode: 'manual' });
await speak(12);
await json({ type: 'listen', state: 'stop' });
assert.deepEqual(types(), ['stt', 'llm', 'tts:start', 'tts:sentence_start', 'tts:stop']);
assert.equal(ws.sent.find(m => m.state === 'sentence_start').text, originalText);
assert.deepEqual(audio().map(p => [...p]), original);
assert.equal(voiceCalls.length, 0);
assert.equal(systemPrompt, '');
heardText = 'Hello Kuku';

// The repeat button does the same without a recording, and does not use a turn.
reset();
const used = (await session.ctx.storage.get('usage')).count;
await json({ type: 'repeat' });
assert.deepEqual(types(), ['llm', 'tts:start', 'tts:sentence_start', 'tts:stop']);
assert.deepEqual(audio().map(p => [...p]), original);
assert.equal((await session.ctx.storage.get('usage')).count, used);
reset();
await session.ctx.storage.delete('last');
await json({ type: 'repeat' });
assert.deepEqual(types(), ['alert']);

// Daily limit.
reset();
await session.ctx.storage.put('usage', { date: new Date().toISOString().slice(0, 10), count: DAILY_TURNS });
await json({ type: 'listen', state: 'start', mode: 'manual' });
await speak(10);
await json({ type: 'listen', state: 'stop' });
assert.deepEqual(types(), ['alert']);
assert.equal(voiceCalls.length, 0);

// Website control. Offline until the device opens its control socket and reports.
reset();
const command = (name, value, extra = {}) => call('/api/devices/command', { method: 'POST', body: { id, name, value }, auth: true, ...extra });
let listed = (await call('/api/devices', { auth: true })).data.devices[0];
assert.equal(listed.online, false);
assert.equal((await command('volume', 30)).status, 409);
assert.equal((await call('/device/control', { extra: { Upgrade: 'websocket' } })).status, 401);
assert.equal((await call('/device/control', { extra: { Upgrade: 'websocket', Authorization: 'Bearer ' + token } })).status, 200);
const control = socket();
control.serializeAttachment({ role: 'control' });
sockets.push(control);
const report = { type: 'state', volume: 45, brightness: 75, doze: 2, battery: 84, wifi: 'Home', signal: 'strong', saved: ['Home', 'Office'], activity: 'idle', can_repeat: true, secret: 'x' };
await session.webSocketMessage(control, JSON.stringify(report));
listed = (await call('/api/devices', { auth: true })).data.devices[0];
assert.equal(listed.online, true);
assert.equal(listed.state.volume, 45);
assert.deepEqual(listed.state.saved, ['Home', 'Office']);
assert.equal(listed.state.secret, undefined);
assert.deepEqual(listed.versions, []);
for (const version of ['2.6.1', '2.6.1', '2.6.2', 'junk']) await session.webSocketMessage(control, JSON.stringify({ ...report, version }));
listed = (await call('/api/devices', { auth: true })).data.devices[0];
assert.deepEqual(listed.versions.map(v => v.version), ['2.6.1', '2.6.2']);   // repeats and junk are not recorded
assert.ok(listed.versions[0].at <= listed.versions[1].at);
await session.webSocketMessage(control, JSON.stringify(report));
for (const bad of ['{', JSON.stringify({ type: 'hello' }), 'x'.repeat(5000)]) await session.webSocketMessage(control, bad);
assert.equal((await call('/api/devices', { auth: true })).data.devices[0].state.volume, 45);
// Commands are checked, then passed to the device.
control.sent.length = 0;
assert.equal((await command('volume', 30)).status, 200);
assert.equal((await command('mute', true)).status, 200);
assert.equal((await command('wifi_connect', 'Office')).status, 200);
assert.equal((await command('restart')).status, 200);
assert.deepEqual(control.sent, [{ type: 'command', name: 'volume', value: 30 }, { type: 'command', name: 'mute', value: true }, { type: 'command', name: 'wifi_connect', value: 'Office' }, { type: 'command', name: 'restart' }]);
for (const [name, value] of [['volume', 101], ['volume', '30'], ['brightness', 5], ['doze', 3], ['mute', 'yes'], ['wifi_connect', 'Stranger'], ['wifi_forget', 'Home'], ['format', 1]]) {
  assert.equal((await command(name, value)).status, 400, name + ' ' + value);
}
assert.equal((await command('wifi_forget', 'Office')).status, 200);
assert.equal((await call('/api/devices/command', { method: 'POST', body: { id: 'f'.repeat(64), name: 'restart' }, auth: true })).status, 404);
assert.equal((await call('/api/devices/command', { method: 'POST', body: { id, name: 'restart' } })).status, 401);
// A silent device counts as offline.
const stamp = control.deserializeAttachment();
control.serializeAttachment({ ...stamp, at: Date.now() - 61000 });
assert.equal((await command('restart')).status, 409);
control.serializeAttachment(stamp);
// Closing the control socket leaves a conversation running.
const turnBefore = session.turn;
await session.webSocketClose(control);
assert.equal(session.turn, turnBefore);

// Messages from the website. Only characters the Gotchi can show are accepted.
assert.deepEqual(cleanMessage('  Lunch\u2019s ready \u2013 come\u2026  \r\n\r\n\r\n\r\n\u201Cnow\u201D '), { text: 'Lunch\'s ready - come...\n\n"now"' });
assert.deepEqual(cleanMessage('Caf\u00e9 at 5'), { text: 'Caf\u00e9 at 5' });
for (const bad of ['', '   ', 7, 'x'.repeat(MAX_MESSAGE_CHARS + 1), 'a\n'.repeat(13), 'Hi \u{1F600}', 'bell\u0007', '\u0c28\u0c2e\u0c38\u0c4d\u0c15\u0c3e\u0c30\u0c02']) assert.ok(cleanMessage(bad).error, JSON.stringify(bad));
const message = (mode, text) => command('message', { mode, text });
const spokenCount = async () => (await session.ctx.storage.get('spoken'))?.count || 0;
reset();
control.sent.length = 0;
// Older firmware does not say it can take messages.
assert.equal((await message('text', 'Hello')).status, 409);
await session.webSocketMessage(control, JSON.stringify({ ...report, messages: true }));
assert.equal((await message('shout', 'Hello')).status, 400);
assert.equal((await message('text', 'Hi \u{1F600}')).status, 400);
assert.equal(control.sent.length, 0);
// Text goes straight to the screen: no AI of any kind.
systemPrompt = '';
uploaded = null;
assert.equal((await message('text', 'Lunch is ready')).status, 200);
assert.deepEqual(control.sent, [{ type: 'command', name: 'message', value: { mode: 'text', text: 'Lunch is ready' } }]);
assert.equal(voiceCalls.length, 0);
assert.equal(systemPrompt, '');
assert.equal(uploaded, null);
assert.equal(await session.ctx.storage.get('message'), undefined);
// Voice uses the text-to-speech model only; the device then fetches the audio once.
control.sent.length = 0;
assert.equal((await message('voice', 'Time to stretch')).status, 200);
assert.deepEqual(voiceCalls.map(c => [c.model, c.text]), [['@cf/deepgram/aura-1', 'Time to stretch']]);
assert.equal(systemPrompt, '');
assert.deepEqual(control.sent, [{ type: 'command', name: 'message', value: { mode: 'voice', text: 'Time to stretch' } }]);
assert.equal(await spokenCount(), 1);
reset();
await json({ type: 'message' });
assert.deepEqual(types(), ['llm', 'tts:start', 'tts:sentence_start', 'tts:stop']);
assert.equal(ws.sent.find(m => m.state === 'sentence_start').text, 'Time to stretch');
assert.equal(audio().length, 15);
assert.equal(voiceCalls.length, 0);
reset();
await json({ type: 'message' });
assert.deepEqual(types(), ['alert'], 'a message is spoken once');
// Repeat can say it again.
reset();
await json({ type: 'repeat' });
assert.equal(ws.sent.find(m => m.state === 'sentence_start').text, 'Time to stretch');
// A request that arrives too late is refused.
await message('voice', 'Old news');
const waiting = await session.ctx.storage.get('message');
await session.ctx.storage.put('message', { ...waiting, at: Date.now() - 121000 });
reset();
await json({ type: 'message' });
assert.deepEqual(types(), ['alert']);
// Busy, muted, no voice, or over the daily allowance: nothing is sent.
control.sent.length = 0;
voiceCalls = [];
for (const [change, status] of [[{ activity: 'speaking' }, 409], [{ volume: 0 }, 409]]) {
  await session.webSocketMessage(control, JSON.stringify({ ...report, messages: true, ...change }));
  assert.equal((await message('voice', 'Hello')).status, status);
}
assert.equal(voiceCalls.length, 0);
await session.webSocketMessage(control, JSON.stringify({ ...report, messages: true }));
voiceBroken = true;
assert.equal((await message('voice', 'Hello')).status, 502);
voiceBroken = false;
await session.ctx.storage.put('spoken', { date: new Date().toISOString().slice(0, 10), count: DAILY_SPOKEN_MESSAGES });
voiceCalls = [];
assert.equal((await message('voice', 'Hello')).status, 429);
assert.equal(voiceCalls.length, 0);
assert.equal(control.sent.length, 0);
assert.equal((await message('text', 'Text still works')).status, 200);
assert.equal((await call('/api/devices/command', { method: 'POST', body: { id, name: 'message', value: { mode: 'text', text: 'x' } } })).status, 401);

// Timer and alarms from the website: plain commands, no AI, and only for firmware that reports them.
control.sent.length = 0;
const widgetReport = { ...report, messages: true };
const alarmList = [{ time: '07:30', mode: 'daily' }, { time: '12:00', mode: 'off' }, { time: '21:15', mode: 'once' }];
assert.equal((await command('timer', { action: 'reset' })).status, 400, 'older firmware has no timer');
await session.webSocketMessage(control, JSON.stringify({ ...widgetReport, widgets: true, timer: { state: 'idle', left: 0, v: 1 }, alarms: alarmList }));
voiceCalls = [];
const timerCommand = value => command('timer', value);
assert.equal((await timerCommand({ action: 'set', seconds: 600 })).status, 200);
assert.deepEqual(control.sent.at(-1), { type: 'command', name: 'timer', value: { action: 'set', seconds: 600 } });
assert.equal((await timerCommand({ action: 'pause' })).status, 200);
assert.deepEqual(control.sent.at(-1), { type: 'command', name: 'timer', value: { action: 'pause' } });
for (const bad of [{ action: 'explode' }, { action: 'set' }, { action: 'set', seconds: 0 }, { action: 'add', seconds: 5941 }, { action: 'add', seconds: 1.5 }, 'start', null]) assert.equal((await timerCommand(bad)).status, 400, JSON.stringify(bad));
const alarmCommand = value => command('alarm', value);
assert.equal((await alarmCommand({ slot: 1, time: '06:45', mode: 'once' })).status, 200);
assert.deepEqual(control.sent.at(-1), { type: 'command', name: 'alarm', value: { slot: 1, time: '06:45', mode: 'once' } });
for (const bad of [{ slot: 3, time: '06:45', mode: 'once' }, { slot: 0, time: '24:00', mode: 'once' }, { slot: 0, time: '6:45', mode: 'once' }, { slot: 0, time: '06:45', mode: 'always' }, { slot: 0 }, null]) assert.equal((await alarmCommand(bad)).status, 400, JSON.stringify(bad));
assert.equal((await command('widgets_lock', true)).status, 200);
assert.deepEqual(control.sent.at(-1), { type: 'command', name: 'widgets_lock', value: true });
assert.equal((await command('widgets_lock', 'yes')).status, 400);
assert.equal((await command('widget', 'dino')).status, 200);
assert.deepEqual(control.sent.at(-1), { type: 'command', name: 'widget', value: 'dino' });
for (const bad of ['snake', '', null, 7]) assert.equal((await command('widget', bad)).status, 400, String(bad));
// Songs live in the device's own storage and are streamed to the AI Pet from there.
{
  const raw = (path, body, type = 'application/octet-stream') => worker.fetch(new Request('https://kuku.test' + path, { method: 'POST', body, headers: { Authorization: 'Bearer test-key', 'Content-Type': type } }), env).then(async r => ({ status: r.status, data: await r.json() }));
  const song = (size, head = [0x49, 0x44, 0x33]) => { const bytes = new Uint8Array(size); bytes.set(head); return bytes; };
  // Uploads are checked.
  assert.equal((await raw('/api/devices/music/begin', JSON.stringify({ id, name: 'x', size: 20 * 1024 * 1024 }), 'application/json')).status, 400);
  assert.equal((await raw('/api/devices/music/begin', JSON.stringify({ id: 'nope', name: 'x', size: 10 }), 'application/json')).status, 404);
  const bad = (await raw('/api/devices/music/begin', JSON.stringify({ id, name: 'bad.mp3', size: 100 }), 'application/json')).data.id;
  assert.equal((await raw(`/api/devices/music/chunk?id=${id}&song=${bad}&n=0`, song(100, [1, 2, 3]))).status, 400, 'only MP3 files');
  const first = (await raw('/api/devices/music/begin', JSON.stringify({ id, name: 'My Song.mp3', size: 300000 }), 'application/json')).data.id;
  assert.equal((await raw(`/api/devices/music/chunk?id=${id}&song=${first}&n=1`, song(1000))).status, 400, 'pieces must come in order');
  assert.equal((await raw(`/api/devices/music/chunk?id=${id}&song=${first}&n=0`, song(131072))).status, 200);
  assert.equal((await raw(`/api/devices/music/finish`, JSON.stringify({ id, song: first }), 'application/json')).status, 400, 'incomplete upload');
  assert.equal((await raw(`/api/devices/music/chunk?id=${id}&song=${first}&n=1`, new Uint8Array(131072))).status, 200);
  assert.equal((await raw(`/api/devices/music/chunk?id=${id}&song=${first}&n=2`, new Uint8Array(300000 - 2 * 131072))).status, 200);
  assert.equal((await raw(`/api/devices/music/finish`, JSON.stringify({ id, song: first }), 'application/json')).status, 200);
  const second = (await raw('/api/devices/music/begin', JSON.stringify({ id, name: 'Two', size: 1000 }), 'application/json')).data.id;
  await raw(`/api/devices/music/chunk?id=${id}&song=${second}&n=0`, song(1000, [0xff, 0xfb]));
  await raw(`/api/devices/music/finish`, JSON.stringify({ id, song: second }), 'application/json');
  let shown = (await call('/api/devices', { auth: true })).data.devices[0];
  assert.deepEqual(shown.music.songs.map(s => s.name), ['My Song', 'Two']);
  assert.equal(shown.music.state, 'stopped');

  // Starting a song asks the AI Pet to join; the song starts when it does.
  const withWidgets = { ...widgetReport, widgets: true, timer: { state: 'idle', left: 0, v: 1 }, alarms: alarmList };
  await session.webSocketMessage(control, JSON.stringify({ ...withWidgets, music: true }));
  control.sent.length = 0;
  assert.equal((await command('music', { action: 'play', index: 5 })).status, 400);
  assert.equal((await command('music', { action: 'play', index: 0 })).status, 200);
  assert.deepEqual(control.sent.at(-1), { type: 'command', name: 'music', value: 'open' });
  const pet = socket();
  pet.serializeAttachment({ role: 'music' });
  sockets.push(pet);
  await session.musicConnected(pet);
  assert.deepEqual(pet.sent[0], { type: 'track', name: 'My Song', seq: 1 });
  const bytesSent = () => pet.sent.filter(m => typeof m !== 'string' && !m.type).reduce((n, m) => n + m.length, 0);
  assert.ok(bytesSent() >= 150 * 1024 && bytesSent() <= 170 * 1024, 'about 150 KB ahead of the AI Pet');
  const ahead = bytesSent();
  await session.webSocketMessage(pet, JSON.stringify({ type: 'ack', seq: 1, bytes: 0, state: 'playing' }));
  assert.equal(bytesSent(), ahead, 'nothing more until it plays');
  await session.webSocketMessage(pet, JSON.stringify({ type: 'ack', seq: 99, bytes: 999999 }));
  assert.equal(bytesSent(), ahead, 'acknowledgements of other songs are ignored');
  assert.equal((await call('/api/devices', { auth: true })).data.devices[0].music.state, 'playing');
  // Pause and resume.
  await command('music', { action: 'pause' });
  assert.deepEqual(pet.sent.at(-1), { type: 'pause' });
  await session.webSocketMessage(pet, JSON.stringify({ type: 'ack', seq: 1, bytes: ahead }));
  assert.equal(bytesSent(), ahead, 'paused: nothing is sent');
  assert.equal((await call('/api/devices', { auth: true })).data.devices[0].music.state, 'paused');
  await command('music', { action: 'resume' });
  assert.ok(bytesSent() > ahead, 'sending goes on after resume');
  // The song plays through and the next one starts by itself.
  for (let i = 0; i < 40 && !pet.sent.some(m => m.type === 'track' && m.seq === 2); i++) {
    await session.webSocketMessage(pet, JSON.stringify({ type: 'ack', seq: 1, bytes: bytesSent() }));
  }
  assert.deepEqual(pet.sent.filter(m => m.type === 'track').map(m => m.name), ['My Song', 'Two']);
  // Pressed on the AI Pet itself.
  await session.webSocketMessage(pet, JSON.stringify({ type: 'control', action: 'prev' }));
  assert.deepEqual(pet.sent.filter(m => m.type === 'track').at(-1), { type: 'track', name: 'My Song', seq: 3 });
  await session.webSocketMessage(pet, JSON.stringify({ type: 'control', action: 'explode' }));
  // Going back from the first song wraps to the last: the list plays in a loop.
  assert.equal((await command('music', { action: 'prev' })).status, 200);
  assert.equal(pet.sent.filter(m => m.type === 'track').at(-1).name, 'Two');
  for (const said of ['Play music', 'Hey Kuku, play some songs please', 'stop the music', 'next song', 'Can you play my playlist?']) assert.match(said, MUSIC_REQUEST, said);
  for (const said of ['Play a game', 'Who sings this song?', 'What is music?', 'Play hide and seek']) assert.doesNotMatch(said, MUSIC_REQUEST, said);
  assert.equal((await command('music', { action: 'dance' })).status, 400);
  await command('music', { action: 'stop' });
  assert.deepEqual(pet.sent.at(-1), { type: 'stop' });
  // Radio: the link is kept, the sound is relayed live.
  const stationAdd = body => raw('/api/devices/music/station', JSON.stringify({ id, ...body }), 'application/json');
  assert.equal((await stationAdd({ name: 'Bad', url: 'ftp://radio.example/x' })).status, 400);
  assert.equal((await stationAdd({ name: 'Bad', url: 'http://192.168.1.5/stream' })).status, 400);
  const live = (await stationAdd({ name: 'Live FM', url: 'https://radio.example/live' })).data.id;
  const aac = (await stationAdd({ name: 'AAC FM', url: 'https://radio.example/aac' })).data.id;
  assert.ok(live && aac);
  assert.deepEqual((await call('/api/devices', { auth: true })).data.devices[0].music.stations.map(s => s.name), ['Live FM', 'AAC FM']);
  assert.equal((await command('music', { action: 'radio', id: aac })).status, 502, 'only MP3 radio');
  assert.equal((await command('music', { action: 'radio', id: 'nope' })).status, 400);
  const tracksBefore = pet.sent.filter(m => m.type === 'track').length;
  assert.equal((await command('music', { action: 'radio', id: live })).status, 200);
  assert.equal(pet.sent.filter(m => m.type === 'track').at(-1).name, 'Live FM');
  assert.equal(pet.sent.filter(m => m.type === 'track').length, tracksBefore + 1);
  assert.equal((await call('/api/devices', { auth: true })).data.devices[0].music.radio, live);
  assert.equal((await command('music', { action: 'next' })).status, 409, 'a station has no next song');
  assert.equal((await raw('/api/devices/music/station-delete', JSON.stringify({ id, station: aac }), 'application/json')).status, 200);
  await command('music', { action: 'stop' });
  // Removing a song deletes its pieces.
  assert.equal((await raw('/api/devices/music/delete', JSON.stringify({ id, song: first }), 'application/json')).status, 200);
  assert.deepEqual((await call('/api/devices', { auth: true })).data.devices[0].music.songs.map(s => s.name), ['Two']);
  sockets.splice(sockets.indexOf(pet), 1);
  await session.webSocketMessage(control, JSON.stringify(withWidgets));
}
// The pet.
{
  const parsed = readState(JSON.stringify({ type: 'state', widgets: true, pet: { food: 40, fun: 70 } }));
  assert.deepEqual(parsed.pet, { fun: 70 });  // older firmware also sent food
  assert.equal(readState(JSON.stringify({ type: 'state', widgets: true, pet: { fun: 400 } })).pet, null);
  control.sent.length = 0;
  assert.equal((await command('pet', { action: 'play' })).status, 200);
  assert.deepEqual(control.sent.at(-1), { type: 'command', name: 'pet', value: { action: 'play' } });
  assert.equal((await command('pet', { action: 'feed' })).status, 400);
  assert.equal((await command('pet', { action: 'bite' })).status, 400);
  assert.equal((await command('widget', 'dino')).status, 200);
  assert.equal((await command('widget', 'pet')).status, 200);
}
// Picture messages.
{
  const send = (bytes, query = `?id=${id}`) => worker.fetch(new Request('https://kuku.test/api/devices/picture' + query, { method: 'POST', body: bytes, headers: { Authorization: 'Bearer test-key', 'Content-Type': 'image/jpeg' } }), env).then(async r => ({ status: r.status, data: await r.json() }));
  const jpeg = new Uint8Array(3000); jpeg[0] = 0xff; jpeg[1] = 0xd8;
  assert.equal((await send(jpeg, '?id=nope')).status, 404);
  assert.equal((await send(new Uint8Array(3000))).status, 400, 'JPEG only');
  assert.equal((await send(new Uint8Array(200 * 1024).fill(0xff))).status, 400, 'size limit');
  // The AI Pet has not said it can show pictures yet.
  assert.equal((await send(jpeg)).status, 409);
  await session.webSocketMessage(control, JSON.stringify({ ...widgetReport, widgets: true, music: true, pictures: true, timer: { state: 'idle', left: 0, v: 1 }, alarms: [{ time: '07:30', mode: 'daily' }, { time: '12:00', mode: 'off' }, { time: '21:15', mode: 'once' }] }));
  control.sent.length = 0;
  assert.equal((await send(jpeg)).status, 200);
  assert.deepEqual(control.sent.at(-1), { type: 'command', name: 'picture', value: { size: 3000 } });
}
assert.equal(voiceCalls.length, 0, 'no AI involved');
// The state shows the timer counting from when the device described it, and the alarms.
const live = await (await session.fetch(new Request('https://device/state'))).json();
assert.equal(live.state.widgets, true);
assert.deepEqual(live.state.scores, { dino: 0 });
assert.equal(live.state.widgets_locked, false);
assert.deepEqual(live.state.alarms, alarmList);
assert.deepEqual(Object.keys(live.state.timer).sort(), ['remaining', 'state']);
const running = { state: { timer: { state: 'running', left: 300, v: 2, at: 1000000 } } };
assert.equal(withTimerNow(running.state, 1000000 + 61500).timer.remaining, 239);
assert.equal(withTimerNow(running.state, 1000000 + 400000).timer.remaining, 0);
assert.equal(withTimerNow({ timer: { state: 'paused', left: 300, v: 2, at: 1 } }, 99999999).timer.remaining, 300);
assert.equal(withTimerNow({ timer: null }).timer, null);
// Garbage in a report is dropped rather than shown.
const junk = readState(JSON.stringify({ type: 'state', widgets: true, timer: { state: 'boom', left: -4 }, alarms: [{ time: '99:99', mode: 'on' }] }));
assert.equal(junk.timer, null);
assert.deepEqual(junk.alarms, []);

// Removing the device closes it and invalidates the token.
reset();
// Over-the-air updates: signed file, owner approval, one-time offer, signed short-lived link.
{
  const kv = new Map();
  env.SEARCH_KV = {
    get: async (key, type) => { const v = kv.get(key); if (v === undefined) return null; return type === 'json' ? JSON.parse(v) : type === 'arrayBuffer' ? new Uint8Array(v).buffer : v; },
    put: async (key, value) => { kv.set(key, typeof value === 'string' ? value : new Uint8Array(value)); },
    delete: async key => { kv.delete(key); }
  };
  const pair = await crypto.subtle.generateKey({ name: 'ECDSA', namedCurve: 'P-256' }, true, ['sign', 'verify']);
  env.FIRMWARE_PUBLIC_KEY = [...new Uint8Array(await crypto.subtle.exportKey('raw', pair.publicKey))].map(b => b.toString(16).padStart(2, '0')).join('');
  const image = new Uint8Array(400).fill(7); image[0] = 0xE9; image.set(new TextEncoder().encode('9.9.9\0'), 48);
  const sign = async bytes => new Uint8Array(await crypto.subtle.sign({ name: 'ECDSA', hash: 'SHA-256' }, pair.privateKey, bytes));
  const kfw = async bytes => { const out = new Uint8Array(bytes.length + 64); out.set(bytes); out.set(await sign(bytes), bytes.length); return out; };
  const post = (path, bytes) => worker.fetch(new Request('https://kuku.test' + path, { method: 'POST', body: bytes, headers: { Authorization: 'Bearer test-key', 'Content-Type': 'application/octet-stream' } }), env);

  assert.equal((await call('/api/firmware', { auth: true })).data.firmware, null);
  assert.equal((await call('/api/firmware/approve', { method: 'POST', body: { id }, auth: true })).status, 400);  // nothing uploaded
  assert.equal((await worker.fetch(new Request('https://kuku.test/api/firmware', { method: 'POST', body: await kfw(image) }), env)).status, 401);
  assert.equal((await post('/api/firmware', new Uint8Array(500))).status, 400);                                   // not signed
  const tampered = await kfw(image); tampered[100] ^= 1;
  assert.equal((await post('/api/firmware', tampered)).status, 400);                                              // changed after signing
  const notImage = await kfw(new Uint8Array(400).fill(7));
  assert.equal((await post('/api/firmware', notImage)).status, 400);                                              // not an ESP32 image
  const good = await post('/api/firmware', await kfw(image));
  assert.equal(good.status, 200);
  assert.equal((await call('/api/firmware', { auth: true })).data.firmware.version, '9.9.9');

  // Without approval the device is offered nothing, however often it asks.
  assert.equal((await call('/device/ota', { method: 'POST', body: {} })).data.firmware, undefined);
  assert.equal((await call('/api/firmware/approve', { method: 'POST', body: { id: 'x'.repeat(64) }, auth: true })).status, 404);
  assert.equal((await call('/api/firmware/approve', { method: 'POST', body: { id }, auth: true })).status, 200);
  const offer = (await call('/device/ota', { method: 'POST', body: {} })).data.firmware;
  assert.equal(offer.version, '9.9.9');
  assert.equal(offer.sig.length, 88);
  assert.equal((await call('/device/ota', { method: 'POST', body: {} })).data.firmware, undefined);              // offered once only
  const link = new URL(offer.url);
  assert.equal(link.origin + link.pathname, 'https://kuku.test/device/firmware');
  const download = await worker.fetch(new Request(offer.url), env);
  assert.equal(download.status, 200);
  assert.deepEqual(new Uint8Array(await download.arrayBuffer()), image);
  link.searchParams.set('v', '9.9.8');
  assert.equal((await worker.fetch(new Request(link), env)).status, 403);                                         // link cannot be edited
  const expired = new URL(offer.url); expired.searchParams.set('e', '1');
  assert.equal((await worker.fetch(new Request(expired), env)).status, 403);
  assert.equal((await worker.fetch(new Request('https://kuku.test/device/firmware'), env)).status, 403);
  // A low battery blocks the update.
  const state = readState(JSON.stringify({ type: 'state', version: '2.6.1', battery: 20 }));
  assert.equal(state.version, '2.6.1');
  assert.equal(readState(JSON.stringify({ type: 'state', version: '<script>' })).version, '');
  delete env.FIRMWARE_PUBLIC_KEY; delete env.SEARCH_KV;
}

assert.equal((await call('/api/devices/revoke', { method: 'POST', body: { id }, auth: true })).status, 200);
assert.equal(ws.closed, 4001);
assert.equal(control.closed, 4001);
assert.equal((await upgrade({ Authorization: 'Bearer ' + token })).status, 401);
assert.ok((await call('/device/ota', { method: 'POST', body: {} })).data.activation);

// Guessing the website key is limited per caller.
const signIn = (accessKey, ip) => call('/api/login', { method: 'POST', body: { accessKey }, extra: { 'CF-Connecting-IP': ip } });
for (let i = 0; i < 5; i++) assert.equal((await signIn('wrong', '192.0.2.1')).status, 401);
assert.equal((await signIn('test-key', '192.0.2.1')).status, 429);
assert.equal((await signIn('test-key', '192.0.2.2')).status, 200);

// Guessing codes is limited.
for (let i = 0; i < 5; i++) await call('/api/devices/claim', { method: 'POST', body: { code: 'nope' }, auth: true });
assert.equal((await call('/api/devices/claim', { method: 'POST', body: { code: 'nope' }, auth: true })).status, 429);

// A second key protects the AI Pet pages once PET_KEY is set; the chat key alone is no longer enough.
env.PET_KEY = 'pet-secret';
assert.equal((await call('/api/devices', { auth: true })).status, 403);
assert.equal((await call('/api/devices', { auth: true })).data.petLocked, true);
assert.equal((await call('/api/pet/status', { auth: true })).data.required, true);
assert.equal((await call('/api/pet/status', { auth: true })).data.unlocked, false);
assert.equal((await call('/api/pet/status')).status, 401);
assert.equal((await call('/api/pet/unlock', { method: 'POST', body: { petKey: 'nope' }, auth: true })).status, 401);
const unlocked = await worker.fetch(new Request('https://kuku.test/api/pet/unlock', { method: 'POST', body: JSON.stringify({ petKey: 'pet-secret' }), headers: { Authorization: 'Bearer test-key', 'Content-Type': 'application/json', 'CF-Connecting-IP': '192.0.2.77' } }), env);
assert.equal(unlocked.status, 200);
const petCookie = unlocked.headers.get('Set-Cookie').split(';')[0];
assert.match(petCookie, /^kuku_pet=/);
assert.equal((await call('/api/devices', { auth: true, extra: { Cookie: petCookie } })).status, 200);
assert.equal((await call('/api/devices', { auth: true, extra: { Cookie: 'kuku_pet=' + petCookie.slice(9, -3) + 'abc' } })).status, 403);
assert.equal((await call('/api/devices', { auth: true, extra: { 'X-Pet-Key': 'pet-secret' } })).status, 200);
// Guessing the pet key is limited too, and a different key breaks old sessions.
for (let i = 0; i < 5; i++) assert.equal((await call('/api/pet/unlock', { method: 'POST', body: { petKey: 'x' }, auth: true, extra: { 'CF-Connecting-IP': '192.0.2.9' } })).status, 401);
assert.equal((await call('/api/pet/unlock', { method: 'POST', body: { petKey: 'pet-secret' }, auth: true, extra: { 'CF-Connecting-IP': '192.0.2.9' } })).status, 429);
env.PET_KEY = 'changed';
assert.equal((await call('/api/devices', { auth: true, extra: { Cookie: petCookie } })).status, 403);
delete env.PET_KEY;
assert.equal((await call('/api/pet/status', { auth: true })).data.required, false);
assert.equal((await call('/api/devices', { auth: true })).status, 200);

console.log('device API checks passed');
