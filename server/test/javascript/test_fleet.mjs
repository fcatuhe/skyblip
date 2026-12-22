import test from 'node:test';
import assert from 'node:assert/strict';

import { FakeSkyblip, signedImage } from './fake_skyblip.mjs';
import { Fleet, namesOf, slugOf } from '#skyblip/fleet';
import { take } from '../../app/javascript/controllers/briefing/shelf.js';

function storage() {
  const items = new Map();
  return { getItem: key => items.get(key) ?? null, setItem: (key, value) => items.set(key, value), items };
}

function airwaves(...fakes) {
  const devices = new Map(fakes.map(fake => [fake, fake.device()]));
  const asked = [];
  const matches = (fake, filters) => filters.some(({ name, namePrefix, services }) =>
    (name && fake.name === name) || (namePrefix && fake.name.startsWith(namePrefix)) || (services && fake.name.startsWith('skyBlip')));
  const radio = {
    asked,
    picks: [],
    requestDevice: async ({ filters }) => {
      asked.push(filters);
      const fake = radio.picks.shift() ?? fakes.find(each => matches(each, filters));
      if (!fake || !matches(fake, filters)) throw Object.assign(new Error('User cancelled the requestDevice() chooser.'), { name: 'NotFoundError' });
      return devices.get(fake);
    },
    getDevices: null,
    deviceOf: fake => devices.get(fake),
  };
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio }, configurable: true, writable: true });
  return radio;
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

test('a device is named by its product and its address, and a Go+ is the same unit as a Go', () => {
  assert.equal(slugOf('skyBlip Go 00012A'), 'go-00012a');
  assert.equal(slugOf('skyBlip Go+ 00012A'), 'go-00012a');
  assert.equal(slugOf('skyBlip Bravo 3F2A'), 'bravo-3f2a');
  assert.equal(slugOf('activate 3F2A skyBlip'), 'activate-3f2a');
  assert.equal(slugOf('SoftRF-1A2B3C'), null);
  assert.deepEqual(namesOf('go-00012a'), ['skyBlip Go 00012A', 'skyBlip Go+ 00012A']);
  assert.deepEqual(namesOf('bravo-3f2a'), ['skyBlip Bravo 3F2A']);
});

test('a connected device is remembered by this browser, and listed again after a reload', async () => {
  const shelf = storage();
  airwaves(new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300, stored: { aircraft_type: 3, callsign: 'F-JXYZ' } }));
  const fleet = new Fleet({ storage: shelf });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.state.running && unit.state.settings);
  unit.disconnect();

  const reloaded = new Fleet({ storage: shelf });
  const [again] = reloaded.remembered;
  assert.equal(again.slug, 'go-00012a');
  assert.equal(again.linked, false);
  assert.equal(again.record.settings.callsign, 'F-JXYZ');
  assert.equal(again.record.settings.aircraft_type, 3);
  assert.equal(again.record.running, '0.1.0+12');
  assert.equal(again.record.track, 'release');
  assert.ok(again.record.seen);
});

test('a Go that keeps several aircraft is remembered with how many it stores, beside the one in use', async () => {
  const shelf = storage();
  const aircraft = [{ aircraft_type: 1, callsign: 'D-EFLY', aircraft_address: 0, flarm_id: 0 }, { aircraft_type: 4, callsign: 'F-CABC', aircraft_address: 0, flarm_id: 0 }];
  airwaves(new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300, aircraft, inUse: 1 }));
  const fleet = new Fleet({ storage: shelf });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.state.running && unit.state.aircraft);
  unit.disconnect();

  const [again] = new Fleet({ storage: shelf }).remembered;
  assert.equal(again.record.aircraftCount, 2);
  assert.equal(again.record.settings.callsign, 'F-CABC');
});

test('an image taken from a release is remembered as one, beside its version', async () => {
  const shelf = storage();
  airwaves(new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 }));
  const fleet = new Fleet({ storage: shelf });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.state.running && unit.state.settings);
  const option = { value: '/releases/v0.2.0/skyblip-go-0.2.0.signed.bin', dataset: { track: 'release' } };
  await take(unit, option, async () => signedImage({ major: 0, minor: 2, revision: 0, build: 15 }, 6000));
  await settled(fleet, () => unit.state.upgrade === true);
  unit.disconnect();

  const [again] = new Fleet({ storage: shelf }).remembered;
  assert.equal(again.record.newest, '0.2.0+15');
  assert.equal(again.record.newestRelease, true);
});

