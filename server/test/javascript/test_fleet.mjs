import test from 'node:test';
import assert from 'node:assert/strict';

import { FakeSkyblip, signedImage } from './fake_skyblip.mjs';
import { UUID } from '#skyblip/ble';
import { Fleet, installedNames, namesOf, slugFromState, slugOf } from '#skyblip/fleet';
import { usbHandleFor } from '#skyblip/usb_link';
import { take } from '../../app/javascript/controllers/briefing/shelf.js';

function storage() {
  const items = new Map();
  return { getItem: key => items.get(key) ?? null, setItem: (key, value) => items.set(key, value), items };
}

function airwaves(...fakes) {
  const devices = new Map(fakes.map(fake => [fake, fake.device()]));
  const asked = [];
  const matches = (fake, filters) => filters.some(({ name, namePrefix, services }) =>
    (name && fake.name === name) || (namePrefix && fake.name.startsWith(namePrefix)) || (services && (fake.name.startsWith('skyBlip') || fake.product === 'skypost' || Boolean(fake.advertisedServices?.some(service => services.includes(service))))));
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
  assert.equal(slugOf('skyPost Deck 000020'), 'post-000020');
  assert.equal(slugOf('activate 3F2A skyBlip'), 'activate-go-3f2a');
  assert.equal(slugOf('activate 0A44 skyPost'), 'activate-post-0a44');
  assert.equal(slugOf('SoftRF-1A2B3C'), null);
  assert.deepEqual(namesOf('go-00012a'), ['skyBlip Go 00012A', 'skyBlip Go+ 00012A']);
  assert.deepEqual(namesOf('bravo-3f2a'), ['skyBlip Bravo 3F2A']);
  assert.deepEqual(namesOf('post-000020'), ['skyPost Deck 000020']);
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
  const bravo = new FakeSkyblip({ name: 'skyBlip Bravo 3F2A', bufSize: 300, product: 'bravo', address: null, bluetoothTag: 0x3f2a });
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
    stage: 'config',
  });
});

test('a device whose endpoint setup times out says it did not answer with the stage and clears its handle', async () => {
  const fake = new FakeSkyblip({ name: 'skyBlip Go 00012A', bufSize: 300 });
  airwaves(fake);
  const fleet = new Fleet({ storage: storage() });
  const unit = await fleet.connectNew();
  unit.disconnect();
  await settled(fleet, () => !unit.linked);
  fake.config.startNotifications = () => new Promise(() => {
    navigator.userActivation = { isActive: false };
    throw Object.assign(new Error('Bluetooth timed out during config.'), { name: 'TimeoutError' });
  });

  await fleet.connect('go-00012a');
  assert.equal(unit.linked, false);
  assert.equal(unit.handle, null);
  assert.deepEqual(unit.state.notice, {
    key: 'unreachable',
    diagnostic: 'Bluetooth timed out during config.',
    stage: 'config',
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
  const fake = new FakeSkyblip({ name: 'activate 3F2A skyBlip', bufSize: 300, address: null, bluetoothTag: 0x3f2a });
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
  const first = new FakeSkyblip({ name: 'activate 3F2A skyBlip', address: null, bluetoothTag: 0x3f2a });
  const second = new FakeSkyblip({ name: 'activate 3F2A skyBlip', address: null, bluetoothTag: 0x3f2a });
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

test('slugFromState derives canonical slugs for Go, Bravo, and skyPost (activated and pending)', () => {
  assert.equal(slugFromState({ address: '00012A', identity: { product: 'go', bluetoothTag: 0x3f2a }, settings: {} }), 'go-00012a');
  assert.equal(slugFromState({ address: null, identity: { product: 'go', bluetoothTag: 0x3f2a }, settings: null }), null);
  assert.equal(slugFromState({ address: null, identity: { product: 'go', bluetoothTag: 0x3f2a }, settings: {} }), 'activate-go-3f2a');
  assert.equal(slugFromState({ address: null, identity: { product: 'bravo', bluetoothTag: 0x5c1d } }), 'bravo-5c1d');
  assert.equal(slugFromState({ address: '000020', identity: { product: 'skypost', variant: 'deck', bluetoothTag: 0x0a44 }, settings: {} }), 'post-000020');
  assert.equal(slugFromState({ address: null, identity: { product: 'skypost', variant: 'deck', bluetoothTag: 0x0a44 }, settings: {} }), 'activate-post-0a44');
});

test('connectNewUsb reconciles a remembered unit preserving its record, channel, and seen timestamp', async () => {
  const shelf = storage();
  shelf.setItem('skyblip.devices.v1', JSON.stringify([{
    slug: 'go-00012a', name: 'skyBlip Go 00012A', channel: 'beta', chosenAt: 10, pending: true, seen: '2026-01-01T00:00:00.000Z',
  }]));
  const fake = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, variant: 'plus', bufSize: 2475 });
  const port = fake.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [port],
    getPorts: async () => [...serial.ports],
    requestPort: async () => port,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: shelf });
  const before = fleet.unit('go-00012a');
  const unit = await fleet.connectNewUsb();
  await settled(fleet, () => unit.state?.running && unit.state?.settings);

  assert.equal(unit, before);
  assert.equal(unit.slug, 'go-00012a');
  assert.equal(unit.transport, 'usb');
  assert.equal(unit.name, 'skyBlip Go+ 00012A');
  assert.equal(unit.record.channel, 'beta');
  assert.equal(fleet.units.length, 1);
  unit.disconnect();
});

test('Fleet.restore auto-connects permitted USB ports and connects newly plugged ports on connect events', async () => {
  const first = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, bufSize: 2475 });
  const second = new FakeSkyblip({ name: 'skyBlip Bravo 5C1D', product: 'bravo', address: null, bluetoothTag: 0x5c1d, bufSize: 2475 });
  const firstPort = first.usbPort();
  const secondPort = second.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [firstPort],
    getPorts: async () => [...serial.ports],
    requestPort: async () => firstPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage() });
  await fleet.restore();
  assert.equal(fleet.unit('go-00012a')?.linked, true);
  assert.equal(fleet.unit('go-00012a')?.transport, 'usb');

  serial.ports.push(secondPort);
  serial.dispatchEvent(Object.assign(new Event('connect'), { port: secondPort }));
  await settled(fleet, () => fleet.unit('bravo-5c1d')?.linked);
  assert.equal(fleet.unit('bravo-5c1d').transport, 'usb');

  fleet.units.forEach(unit => unit.disconnect());
});

