import { imageEnd, readImage, versionText } from '#skyblip/image';
import { hasWebSerial } from '#skyblip/readiness';

export const ESP32_S3_USB_FILTER = { usbVendorId: 0x303a, usbProductId: 0x1001 };
export const SKYPOST_SLOT0_OFFSET = 0x20000;
export const SKYPOST_SLOT0_BYTES = 0x300000;
export const SKYPOST_FACTORY_BYTES = SKYPOST_SLOT0_OFFSET + SKYPOST_SLOT0_BYTES;
const FLASH_SIZE = 0x800000;
const ESP_IMAGE_MAGIC = 0xe9;
const ESP32_S3_CHIP_ID = 9;
const MCUBOOT_IMAGE_MAGIC = 0x96f3b83d;
const HEADER_MIN_BYTES = 32;
const TLV_INFO_BYTES = 4;
const PROTECTED_TLV_MAGIC = 0x6908;
const TLV_MAGIC = 0x6907;
const IMAGE_OK_FROM_END = 24;
const IMAGE_OK_SET = 0x01;
const TRAILER_MAGIC = Uint8Array.of(0x77, 0xc2, 0x95, 0xf3, 0x60, 0xd2, 0xef, 0x7f, 0x35, 0x52, 0x50, 0x0f, 0x2c, 0xb6, 0x79, 0x80);
const BLOCK = 1024;
const WRITE_REG = 0x09;
const RTC_CNTL_OPTION1_REG = 0x6000812c;
const RTC_CNTL_FORCE_DOWNLOAD_BOOT_MASK = 0x1;
const RTC_CNTL_WDTCONFIG0_REG = 0x60008098;
const RTC_CNTL_WDTCONFIG1_REG = 0x6000809c;
const RTC_CNTL_WDTWPROTECT_REG = 0x600080b0;
const RTC_CNTL_WDT_WKEY = 0x50d83aa1;
const RTC_WDT_RESET = ((1 << 31) | (5 << 28) | (1 << 8) | 2) >>> 0;
const delay = ms => new Promise(resolve => setTimeout(resolve, ms));

export class EspFlashError extends Error {
  constructor(key, cause, reason = null) {
    super(reason ? `${key}: ${reason}` : key, { cause });
    this.key = key;
    this.reason = reason;
  }
}

function invalidFactory(reason) {
  return new EspFlashError('invalid', null, reason);
}

function walkTlvArea(view, start, expectedMagic, maxEnd) {
  if (start + TLV_INFO_BYTES > maxEnd) throw invalidFactory('tlv_header_oob');
  if (view.getUint16(start, true) !== expectedMagic) throw invalidFactory('tlv_magic');
  const total = view.getUint16(start + 2, true);
  if (total < TLV_INFO_BYTES) throw invalidFactory('tlv_size');
  const end = start + total;
  if (end > maxEnd) throw invalidFactory('tlv_bounds');
  for (let at = start + TLV_INFO_BYTES; at < end;) {
    if (at + TLV_INFO_BYTES > end) throw invalidFactory('tlv_entry_header');
    const length = view.getUint16(at + 2, true);
    const next = at + TLV_INFO_BYTES + length;
    if (next > end) throw invalidFactory('tlv_entry_bounds');
    at = next;
  }
  return { total, end };
}

