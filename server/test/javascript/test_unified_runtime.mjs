import test from 'node:test';
import assert from 'node:assert/strict';

import { Attempts, isFinalOutcome, missingProofOf, sanitizedAttempt, updateOutcomeOf } from '#skyblip/attempts';
import { channelOf, hasFixedChannel } from '#skyblip/channel';
import { ForgottenDevices } from '#skyblip/forgotten';
import { FrameError, WRITTEN_ONLY, encodeFrame, printable } from '#skyblip/link';
import { LINK_REGISTRY } from '#skyblip/link_registry';
import { readImage } from '#skyblip/image';
import {
  assignedSlug,
  canonicalSlug,
  installedNames,
  isDeviceSlug,
  isPendingSlug,
  isSkypostName,
  nameOf,
  namesOf,
  pendingSlug,
  productOfSlug,
  slugOf,
  tagOfSlug,
} from '#skyblip/names';
import { SKYPOST_SETTING_KEYS, askedOf, cachedSettings, stationChanges, stationSettingsOf } from '#skyblip/settings';
import { stationStatusOf } from '#skyblip/station_status';
import { lineOf } from '#skyblip/terminal';
import { Updater, capabilitiesOf } from '#skyblip/update';
import { signedImage } from './fake_image.mjs';
import { FakeSkyblip } from './fake_skyblip.mjs';

function storage() {
  const data = new Map();
  return {
    getItem: key => data.get(key) ?? null,
    setItem: (key, value) => data.set(key, String(value)),
    removeItem: key => data.delete(key),
  };
}

test('names module separates Go, Bravo, and skyPost slugs, keeps activate-xxxx as Go alias, and avoids cross-product collisions', () => {
  assert.equal(canonicalSlug('activate-3f2a'), 'activate-go-3f2a');
  assert.equal(canonicalSlug('activate-go-3f2a'), 'activate-go-3f2a');
  assert.equal(canonicalSlug('activate-post-3f2a'), 'activate-post-3f2a');
  assert.equal(canonicalSlug('post-000020'), 'post-000020');
  assert.equal(isPendingSlug('activate-3f2a'), true);
  assert.equal(isPendingSlug('activate-post-3f2a'), true);
  assert.equal(isPendingSlug('post-000020'), false);
  assert.equal(isDeviceSlug('post-000020'), true);
  assert.equal(isDeviceSlug('usb-1'), false);
  assert.equal(productOfSlug('activate-3f2a'), 'go');
  assert.equal(productOfSlug('activate-post-3f2a'), 'skypost');
  assert.equal(productOfSlug('post-000020'), 'skypost');
  assert.equal(tagOfSlug('activate-post-3f2a'), 0x3f2a);
  assert.equal(tagOfSlug('post-000020'), null);
  assert.equal(assignedSlug('skypost', '000020'), 'post-000020');
  assert.equal(pendingSlug('skypost', 0x3f2a), 'activate-post-3f2a');
  assert.equal(pendingSlug('go', 0x3f2a), 'activate-go-3f2a');
  assert.equal(slugOf('skyPost Deck 000020'), 'post-000020');
  assert.equal(slugOf('activate 3F2A skyPost'), 'activate-post-3f2a');
  assert.equal(slugOf('activate 3F2A skyBlip'), 'activate-go-3f2a');
  assert.deepEqual(namesOf('activate-post-3f2a'), ['activate 3F2A skyPost']);
  assert.equal(nameOf('post-000020'), 'skyPost Deck 000020');
  assert.deepEqual(installedNames('skypost', 0x0a44), { names: ['activate 0A44 skyPost'], namePrefixes: ['skyPost'] });
  assert.equal(isSkypostName('skyPost Deck 000020'), true);
  assert.equal(isSkypostName('activate 0A44 skyPost'), true);
  assert.equal(isSkypostName('skyBlip Go 00012A'), false);
});