test('a rebooting or unplugged Go never hijacks an idle Bravo USB port, and a mismatched USB unit is detached without corrupting records', async () => {
  const previousTimings = globalThis.__skyblipTestTimings;
  globalThis.__skyblipTestTimings = { usbOpenRetryMs: 20, usbOpenIntervalMs: 5 };
  try {
    const shelf = storage();
    const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, stored: { aircraft_type: 3, callsign: 'F-JXYZ' }, bufSize: 2475 });
    const bravo = new FakeSkyblip({ name: 'skyBlip Bravo 5C1D', product: 'bravo', address: null, bluetoothTag: 0x5c1d, bufSize: 2475 });
    const goPort = go.usbPort();
    const bravoPort = bravo.usbPort();
    const serial = Object.assign(new EventTarget(), {
      ports: [goPort, bravoPort],
      getPorts: async () => [...serial.ports],
      requestPort: async () => {
        throw Object.assign(new Error('Cancelled'), { name: 'NotFoundError' });
      },
    });
    Object.defineProperty(globalThis, 'navigator', { value: { serial }, configurable: true, writable: true });

    const fleet = new Fleet({ storage: shelf });
    usbHandleFor(bravoPort);
    const goUnit = await fleet.connectNewUsb({ port: goPort });
    await settled(fleet, () => goUnit.state?.running && goUnit.state?.settings);
    assert.equal(goUnit.record.settings.callsign, 'F-JXYZ');

    goPort.unplug();
    serial.ports = [bravoPort];
    await settled(fleet, () => !goUnit.linked);
    await goUnit.connect();
    assert.equal(goUnit.linked, false);
    assert.equal(bravo.connected, false);
    assert.equal(goUnit.record.settings.callsign, 'F-JXYZ');

    const wrongPort = bravo.usbPort();
    goUnit.attach(usbHandleFor(wrongPort));
    await goUnit.connect();
    await settled(fleet, () => !goUnit.linked);
    assert.equal(goUnit.handle, null);
    assert.equal(goUnit.slug, 'go-00012a');
    assert.equal(goUnit.record.settings.callsign, 'F-JXYZ');
  } finally {
    globalThis.__skyblipTestTimings = previousTimings;
  }
});

test('Fleet.connect with via usb probes all free permitted ports, and BLE connect skips a disconnected USB handle when Bluetooth is ready', async () => {
  const shelf = storage();
  shelf.setItem('skyblip.devices.v1', JSON.stringify([{ slug: 'go-00012a', name: 'skyBlip Go 00012A' }]));
  const bravo = new FakeSkyblip({ name: 'skyBlip Bravo 5C1D', product: 'bravo', address: null, bluetoothTag: 0x5c1d, bufSize: 2475 });
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, bufSize: 2475 });
  const bravoPort = bravo.usbPort();
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [bravoPort, goPort],
    getPorts: async () => [...serial.ports],
    requestPort: async () => {
      throw Object.assign(new Error('Cancelled'), { name: 'NotFoundError' });
    },
  });
  const radio = airwaves(go);
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio, serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: shelf });
  const unit = await fleet.connect('go-00012a', { via: 'usb' });
  assert.equal(unit.slug, 'go-00012a');
  assert.equal(unit.linked, true);
  assert.equal(unit.transport, 'usb');
  assert.equal(fleet.unit('bravo-5c1d')?.linked, true);

  unit.disconnect();
  await settled(fleet, () => !unit.linked);
  await fleet.connect('go-00012a');
  assert.equal(unit.linked, true);
  assert.equal(unit.transport, 'ble');
  assert.equal(radio.asked.length, 1);

  fleet.units.forEach(each => each.disconnect());
});

test('concurrent connectNewUsb calls coalesce while the first call is still opening the port', async () => {
  const fake = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, bufSize: 2475 });
  const port = fake.usbPort();
  const originalOpen = port.open.bind(port);
  let releaseOpen;
  port.open = async options => {
    await new Promise(resolve => {
      releaseOpen = resolve;
    });
    return originalOpen(options);
  };
  const serial = Object.assign(new EventTarget(), {
    ports: [port],
    getPorts: async () => [...serial.ports],
    requestPort: async () => port,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage() });
  const first = fleet.connectNewUsb({ port });
  const second = fleet.connectNewUsb({ port });
  await new Promise(resolve => setImmediate(resolve));
  releaseOpen();

  const [u1, u2] = await Promise.all([first, second]);
  assert.equal(u1, u2);
  assert.equal(u1.slug, 'go-00012a');
  assert.equal(u1.linked, true);
  assert.equal(u1.transport, 'usb');
  u1.disconnect();
});

test('takeOver during USB reconcile identifies and takes over from a local BLE link holding the claim, releases BLE, and loads full settings over USB', async () => {
  const entries = [];
  const journal = { record: (name, properties, { device } = {}) => entries.push({ name, device, ...properties }) };
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, stored: { aircraft_type: 3, callsign: 'F-TAKE' }, bufSize: 2475 });
  const radio = airwaves(go);
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [goPort],
    getPorts: async () => [...serial.ports],
    requestPort: async () => goPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio, serial }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage(), journal, returnEveryMs: 5 });
  const bleUnit = await fleet.connectNew();
  await settled(fleet, () => bleUnit.state?.running && bleUnit.state?.settings);
  assert.equal(go.claim, 'ble');
  const oldUpdater = bleUnit.updater;

  const usbUnit = await fleet.connectNewUsb({ port: goPort });
  await settled(fleet, () => usbUnit.state?.running && usbUnit.state?.settings && usbUnit.transport === 'usb');
  assert.equal(usbUnit, bleUnit);
  assert.notEqual(usbUnit.updater, oldUpdater);
  assert.equal(go.ble.connected, false);
  assert.equal(go.usb.connected, true);
  assert.equal(go.claim, 'usb');
  assert.equal(usbUnit.linked, true);
  assert.equal(usbUnit.transport, 'usb');
  assert.equal(usbUnit.state.notice, null);
  assert.equal(usbUnit.state.settings.callsign, 'F-TAKE');

  await new Promise(resolve => setTimeout(resolve, 20));
  const usbDisconnects = entries.filter(e => e.name === 'device.disconnected' && e.transport === 'usb');
  assert.deepEqual(usbDisconnects, []);

  usbUnit.disconnect();
});

