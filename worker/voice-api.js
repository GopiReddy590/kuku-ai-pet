import { json, isAuthenticated } from './auth.js';
import { handleChat } from './chat-api.js';
import { withTimeout } from './timeouts.js';

const MAX_AUDIO_BYTES = 10 * 1024 * 1024;
const DAILY_LIMIT = 250;
const TIRED = "I'm tired right now. Please try again later.";

function result(text_out, emotion = 'neutral', extra = {}) {
  return { text_out, emotion, ...extra };
}

function error(message, status) {
  return json(result(message, 'neutral', { error: message }), status);
}

export async function handleV1(request, env, path) {
  if (!await isAuthenticated(request, env)) return error('Unauthorized. Sign in or send a bearer token.', 401);
  const device = request.headers.get('X-Device-Id');
  if (!device || !/^[A-Za-z0-9_-]{8,100}$/.test(device)) return error('X-Device-Id must be 8 to 100 letters, numbers, _ or -.', 400);
  if (!env.SEARCH_KV) return error('Daily limit storage is unavailable.', 503);
  if (path === '/v1/usage') {
    try {
      const { key, resetAt } = await quotaKey(device);
      const count = Number(await env.SEARCH_KV.get(key) || '0');
      return json({ limit: DAILY_LIMIT, remaining: Math.max(0, DAILY_LIMIT - count), reset_at: resetAt });
    } catch (e) { console.error('Daily quota read failed:', e); return error('Daily limit storage is unavailable.', 503); }
  }
  let remaining;
  try { remaining = await consumeQuota(env.SEARCH_KV, device); }
  catch (e) { console.error('Daily quota failed:', e); return error('Daily limit storage is unavailable.', 503); }
  if (remaining < 0) return json(result('Daily limit reached. Please try again after 00:00 UTC.', 'neutral', { error: 'daily_limit', remaining: 0 }), 429);

  try {
    if (path === '/v1/chat') {
      const body = await readJson(request);
      if (!body) return error('Invalid JSON.', 400);
      if (typeof body.prompt !== 'string' || !body.prompt.trim() || body.prompt.length > 5000) return error('Prompt must be 1 to 5000 characters.', 400);
      if (body.mode !== undefined && body.mode !== 'pet') return error('mode must be pet when supplied.', 400);
      const answer = await chat(body.prompt, body.history, env, false, body.mode === 'pet');
      return json({ ...answer, remaining }, answer.status || 200);
    }
    if (path === '/v1/tts') {
      const body = await readJson(request);
      if (!body || typeof body.text !== 'string' || !body.text.trim() || body.text.length > 2000) return error('Text must be 1 to 2000 characters.', 400);
      const audio = await speakLong(body.text, env);
      return json(result(body.text, 'neutral', { ...audioFields(audio), remaining, tts_available: Boolean(audio) }));
    }
    if (path === '/v1/stt' || path === '/v1/voice') {
      const audio = await readAudio(request);
      if (audio.error) return error(audio.error, audio.status);
      const started = Date.now();
      let text_in;
      try { text_in = await transcribe(audio.file, env); }
      catch (e) { console.error('STT unavailable:', e); return error('I could not understand the audio. Please type your message.', 502); }
      const stt_ms = Date.now() - started;
      if (path === '/v1/stt') return json(result(text_in, 'neutral', { remaining }));
      const answer = await chat(text_in, audio.history, env, true, audio.mode === 'pet');
      const answer_ms = Date.now() - started - stt_ms;
      if (new URL(request.url).searchParams.get('text_only') === '1') {
        console.info('Voice timings:', { stt_ms, answer_ms, tts_ms: 0 });
        return json({ ...answer, text_in, remaining, tts_available: false }, answer.status || 200);
      }
      const ttsStarted = Date.now();
      const spokenText = answer.text_out.slice(0, 2000);
      const speechAudio = await speakLong(spokenText, env);
      console.info('Voice timings:', { stt_ms, answer_ms, tts_ms: Date.now() - ttsStarted });
      return json({ ...answer, text_in, ...audioFields(speechAudio), audio_truncated: answer.text_out.length > spokenText.length, remaining, tts_available: Boolean(speechAudio) }, answer.status || 200);
    }
    return error('Not found.', 404);
  } catch (e) {
    console.error('v1 request failed:', e);
    return error('Kuku is temporarily unavailable. Please try again.', 502);
  }
}

async function consumeQuota(kv, device) {
  const { key, resetAt } = await quotaKey(device);
  const count = Number(await kv.get(key) || '0');
  if (count >= DAILY_LIMIT) return -1;
  const seconds = Math.max(60, Math.ceil((Date.parse(resetAt) - Date.now()) / 1000));
  await kv.put(key, String(count + 1), { expirationTtl: seconds });
  return DAILY_LIMIT - count - 1;
}

async function quotaKey(device) {
  const now = new Date();
  const date = now.toISOString().slice(0, 10);
  const digest = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(device));
  const key = 'daily:' + date + ':' + Array.from(new Uint8Array(digest), b => b.toString(16).padStart(2, '0')).join('');
  return { key, resetAt: new Date(Date.parse(date + 'T00:00:00Z') + 86400000).toISOString() };
}

