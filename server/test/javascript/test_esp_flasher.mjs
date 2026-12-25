import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash, randomBytes } from 'node:crypto';
import { inflateSync } from 'node:zlib';
import { ESP32_S3_USB_FILTER, EspFlashError, flashEsp32S3, slipEncode, slipDecode } from '#skyblip/esp_flasher';

function portFor({ chip = 9, manual = true, retry, drop, failure, corrupt, unsupported } = {}) {
  let input;
  const packets = [];
  const signals = [];
  const chunks = [];
  const port = {
    packets, signals,
    open(options) { this.options = options; },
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

test('USB reset, SYNC retry, ROM commands, deflate blocks, MD5 and reboot', async () => {
  assert.deepEqual(ESP32_S3_USB_FILTER, { usbVendorId: 0x303a, usbProductId: 0x1001 });
  const image = randomBytes(37001);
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
  assert.ok(blocks.length > 16);
  assert.deepEqual(words(packets[5].data), [37 * 1024, blocks.length, 1024, 0, 0]);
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
  assert.deepEqual(inflateSync(compressed), image);
  assert.deepEqual(progress.at(-1), { written, total: written, percent: 100 });
  assert.deepEqual(packets.slice(-3).map(p => p.op), [19, 18, 9]);
  assert.deepEqual(words(packets.at(-3).data), [0, image.length, 0, 0]);
  assert.deepEqual(words(packets.at(-2).data), [1]);
  assert.deepEqual(words(packets.at(-1).data), [0x6000812c, 0, 1, 0]);
});

test('manual boot clears force-download boot, falls back to RTC WDT reset, and skips unsupported MD5', async () => {
  const port = portFor({ unsupported: true });
  await flashEsp32S3({ port, image: randomBytes(32), offset: 4096 });
  assert.deepEqual(port.packets.slice(-7).map(p => p.op), [19, 18, 9, 9, 9, 9, 9]);
  assert.equal(words(port.packets.at(-7).data)[0], 4096);
  assert.deepEqual(words(port.packets.at(-5).data), [0x6000812c, 0, 1, 0]);
  assert.deepEqual(words(port.packets.at(-4).data), [0x600080b0, 0x50d83aa1, 0xffffffff, 0]);
  assert.deepEqual(words(port.packets.at(-3).data), [0x6000809c, 2000, 0xffffffff, 0]);
  assert.deepEqual(words(port.packets.at(-2).data), [0x60008098, ((1 << 31) | (5 << 28) | (1 << 8) | 2) >>> 0, 0xffffffff, 0]);
  assert.deepEqual(words(port.packets.at(-1).data), [0x600080b0, 0, 0xffffffff, 0]);
  checkClosed(port);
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
    await assert.rejects(flashEsp32S3({ port, image: randomBytes(128) }), error => error instanceof EspFlashError && error.key === key);
    assert.equal(port.packets.at(-1).op, last);
    checkClosed(port);
  });
}
