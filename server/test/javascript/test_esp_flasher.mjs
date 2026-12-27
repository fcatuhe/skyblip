import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { inflateSync } from 'node:zlib';
import {
  ESP32_S3_USB_FILTER,
  EspFlashError,
  SKYPOST_FACTORY_BYTES,
  SKYPOST_FLASH_BYTES,
  SKYPOST_SLOT0_OFFSET,
  espIdentityFromMac,
  espTrustPage,
  flashEsp32S3,
  identifyEsp32S3,
  parseJedecFlashId,
  probeEspMeshtastic,
  slipDecode,
  slipEncode,
  validateSkypostFactoryImage,
  withEspTrustRecord,
} from '#skyblip/esp_flasher';
import { RECORD_BYTES, trustRecord } from '#skyblip/uf2';
import { FakeNode } from './fake_meshtastic.mjs';
import { signedImage } from './fake_image.mjs';

const TRAILER_MAGIC = Uint8Array.of(0x77, 0xc2, 0x95, 0xf3, 0x60, 0xd2, 0xef, 0x7f, 0x35, 0x52, 0x50, 0x0f, 0x2c, 0xb6, 0x79, 0x80);
const DEFAULT_MAC = [0xaa, 0xbb, 0xcc, 0xdd, 0x0a, 0x44];
const DEFAULT_JEDEC = 0x1740ef;

globalThis.__skyblipTestTimings = { espDelayMs: 0, espProbeWithinMs: 20, espSyncTimeoutMs: 20 };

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