export function validateSkypostFactoryImage(image, { offset = 0 } = {}) {
  if (!Number.isInteger(offset) || offset !== 0) throw invalidFactory('offset');
  const bytes = image instanceof Uint8Array ? image : new Uint8Array(image);
  if (bytes.length !== SKYPOST_FACTORY_BYTES) throw invalidFactory('size');
  const bootView = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  if (bytes[0] !== ESP_IMAGE_MAGIC || bootView.getUint16(12, true) !== ESP32_S3_CHIP_ID) {
    throw invalidFactory('bootloader_header');
  }

  const slot0 = bytes.subarray(SKYPOST_SLOT0_OFFSET, SKYPOST_FACTORY_BYTES);
  const slotView = new DataView(slot0.buffer, slot0.byteOffset, slot0.byteLength);
  if (slotView.getUint32(0, true) !== MCUBOOT_IMAGE_MAGIC) throw invalidFactory('mcuboot_magic');

  const headerSize = slotView.getUint16(8, true);
  const protectTlvSize = slotView.getUint16(10, true);
  const imageSize = slotView.getUint32(12, true);
  if (headerSize < HEADER_MIN_BYTES || imageSize === 0) throw invalidFactory('mcuboot_header');
  const tlvMaxEnd = SKYPOST_SLOT0_BYTES - IMAGE_OK_FROM_END;
  const tlvStart = headerSize + imageSize;
  if (tlvStart > tlvMaxEnd) throw invalidFactory('image_bounds');

  const protectedArea = walkTlvArea(slotView, tlvStart, PROTECTED_TLV_MAGIC, tlvMaxEnd);
  if (protectTlvSize !== protectedArea.total) throw invalidFactory('protected_tlv_size');
  const unprotectedArea = walkTlvArea(slotView, protectedArea.end, TLV_MAGIC, tlvMaxEnd);
  const end = imageEnd(slot0);
  if (end === null || end !== unprotectedArea.end) throw invalidFactory('tlv_end');

  const parsed = readImage(slot0);
  if (!parsed || parsed.product !== 'skypost') throw invalidFactory('image_class');

  if (slot0[slot0.length - IMAGE_OK_FROM_END] !== IMAGE_OK_SET) throw invalidFactory('not_confirmed');
  const trailerOffset = slot0.length - TRAILER_MAGIC.length;
  for (let i = 0; i < TRAILER_MAGIC.length; i++) {
    if (slot0[trailerOffset + i] !== TRAILER_MAGIC[i]) throw invalidFactory('trailer_magic');
  }

  return {
    version: versionText(parsed.version),
    key: parsed.key,
    product: parsed.product,
    bytes: bytes.length,
    imageEnd: end,
  };
}

export async function requestEspPort() {
  if (!hasWebSerial()) throw new EspFlashError('no_serial');
  try {
    return await navigator.serial.requestPort({ filters: [ESP32_S3_USB_FILTER] });
  } catch (error) {
    if (error.name === 'NotFoundError' || error.name === 'AbortError') {
      throw new EspFlashError('cancelled', error);
    }
    if (error.name === 'NetworkError' || error.name === 'InvalidStateError') {
      throw new EspFlashError('port_busy', error);
    }
    throw new EspFlashError('link_lost', error);
  }
}

export function slipEncode(bytes) {
  const frame = [0xc0];
  for (const byte of bytes) {
    if (byte === 0xc0) frame.push(0xdb, 0xdc);
    else if (byte === 0xdb) frame.push(0xdb, 0xdd);
    else frame.push(byte);
  }
  frame.push(0xc0);
  return Uint8Array.from(frame);
}

export function slipDecode(frame) {
  if (frame.length < 2 || frame[0] !== 0xc0 || frame.at(-1) !== 0xc0) throw new RangeError('SLIP');
  const bytes = [];
  for (let i = 1; i < frame.length - 1; i++) {
    if (frame[i] === 0xc0) throw new RangeError('SLIP');
    if (frame[i] === 0xdb) {
      const code = frame[++i];
      if (code !== 0xdc && code !== 0xdd) throw new RangeError('SLIP');
      bytes.push(code === 0xdc ? 0xc0 : 0xdb);
    } else bytes.push(frame[i]);
  }
  return Uint8Array.from(bytes);
}

function words(...values) {
  const view = new DataView(new ArrayBuffer(values.length * 4));
  values.forEach((value, i) => view.setUint32(i * 4, value, true));
  return new Uint8Array(view.buffer);
}

