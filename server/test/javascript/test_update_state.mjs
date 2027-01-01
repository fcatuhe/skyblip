import test from 'node:test';
import assert from 'node:assert/strict';

import {
  BLOB_PIN, DEFAULTS, signedImage,
} from './fake_skyblip.mjs';
import { SmpError } from '#skyblip/smp';
import { VERDICT_WITHIN_MS, noticeOf } from '#skyblip/update';

import { NEWER, IMAGE_BYTES, session, asking, settled, connected, chosen } from './update_session.mjs';

const FLOWN = { aircraft_type: 7, units: 'metric', callsign: 'F-JABC', aircraft_address: 0x3C6586, alarm: 'soft', flarm_id: 0xDD1234 };
const FLOWN_SHOWN = { ...FLOWN, aircraft_address: '3C6586', flarm_id: 'DD1234' };
const DEFAULTS_SHOWN = { ...DEFAULTS, aircraft_address: '', flarm_id: '' };

async function withSettings(options = {}) {
  const link = await connected({ stored: FLOWN, ...options });
  await link.until(state => state.settings && state.defaults);
  return link;
}

test('connecting reads the stored settings and the ones the firmware ships on', async () => {
  const { updater } = await withSettings();
  assert.deepEqual(updater.state.settings, FLOWN_SHOWN);
  assert.deepEqual(updater.state.defaults, DEFAULTS_SHOWN);
});

test('a save sends only what changed, is asked on the glass, and reads the device back', async () => {
  const { device, updater, until } = await withSettings();
  updater.saveSettings({ ...FLOWN_SHOWN, callsign: 'F-JXYZ' });
  await until(asking('set'));
  assert.deepEqual(device.staged, { callsign: 'F-JXYZ' });
  device.press();
  const saved = await until(state => state.notice?.key === 'saved' && state.settings.callsign === 'F-JXYZ');
  assert.equal(saved.phase, 'ready');
});

test('a save with nothing changed sends nothing', async () => {
  const { device, updater } = await withSettings();
  updater.saveSettings({ ...FLOWN_SHOWN });
  assert.equal(device.commands.includes('set'), false);
});

test('a save refused on the glass says so under Apply, and the settings stay as stored', async () => {
  const { device, updater, until } = await withSettings();
  updater.saveSettings({ units: 'nautical' });
  await until(asking('set'));
  device.refuse();
  assert.deepEqual((await until(settled)).notice, { key: 'cancelled', during: 'set' });
  assert.deepEqual(device.stored, FLOWN);
});

test('a save whose verdict is lost gives up after its deadline, and shows what the device stored', async t => {
  const { device, updater, until } = await withSettings();
  t.mock.timers.enable({ apis: ['setTimeout'] });
  updater.saveSettings({ ...FLOWN_SHOWN, callsign: 'F-JXYZ' });
  await until(asking('set'));
  device.lostReplies = 1;
  device.press();
  t.mock.timers.tick(VERDICT_WITHIN_MS - 1);
  assert.equal(updater.state.phase, 'confirming');
  t.mock.timers.tick(1);
  const read = await until(state => state.settings.callsign === 'F-JXYZ');
  assert.equal(read.phase, 'ready');
  assert.deepEqual(read.notice, { key: 'timeout', during: 'set' });
});

test('a question whose prompt is lost gives up after its deadline, and reads the device back', async t => {
  const { device, updater, until } = await chosen();
  t.mock.timers.enable({ apis: ['setTimeout'] });
  device.lostReplies = 1;
  await updater.install();
  assert.equal(updater.state.phase, 'asking');
  t.mock.timers.tick(VERDICT_WITHIN_MS);
  const timedOut = await until(settled);
  assert.deepEqual(timedOut.notice, { key: 'timeout' });
  await until(state => state.settings !== timedOut.settings);
  assert.equal(device.commands.at(-1), 'get');
});

test('a verdict heard in time leaves no deadline behind', async t => {
  const { device, updater, until } = await withSettings();
  t.mock.timers.enable({ apis: ['setTimeout'] });
  updater.saveSettings({ ...FLOWN_SHOWN, callsign: 'F-JXYZ' });
  await until(asking('set'));
  device.press();
  await until(state => state.notice?.key === 'saved');
  t.mock.timers.tick(VERDICT_WITHIN_MS);
  assert.deepEqual(updater.state.notice, { key: 'saved', during: 'set' });
});

test('a refused question marks the connection refused on the device until the link drops', async () => {
  const { device, updater, until } = await chosen();
  updater.install();
  await until(asking('dfu'));
  device.refuse();
  assert.equal((await until(settled)).refusedOnDevice, true);
  updater.recover();
  assert.equal((await until(state => state.notice?.key === 'refused_on_device')).refusedOnDevice, true);
  device.drop();
  assert.equal((await until(state => state.phase === 'offline')).refusedOnDevice, false);
});

