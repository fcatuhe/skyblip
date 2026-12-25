import test from 'node:test';
import assert from 'node:assert/strict';

import { PairUpdate, connectPair } from '#skyblip/pair_update';
import { partnerOf, partnerSlugOf } from '#skyblip/tango';

function fakeUnit(slug, {
  product = slug.split('-')[0],
  linked = true,
  busy = false,
  handle = null,
  phase = linked ? 'ready' : 'offline',
  task = null,
  trust = 'trusted',
  running = '0.1.0+1000',
  file = { name: 'skyblip.signed.bin', version: '0.1.0+1765', full: false },
  upgrade = true,
  image = { state: 'confirmed', swapPowered: true, imu: null },
  status = { flight: 'ground' },
  notice = null,
  refusedOnDevice = false,
  motionSensorWithoutFirmware = false,
  identityRefused = null,
  tag = null,
  pairedTag = null,
} = {}) {
  return {
    slug, product, linked, busy, handle, tag, pairedTag,
    state: linked || phase !== 'offline' ? {
      phase, task, trust, running, file, upgrade, image, status, notice, refusedOnDevice, motionSensorWithoutFirmware, identityRefused,
    } : null,
  };
}

test('partnerOf and partnerSlugOf find a remembered partner or derive a paired Bravo slug', () => {
  const go = fakeUnit('go-00012a', { tag: 0x1b2c, pairedTag: 0x3f2a });
  const bravo = fakeUnit('bravo-3f2a', { tag: 0x3f2a, pairedTag: 0x1b2c });
  assert.equal(partnerOf(go, [go, bravo]), bravo);
  assert.equal(partnerOf(bravo, [go, bravo]), go);
  assert.equal(partnerSlugOf(go, [go]), 'bravo-3f2a');
  assert.equal(partnerSlugOf(bravo, [bravo]), null);
});

test('two trusted connected units start installing in parallel on one pass', () => {
  const pair = new PairUpdate();
  const go = fakeUnit('go-00012a');
  const bravo = fakeUnit('bravo-3f2a');
  pair.arm([go.slug, bravo.slug]);

  const started = pair.readyToInstall([go, bravo], { shelfSettled: true });
  assert.deepEqual(started, [go, bravo]);
  assert.equal(pair.stateOf(go.slug), 'started');
  assert.equal(pair.stateOf(bravo.slug), 'started');
  assert.deepEqual(pair.readyToInstall([go, bravo], { shelfSettled: true }), []);
});

test('an offline partner waits while the connected unit starts, then starts as soon as it connects', () => {
  const pair = new PairUpdate();
  const go = fakeUnit('go-00012a');
  const bravo = fakeUnit('bravo-3f2a', { linked: false });
  pair.arm([go.slug, bravo.slug]);

  assert.deepEqual(pair.readyToInstall([go, bravo], { shelfSettled: true }), [go]);
  assert.equal(pair.isArmed(bravo.slug), true);

  const bravoConnected = fakeUnit('bravo-3f2a', { linked: true });
  assert.deepEqual(pair.readyToInstall([go, bravoConnected], { shelfSettled: true }), [bravoConnected]);
});

test('two untrusted units serialize only their button prompts, then upload in parallel', () => {
  const pair = new PairUpdate();
  const go = fakeUnit('go-00012a', { trust: 'proven' });
  const bravo = fakeUnit('bravo-3f2a', { trust: 'proven' });
  pair.arm([go.slug, bravo.slug]);

  assert.deepEqual(pair.readyToInstall([go, bravo], { shelfSettled: true }), [go]);
  assert.equal(pair.isArmed(bravo.slug), true);

  go.state.phase = 'confirming';
  go.state.task = 'dfu';
  assert.deepEqual(pair.readyToInstall([go, bravo], { shelfSettled: true }), []);

  go.state.phase = 'uploading';
  go.state.task = 'install';
  assert.deepEqual(pair.readyToInstall([go, bravo], { shelfSettled: true }), [bravo]);
});

