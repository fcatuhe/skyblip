import test from 'node:test';
import assert from 'node:assert/strict';

import { FakeSkyblip, signedImage } from './fake_skyblip.mjs';
import { ActivationWitness } from '#skyblip/device_journal';
import { Fleet } from '#skyblip/fleet';

function airwaves(...fakes) {
  const devices = new Map(fakes.map(fake => [fake, fake.device()]));
  const radio = {
    requestDevice: async ({ filters }) => {
      const fake = fakes.find(each => filters.some(({ name, services }) => (name && each.name === name) || services));
      if (!fake) throw Object.assign(new Error('User cancelled the requestDevice() chooser.'), { name: 'NotFoundError' });
      return devices.get(fake);
    },
    getDevices: null,
  };
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio }, configurable: true, writable: true });
  return radio;
}

function recorder() {
  const entries = [];
  return { entries, record: (name, properties, { device } = {}) => entries.push({ name, device, ...properties }), named: name => entries.filter(entry => entry.name === name) };
}

const settled = (fleet, predicate) => new Promise(resolve => {
  if (predicate(fleet)) return resolve(fleet);
  const stop = fleet.listen(() => {
    if (predicate(fleet)) {
      stop();
      resolve(fleet);
    }
  });
});

test('an upload the unit refused once it landed is told with what it found in slot 1 and both keys', async () => {
  const fake = new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 });
  airwaves(fake);
  const journal = recorder();
  const fleet = new Fleet({ journal });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.state.running);
  await unit.updater.choose(signedImage({ major: 0, minor: 2, revision: 0, build: 15 }, 6000), 'skyblip-go-0.2.0+15.signed.bin');
  fake.refuseInstall = 'wrong_key';
  unit.updater.install();
  await settled(fleet, () => unit.state.phase === 'confirming');
  fake.press();
  await settled(fleet, () => journal.named('device.upload_refused').length);
  unit.disconnect();

  const [started] = journal.named('device.task_started');
  assert.equal(started.key, 'B2B2B2B2');
  assert.match(started.sha, /^[0-9a-f]{16}$/);
  assert.equal(journal.named('device.read')[0].key, 'B2B2B2B2');
  const [refused] = journal.named('device.upload_refused');
  assert.deepEqual(
    { reason: refused.reason, version: refused.version, check: refused.check, staged_key: refused.staged_key, key: refused.key, unit_key: refused.unit_key },
    { reason: 'wrong_key', version: '0.2.0+15', check: 'matched', staged_key: 'B2B2B2B2', key: 'B2B2B2B2', unit_key: 'B2B2B2B2' },
  );
});

test('a capture is told with the profile the page asked for', async () => {
  airwaves(new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 }));
  const journal = recorder();
  const fleet = new Fleet({ journal });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.state.capture);
  unit.updater.orderCapture('power_run');
  await settled(fleet, () => journal.named('device.task_started').length);
  unit.disconnect();

  assert.deepEqual(journal.named('device.task_started').map(({ task, profile }) => ({ task, profile })), [{ task: 'capture', profile: 'power_run' }]);
});

test('a connection is told once, with what the device runs and holds', async () => {
  airwaves(new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300, settings: 'prior', variant: 'plus' }));
  const journal = recorder();
  const fleet = new Fleet({ journal });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.state.running && journal.named('device.read').length);
  unit.disconnect();
  await settled(fleet, () => journal.named('device.disconnected').length);

  const [connected] = journal.named('device.connected');
  assert.equal(connected.device, 'go-00012a');
  assert.equal(connected.returned, false);
  assert.equal(typeof connected.connect_ms, 'number');
  const [read] = journal.named('device.read');
  assert.deepEqual(
    { product: read.product, running: read.running, image: read.image, track: read.track, imu: read.imu, settings: read.settings, activated: read.activated, flight: read.flight },
    { product: 'go', running: '0.1.0+12', image: 'confirmed', track: 'release', imu: 'held', settings: 'prior', activated: true, flight: 'ground' },
  );
  assert.deepEqual(
    { variant: read.variant, version: read.version, release: read.release, device_id: read.device_id, bluetooth_tag: read.bluetooth_tag },
    { variant: 'plus', version: '0.1.0+12', release: true, device_id: '8f3a1c2e9b7d4f60', bluetooth_tag: 0x5afe },
  );
  const [disconnected] = journal.named('device.disconnected');
  assert.equal(disconnected.expected, true);
  assert.equal(journal.named('device.read').length, 1);
});

