import test from 'node:test';
import assert from 'node:assert/strict';

import { installFreshness } from '../../app/javascript/freshness.js';
import { Fleet } from '#skyblip/fleet';
import { TabLease } from '#skyblip/tab_lease';
import { FakeSkyblip } from './fake_skyblip.mjs';

function fakeDom({ digest = 'old-digest', refresh = 'foreground' } = {}) {
  const doc = new EventTarget();
  const win = new EventTarget();
  doc.documentElement = { localName: 'html' };
  doc.visibilityState = 'visible';
  doc.querySelector = selector => {
    if (selector === 'meta[name="assets-digest"]') return { content: digest };
    if (selector === 'meta[name="assets-refresh"]') return { content: refresh };
    return null;
  };
  const actions = [];
  const location = {
    href: 'https://skyblip.eu/briefing/skypost/install',
    assign: url => actions.push(['assign', url]),
    reload: () => actions.push(['reload']),
  };
  return { doc, win, location, actions };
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
    async request(name, fn) {
      held.set(name, { name });
      try {
        return await fn();
      } finally {
        held.delete(name);
      }
    },
    async query() {
      return { held: [...held.values()], pending: [] };
    },
  };

  return { Channel: FakeBroadcastChannel, locks };
}

test('Fleet.beginFlash vetoes freshness.js deploy reloads (page visit, frame, visibilitychange) and restores reloading after release', async () => {
  const { doc, win, location, actions } = fakeDom({ digest: 'digest-v1' });
  const fetchFn = async () => ({ headers: { get: name => (name === 'X-Assets-Digest' ? 'digest-v2' : null) } });
  const stopFreshness = installFreshness({ window: win, document: doc, location, fetch: fetchFn, navigator: { onLine: true } });

  const fleet = new Fleet({ tabs: null });
  const guard = await fleet.beginFlash({ document: doc, window: win });
  assert.equal(guard.ok, true);
  assert.equal(fleet.flashing, true);
  assert.equal(fleet.hasProtectedWork, true);
  assert.equal(fleet.holdsLink, true);

  // Page visit with new assets digest is vetoed while flashing.
  const visitResp = Object.assign(new CustomEvent('turbo:before-fetch-response', {
    cancelable: true,
    detail: { fetchResponse: { isHTML: true, location: '/briefing', header: () => 'digest-v2' } },
  }));
  Object.defineProperty(visitResp, 'target', { value: doc.documentElement });
  win.dispatchEvent(visitResp);
  assert.equal(visitResp.defaultPrevented, false);

  // Frame with new assets digest is vetoed while flashing.
  const frameResp = Object.assign(new CustomEvent('turbo:before-fetch-response', {
    cancelable: true,
    detail: { fetchResponse: { isHTML: true, location: '/briefing', header: () => 'digest-v2' } },
  }));
  Object.defineProperty(frameResp, 'target', { value: { localName: 'turbo-frame' } });
  win.dispatchEvent(frameResp);
  assert.equal(frameResp.defaultPrevented, false);

  // Foreground visibilitychange HEAD check is vetoed while flashing.
  doc.dispatchEvent(new Event('visibilitychange'));
  await new Promise(resolve => setTimeout(resolve, 10));
  assert.deepEqual(actions, []);

  // Once released, freshness reloads normally on new assets digest.
  guard.release();
  assert.equal(fleet.flashing, false);
  doc.dispatchEvent(new Event('visibilitychange'));
  await new Promise(resolve => setTimeout(resolve, 10));
  assert.deepEqual(actions, [['reload']]);

  stopFreshness();
});