test('when an external app holds the claim, connectNewUsb surfaces claimed immediately and closes the port', async () => {
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, claimedBy: 2, bufSize: 2475 });
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [goPort],
    getPorts: async () => [...serial.ports],
    requestPort: async () => goPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage() });
  const started = Date.now();
  const unit = await fleet.connectNewUsb({ port: goPort });
  const elapsed = Date.now() - started;

  assert.ok(elapsed < 1000, `expected fast claimed return, took ${elapsed} ms`);
  assert.equal(unit.linked, false);
  assert.equal(unit.state.notice?.key, 'claimed');
  assert.equal(go.usb.connected, false);
  assert.ok(goPort.closedCount >= 1);
  assert.deepEqual(fleet.units, []);
});

test('takeOver stops a rebooting BLE updater so its retry timer never fires after manual USB takeover', async () => {
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, bufSize: 2475 });
  const radio = airwaves(go);
  const bleDevice = radio.deviceOf(go);
  let bleReconnects = 0;
  const realConnect = bleDevice.gatt.connect.bind(bleDevice.gatt);
  bleDevice.gatt.connect = async () => {
    bleReconnects++;
    if (bleReconnects > 1) throw Object.assign(new Error('Still rebooting'), { name: 'NetworkError' });
    return realConnect();
  };
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [goPort],
    getPorts: async () => [...serial.ports],
    requestPort: async () => goPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio, serial }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage(), returnEveryMs: 10 });
  const bleUnit = await fleet.connectNew();
  await settled(fleet, () => bleUnit.state?.running);
  await bleUnit.updater.choose(signedImage({ major: 0, minor: 2, revision: 0, build: 15 }, 6000), 'skyblip-go-0.2.0+15.signed.bin');
  bleUnit.updater.install();
  await settled(fleet, () => bleUnit.state.phase === 'confirming');
  go.press();
  await settled(fleet, () => bleUnit.state.phase === 'rebooting');
  const rebootingUpdater = bleUnit.updater;

  const usbUnit = await fleet.connectNewUsb({ port: goPort });
  await settled(fleet, () => usbUnit.state?.running && usbUnit.transport === 'usb');
  assert.equal(usbUnit, bleUnit);
  assert.equal(rebootingUpdater.state.phase, 'offline');
  const countAtTakeover = bleReconnects;
  await new Promise(resolve => setTimeout(resolve, 40));
  assert.equal(bleReconnects, countAtTakeover);
  assert.equal(usbUnit.linked, true);
  assert.equal(usbUnit.transport, 'usb');

  usbUnit.disconnect();
});

test('a Go plugged into USB during a Bluetooth upload keeps its upload going', async () => {
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, bufSize: 300 });
  const radio = airwaves(go);
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [],
    getPorts: async () => [...serial.ports],
    requestPort: async () => goPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio, serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage() });
  await fleet.restore();
  const bleUnit = await fleet.connectNew();
  await settled(fleet, () => bleUnit.state?.running);
  const uploadingUpdater = bleUnit.updater;

  await bleUnit.updater.choose(signedImage({ major: 0, minor: 2, revision: 0, build: 15 }, 6000), 'skyblip-go-0.2.0+15.signed.bin');
  bleUnit.updater.install();
  await settled(fleet, () => bleUnit.state.phase === 'confirming');
  const firstChunk = Promise.withResolvers();
  const sendSmp = go.sendSmp.bind(go);
  go.sendSmp = (request, answer, transport) => {
    if (transport !== 'ble' || !go.upload) return sendSmp(request, answer, transport);
    go.sendSmp = sendSmp;
    firstChunk.resolve(() => sendSmp(request, answer, transport));
  };
  go.press();
  const acknowledge = await firstChunk.promise;
  assert.equal(bleUnit.state.phase, 'uploading');

  serial.ports.push(goPort);
  const connectEvent = new Event('connect');
  connectEvent.port = goPort;
  serial.dispatchEvent(connectEvent);
  assert.equal(goPort.openedWith, null);
  assert.equal(bleUnit.updater, uploadingUpdater);
  assert.equal(bleUnit.transport, 'ble');
  assert.equal(bleUnit.state.phase, 'uploading');

  const autoResult = await fleet.connectNewUsb({ port: goPort, automatic: true });
  assert.equal(autoResult, bleUnit);
  assert.equal(bleUnit.updater, uploadingUpdater);
  assert.equal(bleUnit.transport, 'ble');
  assert.equal(bleUnit.state.phase, 'uploading');

  goPort.unplug();
  acknowledge();
  await settled(fleet, () => bleUnit.state.phase === 'rebooting');
  bleUnit.disconnect();
});

