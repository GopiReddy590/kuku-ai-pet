import { withTimeout } from './timeouts.js';

const MODEL = "@cf/zai-org/glm-4.7-flash";
const PRIMARY_TIMEOUT_MS = 3500;
const BACKUP_TIMEOUT_MS = 8000;
const FAST_TIMEOUT_MS = 4000;
// `fastFirst` is for spoken conversations, where waiting is noticed most: the quick Groq
// model is tried before Cloudflare, whose model often reaches its time limit.
export async function generateAnswer(messages, env, maxTokens = 700, { fastFirst = false } = {}) {
  const alternatives = [
    { name: 'groq', key: env.GROQ_API_KEY, url: 'https://api.groq.com/openai/v1/chat/completions', model: 'openai/gpt-oss-20b' },
    { name: 'nvidia', key: env.NVIDIA_API_KEY, url: 'https://integrate.api.nvidia.com/v1/chat/completions', model: 'nvidia/nemotron-3.5-super-vl-120b-a12b' },
    { name: 'openrouter', key: env.OPENROUTER_API_KEY, url: 'https://openrouter.ai/api/v1/chat/completions', model: 'openrouter/free' },
    { name: 'groq', key: env.GROQ_API_KEY, url: 'https://api.groq.com/openai/v1/chat/completions', model: 'openai/gpt-oss-120b' }
  ];
  const cloudflare = { name: 'cloudflare' };
  const order = fastFirst
    ? [{ ...alternatives[0], timeout: FAST_TIMEOUT_MS }, cloudflare, ...alternatives.slice(1)]
    : [cloudflare, ...alternatives];
  for (const p of order) {
    const answer = p === cloudflare ? await askCloudflare(messages, env, maxTokens) : await askProvider(p, messages, maxTokens);
    if (answer) return answer;
  }
  throw new Error('All AI providers unavailable');
}

async function askCloudflare(messages, env, maxTokens) {
  if (!env.AI) return null;
  try {
    const result = await withTimeout(
      env.AI.run(MODEL, { messages, max_completion_tokens: maxTokens, chat_template_kwargs: { enable_thinking: false } }),
      PRIMARY_TIMEOUT_MS,
      'Cloudflare AI'
    );
    const text = extractAnswer(result);
    if (text && result?.choices?.[0]?.finish_reason !== 'length') return { text, model: MODEL, provider: 'cloudflare' };
    if (text) throw new Error('Response was cut off');
    throw new Error('Empty response');
  } catch(e) { console.warn('Cloudflare AI failed:', e.message); return null; }
}

async function askProvider(p, messages, maxTokens) {
  if (!p.key) return null;
  try {
    const options = p.name === 'groq'
      ? { reasoning_effort: 'low', include_reasoning: false, max_tokens: Math.max(maxTokens, 400) }
      // Left to think first, NVIDIA's models are slow and can run out of room before answering.
      : p.name === 'nvidia'
        ? { max_tokens: maxTokens, chat_template_kwargs: { enable_thinking: false } }
        : { max_tokens: maxTokens };
    const response = await fetch(p.url, { method: 'POST', headers: { 'Content-Type': 'application/json', Authorization: 'Bearer ' + p.key }, body: JSON.stringify({ model: p.model, messages, ...options }), signal: AbortSignal.timeout(p.timeout || BACKUP_TIMEOUT_MS) });
    if (!response.ok) throw new Error('HTTP ' + response.status);
    const data = await response.json();
    const text = extractAnswer(data);
    if (text && data?.choices?.[0]?.finish_reason !== 'length') return { text, model: data.model || p.model, provider: p.name };
    if (text) throw new Error('Response was cut off');
    throw new Error('Empty response');
  } catch(e) { console.warn(p.name + ' failed:', e.message); return null; }
}
function extractAnswer(data) {
  const value = data?.choices?.[0]?.message?.content ?? data?.response ?? data?.output_text ?? data?.text;
  if (typeof value === 'string') return value.trim();
  if (Array.isArray(value)) return value.filter(x => x && x.type === 'text').map(x => x.text).join('\n').trim();
  return '';
}
