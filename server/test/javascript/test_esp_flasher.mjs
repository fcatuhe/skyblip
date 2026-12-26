import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { inflateSync } from 'node:zlib';
import {
  ESP32_S3_USB_FILTER,
  EspFlashError,
  SKYPOST_FACTORY_BYTES,
  SKYPOST_SLOT0_OFFSET,
  flashEsp32S3,
  slipDecode,
  slipEncode,
  validateSkypostFactoryImage,
} from '#skyblip/esp_flasher';
import { signedImage } from './fake_image.mjs';

const TRAILER_MAGIC = Uint8Array.of(0x77, 0xc2, 0x95, 0xf3, 0x60, 0xd2, 0xef, 0x7f, 0x35, 0x52, 0x50, 0x0f, 0x2c, 0xb6, 0x79, 0x80);

function skypostFactoryImage({
  product = 'skypost',
  imageSize = 24000,
  totalSize = SKYPOST_FACTORY_BYTES,
  bootMagic = 0xe9,
  chipId = 9,
  imageOk = 0x01,
  trailerMagic = TRAILER_MAGIC,
} = {}) {
  const bytes = new Uint8Array(totalSize).fill(0xff);
  const bootView = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  if (totalSize >= 24) {
    bytes[0] = bootMagic;
    bootView.setUint16(12, chipId, true);
  }
  if (totalSize >= SKYPOST_SLOT0_OFFSET + imageSize) {
    const app = signedImage({ major: 0, minor: 9, revision: 0, build: 4000 }, imageSize, { product });
    bytes.set(app, SKYPOST_SLOT0_OFFSET);
  }
  if (totalSize >= 24) {
    bytes[totalSize - 24] = imageOk;
    if (trailerMagic) bytes.set(trailerMagic, totalSize - trailerMagic.length);
  }
  return bytes;
}

function portFor({ chip = 9, manual = true, retry, drop, failure, corrupt, unsupported, busy = false } = {}) {
  let input;
  const packets = [];
  const signals = [];
  const chunks = [];
  const port = {
    packets, signals, opened: false,
    open(options) {
      if (busy) throw Object.assign(new Error('Device busy'), { name: 'NetworkError' });
      this.opened = true;
      this.options = options;
    },
    setSignals({ dataTerminalReady, requestToSend }) {
      if (manual) throw new Error('manual');
      signals.push([dataTerminalReady, requestToSend]);
    },
    close() { this.closed = true; },
    readable: new ReadableStream({ start(controller) { input = controller; } }),
    writable: new WritableStream({
      write(frame) {
        const request = Buffer.from(slipDecode(frame));
        const op = request[1];
        const data = request.subarray(8);
        packets.push({ op, request, data });
        if (op === drop) return input.close();
        if (op === 8 && retry && packets.length === 1) return;
        if (op === 0x11) chunks.push(data.subarray(16));
        let body = '';
        if (op === 0x13 && !unsupported) {
          body = corrupt ? '0'.repeat(32) : createHash('md5').update(inflateSync(Buffer.concat(chunks))).digest('hex');
        }
        const reply = Buffer.alloc(12 + body.length);
        reply.set([1, op, body.length + 4]);
        if (op === 10) reply.writeUInt32LE(chip, 4);
        reply.write(body, 8);
        if (op === failure) reply.set([1, 8], reply.length - 4);
        if (op === 0x13 && unsupported) reply.set([1, 5], 8);
        const encoded = slipEncode(reply);
        if (op === 8 && packets.length === 2) input.enqueue(Buffer.from('ESP-ROM:esp32s3-20210327\r\n'));
        input.enqueue(encoded.slice(0, 3));
        input.enqueue(encoded.slice(3));
        if (op === 8) input.enqueue(Buffer.concat(Array(7).fill(encoded)));
      }
    })
  };
  return port;
}

function checkClosed(port) {
  assert.equal(port.closed, true);
  assert.equal(port.readable.locked, false);
  assert.equal(port.writable.locked, false);
}

function words(data) {
  return Array.from({ length: data.length / 4 }, (_, i) => data.readUInt32LE(i * 4));
}