test('a Bluetooth unit rebooting after an install is not stolen by a USB connect event, keeps its install witness, and connects USB once settled', async () => {
  const entries = [];
  const journal = { record: (name, properties, { device } = {}) => entries.push({ name, device, ...properties }) };
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, bufSize: 300 });
  const radio = airwaves(go);
  const bleDevice = radio.deviceOf(go);
  let allowReturn = false;
  const realConnect = bleDevice.gatt.connect.bind(bleDevice.gatt);
  bleDevice.gatt.connect = async () => {
    if (allowReturn || !go.finished) return realConnect();
    throw Object.assign(new Error('Still rebooting'), { name: 'NetworkError' });
  };
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [],
    getPorts: async () => [...serial.ports],
    requestPort: async () => goPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio, serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage(), journal, returnEveryMs: 10 });
  await fleet.restore();
  const bleUnit = await fleet.connectNew();
  await settled(fleet, () => bleUnit.state?.running);
  const installingUpdater = bleUnit.updater;

  await bleUnit.updater.choose(signedImage({ major: 0, minor: 2, revision: 0, build: 15 }, 6000), 'skyblip-go-0.2.0+15.signed.bin');
  bleUnit.updater.install();
  await settled(fleet, () => bleUnit.state.phase === 'confirming');
  go.press();
  await settled(fleet, () => bleUnit.state.phase === 'rebooting');

  serial.ports.push(goPort);
  serial.dispatchEvent(Object.assign(new Event('connect'), { port: goPort }));
  await new Promise(resolve => setTimeout(resolve, 25));
  assert.equal(bleUnit.updater, installingUpdater);
  assert.equal(bleUnit.state.phase, 'rebooting');
  assert.deepEqual(bleUnit.state.attempt, { version: '0.2.0+15', restarted: true });
  assert.equal(go.usb.connected, false);

  go.running = '0.2.0.15';
  allowReturn = true;
  await settled(fleet, () => bleUnit.transport === 'usb' && bleUnit.linked && bleUnit.state?.settings);

  const installed = entries.find(e => e.name === 'device.installed');
  assert.ok(installed, 'expected device.installed witness before USB takeover');
  assert.equal(installed.to, '0.2.0+15');
  assert.equal(bleUnit.transport, 'usb');
  assert.equal(go.ble.connected, false);
  assert.equal(go.usb.connected, true);

  bleUnit.disconnect();
});

test('Fleet.restore connects permitted USB ports before BLE so USB claims first on page load', async () => {
  const shelf = storage();
  shelf.setItem('skyblip.devices.v1', JSON.stringify([{ slug: 'go-00012a', name: 'skyBlip Go 00012A' }]));
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, bufSize: 2475 });
  const radio = airwaves(go);
  radio.getDevices = async () => [radio.deviceOf(go)];
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [goPort],
    getPorts: async () => [...serial.ports],
    requestPort: async () => goPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio, serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: shelf });
  await fleet.restore();
  const unit = fleet.unit('go-00012a');
  assert.equal(unit.linked, true);
  assert.equal(unit.transport, 'usb');
  assert.equal(go.ble.connected, false);
  assert.equal(go.usb.connected, true);
  assert.equal(go.claim, 'usb');

  unit.disconnect();
});

test('takeOver retries USB relearn when BLE gatt.disconnect() drops the claim asynchronously', async () => {
  for (const delayMs of [20, 120]) {
    const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, stored: { aircraft_type: 3, callsign: 'F-LAG' }, bufSize: 2475 });
    const radio = airwaves(go);
    const bleDevice = radio.deviceOf(go);
    const immediateDisconnect = bleDevice.gatt.disconnect.bind(bleDevice.gatt);
    bleDevice.gatt.disconnect = () => {
      setTimeout(() => immediateDisconnect(), delayMs);
    };
    const goPort = go.usbPort();
    const serial = Object.assign(new EventTarget(), {
      ports: [goPort],
      getPorts: async () => [...serial.ports],
      requestPort: async () => goPort,
    });
    Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio, serial }, configurable: true, writable: true });

    const fleet = new Fleet({ storage: storage(), returnEveryMs: 5 });
    const bleUnit = await fleet.connectNew();
    await settled(fleet, () => bleUnit.state?.running && bleUnit.state?.settings);
    assert.equal(go.claim, 'ble');

    const usbUnit = await fleet.connectNewUsb({ port: goPort });
    assert.equal(usbUnit, bleUnit);
    assert.equal(go.ble.connected, false);
    assert.equal(go.usb.connected, true);
    assert.equal(go.claim, 'usb');
    assert.equal(usbUnit.state.notice, null);
    assert.equal(usbUnit.state.settings.callsign, 'F-LAG');

    usbUnit.disconnect();
  }
});

test('takeOver retries USB relearn when the firmware holds the BLE claim briefly after gattserverdisconnected', async () => {
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, stored: { aircraft_type: 3, callsign: 'F-HOLD' }, bufSize: 2475 });
  const radio = airwaves(go);
  const bleDevice = radio.deviceOf(go);
  const immediateDisconnect = bleDevice.gatt.disconnect.bind(bleDevice.gatt);
  bleDevice.gatt.disconnect = () => {
    immediateDisconnect();
    go.claim = 'ble';
    setTimeout(() => {
      if (go.claim === 'ble') go.claim = null;
    }, 80);
  };
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [goPort],
    getPorts: async () => [...serial.ports],
    requestPort: async () => goPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio, serial }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage(), returnEveryMs: 5 });
  const bleUnit = await fleet.connectNew();
  await settled(fleet, () => bleUnit.state?.running && bleUnit.state?.settings);
  assert.equal(go.claim, 'ble');

  const usbUnit = await fleet.connectNewUsb({ port: goPort });
  assert.equal(usbUnit, bleUnit);
  assert.equal(go.claim, 'usb');
  assert.equal(usbUnit.state.notice, null);
  assert.equal(usbUnit.state.settings.callsign, 'F-HOLD');

  usbUnit.disconnect();
});