function portFor({
  chip = 9,
  mac = DEFAULT_MAC,
  jedec = DEFAULT_JEDEC,
  manual = true,
  retry,
  drop,
  failure,
  corrupt,
  unsupported,
  busy = false,
} = {}) {
  let input;
  const packets = [];
  const signals = [];
  const chunks = [];
  const mac0 = ((mac[2] << 24) | (mac[3] << 16) | (mac[4] << 8) | mac[5]) >>> 0;
  const mac1 = ((mac[0] << 8) | mac[1]) >>> 0;
  const regs = new Map([
    [0x40001000, chip >>> 0],
    [0x60007044, mac0],
    [0x60007048, mac1],
    [0x60002000, 0],
    [0x60002018, 0x12345678],
    [0x60002020, 0x70000003],
    [0x60002028, 0],
    [0x60002058, 0],
  ]);
  const port = {
    packets, signals, regs, opened: false,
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
        if (op === 0x09) {
          const addr = data.readUInt32LE(0);
          const val = data.readUInt32LE(4);
          const mask = data.readUInt32LE(8);
          const prev = regs.get(addr) ?? 0;
          regs.set(addr, ((prev & ~mask) | (val & mask)) >>> 0);
          if (addr === 0x60002000 && (val & (1 << 18))) {
            const cmd = regs.get(0x60002020) & 0xff;
            if (cmd === 0x9f) regs.set(0x60002058, jedec >>> 0);
            regs.set(0x60002000, 0);
          }
        }
        let body = '';
        if (op === 0x13 && !unsupported) {
          body = corrupt ? '0'.repeat(32) : createHash('md5').update(inflateSync(Buffer.concat(chunks))).digest('hex');
        }
        const reply = Buffer.alloc(12 + body.length);
        reply.set([1, op, body.length + 4]);
        if (op === 0x0a) reply.writeUInt32LE((regs.get(data.readUInt32LE(0)) ?? 0) >>> 0, 4);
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

test('espIdentityFromMac and parseJedecFlashId decode eFuse MAC and SPI JEDEC capacity', () => {
  assert.deepEqual(espIdentityFromMac(DEFAULT_MAC), {
    mac: 'aabbccdd0a44',
    deviceId: '0000aabbccdd0a44',
    bluetoothTag: 0x0a44,
  });
  assert.throws(() => espIdentityFromMac([0, 0, 0, 0, 0, 0]), error => error instanceof EspFlashError && error.key === 'mac_unreadable');
  assert.throws(() => espIdentityFromMac([255, 255, 255, 255, 255, 255]), error => error instanceof EspFlashError && error.key === 'mac_unreadable');

  assert.deepEqual(parseJedecFlashId(0x1740ef), {
    jedec: 0x1740ef,
    manufacturer: 0xef,
    memoryType: 0x40,
    capacityCode: 0x17,
    flashBytes: SKYPOST_FLASH_BYTES,
  });
  assert.equal(parseJedecFlashId(0x1640ef).flashBytes, 0x400000);
  assert.equal(parseJedecFlashId(0x1840ef).flashBytes, 0x1000000);
  assert.equal(parseJedecFlashId(0xffffff).flashBytes, null);
  assert.equal(parseJedecFlashId(0x000000).flashBytes, null);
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

test('espTrustPage and withEspTrustRecord place the 77-byte record on an erased 4 KiB page before the trailer and refuse occupied pages', () => {
  const image = skypostFactoryImage();
  const record = trustRecord({ publicKey: Uint8Array.from({ length: 32 }, (_, i) => i), label: 'Chrome on Linux' });
  assert.equal(record.length, RECORD_BYTES);
  const { bytes, offset, slotPage } = withEspTrustRecord(image, record);
  assert.equal(offset % 4096, 0);
  assert.equal(offset, SKYPOST_SLOT0_OFFSET + slotPage);
  assert.ok(offset + 4096 <= SKYPOST_FACTORY_BYTES - 4096);
  assert.deepEqual(bytes.subarray(offset, offset + RECORD_BYTES), record);
  assert.equal(validateSkypostFactoryImage(bytes).product, 'skypost');

  const occupied = image.slice();
  occupied[offset + 100] = 0x00;
  assert.throws(() => espTrustPage(occupied), error => error instanceof EspFlashError && error.key === 'trust_page_occupied');
});

test('identifyEsp32S3 reads chip ID 9, eFuse MAC, and 8 MiB SPI1 JEDEC flash ID while restoring SPI registers', async () => {
  const port = portFor();
  const info = await identifyEsp32S3({ port });
  checkClosed(port);
  assert.equal(info.chipId, 9);
  assert.equal(info.deviceId, '0000aabbccdd0a44');
  assert.equal(info.bluetoothTag, 0x0a44);
  assert.equal(info.flashBytes, SKYPOST_FLASH_BYTES);
  assert.equal(info.boardProfile, 't_beam_supreme_8mb');
  assert.equal(port.regs.get(0x60002018), 0x12345678);
  assert.equal(port.regs.get(0x60002020), 0x70000003);
  assert.equal(port.packets.some(p => p.op === 0x10), false);
});

test('flashEsp32S3 rejects wrong flash size, unreadable MAC, and mismatched expectedDeviceId before erasing', async () => {
  const cases = [
    [{ jedec: 0x1640ef }, {}, 'wrong_flash_size'],
    [{ jedec: 0x1840ef }, {}, 'wrong_flash_size'],
    [{ mac: [0, 0, 0, 0, 0, 0] }, {}, 'mac_unreadable'],
    [{}, { expectedDeviceId: '0000112233445566' }, 'wrong_device'],
  ];
  for (const [portOpts, flashOpts, key] of cases) {
    const port = portFor(portOpts);
    await assert.rejects(
      flashEsp32S3({ port, image: skypostFactoryImage(), ...flashOpts }),
      error => error instanceof EspFlashError && error.key === key,
      key,
    );
    assert.equal(port.packets.some(p => p.op === 0x10), false, `${key} must never start erase`);
    checkClosed(port);
  }
});

test('USB reset, SYNC retry, ROM commands, deflate blocks, MD5 and reboot', async () => {
  assert.deepEqual(ESP32_S3_USB_FILTER, { usbVendorId: 0x303a, usbProductId: 0x1001 });
  const image = skypostFactoryImage({ imageSize: 36000 });
  const port = portFor({ manual: false, retry: true });
  const stages = [], progress = [];
  const result = await flashEsp32S3({ port, image, expectedDeviceId: '0000aabbccdd0a44', onStage: stage => stages.push(stage), onProgress: item => progress.push(item) });
  checkClosed(port);
  assert.equal(result.deviceId, '0000aabbccdd0a44');
  assert.equal(result.flashBytes, SKYPOST_FLASH_BYTES);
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
  const beginIndex = packets.findIndex(p => p.op === 0x10);
  assert.ok(beginIndex > 5);
  assert.deepEqual(words(packets[2].data), [0x40001000]);
  assert.deepEqual(words(packets[3].data), [0x60007044]);
  assert.deepEqual(words(packets[4].data), [0x60007048]);
  assert.equal(packets[5].op, 0x0d);
  assert.equal(packets[beginIndex - 1].op, 0x0b);
  assert.deepEqual(words(packets[beginIndex - 1].data), [0, 8388608, 65536, 4096, 256, 65535]);
  const blocks = packets.slice(beginIndex + 1, -3);
  assert.ok(blocks.length >= 1);
  assert.deepEqual(words(packets[beginIndex].data), [SKYPOST_FACTORY_BYTES, blocks.length, 1024, 0, 0]);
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

test('probeEspMeshtastic deasserts DTR and RTS, maps hwModel 12 to T-Beam Supreme board hint separate from product, and never restarts into DFU', async () => {
  const signals = [];
  const node = new FakeNode({ nodeNum: 0x9a3f2a, hwModel: 12 });
  const port = {
    closed: false,
    async open(options) {
      this.options = options;
      this.readable = node.readable;
      this.writable = node.writable;
    },
    async setSignals(value) {
      signals.push(value);
    },
    async close() {
      this.closed = true;
    },
  };
  const probed = await probeEspMeshtastic({ port, withinMs: 50 });
  assert.deepEqual(port.options, { baudRate: 115200 });
  assert.deepEqual(signals, [{ dataTerminalReady: false, requestToSend: false }]);
  assert.equal(probed.hwModel, 12);
  assert.equal(probed.boardHint, 't_beam_supreme');
  assert.equal(probed.product, null);
  assert.equal(node.restarted, false);
  assert.equal(port.closed, true);
});

test('identifyEsp32S3 rejects non-T-Beam Meshtastic boards before ROM sync when probeMeshtastic is enabled', async () => {
  const node = new FakeNode({ nodeNum: 0x9a3f2a, hwModel: 44 });
  const port = {
    opens: 0,
    async open() {
      this.opens++;
      this.readable = node.readable;
      this.writable = node.writable;
    },
    async setSignals() {},
    async close() {},
  };
  await assert.rejects(
    identifyEsp32S3({ port, probeMeshtastic: true, probeWithinMs: 50 }),
    error => error instanceof EspFlashError && error.key === 'other_board' && error.reason === '44',
  );
  assert.equal(port.opens, 1);
  assert.equal(node.restarted, false);
});

test('flashEsp32S3 only injects InstallTrust when allowInstallTrust is explicitly enabled', async () => {
  const image = skypostFactoryImage();
  const record = trustRecord({ publicKey: Uint8Array.from({ length: 32 }, (_, i) => i + 1), label: 'Chrome' });

  const gatedPort = portFor();
  const gated = await flashEsp32S3({ port: gatedPort, image, trustRecord: record });
  assert.equal(gated.trusted, false);

  const enabledPort = portFor();
  const enabled = await flashEsp32S3({ port: enabledPort, image, trustRecord: record, allowInstallTrust: true });
  assert.equal(enabled.trusted, true);
});