test('a trusted partner starts immediately even while an untrusted unit awaits a button press', () => {
  const pair = new PairUpdate();
  const go = fakeUnit('go-00012a', { trust: 'proven', phase: 'confirming', task: 'dfu' });
  const bravo = fakeUnit('bravo-3f2a', { trust: 'trusted' });
  pair.arm([go.slug, bravo.slug]);

  assert.deepEqual(pair.readyToInstall([go, bravo], { shelfSettled: true }), [bravo]);
});

test('an up-to-date unit is marked current and skipped while its partner updates', () => {
  const pair = new PairUpdate();
  const go = fakeUnit('go-00012a', { running: '0.1.0+1765', upgrade: false });
  const bravo = fakeUnit('bravo-3f2a', { running: '0.1.0+40', upgrade: true });
  pair.arm([go.slug, bravo.slug]);

  assert.deepEqual(pair.readyToInstall([go, bravo], { shelfSettled: true }), [bravo]);
  assert.equal(pair.stateOf(go.slug), 'current');
});

test('a unit waiting for full IMU image or shelf settling waits without disarming', () => {
  const pair = new PairUpdate();
  const go = fakeUnit('go-00012a', { notice: { key: 'needs_full' } });
  pair.arm([go.slug]);

  assert.deepEqual(pair.readyToInstall([go], { shelfSettled: false }), []);
  assert.equal(pair.isArmed(go.slug), true);
  assert.deepEqual(pair.readyToInstall([go], { shelfSettled: true }), []);
  assert.equal(pair.isArmed(go.slug), true);

  go.state.notice = null;
  go.state.file = { name: 'skyblip.full.signed.bin', version: '0.1.0+1765', full: true };
  assert.deepEqual(pair.readyToInstall([go], { shelfSettled: true }), [go]);
});

test('a unit with low battery, in flight, or needing USB stops without auto-installing', () => {
  const pair = new PairUpdate();
  const low = fakeUnit('go-00012a', { image: { state: 'confirmed', swapPowered: false } });
  const flying = fakeUnit('bravo-3f2a', { status: { flight: 'airborne' } });
  const cable = fakeUnit('bravo-5c1d');
  pair.arm([low.slug, flying.slug, cable.slug]);

  assert.deepEqual(pair.readyToInstall([low, flying, cable], {
    shelfSettled: true,
    planFor: unit => unit === cable ? { say: 'cable' } : { say: 'update' },
  }), []);
  assert.equal(pair.stateOf(low.slug), 'stopped');
  assert.equal(pair.stateOf(flying.slug), 'stopped');
  assert.equal(pair.stateOf(cable.slug), 'stopped');
});

test('connectPair picks at most one unit needing a chooser first and connects held handles in parallel', () => {
  const calls = [];
  const units = new Map([
    ['go-00012a', fakeUnit('go-00012a', { linked: false, handle: null })],
    ['bravo-3f2a', fakeUnit('bravo-3f2a', { linked: false, handle: { id: 'b' } })],
  ]);
  const fleet = {
    unit: slug => units.get(slug) ?? null,
    connect: slug => {
      calls.push(slug);
      return Promise.resolve(units.get(slug));
    },
  };
  const result = connectPair(fleet, ['go-00012a', 'bravo-3f2a']);
  assert.equal(result.picked, 'go-00012a');
  assert.deepEqual(result.remaining, []);
  assert.deepEqual(calls, ['go-00012a', 'bravo-3f2a']);
});

test('connectPair reports the second offline unit without a handle as remaining', () => {
  const calls = [];
  const units = new Map([
    ['go-00012a', fakeUnit('go-00012a', { linked: false, handle: null })],
    ['bravo-3f2a', fakeUnit('bravo-3f2a', { linked: false, handle: null })],
  ]);
  const fleet = {
    unit: slug => units.get(slug) ?? null,
    connect: slug => {
      calls.push(slug);
      return Promise.resolve(units.get(slug));
    },
  };
  const result = connectPair(fleet, ['go-00012a', 'bravo-3f2a']);
  assert.equal(result.picked, 'go-00012a');
  assert.deepEqual(result.remaining, ['bravo-3f2a']);
  assert.deepEqual(calls, ['go-00012a']);
});