test('SLIP quotes delimiters and escapes and rejects broken frames', () => {
  const bytes = Uint8Array.of(0, 192, 219, 255);
  assert.deepEqual(slipEncode(bytes), Uint8Array.of(192, 0, 219, 220, 219, 221, 255, 192));
  assert.deepEqual(slipDecode(slipEncode(bytes)), bytes);
  assert.throws(() => slipDecode([192, 219, 1, 192]), RangeError);
  assert.throws(() => slipDecode([192, 1]), RangeError);
});

test('validateSkypostFactoryImage accepts a valid 0x320000 confirmed skyPost image and rejects short, oversize, bad magic, foreign TLV, and missing trailer before erase', async () => {
  const valid = skypostFactoryImage();
  const meta = validateSkypostFactoryImage(valid);
  assert.equal(meta.product, 'skypost');
  assert.equal(meta.version, '0.9.0+4000');
  assert.equal(meta.bytes, SKYPOST_FACTORY_BYTES);

  const badBoot = skypostFactoryImage({ bootMagic: 0x00 });
  const badChip = skypostFactoryImage({ chipId: 0 });
  const badMcuboot = skypostFactoryImage();
  badMcuboot[SKYPOST_SLOT0_OFFSET] = 0x00;
  const badTlv = skypostFactoryImage();
  const slotView = new DataView(badTlv.buffer, SKYPOST_SLOT0_OFFSET, SKYPOST_FACTORY_BYTES - SKYPOST_SLOT0_OFFSET);
  const tlvAt = slotView.getUint16(8, true) + slotView.getUint32(12, true);
  slotView.setUint16(tlvAt + 2, 0xffff, true);
  const foreignGo = skypostFactoryImage({ product: 'go' });
  const unmarked = skypostFactoryImage({ product: null });
  const unconfirmed = skypostFactoryImage({ imageOk: 0xff });
  const missingTrailer = skypostFactoryImage({ trailerMagic: new Uint8Array(16).fill(0xff) });

  const cases = [
    ['short image', skypostFactoryImage({ totalSize: SKYPOST_FACTORY_BYTES - 1 }), 0],
    ['oversize image', skypostFactoryImage({ totalSize: SKYPOST_FACTORY_BYTES + 1 }), 0],
    ['non-zero offset', valid, 4096],
    ['bad bootloader magic', badBoot, 0],
    ['wrong ESP chip header', badChip, 0],
    ['bad MCUboot magic', badMcuboot, 0],
    ['corrupt TLV bounds', badTlv, 0],
    ['foreign product TLV', foreignGo, 0],
    ['unmarked product TLV', unmarked, 0],
    ['missing IMAGE_OK', unconfirmed, 0],
    ['missing trailer magic', missingTrailer, 0],
  ];

  for (const [label, image, offset] of cases) {
    const port = portFor();
    await assert.rejects(
      flashEsp32S3({ port, image, offset }),
      error => error instanceof EspFlashError && error.key === 'invalid',
      label,
    );
    assert.equal(port.opened, false, `${label} must never open port`);
    assert.equal(port.packets.length, 0, `${label} must never send ROM commands`);
  }
});