test('a Go and a Bravo stay connected side by side', async () => {
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 });
  const bravo = new FakeSkyblip({ name: 'skyBlip Bravo 3F2A', bufSize: 300, product: 'bravo', address: null });
  const radio = airwaves(go, bravo);
  const fleet = new Fleet({ storage: storage() });
  radio.picks.push(go);
  await fleet.connectNew();
  radio.picks.push(bravo);
  await fleet.connectNew();
  await settled(fleet, () => fleet.units.every(unit => unit.state?.running));
  assert.deepEqual(fleet.units.map(unit => [unit.slug, unit.linked, unit.product]), [
    ['go-00012a', true, 'go'],
    ['bravo-3f2a', true, 'bravo'],
  ]);
  assert.ok(go.connected && bravo.connected);
  fleet.units.forEach(unit => unit.disconnect());
});

test('the unit a device is paired with is remembered after a reload', async () => {
  const shelf = storage();
  airwaves(new FakeSkyblip({ name: 'skyBlip Bravo 3F2A', bufSize: 300, product: 'bravo', address: null, bluetoothTag: 0x3f2a, pairedTag: 0x1b2c }));
  const fleet = new Fleet({ storage: shelf });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.state.settings);
  assert.equal(unit.pairedTag, 0x1b2c);
  unit.disconnect();

  const [again] = new Fleet({ storage: shelf }).remembered;
  assert.equal(again.linked, false);
  assert.equal(again.pairedTag, 0x1b2c);
});

test('a device remembered from another visit is asked for by its name only', async () => {
  const shelf = storage();
  shelf.setItem('skyblip.devices.v1', JSON.stringify([{ slug: 'go-00012a', name: 'skyBlip Go 00012A' }]));
  const radio = airwaves(new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 }));
  const fleet = new Fleet({ storage: shelf });
  const unit = await fleet.connect('go-00012a');
  assert.deepEqual(radio.asked, [[{ name: 'skyBlip Go 00012A' }, { name: 'skyBlip Go+ 00012A' }]]);
  assert.equal(unit.linked, true);
  unit.disconnect();
});

test('a device connected once in this session connects again without the chooser', async () => {
  const radio = airwaves(new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 }));
  const fleet = new Fleet({ storage: storage() });
  const unit = await fleet.connectNew();
  unit.disconnect();
  await settled(fleet, () => !unit.linked);
  await fleet.connect('go-00012a');
  assert.equal(radio.asked.length, 1);
  assert.equal(unit.linked, true);
  unit.disconnect();
});

test('a device the browser lost track of is asked for again by its name, in the same tap', async () => {
  const radio = airwaves(new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 }));
  const fleet = new Fleet({ storage: storage() });
  const unit = await fleet.connectNew();
  unit.disconnect();
  await settled(fleet, () => !unit.linked);
  const handle = unit.handle;
  const connect = handle.gatt.connect;
  handle.gatt.connect = async () => {
    throw Object.assign(new Error('Bluetooth Device is no longer in range.'), { name: 'NetworkError' });
  };
  const choose = radio.requestDevice;
  radio.requestDevice = async options => {
    handle.gatt.connect = connect;
    return choose(options);
  };

  await fleet.connect('go-00012a');
  assert.deepEqual(radio.asked.at(-1), [{ name: 'skyBlip Go 00012A' }, { name: 'skyBlip Go+ 00012A' }]);
  assert.equal(unit.linked, true);
  unit.disconnect();
});

test('a device that answers after the tap is over says it did not answer, and the next tap asks the chooser by its name', async () => {
  const radio = airwaves(new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 }));
  const fleet = new Fleet({ storage: storage() });
  const unit = await fleet.connectNew();
  unit.disconnect();
  await settled(fleet, () => !unit.linked);
  const handle = unit.handle;
  const connect = handle.gatt.connect;
  handle.gatt.connect = async () => {
    navigator.userActivation = { isActive: false };
    throw Object.assign(new Error('Connection Error: Connection attempt failed.'), { name: 'NetworkError' });
  };

  await fleet.connect('go-00012a');
  assert.equal(radio.asked.length, 1);
  assert.equal(unit.linked, false);
  assert.deepEqual(unit.state.notice, { key: 'unreachable', diagnostic: 'Connection Error: Connection attempt failed.', stage: 'gatt' });

  navigator.userActivation = { isActive: true };
  handle.gatt.connect = connect;
  await fleet.connect('go-00012a');
  assert.deepEqual(radio.asked.at(-1), [{ name: 'skyBlip Go 00012A' }, { name: 'skyBlip Go+ 00012A' }]);
  assert.equal(unit.linked, true);
  unit.disconnect();
});

