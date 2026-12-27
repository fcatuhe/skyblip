import test from 'node:test';
import assert from 'node:assert/strict';

import { Fleet } from '#skyblip/fleet';
import { TabLease } from '#skyblip/tab_lease';
import { FakeSkyblip, signedImage } from './fake_skyblip.mjs';

function airwaves(...fakes) {
  const devices = new Map(fakes.map(fake => [fake, fake.device()]));
  const matches = (fake, filters) => filters.some(({ name, namePrefix, services }) =>
    (name && fake.name === name) || (namePrefix && fake.name.startsWith(namePrefix)) || (services && fake.name.startsWith('skyBlip')));
  return {
    requestDevice: async ({ filters }) => {
      const fake = fakes.find(each => matches(each, filters));
      if (!fake) throw Object.assign(new Error('User cancelled the requestDevice() chooser.'), { name: 'NotFoundError' });
      return devices.get(fake);
    },
    getDevices: null,
  };
}

function storage() {
  const data = new Map();
  return {
    getItem: key => data.get(key) ?? null,
    setItem: (key, value) => data.set(key, String(value)),
    removeItem: key => data.delete(key),
  };
}

function fakeBus() {
  const channels = new Set();
  class FakeBroadcastChannel extends EventTarget {
    constructor(name) {
      super();
      this.name = name;
      this.closed = false;
      channels.add(this);
    }

    postMessage(data) {
      if (this.closed) return;
      for (const peer of channels) {
        if (peer !== this && !peer.closed && peer.name === this.name) {
          queueMicrotask(() => peer.dispatchEvent(Object.assign(new Event('message'), { data: structuredClone(data) })));
        }
      }
    }

    close() {
      this.closed = true;
      channels.delete(this);
    }
  }

  const held = new Map();
  const locks = {
    async request(name, options, fn = options) {
      if (typeof options === 'object' && options?.ifAvailable && held.has(name)) return fn(null);
      held.set(name, { name });
      try {
        return await fn({ name });
      } finally {
        held.delete(name);
      }
    },
    async query() {
      await Promise.resolve();
      return { held: [...held.values()], pending: [] };
    },
  };

  return { Channel: FakeBroadcastChannel, locks };
}

function settled(fleet, check, ms = 1000) {
  return new Promise((resolve, reject) => {
    if (check()) return resolve();
    const timer = setTimeout(() => {
      stop();
      reject(new Error('timed out waiting for fleet state'));
    }, ms);
    const stop = fleet.listen(() => {
      if (!check()) return;
      clearTimeout(timer);
      stop();
      resolve();
    });
  });
}

test('TabLease keeps Tab 2 restore hands-off while Tab 1 holds a USB link, then hands off cleanly when Tab 2 connects', async () => {
  const { Channel, locks } = fakeBus();
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, bufSize: 300 });
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [goPort],
    getPorts: async () => [...serial.ports],
    requestPort: async () => goPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const shared = storage();
  let fleet1;
  const lease1 = new TabLease({
    id: 'tab-1', Channel, locks, timeoutMs: 100,
    isActive: () => fleet1.holdsLink,
    isBusy: () => fleet1.hasProtectedWork,
    onRelease: () => fleet1.disconnectAll(),
  });
  fleet1 = new Fleet({ storage: shared, tabs: lease1 });

  let fleet2;
  const lease2 = new TabLease({
    id: 'tab-2', Channel, locks, timeoutMs: 100,
    isActive: () => fleet2.holdsLink,
    isBusy: () => fleet2.hasProtectedWork,
    onRelease: () => fleet2.disconnectAll(),
  });
  fleet2 = new Fleet({ storage: shared, tabs: lease2 });

  await fleet1.restore();
  await settled(fleet1, () => fleet1.unit('go-00012a')?.linked);
  assert.equal(await lease2.otherTabActive(), true);
  assert.equal(await lease2.otherTabHoldsUsb(), true);

  await fleet2.restore();
  assert.equal(fleet2.unit('go-00012a')?.linked ?? false, false);
  assert.equal(fleet2.unit('go-00012a')?.state?.notice ?? null, null);
  assert.equal(fleet1.unit('go-00012a').linked, true);

  const unit2 = await fleet2.connectNewUsb();
  assert.equal(unit2.linked, true);
  assert.equal(unit2.slug, 'go-00012a');
  assert.equal(fleet1.unit('go-00012a').linked, false);

  await fleet2.disconnectAll();
  lease1.close();
  lease2.close();
});

