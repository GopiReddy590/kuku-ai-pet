const COOKIE = 'kuku_session';
const PET_COOKIE = 'kuku_pet';
const PET_MAX_AGE = 12 * 60 * 60;
const MAX_AGE = 7 * 24 * 60 * 60;

export function json(data, status = 200, headers = {}) {
  return new Response(JSON.stringify(data), {
    status,
    headers: { 'Content-Type': 'application/json; charset=utf-8', 'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff', ...headers }
  });
}

export async function login(request, env) {
  if (!env.API_KEY) return json({ success: false, error: 'Login is not configured' }, 503);
  let body;
  try { body = await request.json(); } catch { return json({ success: false, error: 'Invalid JSON' }, 400); }
  const caller = await callerKey(request);
  if (!await loginRecord(env, caller)) return json({ success: false, error: 'Too many wrong keys. Try again in 10 minutes.' }, 429);
  const right = typeof body?.accessKey === 'string' && sameString(body.accessKey, env.API_KEY);
  await loginRecord(env, caller, right);
  if (!right) return json({ success: false, error: 'Invalid access key' }, 401);
  const payload = encode(JSON.stringify({ exp: Date.now() + MAX_AGE * 1000 }));
  const signature = await sign(payload, env.API_KEY);
  return json({ success: true }, 200, {
    'Set-Cookie': COOKIE + '=' + payload + '.' + signature + '; Path=/; Max-Age=' + MAX_AGE + '; HttpOnly; Secure; SameSite=Strict'
  });
}

// Slows guessing of the access key. Without the device registry there is no limit.
async function loginRecord(env, key, ok) {
  if (!env.KUKU_REGISTRY) return true;
  try {
    const stub = env.KUKU_REGISTRY.get(env.KUKU_REGISTRY.idFromName('registry'));
    const response = await stub.fetch('https://registry/login', { method: 'POST', body: JSON.stringify({ key, ok }) });
    return (await response.json()).allowed !== false;
  } catch (e) {
    console.warn('Sign-in limit unavailable:', e.message);
    return true;
  }
}
async function callerKey(request) {
  const digest = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(request.headers.get('CF-Connecting-IP') || 'unknown'));
  return Array.from(new Uint8Array(digest), b => b.toString(16).padStart(2, '0')).join('');
}

// A second key for the AI Pet's pages. Having the chat key is not enough once PET_KEY is set.
// Without PET_KEY nothing changes.
export async function petStatus(request, env) {
  return { required: !!env.PET_KEY, unlocked: await isPetUnlocked(request, env) };
}

export async function petUnlock(request, env) {
  if (!env.PET_KEY) return json({ success: true });
  let body;
  try { body = await request.json(); } catch { return json({ success: false, error: 'Invalid JSON' }, 400); }
  const caller = 'pet:' + await callerKey(request);
  if (!await loginRecord(env, caller)) return json({ success: false, error: 'Too many wrong keys. Try again in 10 minutes.' }, 429);
  const right = typeof body?.petKey === 'string' && sameString(body.petKey, env.PET_KEY);
  await loginRecord(env, caller, right);
  if (!right) return json({ success: false, error: 'Wrong pet key' }, 401);
  const payload = encode(JSON.stringify({ exp: Date.now() + PET_MAX_AGE * 1000 }));
  const signature = await sign(payload, 'pet:' + env.PET_KEY + env.API_KEY);
  return json({ success: true }, 200, {
    'Set-Cookie': PET_COOKIE + '=' + payload + '.' + signature + '; Path=/; Max-Age=' + PET_MAX_AGE + '; HttpOnly; Secure; SameSite=Strict'
  });
}

export function petLock() {
  return json({ success: true }, 200, {
    'Set-Cookie': PET_COOKIE + '=; Path=/; Max-Age=0; HttpOnly; Secure; SameSite=Strict'
  });
}

export async function isPetUnlocked(request, env) {
  if (!env.PET_KEY) return true;
  if (request.headers.get('X-Pet-Key') === env.PET_KEY) return true;
  const origin = request.headers.get('Origin');
  if (origin && origin !== new URL(request.url).origin) return false;
  const cookie = request.headers.get('Cookie') || '';
  const value = cookie.split(';').map(x => x.trim()).find(x => x.startsWith(PET_COOKIE + '='))?.slice(PET_COOKIE.length + 1);
  const dot = value ? value.lastIndexOf('.') : -1;
  if (dot <= 0) return false;
  const payload = value.slice(0, dot);
  try {
    const data = JSON.parse(new TextDecoder().decode(fromBase64Url(payload)));
    if (!Number.isFinite(data.exp) || data.exp <= Date.now()) return false;
    const key = await hmacKey('pet:' + env.PET_KEY + env.API_KEY);
    return await crypto.subtle.verify('HMAC', key, fromBase64Url(value.slice(dot + 1)), new TextEncoder().encode(payload));
  } catch { return false; }
}

export function logout() {
  return json({ success: true }, 200, {
    'Set-Cookie': COOKIE + '=; Path=/; Max-Age=0; HttpOnly; Secure; SameSite=Strict'
  });
}

export async function isAuthenticated(request, env) {
  if (!env.API_KEY) return false;
  if (request.headers.get('Authorization') === 'Bearer ' + env.API_KEY) return true;
  const origin = request.headers.get('Origin');
  if (origin && origin !== new URL(request.url).origin) return false;
  const cookie = request.headers.get('Cookie') || '';
  const value = cookie.split(';').map(x => x.trim()).find(x => x.startsWith(COOKIE + '='))?.slice(COOKIE.length + 1);
  if (!value) return false;
  const dot = value.lastIndexOf('.');
  if (dot <= 0) return false;
  const payload = value.slice(0, dot);
  const signature = value.slice(dot + 1);
  try {
    const data = JSON.parse(new TextDecoder().decode(fromBase64Url(payload)));
    if (!Number.isFinite(data.exp) || data.exp <= Date.now()) return false;
    const key = await hmacKey(env.API_KEY);
    return await crypto.subtle.verify('HMAC', key, fromBase64Url(signature), new TextEncoder().encode(payload));
  } catch { return false; }
}

function sameString(a, b) {
  if (a.length !== b.length) return false;
  let difference = 0;
  for (let i = 0; i < a.length; i++) difference |= a.charCodeAt(i) ^ b.charCodeAt(i);
  return difference === 0;
}
function encode(value) {
  return btoa(unescape(encodeURIComponent(value))).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
}
function fromBase64Url(value) {
  const padded = value.replace(/-/g, '+').replace(/_/g, '/').padEnd(Math.ceil(value.length / 4) * 4, '=');
  return Uint8Array.from(atob(padded), c => c.charCodeAt(0));
}
async function hmacKey(secret) {
  return crypto.subtle.importKey('raw', new TextEncoder().encode(secret), { name: 'HMAC', hash: 'SHA-256' }, false, ['sign', 'verify']);
}
async function sign(payload, secret) {
  const signature = await crypto.subtle.sign('HMAC', await hmacKey(secret), new TextEncoder().encode(payload));
  return btoa(String.fromCharCode(...new Uint8Array(signature))).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
}