test('a device that refuses for another reason shows why without reopening the chooser, and drops its handle for the next tap', async () => {
  const radio = airwaves(new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 }));
  const fleet = new Fleet({ storage: storage() });
  const unit = await fleet.connectNew();
  unit.disconnect();
  await settled(fleet, () => !unit.linked);
  const handle = unit.handle;
  const realConnect = handle.gatt.connect;
  handle.gatt.connect = async () => {
    throw Object.assign(new Error('Connection attempt failed.'), { name: 'NotSupportedError' });
  };

  await fleet.connect('go-00012a');
  assert.equal(radio.asked.length, 1);
  assert.equal(unit.handle, null);
  assert.deepEqual(unit.state.notice, { key: 'failed', detail: 'Connection attempt failed.', stage: 'gatt' });

  handle.gatt.connect = realConnect;
  await fleet.connect('go-00012a');
  assert.equal(radio.asked.length, 2);
  assert.equal(unit.linked, true);
  unit.disconnect();
});

test('a device whose services the browser cannot read says it did not answer, not that it is no skyBlip', async () => {
  airwaves(new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 }));
  const fleet = new Fleet({ storage: storage() });
  const unit = await fleet.connectNew();
  unit.disconnect();
  await settled(fleet, () => !unit.linked);
  const handle = unit.handle;
  const connect = handle.gatt.connect;
  handle.gatt.connect = async () => {
    await connect();
    return {
      getPrimaryService: async () => {
        throw Object.assign(new Error('GATT Server is disconnected. Cannot retrieve services. (Re)connect first with `device.gatt.connect`.'), { name: 'NetworkError' });
      },
    };
  };

  await fleet.connect('go-00012a');
  assert.equal(unit.linked, false);
  assert.deepEqual(unit.state.notice, {
    key: 'unreachable',
    diagnostic: 'GATT Server is disconnected. Cannot retrieve services. (Re)connect first with `device.gatt.connect`.',
    stage: 'config_service',
  });
});

test('a device whose notification setup times out says it did not answer with the exact stage and clears its handle', async () => {
  const fake = new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 });
  airwaves(fake);
  const fleet = new Fleet({ storage: storage() });
  const unit = await fleet.connectNew();
  unit.disconnect();
  await settled(fleet, () => !unit.linked);
  fake.config.startNotifications = () => new Promise(() => {
    navigator.userActivation = { isActive: false };
    throw Object.assign(new Error('Bluetooth timed out during config_notify.'), { name: 'TimeoutError' });
  });

  await fleet.connect('go-00012a');
  assert.equal(unit.linked, false);
  assert.equal(unit.handle, null);
  assert.deepEqual(unit.state.notice, {
    key: 'unreachable',
    diagnostic: 'Bluetooth timed out during config_notify.',
    stage: 'config_notify',
  });
});

test('a chooser closed without a pick leaves nothing new behind', async () => {
  airwaves();
  const fleet = new Fleet({ storage: storage() });
  assert.equal(await fleet.connectNew(), null);
  assert.deepEqual(fleet.units, []);
});

test('a unit activated while connected is remembered under its new name, once', async () => {
  const shelf = storage();
  const fake = new FakeSkyblip({ name: 'activate 3F2A skyBlip', bufSize: 300, address: null });
  airwaves(fake);
  const fleet = new Fleet({ storage: shelf });
  const unit = await fleet.connectNew({ activation: true });
  await settled(fleet, () => unit.state.settings);
  assert.equal(unit.needsActivation, true);
  assert.deepEqual(fleet.remembered, []);

  fake.address = 0x00012a;
  fake.answer({ command: 'get' });
  await settled(fleet, () => unit.slug === 'go-00012a');
  assert.equal(unit.needsActivation, false);
  assert.equal(unit.name, 'skyBlip Go 00012A');
  assert.deepEqual(JSON.parse(shelf.getItem('skyblip.devices.v1')).map(record => record.slug), ['go-00012a']);
  unit.disconnect();
});

test('forgetting a device drops it from this browser and from its link', async () => {
  const shelf = storage();
  const fake = new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 });
  airwaves(fake);
  const fleet = new Fleet({ storage: shelf });
  await fleet.connectNew();
  fleet.forget('go-00012a');
  assert.equal(fake.connected, false);
  assert.deepEqual(fleet.units, []);
  assert.deepEqual(JSON.parse(shelf.getItem('skyblip.devices.v1')), []);
});

