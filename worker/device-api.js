// Routes for Kuku OS devices (/device/...) and for managing them from the website (/api/devices).
import { json, isAuthenticated, isPetUnlocked } from './auth.js';
import { CODE_LIFETIME_MS, sha256 } from './device-registry.js';
import { firmwareStatus, storeFirmware, approve, offerFor, serveFirmware } from './firmware.js';

export async function handleDevice(request, env, path) {
  if (!env.KUKU_REGISTRY || !env.KUKU_DEVICE) return json({ error: 'Device service is not configured' }, 503);
  if (path === '/api/devices' || path.startsWith('/api/devices/') || path.startsWith('/api/firmware')) return manage(request, env, path);

  // The download link is signed and short-lived, so the update needs no device login.
  if (path === '/device/firmware' && request.method === 'GET') return serveFirmware(env, new URL(request.url));

  const identity = await deviceIdentity(request);
  if (!identity) return json({ error: 'Device-Id and Client-Id headers are required' }, 400);

  if ((path === '/device/ws' || path === '/device/control' || path === '/device/music') && request.method === 'GET') {
    const token = request.headers.get('Authorization')?.match(/^Bearer (\S{20,100})$/)?.[1];
    if (!token || !(await registry(env, 'verify', { id: identity, token })).data.ok) return json({ error: 'Unauthorized' }, 401);
    return device(env, identity).fetch(request);
  }

  // The AI Pet fetches the picture the owner just sent.
  if (path === '/device/picture' && request.method === 'GET') {
    const token = request.headers.get('Authorization')?.match(/^Bearer (\S{20,100})$/)?.[1];
    if (!token || !(await registry(env, 'verify', { id: identity, token })).data.ok) return json({ error: 'Unauthorized' }, 401);
    return device(env, identity).fetch('https://device/picture');
  }

  if (path === '/device/ota/activate' && request.method === 'POST') {
    const { data } = await registry(env, 'check', { id: identity });
    // 202 tells the device to keep waiting for the owner to enter the code.
    return json({}, data.claimed ? 200 : 202);
  }

  if (path === '/device/ota' && (request.method === 'POST' || request.method === 'GET')) {
    const { data } = await registry(env, 'check', { id: identity });
    if (data.busy) return json({ error: 'Too many devices are waiting to pair. Try again later.' }, 429);
    const socketUrl = new URL('/device/ws', request.url);
    socketUrl.protocol = socketUrl.protocol === 'http:' ? 'ws:' : 'wss:';
    const reply = {
      server_time: { timestamp: Date.now(), timezone_offset: timezoneOffset(request.cf?.timezone) },
      websocket: { url: socketUrl.toString(), version: 1, ...(data.token ? { token: data.token } : {}) }
    };
    if (!data.claimed) {
      reply.activation = {
        code: data.code,
        message: 'Enter code ' + data.code + ' on the Kuku website, Pet control page.',
        challenge: 'pair',
        timeout_ms: CODE_LIFETIME_MS
      };
    }
    if (data.claimed) {
      const firmware = await offerFor(env, identity, new URL(request.url).origin);
      if (firmware) reply.firmware = firmware;
    }
    return json(reply);
  }
  return json({ error: 'Not found' }, 404);
}