test('a cancel that stops an upload refuses no question, so the connection may ask again', async () => {
  const { device, updater, until } = await chosen();
  device.refuseAfterPackets = 3;
  updater.install();
  await until(asking('dfu'));
  device.press();
  assert.equal((await until(settled)).refusedOnDevice, false);
  updater.recover();
  await until(asking('recovery'));
});

test('in flight the page asks no install, no recovery and no save, and landing gives them back', async () => {
  const { device, updater, until } = await chosen({ stored: FLOWN });
  await until(state => state.settings);
  device.takeOff();
  await until(state => state.status.flight === 'airborne');
  assert.equal(updater.inFlight, true);
  const sent = device.commands.length;
  updater.recover();
  await updater.install();
  assert.equal(updater.state.notice.key, 'in_flight');
  updater.saveSettings({ ...FLOWN_SHOWN, units: 'nautical' });
  assert.deepEqual(updater.state.notice, { key: 'in_flight', during: 'set' });
  assert.equal(device.commands.length, sent);
  device.land();
  await until(state => state.status.flight === 'ground');
  updater.recover();
  await until(asking('recovery'));
});

test('a device with no fix since boot is asked to save and to install', async () => {
  const { device, updater, until } = await chosen({ stored: FLOWN, flight: 'unknown' });
  await until(state => state.settings);
  assert.equal(updater.inFlight, false);
  updater.saveSettings({ ...FLOWN_SHOWN, units: 'nautical' });
  await until(state => state.phase === 'confirming');
  device.press();
  assert.equal((await until(settled)).notice.key, 'saved');
  assert.equal(device.stored.units, 'nautical');
  updater.install();
  await until(asking('dfu'));
});

test('taking off while the glass asks takes the question away, and the page says why', async () => {
  const { device, updater, until } = await withSettings();
  updater.saveSettings({ units: 'nautical' });
  await until(asking('set'));
  device.takeOff();
  assert.equal((await until(settled)).notice.key, 'in_flight');
  assert.deepEqual(device.stored, FLOWN);
});

test('an upload that ends aloft waits past the deadline for the landing that installs it', async t => {
  const { device, updater, until } = await chosen();
  t.mock.timers.enable({ apis: ['setTimeout'] });
  updater.install();
  await until(asking('dfu'));
  device.press();
  await until(state => state.phase === 'uploading');
  device.takeOff();
  await until(state => state.phase === 'asking' && state.task === 'install' && state.status.flight === 'airborne');
  t.mock.timers.tick(VERDICT_WITHIN_MS);
  assert.equal(updater.state.phase, 'asking');
  assert.equal(updater.state.notice, null);
  device.land();
  await until(state => state.phase === 'installing');
});

test('an install verdict lost at the landing still gives up after its deadline', async t => {
  const { device, updater, until } = await chosen();
  t.mock.timers.enable({ apis: ['setTimeout'] });
  updater.install();
  await until(asking('dfu'));
  device.press();
  await until(state => state.phase === 'uploading');
  device.takeOff();
  await until(state => state.phase === 'asking' && state.task === 'install' && state.status.flight === 'airborne');
  device.installHeld = false;
  device.land();
  await until(state => state.status.flight === 'ground');
  t.mock.timers.tick(VERDICT_WITHIN_MS);
  assert.equal(updater.state.phase, 'ready');
  assert.deepEqual(updater.state.notice, { key: 'timeout' });
});

test('the SMP refusals the page words are the ones Zephyr sends', () => {
  assert.equal(noticeOf(new SmpError(11)).key, 'window_closed');
  assert.equal(noticeOf(new SmpError(27, 1)).key, 'older');
  assert.equal(noticeOf(new SmpError(30, 1)).key, 'too_large');
  assert.equal(noticeOf(new SmpError(23, 1)).key, 'not_image');
  assert.equal(noticeOf(new SmpError(12, 1)).key, 'flash');
  assert.deepEqual(noticeOf(new SmpError(9, 1)), { key: 'smp', detail: 'SMP group 1 rc 9' });
});

const BASE = { pin: BLOB_PIN, full: false };
const FULL = { pin: BLOB_PIN, full: true };

async function choosing(options, imu, name) {
  const link = await connected(options);
  await link.updater.choose(signedImage(NEWER, IMAGE_BYTES, { imu }), name);
  return link;
}

for (const [reported, advice] of [
  ['none', 'base'],
  [BLOB_PIN.slice(0, 16), 'base'],
  ['missing', 'full'],
  ['corrupt', 'full'],
  ['unreadable', 'full'],
  ['writing', 'full'],
]) {
  test(`a device reporting imu ${reported} is advised the ${advice} image before any file is chosen`, async () => {
    const { updater } = await connected({ imu: reported });
    assert.equal(updater.state.image.imu, reported);
    assert.equal(updater.state.advice, advice);
  });
}

