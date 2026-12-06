import test from 'node:test';
import assert from 'node:assert/strict';

import { captureOf } from '#skyblip/update';
import { asking, connected } from './update_session.mjs';

const bravo = (options = {}) => connected({ product: 'bravo', ...options });

test('a capture is asked on Bravo and armed by its press', async () => {
  const { device, updater, until } = await bravo();
  updater.orderCapture('power_run');
  await until(asking('capture'));
  assert.equal(device.staged, 'power_run');
  device.press();
  const armed = await until(state => state.notice?.key === 'capture_armed');
  assert.equal(armed.phase, 'ready');
  assert.equal(armed.notice.during, 'capture');
  assert.equal(device.capturing, true);
});

test('a screen test allowed on the device says it runs and to keep the device still', async () => {
  const { device, updater, until } = await connected();
  updater.orderCapture('screen');
  await until(asking('capture'));
  assert.equal(device.staged, 'screen');
  device.press();
  const armed = await until(state => state.notice?.key === 'screen_test_armed');
  assert.equal(armed.notice.during, 'capture');
});

test('the dump is read again once the status drops the screen test, on any page', async () => {
  const { device, until } = await connected();
  await until(state => state.capture?.evictsFlights === 3);
  const status = { command: 'status', flight: 'ground', upload: false, charging: false, power_level: 'normal', went_dark_flat: false };
  device.push({ ...status, screen_test: 'lilygo' });
  await until(state => state.status?.screenTest === 'lilygo');
  device.evictsFlights = 4;
  device.push(status);
  const read = await until(state => state.capture?.evictsFlights === 4);
  assert.equal(read.status.screenTest, null);
});

test('a dump read when the status drops the screen test is read again once the unit refreshed its snapshot, so a stale reply does not stick', async () => {
  const { device, until } = await connected({ rereadAfterMs: 0 });
  await until(state => state.capture?.armed === false);
  const status = { command: 'status', flight: 'ground', upload: false, charging: false, power_level: 'normal', went_dark_flat: false };
  device.capturing = true;
  device.push({ ...status, screen_test: 'lilygo' });
  await until(state => state.status?.screenTest === 'lilygo');
  device.capturing = false;
  device.staleDumps = 1;
  device.push(status);
  await until(state => state.status?.screenTest === null && device.staleDumps === 0 && state.capture?.armed === false);
  assert.equal(device.commands.filter(command => command === 'diagnostics').length, 3);
});

test('the second read waiting after a capture change is dropped with the link, so it never says the link was lost', async t => {
  const { device, updater, until } = await connected({ rereadAfterMs: 1_000 });
  await until(state => state.capture);
  const status = { command: 'status', flight: 'ground', upload: false, charging: false, power_level: 'normal', went_dark_flat: false };
  device.push({ ...status, screen_test: 'lilygo' });
  await until(state => state.status?.screenTest === 'lilygo');
  t.mock.timers.enable({ apis: ['setTimeout'] });
  const replied = until(state => state.status?.screenTest === null && device.commands.filter(command => command === 'diagnostics').length === 2);
  device.push(status);
  for (let turn = 0; turn < 50; turn++) {
    await new Promise(resolve => setImmediate(resolve));
    t.mock.timers.tick(1);
  }
  await replied;
  updater.disconnect();
  for (let turn = 0; turn < 50; turn++) {
    await new Promise(resolve => setImmediate(resolve));
    t.mock.timers.tick(100);
  }
  assert.equal(updater.state.phase, 'offline');
  assert.equal(updater.state.notice, null);
});

test('the dump read on connect is read once, with no second read to confirm it', async () => {
  const { device, until } = await connected({ rereadAfterMs: 0 });
  await until(state => state.capture);
  device.push({ command: 'status', flight: 'airborne', upload: false, charging: false, power_level: 'normal', went_dark_flat: false });
  await until(state => state.status?.flight === 'airborne');
  assert.equal(device.commands.filter(command => command === 'diagnostics').length, 1);
});

test('a capture refused as capturing reads the dump again, so the page learns a capture runs', async () => {
  const { device, updater, until } = await connected({ rereadAfterMs: 60_000 });
  await until(state => state.capture?.armed === false);
  device.capturing = true;
  updater.orderCapture('screen');
  const refused = await until(state => state.notice?.key === 'capturing' && state.capture?.armed === true);
  assert.equal(refused.phase, 'ready');
});