test('write-only wifi_passphrase is redacted in printable, FrameError, terminal lineOf, askedOf, and cachedSettings', () => {
  const secret = 'correct-horse-battery-staple';
  const frame = { command: 'set', wifi_ssid: 'Airfield WiFi', wifi_passphrase: secret };
  assert.equal(printable(frame).includes(secret), false);
  assert.equal(printable(frame).includes(WRITTEN_ONLY), true);
  assert.equal(lineOf({ endpoint: 'config', direction: 'tx', frame }).text.includes(secret), false);
  assert.equal(lineOf({ endpoint: 'config', direction: 'tx', bytes: encodeFrame(frame) }).text.includes(secret), false);
  assert.throws(
    () => encodeFrame({ command: 'set', wifi_passphrase: 12345 }),
    error => error instanceof FrameError && !error.message.includes('12345') && error.message.includes(WRITTEN_ONLY),
  );
  assert.deepEqual(askedOf(frame), { command: 'set', wifi_ssid: 'Airfield WiFi', wifi_passphrase: true });
  assert.deepEqual(askedOf({ command: 'set', wifi_passphrase: '' }), { command: 'set', wifi_passphrase: false });
  assert.deepEqual(cachedSettings('skypost', { wifi_ssid: 'Airfield WiFi', wifi_passphrase: secret, station_name: 'LFXX' }), {
    wifi_ssid: 'Airfield WiFi',
    station_name: 'LFXX',
  });
  assert.deepEqual(stationChanges({ wifi_ssid: 'Old' }, { wifi_ssid: 'Old', wifi_passphrase: '' }), {});
  assert.deepEqual(stationChanges({ wifi_ssid: 'Old' }, { wifi_ssid: 'Old', clear_wifi_passphrase: true }), { wifi_passphrase: '' });
  assert.deepEqual(stationSettingsOf({ wifi_ssid: 'Airfield WiFi', wifi_passphrase: secret, station_name: 'LFXX' }), {
    wifi_ssid: 'Airfield WiFi',
    station_name: 'LFXX',
  });
});

test('Attempts stores sanitized records and updateOutcomeOf distinguishes proving, rollback causes, superseded, and autonomous updates', () => {
  const shelf = storage();
  const attempts = new Attempts({ storage: shelf, now: () => 1000 });
  assert.equal(sanitizedAttempt({ kind: 'bogus', stage: 'asked' }), null);
  const first = attempts.begin({ deviceId: '0000AABBCCDD0A44', slug: 'post-000020', kind: 'update', expectedVersion: '0.9.0+4000', stage: 'writing', secret: 'drop-me' });
  assert.deepEqual(first, { deviceId: '0000aabbccdd0a44', slug: 'post-000020', kind: 'update', expectedVersion: '0.9.0+4000', stage: 'writing', startedAt: 1000 });
  const reloaded = new Attempts({ storage: shelf });
  assert.deepEqual(reloaded.of({ deviceId: '0000aabbccdd0a44' }), first);

  const identity = { product: 'skypost', deviceId: '0000aabbccdd0a44' };
  const proving = updateOutcomeOf(first, { identity, image: { state: 'probation' }, running: '0.9.0+4000', installReport: { proof: 'started' } });
  assert.equal(proving.key, 'proving');
  assert.equal(proving.by, 'you');
  assert.equal(proving.missing, 'gnss');
  assert.equal(isFinalOutcome(proving), false);

  const rolledBack = updateOutcomeOf(first, { identity, image: { state: 'reverted', to: '0.9.0+4000' }, running: '0.8.5+3900', installReport: { proof: 'started' } });
  assert.equal(rolledBack.key, 'rolled_back');
  assert.equal(rolledBack.missing, 'gnss');
  assert.equal(isFinalOutcome(rolledBack), true);

  const superseded = updateOutcomeOf(first, { identity, image: { state: 'confirmed' }, running: '0.9.1+4100' });
  assert.equal(superseded.key, 'superseded');
  assert.equal(superseded.by, 'device');

  const autonomous = updateOutcomeOf(null, { identity, image: { state: 'confirmed' }, running: '0.8.5+3900', stationStatus: { updateStage: 'downloading' } });
  assert.equal(autonomous.key, 'updating');
  assert.equal(autonomous.stage, 'downloading');

  assert.equal(missingProofOf('skypost', { proof: 'gnss_heard' }), 'network');
  assert.equal(missingProofOf('go', { proof: 'gnss_heard' }), 'hub');
});

