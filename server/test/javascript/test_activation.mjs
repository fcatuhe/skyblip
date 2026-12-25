import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

import { FakeServer, FakeUnit, REGISTRATION_FRAME_BYTES, VECTORS, keyPair, messages, verifies } from './fake_activation.mjs';
import { ATT_HEADER_BYTES } from './fake_skyblip.mjs';
import { Activator, PROMPT_CEILING_MS } from '#skyblip/activation';
import { addressOf } from '#skyblip/ble';
import { usbHandleFor } from '#skyblip/usb_link';

const CHROME_MTU = 498;

function session(server, device = null) {
  const watchers = [];
  const activator = new Activator({
    server,
    device,
    onChange: state => {
      for (const watcher of watchers.splice(0)) {
        if (watcher.until(state)) watcher.resolve(state);
        else watchers.push(watcher);
      }
    },
  });
  const until = predicate =>
    new Promise(resolve => {
      if (predicate(activator.state)) resolve(activator.state);
      else watchers.push({ until: predicate, resolve });
    });
  return { activator, until };
}

async function connected(options = {}, server = new FakeServer()) {
  const unit = new FakeUnit({ mtu: CHROME_MTU, ...options }).install();
  const { activator, until } = session(server);
  await activator.connect();
  await until(state => state.read);
  return { unit, server, activator, until };
}

const confirming = state => state.phase === 'confirming';
const settled = state => state.phase === 'ready' && state.notice;

test('the vectors hold for node:crypto too, so the fakes sign as the server and the firmware do', () => {
  const server = keyPair(VECTORS.server_seed);
  const unit = keyPair(VECTORS.unit_seed);
  const fields = { deviceId: VECTORS.device_id, publicKey: VECTORS.unit_public_key, unitNonce: VECTORS.unit_nonce,
    serverNonce: VECTORS.server_nonce, serverKeyId: VECTORS.server_key_id, release: VECTORS.release, product: VECTORS.product,
    variant: VECTORS.variant, bluetoothTag: VECTORS.bluetooth_tag, version: VECTORS.version, serial: VECTORS.serial };
  assert.equal(server.id, VECTORS.server_key_id);
  assert.equal(server.sign(messages.register(fields)), VECTORS.register_signature);
  assert.equal(unit.sign(messages.registration(fields)), VECTORS.registration_signature);
  assert.equal(server.sign(messages.unlock(fields)), VECTORS.unlock_signature);
  assert.ok(verifies(VECTORS.unit_public_key, VECTORS.registration_signature, messages.registration(fields)));
  const development = messages.registration({ ...fields, release: false });
  assert.equal(development.toString('hex'), VECTORS.development_registration_message);
  assert.equal(unit.sign(development), VECTORS.development_registration_signature);
  assert.equal(messages.registrationV1(fields).toString('hex'), VECTORS.v1_registration_message);
  assert.equal(unit.sign(messages.registrationV1(fields)), VECTORS.v1_registration_signature);
});

test('the page counts down the prompt the firmware stands for as long', () => {
  const config = readFileSync(new URL('../../../firmware/products/common/services/config_service.h', import.meta.url), 'utf8');
  const [, seconds] = config.match(/kPromptCeilingMs = (\d+)u \* 1000u;/);
  assert.equal(PROMPT_CEILING_MS, Number(seconds) * 1000);
});

test('a unit not yet activated reports no address', async () => {
  const { activator } = await connected();
  assert.equal(activator.state.phase, 'ready');
  assert.equal(activator.state.address, null);
  assert.equal(addressOf({ address: 0x00012a }), '00012A');
});