function md5(bytes) {
  const padded = new Uint8Array(Math.ceil((bytes.length + 9) / 64) * 64);
  padded.set(bytes);
  padded[bytes.length] = 128;
  const view = new DataView(padded.buffer);
  view.setUint32(padded.length - 8, bytes.length * 8, true);
  const shifts = [7,12,17,22,5,9,14,20,4,11,16,23,6,10,15,21];
  const constants = Int32Array.from({ length: 64 }, (_, i) => Math.abs(Math.sin(i + 1)) * 2 ** 32);
  const state = new Int32Array([0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476]);
  for (let start = 0; start < padded.length; start += 64) {
    let [a, b, c, d] = state;
    for (let i = 0; i < 64; i++) {
      let f, index;
      if (i < 16) {
        f = (b & c) | (~b & d);
        index = i;
      } else if (i < 32) {
        f = (d & b) | (~d & c);
        index = 5 * i + 1;
      } else if (i < 48) {
        f = b ^ c ^ d;
        index = 3 * i + 5;
      } else {
        f = c ^ (b | ~d);
        index = 7 * i;
      }
      const sum = a + f + constants[i] + view.getUint32(start + (index % 16) * 4, true);
      const shift = shifts[(i >> 4) * 4 + i % 4];
      const next = b + ((sum << shift) | (sum >>> (32 - shift)));
      a = d;
      d = c;
      c = b;
      b = next | 0;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
  }
  return Array.from(words(...state), byte => byte.toString(16).padStart(2, '0')).join('');
}

async function compress(bytes) {
  let position = 0;
  const stream = new ReadableStream({
    pull(controller) {
      if (position >= bytes.length) controller.close();
      else {
        controller.enqueue(bytes.subarray(position, position + 16384));
        position += 16384;
      }
    }
  });
  return new Uint8Array(await new Response(stream.pipeThrough(new CompressionStream('deflate'))).arrayBuffer());
}

async function reset(port) {
  try {
    for (const [dataTerminalReady, requestToSend] of [[false,false], [true,false], [true,true], [false,true], [false,false]]) {
      await port.setSignals({ dataTerminalReady, requestToSend });
      if (!dataTerminalReady || !requestToSend) await delay(100);
    }
  } catch {}
}

async function hardReset(port) {
  try {
    await port.setSignals({ dataTerminalReady: false, requestToSend: true });
    await delay(200);
    await port.setSignals({ dataTerminalReady: false, requestToSend: false });
    await delay(200);
    return true;
  } catch {
    return false;
  }
}

async function watchdogReset(rom) {
  try {
    await rom.command(WRITE_REG, words(RTC_CNTL_WDTWPROTECT_REG, RTC_CNTL_WDT_WKEY, 0xffffffff, 0));
    await rom.command(WRITE_REG, words(RTC_CNTL_WDTCONFIG1_REG, 2000, 0xffffffff, 0));
    await rom.command(WRITE_REG, words(RTC_CNTL_WDTCONFIG0_REG, RTC_WDT_RESET, 0xffffffff, 0));
    await rom.command(WRITE_REG, words(RTC_CNTL_WDTWPROTECT_REG, 0, 0xffffffff, 0));
    await delay(500);
  } catch {}
}

class Rom {
  constructor(reader, writer) {
    this.reader = reader;
    this.writer = writer;
    this.buffer = [];
  }

  async command(op, data, checksum = 0, timeout = 5000) {
    const packet = new Uint8Array(8 + data.length);
    packet.set(words((op << 8) | (data.length << 16), checksum));
    packet.set(data, 8);
    await this.writer.write(slipEncode(packet));
    const key = op === 8 ? 'sync_failed' : op === 0x13 ? 'verify_failed' : 'write_failed';
    let timer;
    const deadline = new Promise((_, reject) => {
      timer = setTimeout(() => reject(new EspFlashError(key)), timeout);
    });
    try {
      while (true) {
        const start = this.buffer.indexOf(0xc0);
        if (start > 0) this.buffer.splice(0, start);
        const end = start >= 0 ? this.buffer.indexOf(0xc0, 1) : -1;
        if (end < 0) {
          this.pending ??= this.reader.read();
          const { value, done } = await Promise.race([this.pending, deadline]);
          this.pending = null;
          if (done) throw new EspFlashError('link_lost');
          for (const byte of value) this.buffer.push(byte);
          if (this.buffer.length > 65536) throw new EspFlashError(key);
          continue;
        }
        if (end === 1) {
          this.buffer.splice(0, 1);
          continue;
        }
        const frame = this.buffer.splice(0, end + 1);
        if (frame[1] !== 1 || frame[2] !== op) continue;
        const reply = slipDecode(frame);
        const view = new DataView(reply.buffer);
        if (reply.length < 12 || view.getUint16(2, true) !== reply.length - 8) throw new EspFlashError(key);
        if (reply.at(-4)) {
          if (op === 0x13 && reply.at(-3) === 5 && reply.length === 12) return null;
          throw new EspFlashError(key);
        }
        return { value: view.getUint32(4, true), body: reply.subarray(8, -4) };
      }
    } finally {
      clearTimeout(timer);
    }
  }

  async sync() {
    const payload = new Uint8Array(36).fill(0x55);
    payload.set([7, 7, 18, 32]);
    for (let attempt = 1; attempt <= 8; attempt++) {
      try {
        await this.command(8, payload, 0, 500);
        return;
      } catch (error) {
        if (attempt === 8 || error.key !== 'sync_failed') throw error;
      }
    }
  }
}

export async function flashEsp32S3({ port, image, offset = 0, onStage = () => {}, onProgress = () => {} }) {
  const bytes = image instanceof Uint8Array ? image : new Uint8Array(image);
  validateSkypostFactoryImage(bytes, { offset });
  let reader, writer, opened;
  try {
    onStage('connecting');
    try {
      await port.open({ baudRate: 115200 });
    } catch (error) {
      if (error?.name === 'NetworkError' || error?.name === 'InvalidStateError') {
        throw new EspFlashError('port_busy', error);
      }
      throw error;
    }
    opened = true;
    await reset(port);
    reader = port.readable.getReader();
    writer = port.writable.getWriter();
    const rom = new Rom(reader, writer);
    onStage('syncing');
    await rom.sync();
    const chip = await rom.command(0x0a, words(0x40001000));
    if (chip.value !== 9) throw new EspFlashError('wrong_chip');
    await rom.command(0x0d, words(0, 0));
    await rom.command(0x0b, words(0, FLASH_SIZE, 65536, 4096, 256, 0xffff));
    const compressed = await compress(bytes);
    const total = compressed.length;
    onStage('erasing');
    await rom.command(0x10, words(Math.ceil(bytes.length / BLOCK) * BLOCK, Math.ceil(total / BLOCK), BLOCK, offset, 0), 0, 120000);
    onStage('flashing');
    for (let start = 0; start < total; start += BLOCK) {
      const chunk = compressed.subarray(start, start + BLOCK);
      const data = new Uint8Array(16 + chunk.length);
      data.set(words(chunk.length, start / BLOCK, 0, 0));
      data.set(chunk, 16);
      await rom.command(0x11, data, chunk.reduce((sum, byte) => sum ^ byte, 0xef), 30000);
      const written = start + chunk.length;
      onProgress({ written, total, percent: Math.floor(written * 100 / total) });
    }
    onStage('verifying');
    const digest = await rom.command(0x13, words(offset, bytes.length, 0, 0), 0, 60000);
    if (digest && new TextDecoder().decode(digest.body).toLowerCase() !== md5(bytes)) throw new EspFlashError('verify_failed');
    onStage('rebooting');
    await rom.command(0x12, words(1));
    try {
      await rom.command(WRITE_REG, words(RTC_CNTL_OPTION1_REG, 0, RTC_CNTL_FORCE_DOWNLOAD_BOOT_MASK, 0));
    } catch {}
    if (!(await hardReset(port))) await watchdogReset(rom);
  } catch (error) {
    if (error instanceof EspFlashError) throw error;
    throw new EspFlashError('link_lost', error);
  } finally {
    try { await reader?.cancel(); } catch {}
    reader?.releaseLock();
    writer?.releaseLock();
    if (opened) {
      try { await port.close(); } catch {}
    }
  }
}