test('ForgottenDevices persists suppressed deviceId and slug entries across reloads', () => {
  const shelf = storage();
  const forgotten = new ForgottenDevices({ storage: shelf });
  forgotten.add({ deviceId: '0000aabbccdd0a44', slug: 'post-000020' });
  assert.equal(forgotten.has({ deviceId: '0000aabbccdd0a44', slug: 'activate-post-0a44' }), true);
  assert.equal(forgotten.has({ slug: 'post-000020' }), true);

  const reloaded = new ForgottenDevices({ storage: shelf });
  assert.equal(reloaded.has({ deviceId: '0000aabbccdd0a44' }), true);
  reloaded.remove({ deviceId: '0000aabbccdd0a44' });
  assert.equal(reloaded.has({ slug: 'post-000020' }), false);
});

test('channelOf keeps skyPost on its fixed track regardless of browser record preference', () => {
  const state = { identity: { product: 'skypost', release: false }, running: '0.9.0+4000' };
  assert.equal(hasFixedChannel(state), true);
  assert.deepEqual(channelOf(state, { channel: 'release', chosenAt: 100, pending: true }), { channel: 'development', from: 'track' });
});

test('stationStatusOf maps station_status wire fields to camelCase', () => {
  const parsed = stationStatusOf({ command: 'station_status', relay: 'no_pps', update_stage: 'up_to_date', aircraft_count: 3, wifi_join_error: 'bad_passphrase' });
  assert.equal(parsed.relay, 'no_pps');
  assert.equal(parsed.updateStage, 'up_to_date');
  assert.equal(parsed.aircraftCount, 3);
  assert.equal(parsed.wifiJoinError, 'bad_passphrase');
});

test('Updater gates learning by capabilities on old skyPost without SMP, handles station_status, tracks passphraseSaved, and ignores late replies after close', async () => {
  const station = new FakeSkyblip({
    name: 'skyPost Deck 000020',
    product: 'skypost',
    variant: 'deck',
    address: 0x000020,
    bluetoothTag: 0x0a44,
    usbLink: true,
    bufSize: 2475,
    stored: { wifi_ssid: 'Airfield', station_name: 'LFXX' },
  });
  const asked = [];
  const origAnswer = station.answer.bind(station);
  station.answer = (frame, transport) => {
    asked.push(frame.command);
    if (frame.command === 'identity') {
      return station.reply({
        command: 'identity',
        product: 'skypost',
        variant: 'deck',
        version: '0.9.0+4000',
        release: false,
        device_id: station.deviceId,
        bluetooth_tag: 0x0a44,
        usb_link: true,
        capabilities: 1 << 0,
      }, { transport });
    }
    if (frame.command === 'station_status') {
      return station.reply({ command: 'station_status', relay: 'no_aircraft', update_stage: 'up_to_date', aircraft_count: 0 }, { transport });
    }
    if (frame.command === 'defaults' || frame.command === 'install_report') {
      return station.acknowledge(false, 'unknown_command', transport);
    }
    if (frame.command === 'set') {
      Object.assign(station.stored, { wifi_ssid: frame.wifi_ssid ?? station.stored.wifi_ssid });
      return station.acknowledge(true, undefined, transport);
    }
    if (frame.command === 'get') {
      return station.reply({ command: 'config', address: 0x000020, wifi_ssid: station.stored.wifi_ssid, station_name: station.stored.station_name }, { transport });
    }
    return origAnswer(frame, transport);
  };

  const port = station.usbPort();
  const serial = Object.assign(new EventTarget(), { ports: [port], getPorts: async () => [port], requestPort: async () => port });
  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const { usbHandleFor } = await import('#skyblip/usb_link');
  const states = [];
  const updater = new Updater({ device: usbHandleFor(port), onChange: state => states.push(state), answerWithinMs: 100 });
  await updater.connect();

  assert.equal(updater.state.learned, true);
  assert.equal(updater.state.identity.product, 'skypost');
  assert.deepEqual(updater.state.identity.capabilities, ['station_status']);
  assert.equal(updater.state.stationStatus.relay, 'no_aircraft');
  assert.equal(asked.includes('browser_challenge'), false);
  assert.equal(asked.includes('protocols'), false);
  assert.equal(asked.includes('diagnostics'), false);
  assert.equal(asked.includes('station_status'), true);
  assert.deepEqual(['station_status', 'diagnostics', 'browsers'].map(capability => updater.can(capability)), [true, false, false]);

  const reads = asked.filter(command => command === 'station_status').length;
  await updater.readStationStatus();
  assert.equal(asked.filter(command => command === 'station_status').length, reads + 1);

  await updater.saveSettings({ wifi_ssid: 'Airfield 2', wifi_passphrase: 'super-secret' });
  await new Promise(resolve => setTimeout(resolve, 20));
  assert.equal(updater.state.passphraseSaved, true);
  assert.equal(updater.state.asked.wifi_passphrase, true);

  await updater.disconnect();
  assert.equal(updater.state.phase, 'offline');
  assert.equal(updater.state.stationStatus, null);
  assert.equal(updater.state.passphraseSaved, null);
  assert.deepEqual(capabilitiesOf((1 << 0) | (1 << 3)), ['station_status', 'browsers']);
});