test('activating asks the server, then the glass, then stores the unlock code and reads the address back', async () => {
  const { unit, server, activator, until } = await connected();
  activator.activate();
  await until(confirming);
  assert.deepEqual(unit.commands, ['get', 'challenge', 'register']);
  unit.press();
  const done = await until(state => state.notice?.key === 'activated' && state.address);
  assert.equal(done.address, '000001');
  assert.deepEqual(server.requests, ['challenge', 'register']);
  assert.deepEqual(server.units.get(VECTORS.device_id), { serial: 1, publicKey: VECTORS.unit_public_key, product: 'go', variant: 'plus', bluetoothTag: 0x3f2a });
  assert.equal(unit.unlockCode.serial, 1);
  assert.deepEqual(unit.commands, ['get', 'challenge', 'register', 'unlock', 'get']);
});

test('a unit that trusts this browser signs its registration with no press, and activation runs to the end', async () => {
  const { unit, server, activator, until } = await connected({ trustsBrowser: true });
  const phases = [];
  const done = until(state => {
    phases.push(state.phase);
    return state.notice?.key === 'activated' && state.address;
  });
  activator.activate();
  assert.equal((await done).address, '000001');
  assert.ok(!phases.includes('confirming'));
  assert.deepEqual(server.requests, ['challenge', 'register']);
  assert.deepEqual(unit.commands, ['get', 'challenge', 'register', 'unlock', 'get']);
});

test('a unit activated again keeps its serial', async () => {
  const server = new FakeServer();
  for (let round = 0; round < 2; round++) {
    const { unit, activator, until } = await connected({}, server);
    activator.activate();
    await until(confirming);
    unit.press();
    assert.equal((await until(state => state.address)).address, '000001');
  }
});

test('a refusal on the glass is named on the page', async () => {
  const { unit, server, activator, until } = await connected();
  activator.activate();
  await until(confirming);
  unit.refuse();
  assert.equal((await until(settled)).notice.key, 'cancelled');
  assert.deepEqual(server.requests, ['challenge']);
});

test('a unit that trusts another server key refuses the server signature as the server refuses the key', async () => {
  const { activator, until } = await connected({ trusted: keyPair('11'.repeat(32)).publicKey });
  activator.activate();
  assert.equal((await until(settled)).notice.key, 'server_unknown_server_key');
});

test('the server refusing a known unit with another key is said in its words', async () => {
  const server = new FakeServer();
  server.units.set(VECTORS.device_id, { serial: 7, publicKey: 'ab'.repeat(32) });
  const { unit, activator, until } = await connected({}, server);
  activator.activate();
  await until(confirming);
  unit.press();
  const refused = await until(settled);
  assert.equal(refused.notice.key, 'server_other_key');
  assert.equal(refused.notice.detail, `${VECTORS.device_id} ${VECTORS.unit_public_key.slice(0, 8)}`, 'what an admin finds the unit by');
  assert.equal(unit.unlockCode, null);
});

test('activating needs no ground: a unit without a serial is silent, and indoors it has no fix', async () => {
  const { unit, activator, until } = await connected({ flight: 'unknown' });
  activator.activate();
  await until(confirming);
  unit.press();
  assert.equal((await until(state => state.address)).address, '000001');
});

test('an answer that lands after the link dropped is sent to no unit, not to the next one', async () => {
  const server = new FakeServer();
  const first = await connected({}, server);
  first.activator.activate();
  await first.until(confirming);
  server.hold();
  first.unit.press();
  await first.until(state => state.phase === 'registering');
  first.unit.drop();
  await first.until(state => state.phase === 'offline');
  const second = new FakeUnit({ mtu: CHROME_MTU, deviceId: '1111111111111111' }).install();
  await first.activator.connect();
  await first.until(state => state.read);
  server.release();
  await new Promise(resolve => setImmediate(resolve));
  assert.deepEqual(second.commands, ['get']);
  assert.equal(first.activator.state.phase, 'ready');
  assert.equal(first.activator.state.notice, null);
});