test('plugging in a permitted USB cable during an active activation defers takeover until activation finishes', async () => {
  const { Activator } = await import('#skyblip/activation');
  const go = new FakeSkyblip({ name: 'activate 3F2A skyBlip', address: null, bluetoothTag: 0x3f2a, bufSize: 2475 });
  const radio = airwaves(go);
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [],
    getPorts: async () => [...serial.ports],
    requestPort: async () => goPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio, serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage() });
  fleet.watchSerial();
  const unit = await fleet.connectNew({ activation: true });
  await settled(fleet, () => unit.linked && unit.state?.settings);

  let releaseChallenge;
  const server = {
    challenge: () => new Promise(resolve => { releaseChallenge = resolve; }),
    register: async () => ({ serial: 3, signature: '00'.repeat(64) }),
  };
  const answer = go.answer.bind(go);
  go.answer = (frame, transport) => {
    if (frame.command === 'challenge') return go.reply({ command: 'challenge', nonce: new Uint8Array(16), server_key_id: new Uint8Array(4) }, { transport });
    return answer(frame, transport);
  };
  const activator = unit.activator(({ device, onChange }) => new Activator({ server, device, onChange }));
  await activator.connect();
  await settled(fleet, () => activator.state.phase === 'ready' && activator.state.read);
  activator.activate();
  await settled(fleet, () => unit.activating);

  serial.ports.push(goPort);
  serial.dispatchEvent(Object.assign(new Event('connect'), { port: goPort }));
  await new Promise(resolve => setTimeout(resolve, 25));
  assert.equal(go.ble.connected, true);
  assert.equal(go.usb.connected, false);
  assert.equal(unit.transport, 'ble');

  releaseChallenge?.({ server_nonce: '00'.repeat(16), signature: '00'.repeat(64) });
  unit.disconnect();
});

test('a unit left in recovering does not block later USB plug-ins', async () => {
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, bufSize: 2475 });
  const bravo = new FakeSkyblip({ name: 'skyBlip Bravo 4B21', product: 'bravo', address: null, bluetoothTag: 0x4b21, bufSize: 2475 });
  const radio = airwaves(go);
  const bravoPort = bravo.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [],
    getPorts: async () => [...serial.ports],
    requestPort: async () => bravoPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio, serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage() });
  fleet.watchSerial();
  const goUnit = await fleet.connectNew();
  await settled(fleet, () => goUnit.linked && goUnit.state?.running);

  goUnit.updater.recover();
  await settled(fleet, () => goUnit.state.phase === 'confirming');
  go.press();
  await settled(fleet, () => goUnit.state.phase === 'recovering');

  serial.ports.push(bravoPort);
  serial.dispatchEvent(Object.assign(new Event('connect'), { port: bravoPort }));
  await settled(fleet, () => fleet.unit('bravo-4b21')?.linked);
  const bravoUnit = fleet.unit('bravo-4b21');
  assert.equal(bravoUnit.transport, 'usb');
  assert.equal(bravo.usb.connected, true);

  bravoUnit.disconnect();
});

test('unplugging USB after a Bluetooth-to-USB takeover returns to the earlier Bluetooth link', async () => {
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, stored: { aircraft_type: 3, callsign: 'F-BACK' }, bufSize: 2475 });
  const radio = airwaves(go);
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [goPort],
    getPorts: async () => [...serial.ports],
    requestPort: async () => goPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio, serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage(), returnEveryMs: 5 });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.linked && unit.state?.settings);
  assert.equal(unit.transport, 'ble');

  await fleet.connectNewUsb({ port: goPort });
  assert.equal(unit.transport, 'usb');
  assert.equal(go.ble.connected, false);
  assert.equal(go.usb.connected, true);

  goPort.unplug();
  await settled(fleet, () => unit.linked && unit.transport === 'ble' && unit.state?.settings);
  assert.equal(go.ble.connected, true);
  assert.equal(go.usb.connected, false);
  assert.equal(unit.state.settings.callsign, 'F-BACK');

  unit.disconnect();
});

test('Fleet.connect returns null when the browser chooser is closed', async () => {
  const shelf = storage();
  shelf.setItem('skyblip.devices.v1', JSON.stringify([{ slug: 'go-00012a', name: 'skyBlip Go 00012A' }]));
  Object.defineProperty(globalThis, 'navigator', {
    value: {
      bluetooth: { requestDevice: async () => { throw new DOMException('User cancelled', 'NotFoundError'); } },
      userActivation: { isActive: true },
    },
    configurable: true,
    writable: true,
  });

  const fleet = new Fleet({ storage: shelf });
  const result = await fleet.connect('go-00012a');
  assert.equal(result, null);
});

test('Fleet records usbLink from identity rather than inferring it from build numbers', async () => {
  const without = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, running: '0.8.5.3828', usbLink: false });
  const radio = airwaves(without);
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio }, configurable: true, writable: true });

  const shelf = storage();
  const fleet = new Fleet({ storage: shelf });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.linked && unit.state?.identity);
  assert.equal(unit.record.usbLink, false);
  unit.disconnect();

  const wired = new FakeSkyblip({ name: 'skyBlip Go 00012B', address: 0x00012b, running: '0.8.5.3828', usbLink: true });
  const radio2 = airwaves(wired);
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio2 }, configurable: true, writable: true });
  const unit2 = await fleet.connectNew();
  await settled(fleet, () => unit2.linked && unit2.state?.identity);
  assert.equal(unit2.record.usbLink, true);
  unit2.disconnect();

  const narrow = new FakeSkyblip({ name: 'skyBlip Go 00012C', address: 0x00012c, running: '0.8.5.3828', usbLink: true, mtu: 23 });
  const radio3 = airwaves(narrow);
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio3 }, configurable: true, writable: true });
  const unit3 = await fleet.connectNew();
  await settled(fleet, () => unit3.state?.identityRefused === 'small_mtu');
  assert.equal(unit3.record.usbLink, null);
  unit3.disconnect();

  const ancient = new FakeSkyblip({ name: 'skyBlip Go 00012D', address: 0x00012d, running: '0.1.0.12', identity: false });
  const radio4 = airwaves(ancient);
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio4 }, configurable: true, writable: true });
  const unit4 = await fleet.connectNew();
  await settled(fleet, () => unit4.state?.identityRefused === 'unknown_command');
  assert.equal(unit4.record.usbLink, false);
  unit4.disconnect();
});

test('setAutoUsb(false) stops restore and serial plug-in events from opening permitted USB ports', async () => {
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, usbLink: true, bufSize: 2475 });
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [goPort],
    getPorts: async () => [...serial.ports],
    requestPort: async () => goPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage() });
  fleet.setAutoUsb(false);
  await fleet.restore();
  assert.equal(go.usb.connected, false);

  serial.dispatchEvent(Object.assign(new Event('connect'), { port: goPort }));
  await new Promise(resolve => setTimeout(resolve, 30));
  assert.equal(go.usb.connected, false);
});