test('Fleet.beginFlash blocks turbo:before-visit (Back / language switch) and attaches beforeunload until released', async () => {
  const { doc, win } = fakeDom();
  const fleet = new Fleet({ tabs: null });
  const guard = await fleet.beginFlash({ document: doc, window: win });

  const beforeVisit = new Event('turbo:before-visit', { cancelable: true });
  doc.dispatchEvent(beforeVisit);
  assert.equal(beforeVisit.defaultPrevented, true);

  const beforeReload = new CustomEvent('skyblip:before-reload', { cancelable: true });
  doc.dispatchEvent(beforeReload);
  assert.equal(beforeReload.defaultPrevented, true);

  const unload = new Event('beforeunload', { cancelable: true });
  win.dispatchEvent(unload);
  assert.equal(unload.defaultPrevented, true);

  guard.release();

  const visitAfter = new Event('turbo:before-visit', { cancelable: true });
  doc.dispatchEvent(visitAfter);
  assert.equal(visitAfter.defaultPrevented, false);

  const reloadAfter = new CustomEvent('skyblip:before-reload', { cancelable: true });
  doc.dispatchEvent(reloadAfter);
  assert.equal(reloadAfter.defaultPrevented, false);

  const unloadAfter = new Event('beforeunload', { cancelable: true });
  win.dispatchEvent(unloadAfter);
  assert.equal(unloadAfter.defaultPrevented, false);
});

test('Fleet.beginFlash suppresses same-tab serial auto-watching and holds exclusive TabLease flash ownership against other tabs', async () => {
  const { Channel, locks } = fakeBus();
  const go = new FakeSkyblip({ name: 'skyBlip Go 00012A', address: 0x00012a, bufSize: 300 });
  const goPort = go.usbPort();
  const serial = Object.assign(new EventTarget(), {
    ports: [goPort],
    getPorts: async () => [...serial.ports],
    requestPort: async () => goPort,
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial, userAgentData: { platform: 'Linux', mobile: false } }, configurable: true, writable: true });

  let fleet1;
  const lease1 = new TabLease({
    id: 'tab-flash', Channel, locks, timeoutMs: 60,
    isActive: () => fleet1.holdsLink,
    isBusy: () => fleet1.hasProtectedWork,
    onRelease: () => fleet1.disconnectAll(),
  });
  fleet1 = new Fleet({ tabs: lease1 });
  fleet1.watchSerial();

  let fleet2;
  const lease2 = new TabLease({
    id: 'tab-other', Channel, locks, timeoutMs: 60,
    isActive: () => fleet2.holdsLink,
    isBusy: () => fleet2.hasProtectedWork,
    onRelease: () => fleet2.disconnectAll(),
  });
  fleet2 = new Fleet({ tabs: lease2 });

  const { doc, win } = fakeDom();
  const guard = await fleet1.beginFlash({ document: doc, window: win });
  assert.equal(guard.ok, true);

  // Another tab sees the flash lock and cannot connect or start its own flash.
  assert.equal(await lease2.otherTabFlashing(), true);
  assert.equal(await lease2.otherTabActive(), true);
  assert.equal(await lease2.otherTabHoldsUsb(), true);
  const blockedFlash = await fleet2.beginFlash({ document: doc, window: win });
  assert.deepEqual(blockedFlash, { ok: false, reason: 'other_tab_busy' });
  const blockedUsb = await fleet2.connectNewUsb({ port: goPort });
  assert.equal(blockedUsb.linked, false);
  assert.equal(blockedUsb.state.notice.key, 'other_tab_busy');

  // Same-tab serial plug-in event during flash is deferred rather than hijacking the port.
  serial.dispatchEvent(Object.assign(new Event('connect'), { port: goPort }));
  await new Promise(resolve => setTimeout(resolve, 25));
  assert.equal(fleet1.units.length, 0);

  // Releasing the guard clears the flash lock and drains the deferred serial arrival.
  guard.release();
  await new Promise(resolve => setImmediate(resolve));
  assert.equal(await lease2.otherTabFlashing(), false);
  await new Promise(resolve => setTimeout(resolve, 40));
  assert.equal(fleet1.unit('go-00012a')?.linked, true);

  await fleet1.disconnectAll();
  lease1.close();
  lease2.close();
});