async function manage(request, env, path) {
  if (!await isAuthenticated(request, env)) return json({ error: 'Unauthorized' }, 401);
  if (!await isPetUnlocked(request, env)) return json({ error: 'Enter the pet key first', petLocked: true }, 403);
  if (path === '/api/devices' && request.method === 'GET') {
    const { data } = await registry(env, 'list', {});
    const devices = await Promise.all(data.devices.map(async entry => {
      const live = await (await device(env, entry.id).fetch('https://device/state')).json();
      return { ...entry, ...live };
    }));
    return json({ devices });
  }
  if (path === '/api/firmware' && request.method === 'GET') return json(await firmwareStatus(env));
  if (path === '/api/firmware' && request.method === 'POST') {
    const stored = await storeFirmware(env, await request.arrayBuffer());
    return stored.error ? json({ error: stored.error }, stored.status) : json(stored);
  }
  // A picture message: one small JPEG, kept until the next one; the AI Pet is told to fetch it.
  if (path === '/api/devices/picture' && request.method === 'POST') {
    const id = new URL(request.url).searchParams.get('id');
    const { data } = await registry(env, 'list', {});
    if (!data.devices.some(entry => entry.id === id)) return json({ error: 'Unknown device' }, 404);
    return device(env, id).fetch('https://device/picture', { method: 'POST', body: await request.arrayBuffer() });
  }
  // Songs: uploaded to the device's own storage in pieces; the AI Pet plays them from there.
  if (path.startsWith('/api/devices/music/') && request.method === 'POST') {
    const url = new URL(request.url);
    let id = url.searchParams.get('id'), body = null;
    if (request.headers.get('Content-Type')?.includes('application/json')) {
      try { body = await request.json(); } catch { return json({ error: 'Invalid JSON' }, 400); }
      id = body?.id;
    }
    const { data } = await registry(env, 'list', {});
    if (!data.devices.some(entry => entry.id === id)) return json({ error: 'Unknown device' }, 404);
    const action = path.slice('/api/devices/music'.length);  // /begin /chunk /finish /delete
    if (!['/begin', '/chunk', '/finish', '/delete', '/station', '/station-delete'].includes(action)) return json({ error: 'Not found' }, 404);
    return device(env, id).fetch('https://device/music' + action + url.search, { method: 'POST', body: action === '/chunk' ? await request.arrayBuffer() : JSON.stringify(body) });
  }
  if (request.method !== 'POST' || !request.headers.get('Content-Type')?.includes('application/json')) return json({ error: 'Not found' }, 404);
  let body;
  try { body = await request.json(); } catch { return json({ error: 'Invalid JSON' }, 400); }
  if (path === '/api/devices/claim') {
    const { data, status } = await registry(env, 'claim', { code: String(body?.code || '') });
    return json(status === 200 ? { ok: true } : { error: data.error }, status);
  }
  if (path === '/api/devices/profile') {
    const { data } = await registry(env, 'list', {});
    if (!data.devices.some(entry => entry.id === body?.id)) return json({ error: 'Unknown device' }, 404);
    return device(env, body.id).fetch('https://device/profile', { method: 'POST', body: JSON.stringify(body.profile ?? {}) });
  }
  if (path === '/api/devices/command') {
    const { data } = await registry(env, 'list', {});
    if (!data.devices.some(entry => entry.id === body?.id)) return json({ error: 'Unknown device' }, 404);
    return device(env, body.id).fetch('https://device/command', { method: 'POST', body: JSON.stringify({ name: body.name, value: body.value }) });
  }
  if (path === '/api/firmware/approve') {
    const { data } = await registry(env, 'list', {});
    if (!data.devices.some(entry => entry.id === body?.id)) return json({ error: 'Unknown device' }, 404);
    const live = await (await device(env, body.id).fetch('https://device/state')).json();
    const result = await approve(env, body.id, live.online ? live.state?.battery : null);
    return result.error ? json({ error: result.error }, result.status) : json(result);
  }
  if (path === '/api/devices/revoke') {
    if (typeof body?.id !== 'string' || !/^[0-9a-f]{64}$/.test(body.id)) return json({ error: 'Unknown device' }, 400);
    const { data } = await registry(env, 'revoke', { id: body.id });
    if (!data.ok) return json({ error: 'Unknown device' }, 404);
    await device(env, body.id).fetch('https://device/disconnect', { method: 'POST' });
    return json({ ok: true });
  }
  return json({ error: 'Not found' }, 404);
}

async function registry(env, action, body) {
  const stub = env.KUKU_REGISTRY.get(env.KUKU_REGISTRY.idFromName('registry'));
  const response = await stub.fetch('https://registry/' + action, { method: 'POST', body: JSON.stringify(body) });
  return { status: response.status, data: await response.json() };
}

function device(env, id) {
  return env.KUKU_DEVICE.get(env.KUKU_DEVICE.idFromName(id));
}

// The hardware address and the device's random id are combined and hashed; neither is stored.
async function deviceIdentity(request) {
  const hardware = request.headers.get('Device-Id') || '';
  const client = request.headers.get('Client-Id') || '';
  if (!/^[0-9a-fA-F:]{12,23}$/.test(hardware) || !/^[0-9a-fA-F-]{32,40}$/.test(client)) return null;
  return sha256(hardware.toLowerCase() + '|' + client.toLowerCase());
}

// Minutes east of UTC for the caller's time zone, so the device clock shows local time.
function timezoneOffset(timeZone) {
  if (!timeZone) return 0;
  try {
    const now = new Date();
    const parts = Object.fromEntries(new Intl.DateTimeFormat('en-US', {
      timeZone, hourCycle: 'h23', year: 'numeric', month: '2-digit', day: '2-digit', hour: '2-digit', minute: '2-digit'
    }).formatToParts(now).map(part => [part.type, part.value]));
    const local = Date.UTC(+parts.year, +parts.month - 1, +parts.day, +parts.hour, +parts.minute);
    // The parts above stop at the minute, so compare with the same minute.
    return (local - Math.floor(now.getTime() / 60000) * 60000) / 60000;
  } catch { return 0; }
}