test('a link that drops on its own is unexpected, and the next one says why the unit saw it drop', async () => {
  const fake = new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 });
  airwaves(fake);
  const journal = recorder();
  const fleet = new Fleet({ journal });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.state.dump);
  assert.deepEqual(journal.named('device.drop_reported'), []);
  fake.drop(0x08);
  await settled(fleet, () => journal.named('device.disconnected').length);
  assert.equal(journal.named('device.disconnected')[0].expected, false);

  await fleet.connect('go-00012a');
  await settled(fleet, () => journal.named('device.drop_reported').length);
  unit.disconnect();

  assert.deepEqual(journal.named('device.drop_reported').map(({ reason, code }) => ({ reason, code })), [{ reason: 'timeout', code: 8 }]);
});

test('a connection names the keys the unit\'s bootloader verifies', async () => {
  airwaves(new FakeSkyblip({ name: 'skyBlip Go 00012A', bootloaderKeys: [0xa1, 0xb2] }));
  const journal = recorder();
  const fleet = new Fleet({ journal });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.state.running && journal.named('device.read').length);
  const [read] = journal.named('device.read');
  assert.equal(read.track, 'release');
  assert.equal(read.bootloader_keys, 'A1A1A1A1 B2B2B2B2');
  unit.disconnect();
});

test('a connection names the bytes the unit\'s panel answered', async () => {
  const panel = '00112233445566778899aabbccddeeff0102030405';
  airwaves(new FakeSkyblip({ name: 'skyBlip Go 00012A', panel }));
  const journal = recorder();
  const fleet = new Fleet({ journal });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.state.running && journal.named('device.read').length);
  assert.equal(journal.named('device.read')[0].panel, panel);
  unit.disconnect();
});

test('a connection reads which Go a Bravo is paired with, after what it runs, and once while it holds', async () => {
  airwaves(new FakeSkyblip({ name: 'skyBlip Bravo 3F2A', product: 'bravo', address: null, bluetoothTag: 0x3f2a, pairedTag: 0x5afe }));
  const journal = recorder();
  const fleet = new Fleet({ journal });
  const unit = await fleet.connectNew();
  await settled(fleet, () => journal.named('device.pairing_read').length);
  const before = unit.state.settings;
  unit.updater.readSettings();
  await settled(fleet, () => unit.state.settings !== before);
  unit.disconnect();

  const names = journal.entries.map(entry => entry.name);
  assert.ok(names.indexOf('device.read') < names.indexOf('device.pairing_read'));
  assert.deepEqual(
    journal.named('device.pairing_read').map(({ device, product, device_id, paired, paired_tag }) => ({ device, product, device_id, paired, paired_tag })),
    [{ device: 'bravo-3f2a', product: 'bravo', device_id: '8f3a1c2e9b7d4f60', paired: true, paired_tag: 0x5afe }],
  );
});

test('a Go paired in the app is told as a pairing task, then read again with the Bravo it holds', async () => {
  const fake = new FakeSkyblip({ name: 'skyBlip Go 00012A' });
  airwaves(fake);
  const journal = recorder();
  const fleet = new Fleet({ journal });
  const unit = await fleet.connectNew();
  await settled(fleet, () => journal.named('device.pairing_read').length);
  unit.updater.pair(0x3f2a);
  await settled(fleet, () => unit.state.phase === 'confirming');
  fake.press();
  await settled(fleet, () => journal.named('device.pairing_read').length === 2);
  unit.disconnect();

  assert.deepEqual(journal.named('device.pairing_read').map(({ paired, paired_tag }) => ({ paired, paired_tag })), [{ paired: false, paired_tag: null }, { paired: true, paired_tag: 0x3f2a }]);
  assert.deepEqual(journal.named('device.task_started').map(({ task }) => task), ['pair']);
  assert.deepEqual(journal.named('device.task_ended').map(({ task, outcome, confirmed }) => ({ task, outcome, confirmed })), [{ task: 'pair', outcome: 'paired', confirmed: true }]);
});