async function readJson(request) {
  if (!request.headers.get('Content-Type')?.includes('application/json')) return null;
  try { return await request.json(); } catch { return null; }
}

async function readAudio(request) {
  const length = Number(request.headers.get('Content-Length') || '0');
  if (length > MAX_AUDIO_BYTES + 100000) return { error: 'Audio must be at most 10 MB.', status: 413 };
  if (!request.headers.get('Content-Type')?.includes('multipart/form-data')) return { error: 'Send multipart form-data with an audio file.', status: 400 };
  let form;
  try { form = await request.formData(); } catch { return { error: 'Invalid audio form.', status: 400 }; }
  const file = form.get('audio');
  const duration = Number(form.get('duration_ms'));
  if (!(file instanceof File) || !file.size || file.size > MAX_AUDIO_BYTES) return { error: 'Audio must be a nonempty file at most 10 MB.', status: 413 };
  if (form.has('duration_ms') && (!Number.isFinite(duration) || duration <= 0)) return { error: 'duration_ms must be positive when supplied.', status: 400 };
  if (!/^(audio\/|video\/webm)/.test(file.type)) return { error: 'Unsupported audio type.', status: 415 };
  let history = [];
  const mode = form.get('mode');
  if (mode !== null && mode !== 'pet') return { error: 'mode must be pet when supplied.', status: 400 };
  if (form.has('history')) {
    try {
      history = JSON.parse(form.get('history'));
      if (!Array.isArray(history)) throw new Error('Not an array');
    } catch { return { error: 'history must be a JSON array.', status: 400 }; }
  }
  return { file, history, mode };
}

export async function transcribe(file, env) {
  if (env.GROQ_API_KEY) {
    try {
      const form = new FormData();
      form.set('file', file, file.name || 'recording.webm');
      form.set('model', 'whisper-large-v3-turbo');
      form.set('language', 'en');
      form.set('prompt', 'Kuku is the name of the assistant.');
      const response = await fetch('https://api.groq.com/openai/v1/audio/transcriptions', {
        method: 'POST', headers: { Authorization: 'Bearer ' + env.GROQ_API_KEY }, body: form, signal: AbortSignal.timeout(10000)
      });
      if (!response.ok) throw new Error('Groq STT HTTP ' + response.status);
      const text = (await response.json()).text?.trim();
      if (text) return text;
      throw new Error('Empty transcript');
    } catch (e) { console.warn('Groq STT failed:', e.message); }
  }
  if (!env.AI) throw new Error('Workers AI binding unavailable');
  const bytes = new Uint8Array(await file.arrayBuffer());
  let binary = '';
  for (let i = 0; i < bytes.length; i += 8192) binary += String.fromCharCode(...bytes.subarray(i, i + 8192));
  const response = await withTimeout(env.AI.run('@cf/openai/whisper-large-v3-turbo', { audio: btoa(binary), language: 'en', task: 'transcribe' }), 12000, 'Workers AI STT');
  const text = response?.text?.trim();
  if (!text) throw new Error('Empty Workers AI transcript');
  return text;
}

export async function chat(prompt, history, env, voiceMode = false, petMode = false, systemPrompt = undefined, options = {}) {
  const request = new Request('https://kuku.invalid/api/chat', {
    method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ prompt, history, voiceMode, petMode, systemPrompt })
  });
  const response = await handleChat(request, env, options);
  const data = await response.json();
  if (response.ok && data.success) {
    const pet = petMode ? makePetResponse(data.response, data.display_text, prompt) : null;
    return result(pet?.text || data.response, chooseEmotion(prompt, data.response), {
      provider: data.provider, model: data.model, searched: data.searched, sources: data.sources,
      ...(pet ? { mode: 'pet', display_text: pet.display, response_truncated: pet.truncated, ...(pet.truncated ? { full_text: data.response } : {}) } : {})
    });
  }
  const message = response.status === 503 ? data.error : TIRED;
  return result(message, 'neutral', { fallback: true, status: response.status >= 500 ? response.status : 502, ...(petMode ? { mode: 'pet', display_text: 'Please try again' } : {}) });
}

function makePetResponse(response, displayHint, prompt) {
  const cleaned = String(response || '').replace(/\[([^\]]+)\]\(https?:\/\/[^)]+\)/g, '$1').replace(/https?:\/\/\S+/g, '').replace(/(^|\s)#{1,6}\s+/g, '$1').replace(/(\*\*|__|`)/g, '').replace(/\s+/g, ' ').trim();
  const moreDetail = /\b(?:tell me more|more details?|explain (?:more|further)|go into detail)\b/i.test(prompt);
  const sentences = cleaned.split(/(?<=[.!?])\s+(?=[A-Z0-9])/);
  let text = cleaned;
  const maxWords = moreDetail ? 80 : 45;
  const words = text.split(/\s+/);
  if (words.length > maxWords) text = words.slice(0, maxWords).join(' ').replace(/[,;:\s]+$/, '') + '…';
  const truncated = text !== cleaned;
  const displaySource = String(displayHint || sentences[0] || text).replace(/\s+/g, ' ').trim();
  let display = displaySource;
  if ([...display].length > 48) {
    const first = [...display].slice(0, 47).join('');
    const cut = first.lastIndexOf(' ');
    display = (cut > 20 ? first.slice(0, cut) : first).replace(/[\s,;:]+$/, '') + '…';
  }
  return { text, display, truncated };
}