test('Fleet adopts activated and pending skyPost units over BLE and USB without cross-product merges', async () => {
  const shelf = storage();
  const activated = new FakeSkyblip({ name: 'skyPost Deck 000020', product: 'skypost', variant: 'deck', address: 0x000020, bluetoothTag: 0x0a44, deviceId: Uint8Array.from([0, 0, 1, 2, 3, 4, 0x0a, 0x44]), usbLink: true, bufSize: 2475 });
  const pendingPost = new FakeSkyblip({ name: 'activate 3F2A skyPost', product: 'skypost', variant: 'deck', address: null, bluetoothTag: 0x3f2a, deviceId: Uint8Array.from([0, 0, 5, 6, 7, 8, 0x3f, 0x2a]), usbLink: true, bufSize: 2475 });
  const pendingGo = new FakeSkyblip({ name: 'activate 3F2A skyBlip', product: 'go', address: null, bluetoothTag: 0x3f2a, deviceId: Uint8Array.from([1, 2, 3, 4, 5, 6, 0x3f, 0x2a]), bufSize: 2475 });
  const radio = airwaves(activated, pendingPost, pendingGo);
  const fleet = new Fleet({ storage: shelf });

  radio.picks.push(activated);
  const first = await fleet.connectNew();
  await settled(fleet, () => first.state?.running && first.state?.settings);
  assert.equal(first.slug, 'post-000020');
  assert.equal(first.product, 'skypost');
  assert.equal(first.remembered, true);

  radio.picks.push(pendingPost);
  const second = await fleet.connectNew();
  await settled(fleet, () => second.state?.running && second.state?.settings);
  assert.equal(second.slug, 'activate-post-3f2a');
  assert.equal(second.pending, true);
  assert.equal(second.needsActivation, true);
  assert.deepEqual(second.destination, { page: 'setup', step: 'connect', product: 'skypost' });

  radio.picks.push(pendingGo);
  const third = await fleet.connectNew();
  await settled(fleet, () => third.state?.running && third.state?.settings);
  assert.equal(third.slug, 'activate-go-3f2a');
  assert.equal(fleet.units.length, 3);
  assert.notEqual(fleet.unit('activate-go-3f2a'), fleet.unit('activate-post-3f2a'));

  await fleet.disconnectAll();
});

test('Fleet migrates misfiled skyPost records from go- to post- on load while preserving Go records', () => {
  const shelf = storage();
  shelf.setItem('skyblip.devices.v1', JSON.stringify([
    { slug: 'go-000020', name: 'skyBlip Go 000020', product: 'skypost' },
    { slug: 'go-00012a', name: 'skyBlip Go 00012A', product: 'go' },
  ]));
  const fleet = new Fleet({ storage: shelf });
  assert.deepEqual(fleet.remembered.map(unit => unit.slug), ['post-000020', 'go-00012a']);
  assert.equal(fleet.unit('post-000020').name, 'skyPost Deck 000020');
});

test('Fleet surfaces claimed without creating a Go when a USB skyPost is held by another session', async () => {
  const shelf = storage();
  const station = new FakeSkyblip({
    name: 'skyPost Deck 000020',
    product: 'skypost',
    variant: 'deck',
    address: 0x000020,
    bluetoothTag: 0x0a44,
    usbLink: true,
    claimedBy: 1,
    bufSize: 2475,
  });
  const port = station.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [port],
    getPorts: async () => [...serial.ports],
    requestPort: async () => port,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: shelf });
  const result = await fleet.connectNewUsb();
  assert.equal(result.linked, false);
  assert.equal(result.state?.notice?.key, 'claimed');
  assert.equal(station.usb.connected, false);
  assert.deepEqual(fleet.units, []);
  assert.deepEqual(fleet.remembered, []);
});

test('Fleet blocks writes on a named station page when an unassigned station, another station, or a Go connects', async () => {
  const unassigned = new FakeSkyblip({
    name: 'activate 3F2A skyPost',
    product: 'skypost',
    variant: 'deck',
    address: null,
    bluetoothTag: 0x3f2a,
    deviceId: Uint8Array.from([0, 0, 5, 6, 7, 8, 0x3f, 0x2a]),
    usbLink: true,
    bufSize: 2475,
    stored: { station_name: 'NEW', wifi_ssid: '' },
  });
  const otherStation = new FakeSkyblip({
    name: 'skyPost Deck 0002BB',
    product: 'skypost',
    variant: 'deck',
    address: 0x0002bb,
    bluetoothTag: 0x02bb,
    deviceId: Uint8Array.from([0, 0, 1, 2, 3, 4, 0x02, 0xbb]),
    usbLink: true,
    bufSize: 2475,
    stored: { station_name: 'OTHER', wifi_ssid: 'WifiB' },
  });
  const go = new FakeSkyblip({
    name: 'skyBlip Go 00012A',
    product: 'go',
    address: 0x00012a,
    bluetoothTag: 0x012a,
    usbLink: true,
    bufSize: 2475,
  });
  const unassignedPort = unassigned.usbPort();
  const otherPort = otherStation.usbPort();
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [unassignedPort],
    getPorts: async () => [...serial.ports],
    requestPort: async () => serial.ports[0],
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage() });
  const gotUnassigned = await fleet.connect('post-00012a', { via: 'usb' });
  assert.equal(gotUnassigned.slug, 'activate-post-3f2a');
  assert.deepEqual(gotUnassigned.destination, { page: 'setup', step: 'connect', product: 'skypost' });
  assert.equal(fleet.unit('post-00012a').linked, false);
  await fleet.disconnectAll();

  serial.ports = [otherPort];
  const gotOther = await fleet.connect('post-00012a', { via: 'usb' });
  assert.equal(gotOther.slug, 'post-0002bb');
  assert.equal(fleet.unit('post-00012a').linked, false);
  await fleet.disconnectAll();

  serial.ports = [goPort];
  const gotGo = await fleet.connect('post-00012a', { via: 'usb' });
  assert.equal(gotGo.slug, 'go-00012a');
  assert.equal(fleet.unit('post-00012a').linked, false);
  await fleet.disconnectAll();
});

