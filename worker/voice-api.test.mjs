import assert from 'node:assert/strict';
import worker from './worker.js';

const values = new Map();
let auraUnavailable = false;  // Aura 2
let aura1Available = true;
let groqTtsFails = false;
let voiceModels = [];
let lastGroqTtsInput = '';
let groqChunks = [];
let chatReply = 'Hello from Kuku';
let spokenText = '';
const env = {
  API_KEY: 'test-key',
  GROQ_API_KEY: 'test-groq',
  SEARCH_KV: {
    get: async key => values.get(key) || null,
    put: async (key, value) => { values.set(key, value); }
  },
  AI: {
    run: async (model, payload) => {
      if (model.includes('whisper')) return { text: 'Hello from audio' };
      if (model.includes('aura')) voiceModels.push(model);
      if (model.includes('aura-1')) {
        if (!aura1Available) throw new Error('Aura 1 unavailable');
        spokenText = payload.text;
        return new ReadableStream({ start(c) { c.enqueue(new Uint8Array([4, 5, 6])); c.close(); } });
      }
      if (model.includes('aura')) {
        spokenText = payload.text;
        if (auraUnavailable) throw new Error('Aura unavailable');
        return new ReadableStream({ start(c) { c.enqueue(new Uint8Array([1, 2, 3])); c.close(); } });
      }
      return { response: chatReply };
    }
  }
};
const originalFetch = globalThis.fetch;
globalThis.fetch = async (url, init) => {
  if (String(url).includes('/audio/transcriptions')) return new Response('rate limited', { status: 429 });
  if (String(url).includes('/audio/speech')) {
    lastGroqTtsInput = JSON.parse(init.body).input;
    groqChunks.push(lastGroqTtsInput);
    return groqTtsFails
      ? new Response('rate limited', { status: 429 })
      : new Response(new Uint8Array([82, 73, 70, 70]), { headers: { 'Content-Type': 'audio/wav' } });
  }
  throw new Error('Unexpected network request: ' + url);
};

async function call(path, body, contentType) {
  const request = new Request('https://kuku.test' + path, {
    method: 'POST',
    headers: {
      Authorization: 'Bearer test-key',
      'X-Device-Id': 'test-device-001',
      ...(contentType ? { 'Content-Type': contentType } : {})
    }, body
  });
  const response = await worker.fetch(request, env);
  return { status: response.status, data: await response.json() };
}