test('Updater connects to skyPost without SMP, receives pushed station_status, and attests activated skyPost but not keyless Bravo', async () => {
  const attested = [];
  const server = {
    challenge: async () => {
      attested.push('challenge');
      throw new Error('stop');
    },
    attest: async () => {
      attested.push('attest');
    },
  };
  const station = new FakeSkyblip({
    name: 'skyPost Deck 000020',
    product: 'skypost',
    variant: 'deck',
    address: 0x000020,
    bluetoothTag: 0x0a44,
    smp: false,
    stored: { wifi_ssid: 'Airfield', station_name: 'LFXX' },
  });
  const origAnswer = station.answer.bind(station);
  station.answer = (frame, transport) => {
    if (frame.command === 'identity') {
      return station.reply({
        command: 'identity',
        product: 'skypost',
        variant: 'deck',
        version: '0.9.0+4000',
        release: false,
        device_id: station.deviceId,
        bluetooth_tag: 0x0a44,
        usb_link: true,
        capabilities: 1 << 0,
      }, { transport });
    }
    if (frame.command === 'station_status') {
      return station.reply({ command: 'station_status', relay: 'no_pps', update_stage: 'up_to_date', aircraft_count: 0 }, { transport });
    }
    if (frame.command === 'get') {
      return station.reply({ command: 'config', address: 0x000020, wifi_ssid: 'Airfield', station_name: 'LFXX' }, { transport });
    }
    if (frame.command === 'defaults' || frame.command === 'install_report') {
      return station.acknowledge(false, 'unknown_command', transport);
    }
    return origAnswer(frame, transport);
  };
  station.install();
  const updater = new Updater({ onChange: () => {}, attestations: server, answerWithinMs: 100 });
  await updater.connect();
  await new Promise(resolve => setTimeout(resolve, 20));
  assert.equal(updater.state.phase, 'ready');
  assert.equal(updater.state.updatable, false);
  assert.equal(updater.state.running, '0.9.0+4000');
  assert.equal(updater.state.stationStatus.relay, 'no_pps');
  assert.equal(attested.length, 1);

  station.push({ command: 'station_status', relay: 'no_aircraft', update_stage: 'up_to_date', aircraft_count: 2 });
  await new Promise(resolve => setTimeout(resolve, 10));
  assert.equal(updater.state.stationStatus.relay, 'no_aircraft');
  assert.equal(updater.state.stationStatus.aircraftCount, 2);
  await updater.disconnect();

  const bravo = new FakeSkyblip({ name: 'skyBlip Bravo 3F2A', product: 'bravo', address: 0x123456, bluetoothTag: 0x3f2a });
  bravo.install();
  const bravoUpdater = new Updater({ onChange: () => {}, attestations: server, answerWithinMs: 100 });
  await bravoUpdater.connect();
  await new Promise(resolve => setTimeout(resolve, 20));
  assert.equal(attested.length, 1);
  await bravoUpdater.disconnect();
});

