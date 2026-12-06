// Moves Opus packets between the device (one packet per WebSocket frame) and
// Ogg Opus files (what speech-to-text accepts and text-to-speech returns).
// References: RFC 6716 (Opus packets), RFC 3533 (Ogg), RFC 7845 (Ogg Opus).

const SILK = [10, 20, 40, 60];
const HYBRID = [10, 20];
const CELT = [2.5, 5, 10, 20];

const CRC_TABLE = new Uint32Array(256);
for (let i = 0; i < 256; i++) {
  let value = i << 24;
  for (let bit = 0; bit < 8; bit++) value = value & 0x80000000 ? (value << 1) ^ 0x04c11db7 : value << 1;
  CRC_TABLE[i] = value >>> 0;
}

export function oggCrc(bytes) {
  let crc = 0;
  for (let i = 0; i < bytes.length; i++) crc = ((crc << 8) ^ CRC_TABLE[((crc >>> 24) ^ bytes[i]) & 255]) >>> 0;
  return crc;
}

function frameDurationMs(toc) {
  const config = toc >> 3;
  if (config < 12) return SILK[config % 4];
  if (config < 16) return HYBRID[config % 2];
  return CELT[config % 4];
}

function readLength(packet, offset) {
  if (offset >= packet.length) throw new Error('Truncated Opus packet');
  if (packet[offset] < 252) return { length: packet[offset], next: offset + 1 };
  if (offset + 1 >= packet.length) throw new Error('Truncated Opus packet');
  return { length: packet[offset + 1] * 4 + packet[offset], next: offset + 2 };
}

function encodeLength(length) {
  if (length < 252) return [length];
  const first = 252 + (length & 3);
  return [first, (length - first) >> 2];
}

export function splitFrames(packet) {
  if (!packet.length) throw new Error('Empty Opus packet');
  const code = packet[0] & 3;
  if (code === 0) return [packet.subarray(1)];
  if (code === 1) {
    if ((packet.length - 1) % 2) throw new Error('Uneven Opus frames');
    const half = (packet.length - 1) / 2;
    return [packet.subarray(1, 1 + half), packet.subarray(1 + half)];
  }
  if (code === 2) {
    const { length, next } = readLength(packet, 1);
    if (next + length > packet.length) throw new Error('Truncated Opus packet');
    return [packet.subarray(next, next + length), packet.subarray(next + length)];
  }
  if (packet.length < 2) throw new Error('Truncated Opus packet');
  const variable = Boolean(packet[1] & 0x80);
  const padded = Boolean(packet[1] & 0x40);
  const count = packet[1] & 0x3f;
  if (!count) throw new Error('Opus packet without frames');
  let offset = 2;
  let padding = 0;
  if (padded) {
    let value;
    do {
      if (offset >= packet.length) throw new Error('Truncated Opus padding');
      value = packet[offset++];
      padding += value === 255 ? 254 : value;
    } while (value === 255);
  }
  const lengths = [];
  if (variable) {
    for (let i = 0; i < count - 1; i++) {
      const read = readLength(packet, offset);
      lengths.push(read.length);
      offset = read.next;
    }
    lengths.push(packet.length - padding - offset - lengths.reduce((sum, n) => sum + n, 0));
  } else {
    const total = packet.length - padding - offset;
    if (total % count) throw new Error('Uneven Opus frames');
    for (let i = 0; i < count; i++) lengths.push(total / count);
  }
  if (lengths.some(n => n < 0)) throw new Error('Truncated Opus packet');
  return lengths.map(length => {
    const frame = packet.subarray(offset, offset + length);
    offset += length;
    return frame;
  });
}

export function packetDurationMs(packet) {
  return splitFrames(packet).length * frameDurationMs(packet[0]);
}

function buildPacket(toc, frames) {
  const base = toc & 0xfc;
  if (frames.length === 1) return concat([Uint8Array.of(base), frames[0]]);
  const header = [base | 3, 0x80 | frames.length];
  for (const frame of frames.slice(0, -1)) header.push(...encodeLength(frame.length));
  return concat([Uint8Array.from(header), ...frames]);
}

// The device plays one decode buffer per packet and queues only a few, so merge
// short frames into packets of `targetMs` without re-encoding any audio.
export function regroupPackets(packets, targetMs = 60) {
  const output = [];
  let frames = [];
  let toc = null;
  let duration = 0;
  const flush = () => {
    if (frames.length) output.push(buildPacket(toc, frames));
    frames = [];
    duration = 0;
  };
  for (const packet of packets) {
    const each = frameDurationMs(packet[0]);
    for (const frame of splitFrames(packet)) {
      if (frames.length && ((packet[0] & 0xfc) !== (toc & 0xfc) || duration + each > targetMs)) flush();
      toc = packet[0];
      frames.push(frame);
      duration += each;
    }
  }
  flush();
  return output;
}