test('a stop allowed on Bravo says the capture stopped', async () => {
  const { device, updater, until } = await bravo();
  device.capturing = true;
  updater.orderCapture('stop');
  await until(asking('capture'));
  device.press();
  await until(state => state.notice?.key === 'capture_stopped');
  assert.equal(device.capturing, false);
});

test('a refusal on the unit reads as cancelled, under the capture control', async () => {
  const { device, updater, until } = await bravo();
  updater.orderCapture('full');
  await until(asking('capture'));
  device.refuse();
  const refused = await until(state => state.notice?.key === 'cancelled');
  assert.deepEqual(refused.notice, { key: 'cancelled', during: 'capture' });
  assert.equal(refused.refusedOnDevice, true);
  assert.equal(device.capturing, false);
});

test('an arm while a capture runs is refused capturing, and nothing is asked', async () => {
  const { device, updater, until } = await bravo();
  device.capturing = true;
  updater.orderCapture('full');
  const refused = await until(state => state.notice?.key === 'capturing');
  assert.equal(refused.phase, 'ready');
  assert.equal(device.pending, null);
});

test('in flight the page refuses before it asks, as the unit would', async () => {
  const { device, updater, until } = await bravo({ flight: 'airborne' });
  await until(state => state.status?.flight === 'airborne');
  updater.orderCapture('full');
  assert.deepEqual(updater.state.notice, { key: 'in_flight', during: 'capture' });
  assert.equal(device.commands.includes('capture'), false);
});

test('a Go asks for a capture on its glass, and the dump then says it records', async () => {
  const { device, updater, until } = await connected();
  const idle = await until(state => state.capture);
  assert.deepEqual(idle.capture, {
    armed: false, profile: null, session: 0, startedAt: null, records: 0, keeps: 0, takesSectors: 170, evictsFlights: 3, keepsFull: 1926, keepsPowerRun: 433500, keepsModeS: 0,
  });
  updater.orderCapture('power_run');
  await until(asking('capture'));
  device.press();
  const armed = await until(state => state.capture?.armed);
  assert.equal(armed.capture.profile, 'power_run');
  assert.equal(armed.capture.records, 960);
});

test('the dump keeps every group it read, for a report', async () => {
  const { updater, until } = await connected();
  const read = await until(state => state.dump);
  assert.deepEqual(read.dump.system, { uptime_s: 120, reset: 'power_on', link_drop_reason: 0 });
  assert.equal(read.dump.capture.takes_sectors, 170);
});

test('a capture opened before the unit had the time started as many seconds before the dump as its uptime is past the session', () => {
  const dump = { system: { uptime_s: 363 }, capture: { armed: true, profile: 'power_run', session: 21, records: 24 } };
  assert.equal(captureOf(dump, Date.UTC(2026, 10, 25, 16, 24, 39)).startedAt, Date.UTC(2026, 10, 25, 16, 18, 57));
});

test('a capture opened before the unit clock wrapped started as long before as the wrap leaves', () => {
  const dump = { system: { uptime_s: 100 }, capture: { armed: true, profile: 'power_run', session: 4294900 } };
  assert.equal(captureOf(dump, Date.UTC(2026, 10, 25, 17)).startedAt, Date.UTC(2026, 10, 25, 17) - 167296);
});

test('a capture named a second ahead of the unit clock started as the dump was read, not a wrap ago', () => {
  const dump = { system: { uptime_s: 10 }, capture: { armed: true, profile: 'full', session: 11 } };
  assert.equal(captureOf(dump, Date.UTC(2026, 10, 25, 17)).startedAt, Date.UTC(2026, 10, 25, 17));
});

test('a capture opened with the time started at the UTC second that names its session', () => {
  const dump = { system: { uptime_s: 4000 }, capture: { armed: true, profile: 'full', session: 1795969080 } };
  assert.equal(captureOf(dump, Date.UTC(2026, 10, 25, 17)).startedAt, 1795969080 * 1000);
});

test('a capture that does not run has no start', () => {
  const dump = { system: { uptime_s: 363 }, capture: { armed: false, session: 21 } };
  assert.equal(captureOf(dump, Date.UTC(2026, 10, 25, 17)).startedAt, null);
});