test('SKYPOST_SETTING_KEYS derives every readable skypost key from the link registry and stationChanges sends only diffs', () => {
  const configKeys = LINK_REGISTRY.frames.find(frame => frame.command === 'config').keys;
  const expected = configKeys.filter(key => key.product === 'skypost' && !key.write_only).map(key => key.name);
  assert.deepEqual(SKYPOST_SETTING_KEYS, expected);
  assert.ok(!SKYPOST_SETTING_KEYS.includes('wifi_passphrase'));

  const stored = stationSettingsOf({ command: 'config', station_name: 'LFBD', wifi_ssid: 'Club', relay_mode: 'normal', feed_source: 'ogn' });
  assert.deepEqual(
    stationChanges(stored, { station_name: 'LFBD', wifi_ssid: 'Club', wifi_passphrase: '', relay_mode: 'wide', feed_source: 'ogn' }),
    { relay_mode: 'wide' },
  );
  assert.deepEqual(
    stationChanges(stored, { station_name: 'LFBD', wifi_ssid: 'Hangar', wifi_passphrase: 'secret123', relay_mode: 'normal', feed_source: 'both' }),
    { wifi_ssid: 'Hangar', wifi_passphrase: 'secret123', feed_source: 'both' },
  );
});

test('Updater validates skyPost product image class before sending dfu and uploads multi-packet firmware over USB and BLE', async () => {
  const skypostImage = signedImage({ major: 0, minor: 9, revision: 0, build: 4100 }, 6000, { product: 'skypost' });
  const goImage = signedImage({ major: 0, minor: 9, revision: 0, build: 4100 }, 512, { product: 'go' });
  const unknownImage = signedImage({ major: 0, minor: 9, revision: 0, build: 4100 }, 512, { product: 'other' });
  const unmarkedImage = signedImage({ major: 0, minor: 9, revision: 0, build: 4100 }, 512, { product: null });
  assert.equal(readImage(skypostImage).product, 'skypost');
  assert.equal(readImage(goImage).product, 'go');
  assert.equal(readImage(unknownImage).product, 'unknown');
  assert.equal(readImage(unmarkedImage).product, null);

  const station = new FakeSkyblip({
    name: 'skyPost Deck 000020',
    product: 'skypost',
    variant: 'deck',
    address: 0x000020,
    bluetoothTag: 0x0a44,
    usbLink: true,
    bufSize: 2475,
    running: '0.8.5.3950',
    stored: { wifi_ssid: 'Airfield', station_name: 'LFXX' },
  });
  const port = station.usbPort();
  const serial = Object.assign(new EventTarget(), { ports: [port], getPorts: async () => [port], requestPort: async () => port });
  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const { usbHandleFor } = await import('#skyblip/usb_link');
  const watchers = [];
  const updater = new Updater({
    device: usbHandleFor(port),
    answerWithinMs: 100,
    onChange: state => {
      for (const watcher of watchers.splice(0)) {
        if (watcher.until(state)) watcher.resolve(state);
        else watchers.push(watcher);
      }
    },
  });
  const until = predicate => new Promise(resolve => (predicate(updater.state) ? resolve(updater.state) : watchers.push({ until: predicate, resolve })));
  await updater.connect();
  await until(state => state.learned);

  for (const [image, expected] of [[goImage, 'wrong_product'], [unknownImage, 'wrong_product'], [unmarkedImage, 'unmarked_image']]) {
    await updater.choose(image, 'bad.signed.bin');
    await updater.install();
    assert.equal(updater.state.notice?.key, expected);
  }
  assert.equal(station.commands.includes('dfu'), false);

  await updater.choose(skypostImage, 'skypost-0.9.0.signed.bin');
  await updater.install();
  await until(state => state.phase === 'confirming');
  station.press();
  const installing = await until(state => ['installing', 'rebooting'].includes(state.phase));
  assert.ok(['installing', 'rebooting'].includes(installing.phase));
  await updater.disconnect();
});