for (const [reported, image, without] of [
  ['missing', 'confirmed', true], ['corrupt', 'confirmed', true], ['unreadable', 'confirmed', false],
  ['missing', 'probation', false], ['none', 'confirmed', false], ['writing', 'confirmed', false], [BLOB_PIN.slice(0, 16), 'confirmed', false],
]) {
  test(`a ${image} image over a motion sensor reporting ${reported} ${without ? 'is' : 'is not'} a motion sensor without its firmware`, async () => {
    const { updater } = await connected({ imu: reported, image, from: '0.1.0+11', to: '0.1.0+12' });
    assert.equal(updater.state.motionSensorWithoutFirmware, without);
  });
}

test('no advice is given before the device answered the update question', () => {
  const { updater } = session();
  assert.equal(updater.state.advice, null);
});

test('a verified blob other than the one the chosen file pins turns the advice to the full image', async () => {
  const { updater } = await choosing({}, { pin: 'a'.repeat(64), full: false }, 'skyblip-go.signed.bin');
  assert.equal(updater.state.advice, 'full');
  assert.equal(updater.state.notice.key, 'needs_full');
});

for (const reported of ['missing', 'corrupt', 'unreadable', 'writing']) {
  test(`a base file chosen for a device reporting imu ${reported} says it needs the full one, and still installs`, async () => {
    const { updater, until } = await choosing({ imu: reported }, BASE, 'skyblip-go.signed.bin');
    assert.equal(updater.state.notice.key, 'needs_full');
    assert.equal(updater.state.file.full, false);
    updater.install();
    await until(asking('dfu'));
  });
}

for (const [reported, imu, name] of [
  [BLOB_PIN.slice(0, 16), BASE, 'skyblip-go.signed.bin'],
  ['none', BASE, 'skyblip-go.signed.bin'],
  [BLOB_PIN.slice(0, 16), FULL, 'skyblip-go.full.signed.bin'],
  ['missing', FULL, 'skyblip-go.full.signed.bin'],
]) {
  test(`${name} chosen for a device reporting imu ${reported} raises no notice`, async () => {
    const { updater } = await choosing({ imu: reported }, imu, name);
    assert.equal(updater.state.notice, null);
    assert.equal(updater.state.file.full, imu.full);
    assert.equal(updater.state.file.pin, BLOB_PIN);
  });
}

test('a device writing its blob is asked again until the blob is verified', async () => {
  const { device, updater, until } = await connected({ imu: 'writing' });
  assert.equal(updater.state.settling, true);
  device.imu = BLOB_PIN.slice(0, 16);
  updater.refresh();
  const state = await until(state => state.image.imu !== 'writing');
  assert.equal(state.settling, false);
  assert.equal(state.advice, 'base');
});

test('a device on probation is asked again, a confirmed one is not', async () => {
  const { device, updater, until } = await connected({ image: 'probation', from: '0.1.0+12', to: '0.2.0+15' });
  assert.equal(updater.state.settling, true);
  device.image = 'confirmed';
  updater.refresh();
  assert.equal((await until(state => state.image.state === 'confirmed')).settling, false);
});

test('clearImage and choose keep a section notice from another task, while holdChannel clears a firmware notice', async () => {
  const { device, updater, until } = await withSettings();
  updater.saveSettings({ ...FLOWN_SHOWN, callsign: 'F-JXYZ' });
  await until(asking('set'));
  device.press();
  await until(state => state.notice?.key === 'saved' && state.notice?.during === 'set');

  updater.clearImage();
  assert.deepEqual(updater.state.notice, { key: 'saved', during: 'set' });

  await updater.choose(signedImage(NEWER, IMAGE_BYTES), 'skyblip-go-0.2.0+15.signed.bin');
  assert.deepEqual(updater.state.notice, { key: 'saved', during: 'set' });

  await updater.choose(new Uint8Array([1, 2, 3]), 'bad.bin');
  assert.equal(updater.state.notice.key, 'not_image');
  await updater.holdChannel({ channel: 'development', at: 1 });
  assert.equal(updater.state.notice, null);
});

test('a base image needing the full one keeps the section notice of a save across upgrade to full', async () => {
  const { device, updater, until } = await withSettings({ imu: 'missing' });
  updater.saveSettings({ ...FLOWN_SHOWN, callsign: 'F-JXYZ' });
  await until(asking('set'));
  device.press();
  await until(state => state.notice?.key === 'saved' && state.notice?.during === 'set');

  updater.clearImage();
  assert.deepEqual(updater.state.notice, { key: 'saved', during: 'set' });

  await updater.choose(signedImage(NEWER, IMAGE_BYTES, { imu: BASE }), 'skyblip-go-0.2.0+15.signed.bin');
  assert.deepEqual(updater.state.notice, { key: 'needs_full' });

  updater.clearImage();
  assert.deepEqual(updater.state.notice, { key: 'saved', during: 'set' });

  await updater.choose(signedImage(NEWER, IMAGE_BYTES, { imu: FULL }), 'skyblip-go-0.2.0+15.full.signed.bin');
  assert.deepEqual(updater.state.notice, { key: 'saved', during: 'set' });
});