test('a chooser closed with no pick is told, with the browser\'s words for why and how long it stayed open', async () => {
  airwaves();
  const journal = recorder();
  const fleet = new Fleet({ journal });
  assert.equal(await fleet.connectNew(), null);
  const [closed] = journal.entries;
  assert.equal(journal.entries.length, 1);
  assert.deepEqual(
    { name: closed.name, device: closed.device, filter: closed.filter, error: closed.error, detail: closed.detail },
    { name: 'bluetooth.chooser_closed', device: null, filter: 'new', error: 'NotFoundError', detail: 'User cancelled the requestDevice() chooser.' },
  );
  assert.equal(typeof closed.lasted_ms, 'number');
});

test('a chooser pick and a failed connect record the pick, stage, connect duration and browser error', async () => {
  const fake = new FakeSkyblip({ name: 'activate 4C9D skyBlip', address: null });
  const radio = airwaves(fake);
  const device = await radio.requestDevice({ filters: [{ name: 'activate 4C9D skyBlip' }] });
  device.gatt.connect = async () => {
    throw Object.assign(new Error('Connection Error: Connection attempt failed.'), { name: 'NetworkError' });
  };
  radio.requestDevice = async () => device;
  const journal = recorder();
  const fleet = new Fleet({ journal });
  const unit = await fleet.connectNew({ activation: true });
  assert.equal(unit.linked, false);

  const [picked] = journal.named('bluetooth.chooser_picked');
  assert.equal(picked.device, 'activate-go-4c9d');
  assert.equal(picked.filter, 'activation');
  assert.equal(picked.known, true);
  assert.equal(typeof picked.lasted_ms, 'number');

  const [noticed] = journal.named('device.noticed');
  assert.equal(noticed.key, 'unreachable');
  assert.equal(noticed.stage, 'gatt');
  assert.equal(noticed.detail, 'Connection Error: Connection attempt failed.');
  assert.equal(typeof noticed.connect_ms, 'number');
});

test('an install is told from the question to the unit back on the new version', async () => {
  const fake = new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 });
  airwaves(fake);
  const journal = recorder();
  const fleet = new Fleet({ journal, returnEveryMs: 0 });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.state.running);
  await unit.updater.choose(signedImage({ major: 0, minor: 2, revision: 0, build: 15 }, 6000), 'skyblip-go-0.2.0+15.signed.bin');
  unit.attempted = '0.2.0+15';
  unit.updater.install();
  await settled(fleet, () => unit.state.phase === 'confirming');
  fake.press();
  await settled(fleet, () => unit.state.phase === 'rebooting');
  fake.running = '0.2.0.15';
  await settled(fleet, () => journal.named('device.installed').length);
  unit.disconnect();

  assert.deepEqual(journal.named('device.task_started').map(({ task, version, upgrade }) => ({ task, version, upgrade })), [{ task: 'install', version: '0.2.0+15', upgrade: true }]);
  const [ended] = journal.named('device.task_ended');
  assert.equal(ended.outcome, 'granted');
  assert.equal(ended.confirmed, true);
  assert.equal(ended.sent_bytes, ended.total_bytes);
  const [restarted] = journal.named('device.disconnected');
  assert.deepEqual({ phase: restarted.phase, expected: restarted.expected }, { phase: 'installing', expected: true });
  assert.deepEqual(journal.named('device.connected').map(({ returned }) => returned), [false, true]);
  const [installed] = journal.named('device.installed');
  assert.deepEqual({ from: installed.from, to: installed.to, device_id: installed.device_id }, { from: '0.1.0+12', to: '0.2.0+15', device_id: '8f3a1c2e9b7d4f60' });
});

