import { json, login, logout, isAuthenticated, petStatus, petUnlock, petLock } from './auth.js';
import { handleChat } from './chat-api.js';
import { handleV1 } from './voice-api.js';
import { handleDevice } from './device-api.js';
export { KukuRegistry } from './device-registry.js';
export { KukuDevice } from './device-session.js';

export default {
  async fetch(request, env) {
    const path = new URL(request.url).pathname;
    if (path.startsWith('/device/') || path === '/api/devices' || path.startsWith('/api/devices/') || path === '/api/firmware' || path === '/api/firmware/approve') return handleDevice(request, env, path);
    if (request.method === 'GET' && path === '/login') {
      if (await isAuthenticated(request, env)) return Response.redirect(new URL('/', request.url).toString(), 302);
      return frontend(request, env);
    }
    if (request.method === 'GET' && (path === '/' || path === '/pet')) {
      if (!await isAuthenticated(request, env)) return Response.redirect(new URL('/login', request.url).toString(), 302);
      return frontend(request, env);
    }
    if (request.method === 'POST' && path === '/api/login') return login(request, env);
    if (request.method === 'POST' && path === '/api/logout') return logout();
    if (path === '/api/pet/status' || path === '/api/pet/unlock' || path === '/api/pet/lock') {
      if (!await isAuthenticated(request, env)) return json({ success: false, error: 'Unauthorized' }, 401);
      if (path === '/api/pet/status' && request.method === 'GET') return json(await petStatus(request, env));
      if (path === '/api/pet/unlock' && request.method === 'POST') return petUnlock(request, env);
      if (path === '/api/pet/lock' && request.method === 'POST') return petLock();
    }
    if (request.method === 'GET' && path === '/v1/usage') return handleV1(request, env, path);
    if (request.method === 'POST' && ['/v1/voice', '/v1/stt', '/v1/chat', '/v1/tts'].includes(path)) return handleV1(request, env, path);
    if (request.method === 'GET' && (path.startsWith('/assets/') || path.startsWith('/icons/') || path.startsWith('/guide/') || ['/kuku-favicon.svg', '/manifest.webmanifest', '/sw.js'].includes(path))) return env.ASSETS.fetch(request);
    if (request.method === 'POST' && (path === '/api/chat' || path === '/')) {
      if (!await isAuthenticated(request, env)) return json({ success: false, error: 'Unauthorized' }, 401);
      return handleChat(request, env);
    }
    return json({ success: false, error: 'Not found' }, 404);
  }
};

async function frontend(request, env) {
  const response = await env.ASSETS.fetch(new Request(new URL('/', request.url), request));
  const headers = new Headers(response.headers);
  headers.set('Cache-Control', 'no-store');
  headers.set('X-Content-Type-Options', 'nosniff');
  headers.set('Referrer-Policy', 'no-referrer');
  headers.set('X-Frame-Options', 'DENY');
  headers.set('Content-Security-Policy', "default-src 'none'; script-src 'self'; style-src 'self'; connect-src 'self'; img-src 'self' data:; manifest-src 'self'; worker-src 'self'; media-src 'self' data: blob:; base-uri 'none'; form-action 'self'; frame-ancestors 'none'");
  return new Response(response.body, { status: response.status, headers });
}
