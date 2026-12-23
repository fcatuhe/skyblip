import { crc32 } from '#skyblip/uf2';

export const CHANNEL = { config: 0x00, nmea: 0x01, log: 0x02, smp: 0x04 };
export const MAX_PAYLOAD_BYTES = 495;

const OVERHEAD_BYTES = 5;
const MAX_RAW_BYTES = MAX_PAYLOAD_BYTES + OVERHEAD_BYTES;
const VALID_CHANNELS = new Set(Object.values(CHANNEL));

export function encodeWireFrame(channel, payload) {
  if (!VALID_CHANNELS.has(channel)) {
    throw new RangeError(`invalid wire channel: ${channel}`);
  }
  if (!(payload instanceof Uint8Array)) {
    throw new RangeError('wire payload must be a Uint8Array');
  }
  if (payload.length === 0 || payload.length > MAX_PAYLOAD_BYTES) {
    throw new RangeError(`wire payload length ${payload.length} out of range 1..${MAX_PAYLOAD_BYTES}`);
  }

  const raw = new Uint8Array(payload.length + OVERHEAD_BYTES);
  raw[0] = channel;
  raw.set(payload, 1);
  const bodyBytes = 1 + payload.length;
  new DataView(raw.buffer).setUint32(bodyBytes, crc32(raw.subarray(0, bodyBytes)), true);

  const maxEncoded = raw.length + Math.floor((raw.length + 253) / 254) + 1;
  const out = new Uint8Array(maxEncoded);
  let codeIndex = 0;
  let writeIndex = 1;
  let code = 1;

  for (let i = 0; i < raw.length; i++) {
    const byte = raw[i];
    if (byte === 0) {
      out[codeIndex] = code;
      codeIndex = writeIndex++;
      code = 1;
    } else {
      out[writeIndex++] = byte;
      code++;
      if (code === 0xff && i + 1 < raw.length) {
        out[codeIndex] = code;
        codeIndex = writeIndex++;
        code = 1;
      }
    }
  }

  out[codeIndex] = code;
  out[writeIndex++] = 0x00;
  return out.slice(0, writeIndex);
}

export function decodeWireFrames(onFrame, onError = null) {
  const raw = new Uint8Array(MAX_RAW_BYTES);
  const rawView = new DataView(raw.buffer);
  let rawBytes = 0;
  let remaining = 0;
  let pendingZero = false;
  let inFrame = false;
  let failed = false;

  function reset() {
    rawBytes = 0;
    remaining = 0;
    pendingZero = false;
    inFrame = false;
    failed = false;
  }

  return bytes => {
    for (let i = 0; i < bytes.length; i++) {
      const byte = bytes[i];
      if (byte === 0x00) {
        if (!inFrame) continue;
        const overflowed = failed;
        const truncated = remaining !== 0;
        const length = rawBytes;
        reset();
        if (overflowed) {
          onError?.('overflow');
          continue;
        }
        if (truncated) {
          onError?.('cobs');
          continue;
        }
        if (length <= OVERHEAD_BYTES) {
          onError?.('short');
          continue;
        }
        const bodyBytes = length - 4;
        const expected = rawView.getUint32(bodyBytes, true);
        if (crc32(raw.subarray(0, bodyBytes)) !== expected) {
          onError?.('crc');
          continue;
        }
        const channel = raw[0];
        if (!VALID_CHANNELS.has(channel)) {
          onError?.('channel');
          continue;
        }
        onFrame({ channel, payload: raw.slice(1, bodyBytes) });
        continue;
      }

      inFrame = true;
      if (failed) continue;

      if (remaining === 0) {
        if (pendingZero) {
          if (rawBytes >= MAX_RAW_BYTES) {
            failed = true;
            continue;
          }
          raw[rawBytes++] = 0x00;
        }
        remaining = byte - 1;
        pendingZero = byte < 0xff;
      } else {
        if (rawBytes >= MAX_RAW_BYTES) {
          failed = true;
          continue;
        }
        raw[rawBytes++] = byte;
        remaining--;
      }
    }
  };
}