test('a refusal from the server before the glass asks leaves the unit untouched', async () => {
  const { unit, server, activator, until } = await connected();
  server.refuseNext = 'rate_limited';
  activator.activate();
  assert.equal((await until(settled)).notice.key, 'server_rate_limited');
  assert.deepEqual(unit.commands, ['get', 'challenge']);
});

test('the unit refuses what it cannot do, and the page says why', async () => {
  const keyless = await connected({ keyed: false });
  keyless.activator.activate();
  assert.equal((await keyless.until(settled)).notice.key, 'keyless');

  const narrow = await connected({ mtu: ATT_HEADER_BYTES + REGISTRATION_FRAME_BYTES - 1 });
  narrow.activator.activate();
  assert.equal((await narrow.until(settled)).notice.key, 'small_mtu');
});

test('an iPhone link carries the registration frame', async () => {
  const { unit, activator, until } = await connected({ mtu: 185 });
  activator.activate();
  await until(confirming);
  unit.press();
  assert.equal((await until(state => state.address)).address, '000001');
});

test('a link whose MTU was never exchanged reads the unit, and is told small_mtu for the challenge reply', async () => {
  const { unit, server, activator, until } = await connected({ mtu: 23 });
  assert.equal(activator.state.address, null);
  activator.activate();
  assert.equal((await until(settled)).notice.key, 'small_mtu');
  assert.deepEqual(unit.commands, ['get', 'challenge']);
  assert.equal(unit.smallMtuRefusals, 1);
  assert.equal(unit.refusedNotifications, 0);
  assert.deepEqual(server.requests, []);
});

test('a link lost while the glass asks is said as such, with the last activation command', async () => {
  const { unit, activator, until } = await connected();
  activator.activate();
  await until(confirming);
  unit.drop();
  const lost = await until(state => state.phase === 'offline');
  assert.equal(lost.notice.key, 'link_lost');
  assert.equal(lost.notice.lastCommand, 'register');
});

test('another app holding the unit is named', async () => {
  const { unit, activator, until } = await connected();
  unit.claimedBy = 3;
  activator.activate();
  assert.equal((await until(settled)).notice.key, 'claimed');
});

test('activating ends on the unlock, reading the address back and writing nothing more', async () => {
  const { unit, activator, until } = await connected();
  activator.activate();
  await until(confirming);
  unit.press();
  const done = await until(state => state.address);
  assert.equal(done.notice.key, 'activated');
  assert.equal(done.phase, 'ready');
  assert.deepEqual(unit.commands, ['get', 'challenge', 'register', 'unlock', 'get']);
});

async function connectedOverUsb(options = {}) {
  const unit = new FakeUnit(options);
  const port = unit.usbPort();
  Object.defineProperty(globalThis, 'navigator', {
    value: { serial: { getPorts: async () => [port] } },
    configurable: true,
    writable: true,
  });
  const server = new FakeServer();
  const { activator, until } = session(server, usbHandleFor(port));
  await activator.connect();
  await until(state => state.read);
  return { unit, server, activator, until };
}

test('over a USB cable a unit signs its registration with no press, without Web Bluetooth', async () => {
  const { unit, server, activator, until } = await connectedOverUsb();
  const phases = [];
  const done = until(state => {
    phases.push(state.phase);
    return state.notice?.key === 'activated' && state.address;
  });
  activator.activate();
  assert.equal((await done).address, '000001');
  assert.ok(!phases.includes('confirming'));
  assert.deepEqual(server.requests, ['challenge', 'register']);
  assert.deepEqual(unit.commands, ['get', 'challenge', 'register', 'unlock', 'get']);
  activator.disconnect();
});

test('a unit on older firmware still asks for the press over a USB cable, and the page waits for it', async () => {
  const { unit, activator, until } = await connectedOverUsb({ asksOverUsb: true });
  activator.activate();
  await until(confirming);
  unit.press();
  const done = await until(state => state.address);
  assert.equal(done.address, '000001');
  assert.equal(done.notice.key, 'activated');
  activator.disconnect();
});