test('Fleet detaches a Bluetooth device whose live product contradicts the named station page', async () => {
  const spoofed = new FakeSkyblip({
    name: 'skyPost Deck 00012A',
    product: 'go',
    address: 0x00012a,
    bluetoothTag: 0x012a,
    bufSize: 2475,
  });
  const radio = airwaves(spoofed);
  const fleet = new Fleet({ storage: storage() });

  radio.picks.push(spoofed);
  const unit = await fleet.connect('post-00012a');
  assert.equal(unit.slug, 'post-00012a');
  assert.equal(unit.linked, false);
  assert.equal(spoofed.connected, false);
  assert.equal(spoofed.commands.includes('set'), false);
});

test('Fleet clears per-station live state on disconnect so station A never leaks into station B', async () => {
  const stationA = new FakeSkyblip({
    name: 'skyPost Deck 00012A',
    product: 'skypost',
    variant: 'deck',
    address: 0x00012a,
    bluetoothTag: 0x012a,
    deviceId: Uint8Array.from([0, 0, 1, 1, 1, 1, 0x01, 0x2a]),
    usbLink: true,
    bufSize: 2475,
    stored: { station_name: 'STATION-A', wifi_ssid: 'WifiA', relay_mode: 'normal', feed_source: 'ogn' },
  });
  const stationB = new FakeSkyblip({
    name: 'skyPost Deck 0002BB',
    product: 'skypost',
    variant: 'deck',
    address: 0x0002bb,
    bluetoothTag: 0x02bb,
    deviceId: Uint8Array.from([0, 0, 2, 2, 2, 2, 0x02, 0xbb]),
    usbLink: true,
    bufSize: 2475,
    stored: { station_name: 'STATION-B', wifi_ssid: 'WifiB', relay_mode: 'wide', feed_source: 'both' },
  });
  const portA = stationA.usbPort();
  const portB = stationB.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [portA, portB],
    getPorts: async () => [...serial.ports],
    requestPort: async () => portA,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage() });
  const unitA = await fleet.connectNewUsb({ port: portA });
  await settled(fleet, () => unitA.state?.settings?.station_name === 'STATION-A');
  await unitA.disconnect();
  await settled(fleet, () => unitA.state.phase === 'offline');
  assert.equal(unitA.state.settings, null);
  assert.equal(unitA.state.address, null);
  assert.equal(unitA.state.identity, null);

  const unitB = await fleet.connectNewUsb({ port: portB });
  await settled(fleet, () => unitB.state?.settings?.station_name === 'STATION-B');
  assert.equal(unitB.state.address, '0002BB');
  assert.equal(unitB.state.settings.wifi_ssid, 'WifiB');
  await fleet.disconnectAll();
});

test('Fleet forget suppresses automatic restoration across reloads and USB arrivals until explicit Add', async () => {
  const shelf = storage();
  const station = new FakeSkyblip({ name: 'skyPost Deck 000020', product: 'skypost', variant: 'deck', address: 0x000020, bluetoothTag: 0x0a44, usbLink: true, bufSize: 2475 });
  const port = station.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [port],
    getPorts: async () => [...serial.ports],
    requestPort: async () => port,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: shelf });
  const unit = await fleet.connectNewUsb();
  await settled(fleet, () => unit.verified);
  assert.equal(unit.slug, 'post-000020');

  await fleet.forget('post-000020');
  assert.equal(fleet.unit('post-000020'), null);

  const reloaded = new Fleet({ storage: shelf });
  await reloaded.restore();
  assert.equal(reloaded.unit('post-000020'), null);
  assert.equal(reloaded.arrivals.some(a => a.key === 'forgotten'), true);

  const addedBack = await reloaded.connectNewUsb();
  await settled(reloaded, () => addedBack.verified);
  assert.equal(addedBack.slug, 'post-000020');
  assert.equal(addedBack.linked, true);
  await reloaded.disconnectAll();
});

test('Fleet homeDestination obeys the sole-live barrier, skips previews and second visits, and routes unassigned units to Setup Connect', async () => {
  const shelf = storage();
  const unactivated = new FakeSkyblip({ name: 'activate 0A44 skyPost', product: 'skypost', variant: 'deck', address: null, bluetoothTag: 0x0a44, usbLink: true, bufSize: 2475 });
  const port = unactivated.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [port],
    getPorts: async () => [...serial.ports],
    requestPort: async () => port,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: shelf });
  assert.equal(await fleet.homeDestination({ preview: true }), null);
  assert.equal(unactivated.usb.connected, false);

  const dest = await fleet.homeDestination({ preview: false, withinMs: 500 });
  assert.equal(dest?.page, 'setup');
  assert.equal(dest?.step, 'connect');
  assert.equal(dest?.product, 'skypost');
  assert.equal(dest?.slug, 'activate-post-0a44');

  assert.equal(await fleet.homeDestination({ preview: false, withinMs: 50 }), null);
  await fleet.disconnectAll();

  const offlineShelf = storage();
  offlineShelf.setItem('skyblip.devices.v1', JSON.stringify([{ slug: 'go-00012a', name: 'skyBlip Go 00012A', product: 'go' }]));
  serial.ports = [];
  const offlineFleet = new Fleet({ storage: offlineShelf });
  assert.equal(await offlineFleet.homeDestination({ preview: false, withinMs: 100 }), null);
});

test('Fleet queues serial arrivals during protected work and drains them once work ends', async () => {
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, usbLink: true, bufSize: 2475 });
  const port = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [],
    getPorts: async () => [...serial.ports],
    requestPort: async () => port,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage(), tabs: null });
  fleet.watchSerial();
  const guard = await fleet.beginFlash({ document: new EventTarget(), window: new EventTarget() });
  assert.equal(guard.ok, true);

  serial.dispatchEvent(Object.assign(new Event('connect'), { port }));
  assert.equal(fleet.arrivals.some(a => a.key === 'waiting'), true);
  assert.equal(go.usb.connected, false);

  guard.release();
  await settled(fleet, () => fleet.unit('go-00012a')?.verified);
  assert.equal(fleet.arrivals.length, 0);
  await fleet.disconnectAll();
});

