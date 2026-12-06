// Over-the-air updates. The owner signs a firmware file on their own computer (tools/sign_update.py); this Worker
// only stores it and hands it to a device the owner approved. The device checks the signature itself.
export const PUBLIC_KEY_HEX = '04e66f3e5a5cbb65ffa9daa8f9f6eb856c82d33ef530120936921eba54d4b67e2bdf0837f56981453998d51ef7dfb2327f7a8d7a980bbc349fe31e2082b067de54';
export const MAX_IMAGE = 0x3f0000;
const SIGNATURE_BYTES = 64;
const APPROVAL_SECONDS = 600;   // a device has this long to start an approved update
const LINK_SECONDS = 900;       // and the download link works this long
const MIN_BATTERY = 30;

const hex = text => Uint8Array.from(text.match(/../g), pair => parseInt(pair, 16));
const base64 = bytes => btoa(String.fromCharCode(...bytes));

// The version string inside an ESP32 app image (header 24 + segment header 8, then app description at +16).
export function imageVersion(image) {
  if (image.length < 80 || image[0] !== 0xE9) return null;
  const end = image.indexOf(0, 48);
  const version = new TextDecoder().decode(image.subarray(48, end < 0 || end > 80 ? 80 : end));
  return /^\d+\.\d+\.\d+$/.test(version) ? version : null;
}

export function newer(a, b) {   // is version a newer than b?
  const x = a.split('.').map(Number), y = b.split('.').map(Number);
  for (let i = 0; i < 3; i++) if (x[i] !== y[i]) return x[i] > y[i];
  return false;
}

async function verify(env, image, signature) {
  const key = await crypto.subtle.importKey('raw', hex(env.FIRMWARE_PUBLIC_KEY || PUBLIC_KEY_HEX), { name: 'ECDSA', namedCurve: 'P-256' }, false, ['verify']);
  return crypto.subtle.verify({ name: 'ECDSA', hash: 'SHA-256' }, key, signature, image);
}

async function linkSignature(env, version, expires) {
  const key = await crypto.subtle.importKey('raw', new TextEncoder().encode('firmware:' + env.API_KEY), { name: 'HMAC', hash: 'SHA-256' }, false, ['sign']);
  return base64(new Uint8Array(await crypto.subtle.sign('HMAC', key, new TextEncoder().encode(version + '|' + expires))));
}

export async function firmwareStatus(env) {
  const meta = await env.SEARCH_KV.get('fw:meta', 'json');
  return { firmware: meta ? { version: meta.version, size: meta.size, uploaded: meta.uploaded } : null };
}

// A .kfw file: the image, then its 64 byte signature.
export async function storeFirmware(env, body) {
  if (body.byteLength <= SIGNATURE_BYTES + 80 || body.byteLength - SIGNATURE_BYTES > MAX_IMAGE) return { error: 'That is not a Kuku update file (wrong size).', status: 400 };
  const image = new Uint8Array(body, 0, body.byteLength - SIGNATURE_BYTES);
  const signature = new Uint8Array(body, body.byteLength - SIGNATURE_BYTES);
  const version = imageVersion(image);
  if (!version) return { error: 'That is not a Kuku update file.', status: 400 };
  if (!await verify(env, image, signature)) return { error: 'The signature does not match. Only files signed with your own key are accepted.', status: 400 };
  await env.SEARCH_KV.put('fw:image', image);
  await env.SEARCH_KV.put('fw:meta', JSON.stringify({ version, size: image.length, signature: base64(signature), uploaded: new Date().toISOString() }));
  return { ok: true, version, size: image.length };
}

// The owner pressed Update for this AI Pet.
export async function approve(env, id, battery) {
  const meta = await env.SEARCH_KV.get('fw:meta', 'json');
  if (!meta) return { error: 'Upload an update file first.', status: 400 };
  if (typeof battery === 'number' && battery < MIN_BATTERY) return { error: 'Charge your AI Pet above ' + MIN_BATTERY + '% first.', status: 400 };
  await env.SEARCH_KV.put('fw:pending:' + id, meta.version, { expirationTtl: APPROVAL_SECONDS });
  return { ok: true, version: meta.version };
}

// Called when the device asks for its settings: the update is offered once, only after approval.
export async function offerFor(env, id, origin) {
  if (!env.SEARCH_KV) return null;
  const approved = await env.SEARCH_KV.get('fw:pending:' + id);
  if (!approved) return null;
  await env.SEARCH_KV.delete('fw:pending:' + id);
  const meta = await env.SEARCH_KV.get('fw:meta', 'json');
  if (!meta || meta.version !== approved) return null;
  const expires = Math.floor(Date.now() / 1000) + LINK_SECONDS;
  const query = new URLSearchParams({ v: meta.version, e: String(expires), s: await linkSignature(env, meta.version, expires) });
  return { version: meta.version, url: origin + '/device/firmware?' + query, sig: meta.signature };
}

export async function serveFirmware(env, url) {
  const version = url.searchParams.get('v') || '', expires = Number(url.searchParams.get('e')), signature = url.searchParams.get('s') || '';
  if (!/^\d+\.\d+\.\d+$/.test(version) || !(expires > Date.now() / 1000) || signature !== await linkSignature(env, version, expires)) {
    return new Response('{"error":"Link expired"}', { status: 403, headers: { 'Content-Type': 'application/json' } });
  }
  const image = await env.SEARCH_KV.get('fw:image', 'arrayBuffer');
  const meta = await env.SEARCH_KV.get('fw:meta', 'json');
  if (!image || meta?.version !== version) return new Response('{"error":"Not found"}', { status: 404, headers: { 'Content-Type': 'application/json' } });
  return new Response(image, { headers: { 'Content-Type': 'application/octet-stream', 'Cache-Control': 'no-store' } });
}
