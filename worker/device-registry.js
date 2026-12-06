// One shared Durable Object that holds pairing codes and device tokens.
// Only token hashes are stored. Device ids are hashes, never hardware addresses.
import { json } from './auth.js';

export const CODE_LIFETIME_MS = 10 * 60 * 1000;
const MAX_PENDING = 10;
const MAX_DEVICES = 5;
const MAX_FAILED_CLAIMS = 5;
const FAILED_CLAIM_WINDOW_MS = 10 * 60 * 1000;
const MAX_FAILED_LOGINS = 5;

export class KukuRegistry {
  constructor(ctx) {
    this.storage = ctx.storage;
  }

  async fetch(request) {
    const action = new URL(request.url).pathname.slice(1);
    const body = await request.json();
    if (action === 'check') return json(await this.check(body.id));
    if (action === 'verify') return json({ ok: await this.verify(body.id, body.token) });
    if (action === 'claim') {
      const result = await this.claim(body.code);
      return json(result, result.status || 200);
    }
    if (action === 'list') return json({ devices: await this.list() });
    if (action === 'revoke') return json({ ok: await this.revoke(body.id) });
    if (action === 'login') return json({ allowed: await this.login(body.key, body.ok) });
    return json({ error: 'Not found' }, 404);
  }

  // Called each time a device asks for its settings.
  async check(id) {
    const key = 'device:' + id;
    const record = await this.storage.get(key);
    if (record?.claimed) {
      // A new token is issued until the device has connected with one, in case a reply was lost.
      if (record.tokenUsed) return { claimed: true };
      const token = randomToken();
      await this.storage.put(key, { ...record, tokenHash: await sha256(token) });
      return { claimed: true, token };
    }
    if (record && record.codeExpires > Date.now()) return { claimed: false, code: record.code };

    if (record) await this.storage.delete(['code:' + record.code, key]);
    let pending = 0;
    for (const [other, value] of await this.storage.list({ prefix: 'device:' })) {
      if (value.claimed) continue;
      if (value.codeExpires > Date.now()) pending++;
      else await this.storage.delete(['code:' + value.code, other]);
    }
    if (pending >= MAX_PENDING) return { claimed: false, busy: true };
    let code;
    do { code = randomCode(); } while (await this.storage.get('code:' + code));
    await this.storage.put(key, { claimed: false, code, codeExpires: Date.now() + CODE_LIFETIME_MS });
    await this.storage.put('code:' + code, id);
    return { claimed: false, code };
  }

  async claim(code) {
    const now = Date.now();
    let failures = await this.storage.get('claim-failures');
    if (!failures || now - failures.since > FAILED_CLAIM_WINDOW_MS) failures = { count: 0, since: now };
    if (failures.count >= MAX_FAILED_CLAIMS) return { error: 'Too many wrong codes. Try again in 10 minutes.', status: 429 };

    const id = typeof code === 'string' && /^\d{6}$/.test(code) ? await this.storage.get('code:' + code) : null;
    const record = id ? await this.storage.get('device:' + id) : null;
    if (!record || record.claimed || record.codeExpires <= now) {
      await this.storage.put('claim-failures', { ...failures, count: failures.count + 1 });
      return { error: 'That code is not valid. Check the code on your AI Pet.', status: 404 };
    }
    if ((await this.list()).length >= MAX_DEVICES) return { error: 'Remove a paired device first.', status: 409 };
    await this.storage.put('device:' + id, { claimed: true, claimedAt: new Date(now).toISOString(), tokenUsed: false });
    await this.storage.delete(['code:' + code, 'claim-failures']);
    return { ok: true, id };
  }

  async verify(id, token) {
    const record = await this.storage.get('device:' + id);
    if (!record?.claimed || !record.tokenHash || typeof token !== 'string') return false;
    if (!sameString(record.tokenHash, await sha256(token))) return false;
    await this.storage.put('device:' + id, { ...record, tokenUsed: true, lastSeen: new Date().toISOString() });
    return true;
  }

  async list() {
    const devices = [];
    for (const [key, value] of await this.storage.list({ prefix: 'device:' })) {
      if (value.claimed) devices.push({ id: key.slice('device:'.length), paired_at: value.claimedAt, last_seen: value.lastSeen || null });
    }
    return devices;
  }

  // Counts wrong website sign-ins per caller. `ok` is undefined when only asking.
  async login(key, ok) {
    const name = 'login:' + key;
    const now = Date.now();
    let failures = await this.storage.get(name);
    if (failures && now - failures.since > FAILED_CLAIM_WINDOW_MS) failures = null;
    if (ok === undefined) return !failures || failures.count < MAX_FAILED_LOGINS;
    if (ok) await this.storage.delete([name]);
    else await this.storage.put(name, { count: (failures?.count || 0) + 1, since: failures?.since || now });
    return true;
  }

  async revoke(id) {
    const key = 'device:' + id;
    const record = await this.storage.get(key);
    if (!record) return false;
    await this.storage.delete(record.code ? ['code:' + record.code, key] : [key]);
    return true;
  }
}

export async function sha256(text) {
  const digest = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(text));
  return Array.from(new Uint8Array(digest), b => b.toString(16).padStart(2, '0')).join('');
}

function randomToken() {
  return btoa(String.fromCharCode(...crypto.getRandomValues(new Uint8Array(32)))).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
}

function randomCode() {
  const limit = Math.floor(0x100000000 / 1000000) * 1000000;
  let value;
  do { value = crypto.getRandomValues(new Uint32Array(1))[0]; } while (value >= limit);
  return String(value % 1000000).padStart(6, '0');
}

function sameString(a, b) {
  if (a.length !== b.length) return false;
  let difference = 0;
  for (let i = 0; i < a.length; i++) difference |= a.charCodeAt(i) ^ b.charCodeAt(i);
  return difference === 0;
}
