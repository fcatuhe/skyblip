import test from 'node:test';
import assert from 'node:assert/strict';

import { BluetoothReadiness } from '#skyblip/readiness';
import { ReconnectTip } from '#skyblip/reconnect_tip';

const CHROME = [{ brand: 'Chromium', version: '142' }, { brand: 'Google Chrome', version: '142' }];

function storage(values = new Map()) {
  return { getItem: key => values.get(key) ?? null, setItem: (key, value) => values.set(key, value) };
}

async function readinessOn(platform, { present = true, getDevices = false, brands = CHROME, bluetooth = true } = {}) {
  const adapter = Object.assign(new EventTarget(), { getAvailability: async () => present, requestDevice: async () => null });
  if (getDevices) adapter.getDevices = async () => [];
  const userAgentData = brands && { platform, brands, mobile: platform === 'Android' };
  const readiness = new BluetoothReadiness({ userAgent: 'Mozilla/5.0', userAgentData, ...(bluetooth && { bluetooth: adapter }) });
  readiness.listen(() => {});
  await new Promise(resolve => setImmediate(resolve));
  return readiness;
}

test('the tip helps where Bluetooth works and Chrome forgets its devices, and leaves Bluetooth ready', async () => {
  for (const platform of ['Linux', 'macOS', 'Windows', 'Android']) {
    const readiness = await readinessOn(platform);
    assert.equal(new ReconnectTip({ readiness, storage: storage() }).useful, true, platform);
    assert.deepEqual([readiness.ready, readiness.fixable], [true, false], platform);
  }
});

test('the tip is of no use once Chrome remembers, while Bluetooth is blocked, or outside Chromium', async () => {
  const cases = [
    await readinessOn('macOS', { getDevices: true }),
    await readinessOn('Windows', { present: false }),
    await readinessOn('Linux', { bluetooth: false }),
    await readinessOn('Linux', { brands: null, bluetooth: false }),
  ];
  for (const readiness of cases) assert.equal(new ReconnectTip({ readiness, storage: storage() }).useful, false);
});

test('a dismissed tip stays dismissed in this browser', async () => {
  const readiness = await readinessOn('macOS');
  const kept = storage();
  const tip = new ReconnectTip({ readiness, storage: kept });
  assert.equal(tip.dismissed, false);
  tip.dismiss();
  assert.equal(tip.dismissed, true);
  assert.equal(new ReconnectTip({ readiness, storage: kept }).dismissed, true);
});

test('a browser that blocks site data still hides the tip for this page', async t => {
  t.mock.method(console, 'warn', () => {});
  const blocked = { getItem() { throw new Error('denied'); }, setItem() { throw new Error('denied'); } };
  const tip = new ReconnectTip({ readiness: await readinessOn('macOS'), storage: blocked });
  assert.equal(tip.dismissed, false);
  tip.dismiss();
  assert.equal(tip.dismissed, true);
});
