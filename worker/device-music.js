// The owner's songs, kept in the device's own Durable Object storage (no R2, nothing on the AI Pet).
// A song is cut into pieces of at most 128 KB; the session streams them to the AI Pet as it asks for more.
export const CHUNK_BYTES = 128 * 1024;
export const MAX_SONG_BYTES = 15 * 1024 * 1024;
export const MAX_LIBRARY_BYTES = 60 * 1024 * 1024;
export const MAX_SONGS = 30;

const LIBRARY = 'music';
const isMp3 = bytes => bytes.length >= 3 && ((bytes[0] === 0x49 && bytes[1] === 0x44 && bytes[2] === 0x33) || (bytes[0] === 0xff && (bytes[1] & 0xe0) === 0xe0));

export async function library(storage) {
  return (await storage.get(LIBRARY)) || { songs: [] };
}

export const songList = lib => lib.songs.map(({ id, name, size }) => ({ id, name, size }));

export async function beginSong(storage, name, size) {
  const lib = await library(storage);
  if (!Number.isInteger(size) || size < 1 || size > MAX_SONG_BYTES) return { error: 'A song can be up to 15 MB.' };
  if (lib.songs.length >= MAX_SONGS) return { error: 'The library is full (30 songs). Remove one first.' };
  if (lib.songs.reduce((sum, song) => sum + song.size, 0) + size > MAX_LIBRARY_BYTES) return { error: 'The library is full (60 MB). Remove a song first.' };
  const cleaned = String(name || 'Song').replace(/[\u0000-\u001f]/g, '').replace(/\.mp3$/i, '').trim().slice(0, 60) || 'Song';
  const id = crypto.randomUUID().slice(0, 8);
  await storage.put('up:' + id, { name: cleaned, size, chunks: 0, bytes: 0 });
  return { id };
}

export async function addChunk(storage, id, n, bytes) {
  const up = await storage.get('up:' + id);
  if (!up) return { error: 'Unknown upload.' };
  if (n !== up.chunks || bytes.length < 1 || bytes.length > CHUNK_BYTES || up.bytes + bytes.length > up.size) return { error: 'Bad piece.' };
  if (n === 0 && !isMp3(bytes)) {
    await storage.delete('up:' + id);
    return { error: 'Only MP3 files can be played on your AI Pet.' };
  }
  await storage.put(`c:${id}:${n}`, bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.byteLength));
  await storage.put('up:' + id, { ...up, chunks: up.chunks + 1, bytes: up.bytes + bytes.length });
  return { ok: true };
}

export async function finishSong(storage, id) {
  const up = await storage.get('up:' + id);
  if (!up || up.bytes !== up.size || up.chunks === 0) return { error: 'The upload is not complete.' };
  const lib = await library(storage);
  lib.songs.push({ id, name: up.name, size: up.size, chunks: up.chunks });
  await storage.put(LIBRARY, lib);
  await storage.delete('up:' + id);
  return { ok: true };
}

export async function removeSong(storage, id) {
  const lib = await library(storage);
  const song = lib.songs.find(s => s.id === id);
  if (!song) return { error: 'Unknown song.' };
  lib.songs = lib.songs.filter(s => s.id !== id);
  await storage.put(LIBRARY, lib);
  await storage.delete(Array.from({ length: song.chunks }, (_, n) => `c:${id}:${n}`));
  return { ok: true };
}

export const readChunk = (storage, id, n) => storage.get(`c:${id}:${n}`);

// ---- Radio stations ---------------------------------------------------------------------------------------
// Internet radio links the owner pasted. Only the link is kept; the sound is relayed live while it plays.
export const MAX_STATIONS = 10;

export async function stations(storage) {
  return (await storage.get('stations')) || [];
}

export function checkStationUrl(text) {
  let url;
  try { url = new URL(String(text).trim()); } catch { return { error: 'That is not a web link.' }; }
  if (url.protocol !== 'http:' && url.protocol !== 'https:') return { error: 'Use a link that starts with http:// or https://.' };
  if (String(text).length > 300) return { error: 'That link is too long.' };
  const host = url.hostname.toLowerCase();
  if (host === 'localhost' || host.endsWith('.local') || host.endsWith('.internal') || /^(\[|127\.|10\.|0\.|192\.168\.|169\.254\.|172\.(1[6-9]|2\d|3[01])\.)/.test(host)) {
    return { error: 'Use a public radio link.' };
  }
  return { url: url.toString() };
}

export async function addStation(storage, name, link) {
  const list = await stations(storage);
  if (list.length >= MAX_STATIONS) return { error: 'You can keep 10 stations. Remove one first.' };
  const checked = checkStationUrl(link);
  if (checked.error) return checked;
  const cleaned = String(name || 'Radio').replace(/[\u0000-\u001f]/g, '').trim().slice(0, 40) || 'Radio';
  const id = crypto.randomUUID().slice(0, 8);
  await storage.put('stations', [...list, { id, name: cleaned, url: checked.url }]);
  return { id };
}

export async function removeStation(storage, id) {
  const list = await stations(storage);
  if (!list.some(station => station.id === id)) return { error: 'Unknown station.' };
  await storage.put('stations', list.filter(station => station.id !== id));
  return { ok: true };
}

export const stationList = list => list.map(({ id, name }) => ({ id, name }));