test('USB reset, SYNC retry, ROM commands, deflate blocks, MD5 and reboot', async () => {
  assert.deepEqual(ESP32_S3_USB_FILTER, { usbVendorId: 0x303a, usbProductId: 0x1001 });
  const image = skypostFactoryImage({ imageSize: 36000 });
  const port = portFor({ manual: false, retry: true });
  const stages = [], progress = [];
  await flashEsp32S3({ port, image, onStage: stage => stages.push(stage), onProgress: item => progress.push(item) });
  checkClosed(port);
  assert.deepEqual(port.options, { baudRate: 115200 });
  assert.deepEqual(port.signals, [
    [false, false], [true, false], [true, true], [false, true], [false, false],
    [false, true], [false, false]
  ]);
  assert.deepEqual(stages, ['connecting', 'syncing', 'erasing', 'flashing', 'verifying', 'rebooting']);
  const packets = port.packets;
  for (const { request, data } of packets) {
    assert.equal(request[0], 0);
    assert.equal(request.readUInt16LE(2), data.length);
  }
  assert.deepEqual(packets.slice(0, 6).map(p => p.op), [8, 8, 10, 13, 11, 16]);
  assert.deepEqual([...packets[0].data], [7, 7, 18, 32, ...Array(32).fill(85)]);
  assert.deepEqual(words(packets[2].data), [0x40001000]);
  assert.deepEqual(words(packets[3].data), [0, 0]);
  assert.deepEqual(words(packets[4].data), [0, 8388608, 65536, 4096, 256, 65535]);
  const blocks = packets.slice(6, -3);
  assert.ok(blocks.length >= 1);
  assert.deepEqual(words(packets[5].data), [SKYPOST_FACTORY_BYTES, blocks.length, 1024, 0, 0]);
  let written = 0;
  const compressed = Buffer.concat(blocks.map(({ op, request, data }, i) => {
    assert.equal(op, 17);
    const chunk = data.subarray(16);
    assert.deepEqual(words(data.subarray(0, 16)), [chunk.length, i, 0, 0]);
    assert.equal(request.readUInt32LE(4), chunk.reduce((a, b) => a ^ b, 0xef));
    written += chunk.length;
    assert.equal(progress[i].written, written);
    return chunk;
  }));
  assert.deepEqual(Uint8Array.from(inflateSync(compressed)), image);
  assert.deepEqual(progress.at(-1), { written, total: written, percent: 100 });
  assert.deepEqual(packets.slice(-3).map(p => p.op), [19, 18, 9]);
  assert.deepEqual(words(packets.at(-3).data), [0, SKYPOST_FACTORY_BYTES, 0, 0]);
  assert.deepEqual(words(packets.at(-2).data), [1]);
  assert.deepEqual(words(packets.at(-1).data), [0x6000812c, 0, 1, 0]);
});

test('manual boot clears force-download boot, falls back to RTC WDT reset, and skips unsupported MD5', async () => {
  const port = portFor({ unsupported: true });
  await flashEsp32S3({ port, image: skypostFactoryImage() });
  assert.deepEqual(port.packets.slice(-7).map(p => p.op), [19, 18, 9, 9, 9, 9, 9]);
  assert.equal(words(port.packets.at(-7).data)[0], 0);
  assert.deepEqual(words(port.packets.at(-5).data), [0x6000812c, 0, 1, 0]);
  assert.deepEqual(words(port.packets.at(-4).data), [0x600080b0, 0x50d83aa1, 0xffffffff, 0]);
  assert.deepEqual(words(port.packets.at(-3).data), [0x6000809c, 2000, 0xffffffff, 0]);
  assert.deepEqual(words(port.packets.at(-2).data), [0x60008098, ((1 << 31) | (5 << 28) | (1 << 8) | 2) >>> 0, 0xffffffff, 0]);
  assert.deepEqual(words(port.packets.at(-1).data), [0x600080b0, 0, 0xffffffff, 0]);
  checkClosed(port);
});

test('busy serial port reports port_busy instead of link_lost or invalid', async () => {
  const port = portFor({ busy: true });
  await assert.rejects(
    flashEsp32S3({ port, image: skypostFactoryImage() }),
    error => error instanceof EspFlashError && error.key === 'port_busy',
  );
  assert.equal(port.packets.length, 0);
});

for (const [options, key, last] of [
  [{ chip: 0x1234 }, 'wrong_chip', 10],
  [{ failure: 8 }, 'sync_failed', 8],
  [{ failure: 17 }, 'write_failed', 17],
  [{ drop: 17 }, 'link_lost', 17],
  [{ corrupt: true }, 'verify_failed', 19],
  [{ failure: 19 }, 'verify_failed', 19]
]) {
  test(`${key} stops commands and releases the port at opcode ${last}`, async () => {
    const port = portFor(options);
    await assert.rejects(flashEsp32S3({ port, image: skypostFactoryImage() }), error => error instanceof EspFlashError && error.key === key);
    assert.equal(port.packets.at(-1).op, last);
    checkClosed(port);
  });
}