try {
  const chat = await call('/v1/chat', JSON.stringify({ prompt: 'Hello' }), 'application/json');
  assert.equal(chat.status, 200);
  assert.equal(chat.data.text_out, 'Hello from Kuku');
  assert.equal(chat.data.remaining, 249);
  const usageResponse = await worker.fetch(new Request('https://kuku.test/v1/usage', { headers: { Authorization: 'Bearer test-key', 'X-Device-Id': 'test-device-001' } }), env);
  const usage = await usageResponse.json();
  assert.equal(usageResponse.status, 200);
  assert.equal(usage.limit, 250);
  assert.equal(usage.remaining, 249);
  assert.match(usage.reset_at, /T00:00:00\.000Z$/);

  const audio = new File([new Uint8Array([1, 2, 3])], 'audio.webm', { type: 'audio/webm' });
  const form = new FormData();
  form.set('audio', audio);
  form.set('duration_ms', '1000');
  const stt = await call('/v1/stt', form);
  assert.equal(stt.status, 200);
  assert.equal(stt.data.text_out, 'Hello from audio');
  assert.equal(stt.data.remaining, 248);

  const voiceForm = new FormData();
  voiceForm.set('audio', audio);
  voiceForm.set('duration_ms', '1000');
  const voice = await call('/v1/voice', voiceForm);
  assert.equal(voice.status, 200);
  assert.equal(voice.data.text_in, 'Hello from audio');
  assert.equal(voice.data.text_out, 'Hello from Kuku');
  assert.match(voice.data.audio_url, /^data:audio\/mpeg;base64,/);

  voiceModels = [];
  const tts = await call('/v1/tts', JSON.stringify({ text: 'Hi' }), 'application/json');
  assert.equal(tts.status, 200);
  assert.equal(tts.data.text_out, 'Hi');
  assert.equal(tts.data.tts_available, true);
  assert.deepEqual(voiceModels, ['@cf/deepgram/aura-1'], 'the cheaper voice is used first');

  aura1Available = false;
  auraUnavailable = true;
  const backedUpTts = await call('/v1/tts', JSON.stringify({ text: 'x'.repeat(500) }), 'application/json');
  assert.equal(backedUpTts.status, 200);
  assert.match(backedUpTts.data.audio_url, /^data:audio\/wav;base64,/);
  assert.ok(groqChunks.every(chunk => chunk.length <= 200));
  assert.equal(groqChunks.join(''), 'x'.repeat(500));
  assert.equal(backedUpTts.data.audio_urls.length, 3);
  groqTtsFails = true;
  const textOnlyTts = await call('/v1/tts', JSON.stringify({ text: 'Hi again' }), 'application/json');
  assert.equal(textOnlyTts.status, 200);
  assert.equal(textOnlyTts.data.tts_available, false);
  assert.equal(textOnlyTts.data.audio_url, undefined);
  auraUnavailable = false;
  voiceModels = [];
  const lastResort = await call('/v1/tts', JSON.stringify({ text: 'Hello again' }), 'application/json');
  assert.equal(lastResort.data.tts_available, true);
  assert.match(lastResort.data.audio_url, /^data:audio\/mpeg;base64,/);
  assert.deepEqual(voiceModels, ['@cf/deepgram/aura-1', '@cf/deepgram/aura-2-en']);
  aura1Available = true;

  const bad = new FormData();
  bad.set('audio', audio);
  bad.set('duration_ms', '11000');
  assert.equal((await call('/v1/stt', bad)).status, 200);

  const noDuration = new FormData();
  noDuration.set('audio', audio);
  assert.equal((await call('/v1/stt', noDuration)).status, 200);

  const textOnly = new FormData();
  textOnly.set('audio', audio);
  const quick = await call('/v1/voice?text_only=1', textOnly);
  assert.equal(quick.status, 200);
  assert.equal(quick.data.text_out, 'Hello from Kuku');
  assert.equal(quick.data.audio_url, undefined);

  chatReply = 'Hello there! I am Kuku. This third sentence gives extra detail.';
  const petChat = await call('/v1/chat', JSON.stringify({ prompt: 'Hello', mode: 'pet' }), 'application/json');
  assert.equal(petChat.status, 200);
  assert.equal(petChat.data.mode, 'pet');
  assert.equal(petChat.data.text_out, chatReply);
  assert.equal(petChat.data.display_text, 'Hello there!');
  assert.equal(petChat.data.response_truncated, false);
  const shortReply = chatReply;
  chatReply = Array(55).fill('word').join(' ');
  const longPet = await call('/v1/chat', JSON.stringify({ prompt: 'Hello', mode: 'pet' }), 'application/json');
  assert.equal(longPet.data.response_truncated, true);
  assert.equal(longPet.data.full_text, chatReply);
  chatReply = shortReply;
  const websiteChat = await call('/v1/chat', JSON.stringify({ prompt: 'Hello' }), 'application/json');
  assert.equal(websiteChat.data.text_out, chatReply);
  assert.equal(websiteChat.data.mode, undefined);
  const petForm = new FormData();
  petForm.set('audio', audio);
  petForm.set('mode', 'pet');
  auraUnavailable = false;
  const petVoice = await call('/v1/voice', petForm);
  assert.equal(petVoice.status, 200);
  assert.equal(petVoice.data.text_in, 'Hello from audio');
  assert.equal(petVoice.data.text_out, chatReply);
  assert.equal(petVoice.data.display_text, 'Hello there!');
  assert.equal(spokenText, petVoice.data.text_out);
  assert.match(petVoice.data.audio_url, /^data:audio\/mpeg;base64,/);
  const petTextForm = new FormData();
  petTextForm.set('audio', audio);
  petTextForm.set('mode', 'pet');
  const petTextOnly = await call('/v1/voice?text_only=1', petTextForm);
  assert.equal(petTextOnly.data.text_out, petVoice.data.text_out);
  assert.equal(petTextOnly.data.display_text, 'Hello there!');
  assert.equal(petTextOnly.data.audio_url, undefined);
  chatReply = 'It is 22.3 degrees outside. The air is clear.';
  const decimalReply = await call('/v1/chat', JSON.stringify({ prompt: 'Hello', mode: 'pet' }), 'application/json');
  assert.equal(decimalReply.data.text_out, chatReply);
  assert.equal(decimalReply.data.response_truncated, false);
  assert.equal((await call('/v1/chat', JSON.stringify({ prompt: 'Hello', mode: 'bad' }), 'application/json')).status, 400);
  chatReply = 'Hello from Kuku';

  for (const [prompt, emotion] of [
    ['I am happy today', 'happy'],
    ['I feel sad today', 'sad'],
    ['Wow, what a surprise!', 'surprised'],
    ['Good night, I am sleepy', 'sleepy'],
    ['Tell me about clouds', 'neutral']
  ]) {
    const reply = await call('/v1/chat', JSON.stringify({ prompt }), 'application/json');
    assert.equal(reply.data.emotion, emotion, prompt);
  }

  values.set([...values.keys()][0], '250');
  const capped = await call('/v1/chat', JSON.stringify({ prompt: 'Hi' }), 'application/json');
  assert.equal(capped.status, 429);
  assert.equal(capped.data.error, 'daily_limit');
  console.log('voice API integration checks passed');
} finally {
  globalThis.fetch = originalFetch;
}