test('Unit.tryAgain reconnects for a fresh session after refusedOnDevice before resending', async () => {
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, bufSize: 2475 });
  airwaves(go);
  const fleet = new Fleet({ storage: storage() });
  const unit = await fleet.connectNew();
  await settled(fleet, () => unit.verified);

  unit.updater.saveSettings({ callsign: 'F-RETRY' });
  await settled(fleet, () => unit.state.phase === 'confirming');
  go.refuse();
  await settled(fleet, () => unit.state.refusedOnDevice === true);

  let sent = false;
  const ok = await unit.tryAgain(updater => {
    sent = true;
    updater.readSettings();
  });
  assert.equal(ok, true);
  assert.equal(sent, true);
  assert.equal(unit.state.refusedOnDevice, false);
  await fleet.disconnectAll();
});

test('Fleet prevents two Bravos with a colliding 3F2A tag from merging and records a same_tag arrival', async () => {
  const first = new FakeSkyblip({ name: 'skyBlip Bravo 3F2A', product: 'bravo', bluetoothTag: 0x3f2a, deviceId: Uint8Array.from([1, 2, 3, 4, 5, 6, 0x3f, 0x2a]), usbLink: true, bufSize: 2475 });
  const second = new FakeSkyblip({ name: 'skyBlip Bravo 3F2A', product: 'bravo', bluetoothTag: 0x3f2a, deviceId: Uint8Array.from([9, 8, 7, 6, 5, 4, 0x3f, 0x2a]), usbLink: true, bufSize: 2475 });
  const port1 = first.usbPort();
  const port2 = second.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [port1, port2],
    getPorts: async () => [...serial.ports],
    requestPort: async () => port1,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage() });
  const unit1 = await fleet.connectNewUsb({ port: port1 });
  await settled(fleet, () => unit1.verified);
  assert.equal(unit1.slug, 'bravo-3f2a');
  assert.equal(unit1.deviceId, '0102030405063f2a');

  await fleet.connectNewUsb({ port: port2 });
  assert.equal(fleet.unit('bravo-3f2a').deviceId, '0102030405063f2a');
  assert.equal(fleet.arrivals.some(a => a.key === 'same_tag'), true);
  await fleet.disconnectAll();
});

test('Fleet forget calls port.forget and device.forget, tolerates revoke errors, and blocks homeDestination when intent is set', async () => {
  const shelf = storage();
  let portForgotten = 0;
  const station = new FakeSkyblip({ name: 'skyPost Deck 000020', product: 'skypost', variant: 'deck', address: 0x000020, bluetoothTag: 0x0a44, usbLink: true, bufSize: 2475 });
  const port = station.usbPort();
  port.forget = async () => {
    portForgotten++;
    throw new Error('denied');
  };
  const serial = Object.assign(new EventTarget(), {
    ports: [port],
    getPorts: async () => [...serial.ports],
    requestPort: async () => port,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: shelf });
  assert.equal(await fleet.homeDestination({ intent: true, withinMs: 50 }), null);
  const unit = await fleet.connectNewUsb();
  await settled(fleet, () => unit.verified);
  await fleet.forget('post-000020');
  assert.equal(portForgotten, 1);

  const reloaded = new Fleet({ storage: shelf });
  await reloaded.restore();
  assert.equal(reloaded.unit('post-000020'), null);
});

test('Fleet serial connect watcher does not steal a returning 1209:5afe port from an Updater rebooting over USB', async () => {
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, running: '0.1.0.12', usbLink: true, bufSize: 2475 });
  const firstPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [firstPort],
    getPorts: async () => [...serial.ports],
    requestPort: async () => firstPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const fleet = new Fleet({ storage: storage(), returnEveryMs: 10, tabs: null });
  fleet.watchSerial();
  const unit = await fleet.connectNewUsb();
  await settled(fleet, () => unit.verified && unit.state.running === '0.1.0+12');

  await unit.updater.choose(signedImage({ major: 0, minor: 2, revision: 0, build: 15 }, 6000), 'skyblip-go-0.2.0+15.signed.bin');
  unit.updater.install();
  await settled(fleet, () => unit.state.phase === 'confirming');
  go.press();
  await settled(fleet, () => unit.state.phase === 'rebooting');

  firstPort.unplug();
  go.running = '0.2.0.15';
  const returningPort = go.usbPort();
  serial.ports = [returningPort];
  serial.dispatchEvent(Object.assign(new Event('connect'), { port: returningPort }));

  await settled(fleet, () => unit.verified && unit.state.running === '0.2.0+15');
  assert.equal(unit.handle.port, returningPort);
  assert.equal(fleet.arrivals.length, 0);
  await fleet.disconnectAll();
});

test('connectNew forwards service UUID filters for an installed unit with a stale cached name and reconciles it to its pending slug', async () => {
  const go = new FakeSkyblip({ name: 'Meshtastic_3f2a', address: null, bluetoothTag: 0x3f2a, bufSize: 300 });
  go.advertisedServices = [UUID.nus];
  const radio = airwaves(go);
  const recorded = [];
  const journal = { record: (name, properties, extra) => recorded.push({ name, properties, extra }) };
  const fleet = new Fleet({ storage: storage(), journal });

  const unit = await fleet.connectNew({ ...installedNames('go', 0x3f2a), services: [UUID.nus] });
  assert.deepEqual(radio.asked, [[{ name: 'activate 3F2A skyBlip' }, { namePrefix: 'skyBlip Go' }, { services: [UUID.nus] }]]);
  assert.equal(recorded.find(entry => entry.name === 'bluetooth.chooser_picked')?.properties.filter, 'installed');
  assert.equal(unit.slug, 'activate-go-3f2a');
  assert.equal(unit.product, 'go');
  assert.equal(unit.tag, 0x3f2a);
  assert.equal(unit.linked, true);
  unit.disconnect();
});