function concat(parts) {
  const result = new Uint8Array(parts.reduce((sum, part) => sum + part.length, 0));
  let offset = 0;
  for (const part of parts) {
    result.set(part, offset);
    offset += part.length;
  }
  return result;
}

function page(packets, { granule, serial, sequence, flags }) {
  const lacing = [];
  for (const packet of packets) {
    let left = packet.length;
    while (left >= 255) {
      lacing.push(255);
      left -= 255;
    }
    lacing.push(left);
  }
  const header = new Uint8Array(27 + lacing.length);
  header.set([0x4f, 0x67, 0x67, 0x53, 0, flags]);
  const view = new DataView(header.buffer);
  view.setBigUint64(6, BigInt(granule), true);
  view.setUint32(14, serial, true);
  view.setUint32(18, sequence, true);
  header[26] = lacing.length;
  header.set(lacing, 27);
  const bytes = concat([header, ...packets]);
  new DataView(bytes.buffer).setUint32(22, oggCrc(bytes), true);
  return bytes;
}

export function muxOggOpus(packets, inputRate = 16000) {
  if (!packets.length) throw new Error('No audio packets');
  const encoder = new TextEncoder();
  const head = new Uint8Array(19);
  head.set(encoder.encode('OpusHead'));
  const view = new DataView(head.buffer);
  head[8] = 1;
  head[9] = 1;
  view.setUint16(10, 312, true);
  view.setUint32(12, inputRate, true);
  const vendor = encoder.encode('kuku');
  const tags = new Uint8Array(16 + vendor.length);
  tags.set(encoder.encode('OpusTags'));
  new DataView(tags.buffer).setUint32(8, vendor.length, true);
  tags.set(vendor, 12);

  const serial = 0x4b756b75;
  const pages = [
    page([head], { granule: 0, serial, sequence: 0, flags: 2 }),
    page([tags], { granule: 0, serial, sequence: 1, flags: 0 })
  ];
  let granule = 312;
  for (let start = 0; start < packets.length;) {
    const group = [];
    let segments = 0;
    while (start < packets.length && group.length < 50) {
      const needed = Math.floor(packets[start].length / 255) + 1;
      if (needed > 255) throw new Error('Audio packet too large');
      if (segments + needed > 255) break;
      segments += needed;
      granule += Math.round(packetDurationMs(packets[start]) * 48);
      group.push(packets[start++]);
    }
    pages.push(page(group, { granule, serial, sequence: pages.length, flags: start === packets.length ? 4 : 0 }));
  }
  return concat(pages);
}

export function demuxOggOpus(input) {
  const bytes = input instanceof Uint8Array ? input : new Uint8Array(input);
  const packets = [];
  let pending = [];
  let offset = 0;
  let serial = null;
  while (offset + 27 <= bytes.length) {
    if (bytes[offset] !== 0x4f || bytes[offset + 1] !== 0x67 || bytes[offset + 2] !== 0x67 || bytes[offset + 3] !== 0x53) {
      throw new Error('Not an Ogg stream');
    }
    const view = new DataView(bytes.buffer, bytes.byteOffset + offset);
    const stream = view.getUint32(14, true);
    const count = bytes[offset + 26];
    let data = offset + 27 + count;
    if (data > bytes.length) throw new Error('Truncated Ogg page');
    for (let i = 0; i < count; i++) {
      const length = bytes[offset + 27 + i];
      if (data + length > bytes.length) throw new Error('Truncated Ogg page');
      if (serial === null) serial = stream;
      if (stream === serial) {
        pending.push(bytes.subarray(data, data + length));
        if (length < 255) {
          packets.push(concat(pending));
          pending = [];
        }
      }
      data += length;
    }
    offset = data;
  }
  const magic = packet => new TextDecoder().decode(packet.subarray(0, 8));
  if (!packets.length || magic(packets[0]) !== 'OpusHead') throw new Error('Not an Ogg Opus stream');
  const audio = packets.slice(1).filter(packet => packet.length && magic(packet) !== 'OpusTags');
  if (!audio.length) throw new Error('Ogg stream has no audio');
  return audio;
}