test('a refusal on the glass is told as the notice the pilot read and the task it ended', async () => {
  const fake = new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 });
  airwaves(fake);
  const journal = recorder();
  const fleet = new Fleet({ journal });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.state.running);
  await unit.updater.choose(signedImage({ major: 0, minor: 2, revision: 0, build: 15 }, 6000), 'skyblip-go-0.2.0+15.signed.bin');
  unit.updater.install();
  await settled(fleet, () => unit.state.phase === 'confirming');
  fake.refuse();
  await settled(fleet, () => journal.named('device.task_ended').length);
  unit.disconnect();

  const [noticed] = journal.named('device.noticed');
  assert.deepEqual({ key: noticed.key, task: noticed.task, phase: noticed.phase }, { key: 'cancelled', task: 'install', phase: 'ready' });
  const [ended] = journal.named('device.task_ended');
  assert.deepEqual({ task: ended.task, outcome: ended.outcome, confirmed: ended.confirmed }, { task: 'install', outcome: 'cancelled', confirmed: true });
});

test('a unit that reverted an install is told with its install report', async () => {
  const installReport = { check: 'matched', swap: 'test', request_error: 0, boots: 2, probation_boots: 1, proof: 'started', reset: 'watchdog' };
  airwaves(new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300, image: 'reverted', from: '0.1.0+12', to: '0.2.0+15', installReport }));
  const journal = recorder();
  const fleet = new Fleet({ journal });
  const unit = await fleet.connectNew();
  await settled(fleet, () => journal.named('device.install_reported').length);
  unit.disconnect();

  const [reported] = journal.named('device.install_reported');
  assert.deepEqual(
    { cause: reported.cause, image: reported.image, to: reported.to, report: reported.report, boots: reported.boots, probation_boots: reported.probation_boots, reset: reported.reset },
    { cause: 'probation_failed', image: 'reverted', to: '0.2.0+15', report: true, boots: 2, probation_boots: 1, reset: 'watchdog' },
  );
});

test('an activation is told step by step, with what refused it', () => {
  let now = 0;
  const witness = new ActivationWitness({ now: () => now });
  assert.deepEqual(witness.witness({ phase: 'connecting', notice: null }), [['activation.stepped', { phase: 'connecting', previous: undefined, lasted_ms: null }]]);
  now = 1200;
  assert.deepEqual(witness.witness({ phase: 'ready', notice: null }), [['activation.stepped', { phase: 'ready', previous: 'connecting', lasted_ms: 1200 }]]);
  assert.deepEqual(witness.witness({ phase: 'ready', notice: { key: 'server_daily_cap' } }), [['activation.noticed', { key: 'server_daily_cap', detail: undefined, phase: 'ready' }]]);
  assert.deepEqual(witness.witness({ phase: 'ready', notice: { key: 'server_daily_cap' } }), []);
});

test('a read names the beta by its build, the bootloader, and the channel the unit holds', async () => {
  airwaves(new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300, running: '0.8.3.3246', bootloaderKeys: ['212602F2', '88A4BEF5'], channel: { held: 'beta', at: 20 } }));
  const journal = recorder();
  const storage = { items: new Map([['skyblip.betas.v1', '["0.8.3+3246"]']]), getItem(key) { return this.items.get(key) ?? null; }, setItem(key, value) { this.items.set(key, value); } };
  const fleet = new Fleet({ journal, storage });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.state.running && journal.named('device.read').length);
  unit.disconnect();

  const [read] = journal.named('device.read');
  assert.deepEqual([read.track, read.bootloader, read.channel, read.channel_from], ['beta', 'development', 'beta', 'unit']);
});

test('a USB connection records transport usb on connected and disconnected under the reconciled slug', async () => {
  const fake = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, bufSize: 2475 });
  const port = fake.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [port],
    getPorts: async () => [...serial.ports],
    requestPort: async () => port,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial }, configurable: true, writable: true });

  const journal = recorder();
  const fleet = new Fleet({ journal });
  const unit = await fleet.connectNewUsb();
  await settled(fleet, () => unit.state.running && journal.named('device.read').length);
  unit.disconnect();
  await settled(fleet, () => journal.named('device.disconnected').length);

  assert.equal(journal.named('usb.chooser_picked').length, 1);
  assert.equal(journal.named('device.connected')[0].device, 'go-00012a');
  assert.equal(journal.named('device.connected')[0].transport, 'usb');
  assert.equal(journal.named('device.disconnected')[0].transport, 'usb');
});