test('Updater ignores late close events from a replaced connection, disconnects if closed while opening, and guards post-await choose', async () => {
  const stationA = new FakeSkyblip({ name: 'skyPost Deck 00012A', product: 'skypost', variant: 'deck', address: 0x00012a, bluetoothTag: 0x012a, bufSize: 2475 });
  const stationB = new FakeSkyblip({ name: 'skyPost Deck 00012A', product: 'skypost', variant: 'deck', address: 0x00012a, bluetoothTag: 0x012a, bufSize: 2475 });
  let staleClose = null;
  const devA = stationA.device();
  const origAdd = devA.addEventListener.bind(devA);
  devA.addEventListener = (type, fn, opts) => {
    if (type === 'gattserverdisconnected') staleClose = fn;
    return origAdd(type, fn, opts);
  };
  const origDisconnect = devA.gatt.disconnect.bind(devA.gatt);
  devA.gatt.disconnect = () => {
    stationA.ble.connected = false;
  };
  const devB = stationB.device();
  const queue = [devA, devB];
  Object.defineProperty(globalThis, 'navigator', {
    value: { bluetooth: { requestDevice: async () => queue.shift(), getDevices: async () => [] } },
    configurable: true,
    writable: true,
  });

  const updater = new Updater({ onChange: () => {}, answerWithinMs: 100 });
  await updater.connect();
  assert.equal(updater.state.phase, 'ready');
  await updater.disconnect();

  const second = new Updater({ device: devB, onChange: () => {}, answerWithinMs: 100 });
  await second.connect();
  assert.equal(second.state.phase, 'ready');
  staleClose?.();
  assert.equal(second.state.phase, 'ready');

  const skypostImage = signedImage({ major: 0, minor: 9, revision: 0, build: 4100 }, 2048, { product: 'skypost' });
  const origDigest = crypto.subtle.digest.bind(crypto.subtle);
  let releaseHash;
  let hashStarted;
  const hashGate = new Promise(resolve => (hashStarted = resolve));
  crypto.subtle.digest = (algo, data) => {
    hashStarted();
    return new Promise(resolve => {
      releaseHash = () => resolve(origDigest(algo, data));
    });
  };
  try {
    const choosing = second.choose(skypostImage, 'skypost-0.9.0.signed.bin');
    await hashGate;
    second.clearImage();
    releaseHash();
    await choosing;
    assert.equal(second.state.file, null);
  } finally {
    crypto.subtle.digest = origDigest;
    await second.disconnect();
  }

  const slowStation = new FakeSkyblip({ name: 'skyPost Deck 0002BB', product: 'skypost', variant: 'deck', address: 0x0002bb, bluetoothTag: 0x02bb, bufSize: 2475 });
  const slowDev = slowStation.device();
  let releaseConnect;
  let connectStarted;
  const gate = new Promise(resolve => (connectStarted = resolve));
  const realConnect = slowDev.gatt.connect.bind(slowDev.gatt);
  slowDev.gatt.connect = () => {
    connectStarted();
    return new Promise(resolve => {
      releaseConnect = () => resolve(realConnect());
    });
  };
  const third = new Updater({ device: slowDev, onChange: () => {}, answerWithinMs: 100 });
  const pending = third.connect();
  await gate;
  third.disconnect();
  releaseConnect();
  await pending;
  assert.equal(third.state.phase, 'offline');
  assert.equal(slowDev.gatt.connected, false);
  origDisconnect();
});
