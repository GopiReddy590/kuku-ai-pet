import assert from 'node:assert/strict';
import { generateAnswer } from './models.js';

const originalFetch = globalThis.fetch;
const calls = [];
globalThis.fetch = async (url, options) => {
  calls.push(String(url));
  assert.equal(options.signal.aborted, false);
  const body = JSON.parse(options.body);
  assert.equal(body.reasoning_effort, 'low');
  assert.equal(body.include_reasoning, false);
  assert.ok(body.max_tokens >= 400);
  return Response.json({ choices: [{ message: { content: 'Hello from Groq.' } }], model: 'test-model' });
};

try {
  const started = Date.now();
  const answer = await generateAnswer([{ role: 'user', content: 'Hello' }], {
    AI: { run: () => new Promise(() => {}) },
    GROQ_API_KEY: 'test-groq'
  });
  assert.equal(answer.text, 'Hello from Groq.');
  assert.equal(answer.provider, 'groq');
  assert.equal(calls.length, 1);
  assert.ok(Date.now() - started < 9000, 'Fallback should not wait for the hung primary model');
  const attemptedModels = [];
  globalThis.fetch = async (_url, options) => {
    const body = JSON.parse(options.body);
    attemptedModels.push(body.model);
    if (body.model === 'openai/gpt-oss-20b') return Response.json({ choices: [{ message: { content: 'Cut off' }, finish_reason: 'length' }] });
    if (body.model === 'openrouter/free') return new Response('rate limited', { status: 429 });
    return Response.json({ model: body.model, choices: [{ message: { content: 'A complete answer.' }, finish_reason: 'stop' }] });
  };
  const finalBackup = await generateAnswer([{ role: 'user', content: 'Hello' }], { GROQ_API_KEY: 'test', OPENROUTER_API_KEY: 'test' });
  assert.deepEqual(attemptedModels, ['openai/gpt-oss-20b', 'openrouter/free', 'openai/gpt-oss-120b']);
  assert.equal(finalBackup.model, 'openai/gpt-oss-120b');
  assert.equal(finalBackup.text, 'A complete answer.');
  // NVIDIA is the second backup: after Groq 20B, before OpenRouter, with thinking off.
  const order = [];
  globalThis.fetch = async (url, options) => {
    const body = JSON.parse(options.body);
    order.push(body.model);
    if (body.model === 'openai/gpt-oss-20b') return new Response('rate limited', { status: 429 });
    assert.equal(String(url), 'https://integrate.api.nvidia.com/v1/chat/completions');
    assert.equal(options.headers.Authorization, 'Bearer test-nvidia');
    assert.deepEqual(body.chat_template_kwargs, { enable_thinking: false });
    assert.equal(body.max_tokens, 220);
    assert.equal(body.reasoning_effort, undefined);
    return Response.json({ model: body.model, choices: [{ message: { content: 'Hello from NVIDIA.' }, finish_reason: 'stop' }] });
  };
  const second = await generateAnswer([{ role: 'user', content: 'Hello' }], { GROQ_API_KEY: 'test', OPENROUTER_API_KEY: 'test', NVIDIA_API_KEY: 'test-nvidia' }, 220);
  assert.deepEqual(order, ['openai/gpt-oss-20b', 'nvidia/nemotron-3.5-super-vl-120b-a12b']);
  assert.equal(second.provider, 'nvidia');
  assert.equal(second.text, 'Hello from NVIDIA.');
  // If NVIDIA fails too, the remaining backups still run.
  order.length = 0;
  globalThis.fetch = async (_url, options) => {
    const body = JSON.parse(options.body);
    order.push(body.model);
    if (body.model !== 'openai/gpt-oss-120b') return new Response('unavailable', { status: 503 });
    return Response.json({ choices: [{ message: { content: 'Last one.' }, finish_reason: 'stop' }] });
  };
  await generateAnswer([{ role: 'user', content: 'Hello' }], { GROQ_API_KEY: 'test', OPENROUTER_API_KEY: 'test', NVIDIA_API_KEY: 'test' });
  assert.deepEqual(order, ['openai/gpt-oss-20b', 'nvidia/nemotron-3.5-super-vl-120b-a12b', 'openrouter/free', 'openai/gpt-oss-120b']);
  // Spoken conversations try the quick Groq model first, then Cloudflare, then the rest.
  const sequence = [];
  const ai = { run: async () => { sequence.push('cloudflare'); return { response: 'From Cloudflare.' }; } };
  globalThis.fetch = async (_url, options) => {
    sequence.push(JSON.parse(options.body).model);
    return Response.json({ choices: [{ message: { content: 'Quick.' }, finish_reason: 'stop' }] });
  };
  const quick = await generateAnswer([{ role: 'user', content: 'Hi' }], { AI: ai, GROQ_API_KEY: 'k' }, 220, { fastFirst: true });
  assert.equal(quick.provider, 'groq');
  assert.deepEqual(sequence, ['openai/gpt-oss-20b']);
  sequence.length = 0;
  globalThis.fetch = async (_url, options) => { sequence.push(JSON.parse(options.body).model); return new Response('limit', { status: 429 }); };
  const fallback = await generateAnswer([{ role: 'user', content: 'Hi' }], { AI: ai, GROQ_API_KEY: 'k' }, 220, { fastFirst: true });
  assert.equal(fallback.provider, 'cloudflare');
  assert.deepEqual(sequence, ['openai/gpt-oss-20b', 'cloudflare']);
  // Everything else still starts with Cloudflare.
  sequence.length = 0;
  await generateAnswer([{ role: 'user', content: 'Hi' }], { AI: ai, GROQ_API_KEY: 'k' });
  assert.deepEqual(sequence, ['cloudflare']);
  console.log('model timeout and Groq fallback check passed');
} finally {
  globalThis.fetch = originalFetch;
}
