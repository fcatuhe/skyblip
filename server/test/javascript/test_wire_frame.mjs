import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

import { CHANNEL, MAX_PAYLOAD_BYTES, decodeWireFrames, encodeWireFrame } from '#skyblip/wire_frame';

const VECTORS = JSON.parse(readFileSync(new URL('../../../schemas/wire_frame.v1.vectors.json', import.meta.url), 'utf8'));
const fromHex = text => Uint8Array.from(text.match(/../g) ?? [], pair => parseInt(pair, 16));
const toHex = bytes => [...bytes].map(byte => byte.toString(16).padStart(2, '0')).join('');

test('shared golden vectors encode and decode identically to the firmware', () => {
  assert.ok(VECTORS.frames.length > 0);
  for (const vector of VECTORS.frames) {
    const payload = fromHex(vector.payload);
    const encoded = encodeWireFrame(vector.channel, payload);
    assert.equal(toHex(encoded), vector.encoded, vector.name);
    assert.equal(encoded[encoded.length - 1], 0x00);
    assert.ok(!encoded.subarray(0, encoded.length - 1).includes(0x00));

    const frames = [];
    const errors = [];
    const feed = decodeWireFrames(frame => frames.push(frame), reason => errors.push(reason));
    feed(encoded);
    assert.deepEqual(errors, [], vector.name);
    assert.equal(frames.length, 1, vector.name);
    assert.equal(frames[0].channel, vector.channel, vector.name);
    assert.deepEqual(frames[0].payload, payload, vector.name);
  }
});

test('shared invalid vectors report an error and resync cleanly on the next valid frame', () => {
  const validPayload = fromHex(VECTORS.frames[0].payload);
  const validEncoded = fromHex(VECTORS.frames[0].encoded);
  assert.ok(VECTORS.invalid.length > 0);

  for (const entry of VECTORS.invalid) {
    const frames = [];
    const errors = [];
    const feed = decodeWireFrames(frame => frames.push(frame), reason => errors.push(reason));
    feed(fromHex(entry.hex));
    assert.equal(frames.length, 0, entry.why);
    assert.equal(errors.length, 1, entry.why);

    feed(validEncoded);
    assert.equal(frames.length, 1, entry.why);
    assert.equal(frames[0].channel, VECTORS.frames[0].channel, entry.why);
    assert.deepEqual(frames[0].payload, validPayload, entry.why);
  }
});

test('encodeWireFrame rejects invalid channels and out-of-range payloads with RangeError', () => {
  assert.throws(() => encodeWireFrame(0x03, new Uint8Array([1])), RangeError);
  assert.throws(() => encodeWireFrame(0x05, new Uint8Array([1])), RangeError);
  assert.throws(() => encodeWireFrame(-1, new Uint8Array([1])), RangeError);
  assert.throws(() => encodeWireFrame('config', new Uint8Array([1])), RangeError);
  assert.throws(() => encodeWireFrame(CHANNEL.config, new Uint8Array(0)), RangeError);
  assert.throws(() => encodeWireFrame(CHANNEL.smp, new Uint8Array(MAX_PAYLOAD_BYTES + 1)), RangeError);
  assert.throws(() => encodeWireFrame(CHANNEL.config, [1, 2, 3]), RangeError);
});

test('decodeWireFrames handles arbitrary chunk boundaries, empty delimiters, and isolated payload copies', () => {
  const inputs = [
    { channel: CHANNEL.config, payload: new Uint8Array([0x00, 0x00, 0x00]) },
    { channel: CHANNEL.nmea, payload: new TextEncoder().encode('$GPRMC,123519,A*00\r\n') },
    { channel: CHANNEL.log, payload: new Uint8Array(254).fill(0xff) },
    { channel: CHANNEL.smp, payload: new Uint8Array(MAX_PAYLOAD_BYTES).map((_, i) => i & 0xff) },
  ];

  const streamParts = [new Uint8Array([0x00, 0x00])];
  for (const item of inputs) {
    streamParts.push(encodeWireFrame(item.channel, item.payload));
    streamParts.push(new Uint8Array([0x00]));
  }
  const total = streamParts.reduce((sum, part) => sum + part.length, 0);
  const stream = new Uint8Array(total);
  let offset = 0;
  for (const part of streamParts) {
    stream.set(part, offset);
    offset += part.length;
  }

  for (const step of [1, 2, 3, 7, 64, stream.length]) {
    const frames = [];
    const errors = [];
    const feed = decodeWireFrames(frame => frames.push(frame), reason => errors.push(reason));
    for (let at = 0; at < stream.length; at += step) {
      feed(stream.subarray(at, Math.min(at + step, stream.length)));
    }
    assert.deepEqual(errors, []);
    assert.equal(frames.length, inputs.length);
    for (let i = 0; i < inputs.length; i++) {
      assert.equal(frames[i].channel, inputs[i].channel);
      assert.deepEqual(frames[i].payload, inputs[i].payload);
    }
  }
});

test('decodeWireFrames recovers from a long non-zero burst and works without an onError callback', () => {
  const frames = [];
  const errors = [];
  const feed = decodeWireFrames(frame => frames.push(frame), reason => errors.push(reason));
  const noise = new Uint8Array(2000).fill(0x55);
  feed(noise);
  feed(new Uint8Array([0x00]));
  assert.deepEqual(errors, ['overflow']);
  assert.equal(frames.length, 0);

  const valid = encodeWireFrame(CHANNEL.config, new Uint8Array([0x42]));
  feed(valid);
  assert.equal(frames.length, 1);
  assert.deepEqual(frames[0].payload, new Uint8Array([0x42]));

  const silentFrames = [];
  const silentFeed = decodeWireFrames(frame => silentFrames.push(frame));
  silentFeed(new Uint8Array([0x05, 0x01, 0x00]));
  silentFeed(valid);
  assert.equal(silentFrames.length, 1);
});