test('TabLease protects an active upload in Tab 1 and refuses Tab 2 with other_tab_busy across both USB and Bluetooth', async () => {
  const { Channel, locks } = fakeBus();
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, bufSize: 300 });
  const radio = airwaves(go);
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [goPort],
    getPorts: async () => [...serial.ports],
    requestPort: async () => goPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio, serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  let fleet1;
  const lease1 = new TabLease({
    id: 'tab-1', Channel, locks, timeoutMs: 100,
    isActive: () => fleet1.holdsLink,
    isBusy: () => fleet1.hasProtectedWork,
    onRelease: () => fleet1.disconnectAll(),
  });
  fleet1 = new Fleet({ storage: storage(), tabs: lease1 });

  let fleet2;
  const lease2 = new TabLease({
    id: 'tab-2', Channel, locks, timeoutMs: 100,
    isActive: () => fleet2.holdsLink,
    isBusy: () => fleet2.hasProtectedWork,
    onRelease: () => fleet2.disconnectAll(),
  });
  fleet2 = new Fleet({ storage: storage(), tabs: lease2 });

  const unit1 = await fleet1.connectNew();
  await settled(fleet1, () => unit1.state?.running);
  await unit1.updater.choose(signedImage({ major: 0, minor: 2, revision: 0, build: 15 }, 60000), 'skyblip-go-0.2.0+15.signed.bin');
  unit1.updater.install();
  await settled(fleet1, () => unit1.state.phase === 'confirming');

  const refusedUsb = await fleet2.connectNewUsb();
  assert.equal(refusedUsb.linked, false);
  assert.equal(refusedUsb.state.notice.key, 'other_tab_busy');
  assert.equal(unit1.linked, true);
  assert.equal(unit1.state.phase, 'confirming');

  const refusedBle = await fleet2.connectNew();
  assert.equal(refusedBle.linked, false);
  assert.equal(refusedBle.state.notice.key, 'other_tab_busy');
  assert.equal(unit1.linked, true);

  await fleet1.disconnectAll();
  lease1.close();
  lease2.close();
});

test('TabLease hands off an idle Bluetooth connection from Tab 1 to Tab 2 cleanly without claimed', async () => {
  const { Channel, locks } = fakeBus();
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, bufSize: 300 });
  const radio = airwaves(go);
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  let fleet1;
  const lease1 = new TabLease({
    id: 'tab-1', Channel, locks, timeoutMs: 100,
    isActive: () => fleet1.holdsLink,
    isBusy: () => fleet1.hasProtectedWork,
    onRelease: () => fleet1.disconnectAll(),
  });
  fleet1 = new Fleet({ storage: storage(), tabs: lease1 });

  let fleet2;
  const lease2 = new TabLease({
    id: 'tab-2', Channel, locks, timeoutMs: 100,
    isActive: () => fleet2.holdsLink,
    isBusy: () => fleet2.hasProtectedWork,
    onRelease: () => fleet2.disconnectAll(),
  });
  fleet2 = new Fleet({ storage: storage(), tabs: lease2 });

  const unit1 = await fleet1.connectNew();
  await settled(fleet1, () => unit1.state?.settings);

  const unit2 = await fleet2.connectNew();
  await settled(fleet2, () => unit2.state?.settings);
  assert.equal(unit2.linked, true);
  assert.equal(unit2.state.notice, null);
  assert.equal(unit1.linked, false);

  await fleet2.disconnectAll();
  lease1.close();
  lease2.close();
});