function chooseEmotion(prompt, answer) {
  if (/\b(sad|upset|grief|lonely|heartbroken|crying|miss (?:him|her|them))\b/i.test(prompt)) return 'sad';
  if (/\b(sleepy|sleep|sleeping|bedtime|good night|goodnight|go to bed)\b/i.test(prompt)) return 'sleepy';
  if (/\b(surprise|surprised|surprising|shocked|amazing|unbelievable|wow)\b/i.test(prompt)) return 'surprised';
  if (/\b(sorry|hurt|worried|anxious)\b/i.test(prompt)) return 'caring';
  if (/\b(thank you|thanks|great|wonderful|excited|happy|yay)\b/i.test(prompt)) return 'happy';
  if (/\b(joke|play|game|funny)\b/i.test(prompt)) return 'playful';
  if (/\b(i (?:could not|cannot|can't)|please try again|unavailable)\b/i.test(answer)) return 'concerned';
  if (/\b(why|how|curious|explore)\b/i.test(prompt)) return 'curious';
  return 'neutral';
}

async function speak(text, env) {
  if (!text) return null;
  // Aura 1 costs half as much per character as Aura 2. Both draw on the same free daily
  // allowance as the AI Pet's voice, so the dearer one is kept as the last resort.
  const aura1 = await cloudflareVoice('@cf/deepgram/aura-1', { text, encoding: 'mp3', speaker: 'luna' }, env);
  if (aura1) return aura1;
  if (env.GROQ_API_KEY) {
    try {
      const audio = [];
      for (const chunk of splitSpeech(text, 200)) {
      const response = await fetch('https://api.groq.com/openai/v1/audio/speech', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json', Authorization: 'Bearer ' + env.GROQ_API_KEY },
        body: JSON.stringify({ model: 'canopylabs/orpheus-v1-english', input: chunk, voice: 'hannah', response_format: 'wav' }),
        signal: AbortSignal.timeout(10000)
      });
      if (!response.ok) {
        let code = '';
        try {
          const data = await response.json();
          const value = data?.error?.code;
          if (typeof value === 'string' && /^[a-zA-Z0-9_-]{1,80}$/.test(value)) code = ' (' + value + ')';
        } catch {}
        throw new Error('Groq TTS HTTP ' + response.status + code);
      }
      audio.push(audioDataUri(await response.arrayBuffer(), 'audio/wav'));
      }
      return audio.length ? audio : null;
    } catch (e) { console.warn('Groq TTS failed:', e.message); }
  }
  return cloudflareVoice('@cf/deepgram/aura-2-en', { text, encoding: 'mp3' }, env);
}

async function cloudflareVoice(model, input, env) {
  if (!env.AI) return null;
  try {
    const output = await withTimeout(env.AI.run(model, input), 6000, 'Cloudflare TTS');
    const bytes = output instanceof ReadableStream ? await new Response(output).arrayBuffer()
      : output instanceof ArrayBuffer ? output
      : ArrayBuffer.isView(output) ? output.buffer.slice(output.byteOffset, output.byteOffset + output.byteLength)
      : output?.audio instanceof ReadableStream ? await new Response(output.audio).arrayBuffer()
      : null;
    return [audioDataUri(bytes, 'audio/mpeg')];
  } catch (e) { console.warn('Cloudflare TTS failed:', model, e.message); return null; }
}

async function speakLong(text, env) {
  const parts = await Promise.all(splitSpeech(text, 500).map(chunk => speak(chunk, env)));
  return parts.every(part => part?.length) ? parts.flat() : null;
}

function audioFields(audio) {
  return audio?.length ? { audio_url: audio[0], ...(audio.length > 1 ? { audio_urls: audio } : {}) } : {};
}

function splitSpeech(text, limit) {
  const chunks = [];
  let rest = text.trim();
  while (rest.length > limit) {
    const head = rest.slice(0, limit);
    const sentence = Math.max(head.lastIndexOf('. '), head.lastIndexOf('? '), head.lastIndexOf('! '));
    const word = head.lastIndexOf(' ');
    const cut = sentence > limit / 3 ? sentence + 1 : word > 0 ? word : limit;
    chunks.push(rest.slice(0, cut).trim());
    rest = rest.slice(cut).trim();
  }
  if (rest) chunks.push(rest);
  return chunks;
}

function audioDataUri(bytes, type) {
  if (!bytes || !bytes.byteLength || bytes.byteLength > 5 * 1024 * 1024) throw new Error('Invalid TTS audio');
  const data = new Uint8Array(bytes);
  let binary = '';
  for (let i = 0; i < data.length; i += 8192) binary += String.fromCharCode(...data.subarray(i, i + 8192));
  return 'data:' + type + ';base64,' + btoa(binary);
}