test('a browser that grants devices across visits connects the remembered ones by itself', async () => {
  const shelf = storage();
  shelf.setItem('skyblip.devices.v1', JSON.stringify([{ slug: 'go-00012a', name: 'skyBlip Go 00012A' }]));
  const fake = new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 });
  const radio = airwaves(fake);
  radio.getDevices = async () => [radio.deviceOf(fake)];
  const fleet = new Fleet({ storage: shelf });
  await fleet.restore();
  assert.equal(fleet.unit('go-00012a').linked, true);
  assert.deepEqual(radio.asked, []);
  fleet.unit('go-00012a').disconnect();
});

test('picking a connected device again leaves one client on its link, and an install still goes through', async () => {
  const fake = new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 });
  airwaves(fake);
  const fleet = new Fleet({ storage: storage() });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.state.running);
  await fleet.connectNew();
  await unit.updater.connect();
  await unit.updater.choose(signedImage({ major: 0, minor: 2, revision: 0, build: 15 }, 6000), 'skyblip-go-0.2.0+15.signed.bin');
  unit.updater.install();
  await settled(fleet, () => unit.state.phase === 'confirming');
  fake.press();
  await settled(fleet, () => unit.state.phase === 'installing' || unit.state.phase === 'rebooting');
  assert.equal(unit.state.notice, null);
  unit.disconnect();
});

test('a channel chosen on firmware that cannot hold it waits in the browser, and lands on the unit once its firmware can', async () => {
  const shelf = storage();
  const old = new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 });
  airwaves(old);
  const fleet = new Fleet({ storage: shelf });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.state.running && unit.state.settings);
  unit.chooseChannel('beta', 1_800_000_000_000);
  assert.deepEqual([unit.record.channel, unit.record.chosenAt, unit.record.pending], ['beta', 1_800_000_000, true]);
  unit.disconnect();

  const keyed = new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300, channel: { held: null, at: 0 } });
  airwaves(keyed);
  const later = new Fleet({ storage: shelf });
  const again = await later.connectNew();
  await settled(later, () => again.record.pending === false);
  again.disconnect();

  assert.deepEqual(keyed.channel, { held: 'beta', at: 1_800_000_000 });
  assert.equal(again.record.channel, 'beta');
});

test('a browser takes the channel a newer choice left on the unit, over the one it remembers', async () => {
  const shelf = storage();
  shelf.setItem('skyblip.devices.v1', JSON.stringify([{ slug: 'go-00012a', name: 'skyBlip Go 00012A', channel: 'beta', chosenAt: 10, pending: true }]));
  const unit = new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300, channel: { held: 'development', at: 20 } });
  airwaves(unit);
  const fleet = new Fleet({ storage: shelf });
  const go = await fleet.connectNew();
  await settled(fleet, () => go.record.pending === false);
  go.disconnect();

  assert.deepEqual(unit.channel, { held: 'development', at: 20 });
  assert.deepEqual([go.record.channel, go.record.chosenAt], ['development', 20]);
});

test('a browser that cannot store the betas still learns them once, and renders no more for them', () => {
  const fleet = new Fleet({ storage: null });
  let renders = 0;
  fleet.listen(() => {
    renders += 1;
    if (renders < 50) fleet.knowBetas(['0.8.3+3246']);
  });

  fleet.knowBetas(['0.8.3+3246']);

  assert.equal(renders, 1);
  assert.deepEqual(fleet.betas, ['0.8.3+3246']);
});

test('attaching a new Bluetooth handle drops any cached activator bound to the old handle', async () => {
  const first = new FakeSkyblip({ name: 'activate 3F2A skyBlip', address: null });
  const second = new FakeSkyblip({ name: 'activate 3F2A skyBlip', address: null });
  const radio = airwaves(first);
  const fleet = new Fleet({ storage: storage() });
  const unit = await fleet.connectNew({ activation: true });
  const a1 = unit.activator(({ device }) => ({ device, id: 'first' }));
  unit.disconnect();
  await settled(fleet, () => !unit.linked);
  const replacement = second.device();
  unit.attach(replacement);
  const a2 = unit.activator(({ device }) => ({ device, id: 'second' }));
  assert.notEqual(a1, a2);
  assert.equal(a2.device, replacement);
  assert.notEqual(a1.device, a2.device);
  assert.equal(radio.asked.length, 1);
});