test('TabLease aborts Tab 1 if it is still connecting, refuses when Tab 1 is silent, and guards connect(slug) and reconnect()', async () => {
  const { Channel, locks } = fakeBus();
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, bufSize: 300 });
  const radio = airwaves(go);
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [goPort],
    getPorts: async () => [...serial.ports],
    requestPort: async () => {
      throw Object.assign(new Error('chooser should not open'), { name: 'NotFoundError' });
    },
  });
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio, serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  const shared = storage();
  let fleet1;
  const lease1 = new TabLease({
    id: 'tab-1', Channel, locks, timeoutMs: 80,
    isActive: () => fleet1.holdsLink,
    isBusy: () => fleet1.hasProtectedWork,
    onRelease: () => fleet1.disconnectAll(),
  });
  fleet1 = new Fleet({ storage: shared, tabs: lease1 });

  let fleet2;
  const lease2 = new TabLease({
    id: 'tab-2', Channel, locks, timeoutMs: 80,
    isActive: () => fleet2.holdsLink,
    isBusy: () => fleet2.hasProtectedWork,
    onRelease: () => fleet2.disconnectAll(),
  });
  fleet2 = new Fleet({ storage: shared, tabs: lease2 });

  const slowRadio = {
    requestDevice: async options => {
      const dev = await radio.requestDevice(options);
      const origConnect = dev.gatt.connect.bind(dev.gatt);
      dev.gatt.connect = async () => {
        dev.gatt.connect = origConnect;
        await new Promise(resolve => setTimeout(resolve, 35));
        return origConnect();
      };
      return dev;
    },
    getDevices: null,
  };
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: slowRadio, serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });
  const connecting1 = fleet1.connectNew();
  await settled(fleet1, () => fleet1.unit('go-00012a')?.state?.phase === 'connecting');
  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: radio, serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });
  const unit2 = await fleet2.connectNew();
  await connecting1;
  assert.equal(unit2.linked, true);
  assert.equal(fleet1.unit('go-00012a').linked, false);

  await fleet2.disconnectAll();
  const usb1 = await fleet1.connectNewUsb({ port: goPort });
  assert.equal(usb1.linked, true);

  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });
  const unit2ViaSlug = await fleet2.connect('go-00012a');
  assert.equal(unit2ViaSlug.linked, true);
  assert.equal(fleet1.unit('go-00012a').linked, false);

  await unit2ViaSlug.updater.choose(signedImage({ major: 0, minor: 2, revision: 0, build: 15 }, 60000), 'skyblip-go-0.2.0+15.signed.bin');
  unit2ViaSlug.updater.install();
  await settled(fleet2, () => unit2ViaSlug.state.phase === 'confirming');

  const unit1 = fleet1.unit('go-00012a');
  await unit1.reconnect();
  assert.equal(unit1.linked, false);
  assert.equal(unit1.state.notice.key, 'other_tab_busy');

  const silentLease = new TabLease({ id: 'tab-silent', Channel: null, locks, timeoutMs: 40 });
  silentLease.sync({ active: true, usb: false });
  await fleet2.disconnectAll();
  const silentCheck = await lease1.claimForConnect({ transport: 'ble' });
  assert.equal(silentCheck.status, 'busy');
  silentLease.close();

  lease1.close();
  lease2.close();
});

test('TabLease enforces atomic OWNER_LOCK across simultaneous quiet claims, disables speculative takeover without Web Locks, and releases on flash abort', async () => {
  const { Channel, locks } = fakeBus();
  const lease1 = new TabLease({ id: 'tab-a', Channel, locks, timeoutMs: 40 });
  const lease2 = new TabLease({ id: 'tab-b', Channel, locks, timeoutMs: 40 });

  const [first, second] = await Promise.all([lease1.claimQuietly(), lease2.claimQuietly()]);
  assert.equal(Number(first) + Number(second), 1);
  const winner = first ? lease1 : lease2;
  const loser = first ? lease2 : lease1;
  assert.equal(winner.owns, true);
  assert.equal(loser.owns, false);

  winner.unreserve();
  winner.sync({ active: false, usb: false, flash: false });
  assert.equal(winner.owns, false);
  assert.equal(await loser.claimQuietly(), true);
  loser.unreserve();
  loser.sync({ active: false, usb: false, flash: false });

  const noLocks = new TabLease({ id: 'tab-nolock', Channel, locks: null, timeoutMs: 40 });
  assert.equal(await noLocks.claimQuietly(), false);
  noLocks.close();

  const fleet1 = new Fleet({ tabs: lease1 });
  const guard = await fleet1.beginFlash({ document: new EventTarget(), window: new EventTarget() });
  assert.equal(guard.ok, true);
  assert.equal(await lease2.otherTabFlashing(), true);
  guard.release();
  assert.equal(await lease2.otherTabFlashing(), false);
  assert.equal(lease1.owns, false);
  assert.equal(await lease2.claimQuietly(), true);

  lease1.close();
  lease2.close();
});
