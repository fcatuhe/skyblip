import test from 'node:test';
import assert from 'node:assert/strict';

import { FakeServer, VECTORS, keyPair, messages } from './fake_activation.mjs';
import { signedImage } from './fake_image.mjs';
import { UUID } from '#skyblip/ble';
import { decode, encode } from '#skyblip/cbor';
import { readImage } from '#skyblip/image';
import { decodeFrame, encodeFrame } from '#skyblip/link';
import { LINK_REGISTRY } from '#skyblip/link_registry';
import { reassemblePackets } from '#skyblip/smp';
import {
  SKYPOST_SETTING_KEYS,
  SkypostLink,
  handOffStationDevice,
  isSkypostName,
  offeredReleaseOf,
  sameOriginAssetPath,
  stationChanges,
  stationPathOf,
  stationSettingsOf,
  stationSlugOf,
  stationSlugOfName,
  takeHandedOffStationDevice,
  verifyReleaseBytes,
} from '#skyblip/skypost';
import { CHANNEL, decodeWireFrames, encodeWireFrame } from '#skyblip/wire_frame';
import { SKYBLIP_USB_PRODUCT, SKYBLIP_USB_VENDOR, usbHandleFor } from '#skyblip/usb_link';

const SMP_HEADER_BYTES = 8;

function smpResponse(request) {
  const op = request[0] & 0x07;
  const group = (request[4] << 8) | request[5];
  const seq = request[6];
  const id = request[7];
  const body = decode(request.subarray(SMP_HEADER_BYTES));
  let payload;
  if (group === 0 && id === 6) {
    payload = encode({ buf_size: 2475, buf_count: 2 });
  } else if (group === 1 && id === 0) {
    payload = encode({ images: [{ slot: 0, version: '0.4.1.100', active: true, confirmed: true }] });
  } else if (group === 1 && id === 1) {
    const off = body.off ?? 0;
    const data = body.data ?? new Uint8Array(0);
    const next = off + data.length;
    const total = body.len ?? null;
    payload = encode({ rc: 0, off: next });
    return { packet: wrapSmp(op === 2 ? 3 : 1, group, seq, id, payload), next, total };
  } else {
    payload = encode({ rc: 0 });
  }
  return { packet: wrapSmp(op === 2 ? 3 : 1, group, seq, id, payload), next: null, total: null };
}

function wrapSmp(op, group, seq, id, payload) {
  const out = new Uint8Array(SMP_HEADER_BYTES + payload.length);
  out[0] = (1 << 3) | op;
  out[2] = (payload.length >> 8) & 0xff;
  out[3] = payload.length & 0xff;
  out[4] = (group >> 8) & 0xff;
  out[5] = group & 0xff;
  out[6] = seq;
  out[7] = id;
  out.set(payload, SMP_HEADER_BYTES);
  return out;
}

class FakeStation {
  constructor({ usb = false, activated = true, requireConfirm = !usb, product = 'skypost' } = {}) {
    this.usb = usb;
    this.requireConfirm = requireConfirm;
    this.activated = activated;
    this.product = product;
    this.address = activated ? 0x00012a : null;
    this.unitKey = keyPair(VECTORS.unit_seed);
    this.settings = {
      station_name: 'LFBD-MAST',
      wifi_ssid: 'Clubhouse',
      relay_mode: 'normal',
      feed_source: 'ogn',
      ogn_host: 'aprs.glidernet.org',
      ogn_port: 15580,
      adsbfi_host: 'opendata.adsb.fi',
      adsbfi_port: 443,
      antenna_gain_centi_dbd: 200,
      cable_loss_centi_db: 50,
    };
    this.storedPassphrase = 'gliders2026';
    this.commands = [];
    this.pending = null;
    this.uploadWindowOpen = false;
    this.uploadTotal = null;
  }

  bleDevice() {
    const configListeners = [];
    const smpListeners = [];
    const closeListeners = [];
    const notify = (listeners, bytes) => {
      const value = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
      for (const listener of listeners) listener({ target: { value } });
    };
    this.sendConfigReply = frame => queueMicrotask(() => notify(configListeners, encodeFrame(frame)));
    const configChr = {
      startNotifications: async () => {},
      stopNotifications: async () => {},
      addEventListener: (type, fn) => type === 'characteristicvaluechanged' && configListeners.push(fn),
      removeEventListener: () => {},
      writeValueWithResponse: async bytes => this.#handleConfig(decodeFrame(bytes)),
    };
    const feedSmp = reassemblePackets(packet => this.#handleSmp(packet, out => queueMicrotask(() => notify(smpListeners, out))));
    const smpChr = {
      startNotifications: async () => {},
      stopNotifications: async () => {},
      addEventListener: (type, fn) => type === 'characteristicvaluechanged' && smpListeners.push(fn),
      removeEventListener: () => {},
      writeValueWithoutResponse: async bytes => feedSmp(bytes),
    };
    const services = {
      [UUID.skyblip]: { getCharacteristic: async uuid => (uuid === UUID.config ? configChr : null) },
      [UUID.smp]: { getCharacteristic: async uuid => (uuid === UUID.smpChr ? smpChr : null) },
    };
    const device = {
      name: this.activated ? 'skyPost Deck 00012A' : 'activate 3F2A skyPost',
      addEventListener: (type, fn) => type === 'gattserverdisconnected' && closeListeners.push(fn),
      gatt: {
        connected: false,
        connect: async () => {
          device.gatt.connected = true;
          return {
            getPrimaryService: async uuid => {
              if (services[uuid]) return services[uuid];
              const error = new Error('Not found');
              error.name = 'NotFoundError';
              throw error;
            },
          };
        },
        disconnect: () => {
          if (!device.gatt.connected) return;
          device.gatt.connected = false;
          for (const fn of closeListeners.splice(0)) fn();
        },
      },
    };
    return device;
  }

  usbPort() {
    const incoming = [];
    let pullResolve = null;
    const pushBytes = bytes => {
      if (pullResolve) {
        const resolve = pullResolve;
        pullResolve = null;
        resolve({ value: bytes, done: false });
      } else {
        incoming.push(bytes);
      }
    };
    const sendWire = (channel, payload) => pushBytes(encodeWireFrame(channel, payload));
    this.sendConfigReply = frame => sendWire(CHANNEL.config, encodeFrame(frame));
    const feedSmp = reassemblePackets(packet => this.#handleSmp(packet, out => sendWire(CHANNEL.smp, out)));
    const decodeWire = decodeWireFrames(({ channel, payload }) => {
      if (channel === CHANNEL.config) this.#handleConfig(decodeFrame(payload));
      else if (channel === CHANNEL.smp) feedSmp(payload);
    });
    return {
      connected: true,
      getInfo: () => ({ usbVendorId: SKYBLIP_USB_VENDOR, usbProductId: SKYBLIP_USB_PRODUCT }),
      open: async () => {},
      close: async () => {
        if (pullResolve) {
          const resolve = pullResolve;
          pullResolve = null;
          resolve({ value: undefined, done: true });
        }
      },
      setSignals: async () => {},
      addEventListener: () => {},
      removeEventListener: () => {},
      readable: {
        getReader: () => ({
          read: () => (incoming.length > 0 ? Promise.resolve({ value: incoming.shift(), done: false }) : new Promise(resolve => (pullResolve = resolve))),
          cancel: async () => {
            if (pullResolve) {
              const resolve = pullResolve;
              pullResolve = null;
              resolve({ value: undefined, done: true });
            }
          },
          releaseLock: () => {},
        }),
      },
      writable: {
        getWriter: () => ({
          write: async bytes => {
            if (bytes.length === 1 && bytes[0] === 0) return;
            decodeWire(bytes);
          },
          releaseLock: () => {},
        }),
      },
    };
  }

  press() {
    const action = this.pending;
    this.pending = null;
    action?.();
  }

  #handleSmp(bytes, replySmp) {
    const { packet, next, total } = smpResponse(bytes);
    if (total !== null) this.uploadTotal = total;
    replySmp(packet);
    if (this.uploadWindowOpen && this.uploadTotal !== null && next !== null && next >= this.uploadTotal) {
      this.uploadWindowOpen = false;
      this.uploadTotal = null;
      this.sendConfigReply({ command: 'acknowledgement', acknowledge: true, reason: 'install' });
    }
  }

  #handleConfig(frame) {
    this.commands.push(frame.command);
    if (frame.command === 'identity') {
      this.sendConfigReply({
        command: 'identity',
        product: this.product,
        variant: this.product === 'skypost' ? 'deck' : 'standard',
        version: '0.4.1+100',
        release: false,
        device_id: VECTORS.device_id,
        bluetooth_tag: 0x3f2a,
        usb_link: true,
      });
    } else if (frame.command === 'get') {
      this.sendConfigReply({
        command: 'config',
        ...(this.address !== null ? { address: this.address } : {}),
        ...this.settings,
      });
    } else if (frame.command === 'status') {
      this.sendConfigReply({
        command: 'status',
        flight: 'ground',
        upload: Boolean(this.uploadWindowOpen),
        battery_percent: 88,
        charging: true,
        power_level: 'normal',
        went_dark_flat: false,
      });
    } else if (frame.command === 'update') {
      this.sendConfigReply({
        command: 'update',
        image: 'confirmed',
        swap_powered: true,
        imu: 'none',
      });
    } else if (frame.command === 'install_report') {
      this.sendConfigReply({ command: 'install_report' });
    } else if (frame.command === 'set') {
      const apply = () => {
        for (const key of Object.keys(this.settings)) {
          if (key in frame) this.settings[key] = frame[key];
        }
        if ('wifi_passphrase' in frame) this.storedPassphrase = frame.wifi_passphrase;
        this.sendConfigReply({ command: 'acknowledgement', acknowledge: true });
      };
      if (this.requireConfirm) {
        this.pending = apply;
        this.sendConfigReply({ command: 'acknowledgement', acknowledge: false, pending: true, reason: 'confirm' });
      } else {
        apply();
      }
    } else if (frame.command === 'challenge') {
      this.sendConfigReply({ command: 'challenge', nonce: VECTORS.unit_nonce, server_key_id: VECTORS.server_key_id });
    } else if (frame.command === 'register') {
      const serverNonce = Buffer.from(frame.server_nonce).toString('hex');
      const signature = this.unitKey.sign(messages.registration({
        deviceId: VECTORS.device_id,
        publicKey: this.unitKey.publicKey,
        unitNonce: VECTORS.unit_nonce,
        serverNonce,
        serverKeyId: VECTORS.server_key_id,
        release: false,
        product: 'skypost',
        variant: 'deck',
        bluetoothTag: 0x3f2a,
        version: '0.4.1+100',
      }));
      const finish = () => {
        this.sendConfigReply({
          command: 'registration',
          device_id: VECTORS.device_id,
          public_key: this.unitKey.publicKey,
          version: '0.4.1+100',
          server_key_id: VECTORS.server_key_id,
          release: false,
          signature,
          product: 'skypost',
          variant: 'deck',
          bluetooth_tag: 0x3f2a,
        });
      };
      if (this.requireConfirm) {
        this.pending = finish;
        this.sendConfigReply({ command: 'acknowledgement', acknowledge: false, pending: true, reason: 'confirm_register' });
      } else {
        finish();
      }
    } else if (frame.command === 'unlock') {
      this.activated = true;
      this.address = frame.serial;
      this.sendConfigReply({ command: 'acknowledgement', acknowledge: true, reason: 'unlock' });
    } else if (frame.command === 'dfu') {
      const open = () => {
        this.uploadWindowOpen = true;
        this.sendConfigReply({ command: 'acknowledgement', acknowledge: true, reason: 'dfu' });
      };
      if (this.requireConfirm) {
        this.pending = open;
        this.sendConfigReply({ command: 'acknowledgement', acknowledge: false, pending: true, reason: 'confirm_dfu' });
      } else {
        open();
      }
    }
  }
}

function harness({ expectedSlug = null } = {}) {
  const watchers = [];
  const link = new SkypostLink({
    expectedSlug,
    onChange: state => {
      for (const watcher of watchers.splice(0)) {
        if (watcher.until(state)) watcher.resolve(state);
        else watchers.push(watcher);
      }
    },
  });
  const until = predicate =>
    new Promise(resolve => {
      if (predicate(link.state)) resolve(link.state);
      else watchers.push({ until: predicate, resolve });
    });
  return { link, until };
}

test('stationChanges only sends modified settings and omits blank wifi_passphrase', () => {
  const stored = stationSettingsOf({
    command: 'config',
    station_name: 'LFBD',
    wifi_ssid: 'Club',
    relay_mode: 'normal',
    feed_source: 'ogn',
  });
  assert.deepEqual(
    stationChanges(stored, {
      station_name: 'LFBD',
      wifi_ssid: 'Club',
      wifi_passphrase: '',
      relay_mode: 'wide',
      feed_source: 'ogn',
    }),
    { relay_mode: 'wide' },
  );
  assert.deepEqual(
    stationChanges(stored, {
      station_name: 'LFBD',
      wifi_ssid: 'Hangar',
      wifi_passphrase: 'secret123',
      relay_mode: 'normal',
      feed_source: 'both',
    }),
    { wifi_ssid: 'Hangar', wifi_passphrase: 'secret123', feed_source: 'both' },
  );
  assert.deepEqual(
    stationChanges(stored, {
      station_name: 'LFBD',
      wifi_ssid: 'OpenClub',
      wifi_passphrase: '',
      clear_wifi_passphrase: true,
      relay_mode: 'normal',
      feed_source: 'ogn',
    }),
    { wifi_ssid: 'OpenClub', wifi_passphrase: '' },
  );
  assert.equal(stationSlugOf('00012A'), 'post-00012a');
});

test('SkypostLink clears per-station state on disconnect so station A never leaks into station B', async () => {
  const stationA = new FakeStation({ usb: true });
  stationA.settings.station_name = 'STATION-A';
  stationA.settings.wifi_ssid = 'WifiA';
  const portA = stationA.usbPort();

  const stationB = new FakeStation({ usb: true });
  stationB.address = 0x0002bb;
  stationB.settings.station_name = 'STATION-B';
  stationB.settings.wifi_ssid = 'WifiB';
  const portB = stationB.usbPort();

  Object.defineProperty(globalThis, 'navigator', {
    value: { serial: { getPorts: async () => [portA, portB] } },
    configurable: true,
    writable: true,
  });
  const { link, until } = harness();
  await link.connect(usbHandleFor(portA));
  await until(state => state.settings?.station_name === 'STATION-A');
  link.disconnect();
  await until(state => state.phase === 'offline');
  assert.equal(link.state.settings, null);
  assert.equal(link.state.address, null);
  assert.equal(link.state.identity, null);

  await link.connect(usbHandleFor(portB));
  await until(state => state.settings?.station_name === 'STATION-B');
  assert.equal(link.state.address, '0002BB');
  assert.equal(link.state.settings.wifi_ssid, 'WifiB');
  link.disconnect();
});

test('SkypostLink saves Wi-Fi and station settings immediately over USB without a button press', async () => {
  const station = new FakeStation({ usb: true });
  const port = station.usbPort();
  Object.defineProperty(globalThis, 'navigator', {
    value: { serial: { getPorts: async () => [port] } },
    configurable: true,
    writable: true,
  });
  const { link, until } = harness();
  await link.connect(usbHandleFor(port));
  await until(state => state.phase === 'ready');
  assert.equal(link.state.transport, 'usb');
  assert.equal(link.state.identity.product, 'skypost');
  assert.equal(link.state.identity.variant, 'deck');
  assert.equal(link.state.identity.usbLink, true);
  assert.equal(link.state.address, '00012A');

  await link.saveSettings({
    station_name: 'EDKA-ROOF',
    wifi_ssid: 'ClubWiFi',
    wifi_passphrase: 'newpassword1',
    relay_mode: 'wide',
    feed_source: 'both',
  });
  const saved = await until(state => state.notice?.key === 'saved' && state.settings?.station_name === 'EDKA-ROOF');
  assert.equal(saved.settings.wifi_ssid, 'ClubWiFi');
  assert.equal(saved.settings.relay_mode, 'wide');
  assert.equal(saved.settings.feed_source, 'both');
  assert.equal(station.storedPassphrase, 'newpassword1');
  link.disconnect();
});

test('SkypostLink requires a button press over Bluetooth for settings and activates over USB without one', async () => {
  const bleStation = new FakeStation({ usb: false });
  Object.defineProperty(globalThis, 'navigator', {
    value: { bluetooth: { requestDevice: async () => bleStation.bleDevice() } },
    configurable: true,
    writable: true,
  });
  const ble = harness();
  await ble.link.connect(bleStation.bleDevice());
  await ble.until(state => state.phase === 'ready');
  assert.equal(ble.link.state.transport, 'ble');

  await ble.link.saveSettings({ station_name: 'BLE-SITE' });
  await ble.until(state => state.phase === 'confirming');
  assert.equal(bleStation.settings.station_name, 'LFBD-MAST');
  bleStation.press();
  const done = await ble.until(state => state.notice?.key === 'saved' && state.settings?.station_name === 'BLE-SITE');
  assert.equal(done.settings.station_name, 'BLE-SITE');
  ble.link.disconnect();

  const usbStation = new FakeStation({ usb: true, activated: false });
  const port = usbStation.usbPort();
  Object.defineProperty(globalThis, 'navigator', {
    value: { serial: { getPorts: async () => [port] } },
    configurable: true,
    writable: true,
  });
  const server = new FakeServer();
  const usb = harness();
  await usb.link.connect(usbHandleFor(port));
  await usb.until(state => state.phase === 'ready');
  assert.equal(usb.link.state.address, null);
  assert.equal(usb.link.state.canActivate, true);
  await usb.link.activate(server);
  const activated = await usb.until(state => state.notice?.key === 'activated' && state.activatedSlug === 'post-000001');
  assert.equal(activated.address, '000001');
  assert.equal(server.units.get(VECTORS.device_id).product, 'skypost');
  assert.equal(server.units.get(VECTORS.device_id).variant, 'deck');
  usb.link.disconnect();
});

test('SKYPOST_SETTING_KEYS derives every readable skypost key from the link registry and excludes wifi_passphrase', () => {
  const configKeys = LINK_REGISTRY.frames.find(frame => frame.command === 'config').keys;
  const expected = configKeys.filter(key => key.product === 'skypost' && !key.write_only).map(key => key.name);
  assert.deepEqual(SKYPOST_SETTING_KEYS, expected);
  assert.ok(!SKYPOST_SETTING_KEYS.includes('wifi_passphrase'));
  const parsed = stationSettingsOf({ command: 'config', station_name: 'LFBD', wifi_passphrase: 'secret' });
  assert.deepEqual(parsed, { station_name: 'LFBD' });
});

test('SkypostLink validates product image class before sending dfu and uploads multi-packet firmware', async () => {
  const skypostImage = signedImage({ major: 0, minor: 5, revision: 0, build: 200 }, 6000, { product: 'skypost' });
  const goImage = signedImage({ major: 0, minor: 5, revision: 0, build: 200 }, 512, { product: 'go' });
  const unknownImage = signedImage({ major: 0, minor: 5, revision: 0, build: 200 }, 512, { product: 'other' });
  const unmarkedImage = signedImage({ major: 0, minor: 5, revision: 0, build: 200 }, 512, { product: null });
  assert.equal(readImage(skypostImage).product, 'skypost');
  assert.equal(readImage(goImage).product, 'go');
  assert.equal(readImage(unknownImage).product, 'unknown');
  assert.equal(readImage(unmarkedImage).product, null);

  const station = new FakeStation({ usb: true });
  const port = station.usbPort();
  Object.defineProperty(globalThis, 'navigator', {
    value: { serial: { getPorts: async () => [port] } },
    configurable: true,
    writable: true,
  });
  const { link, until } = harness();
  await link.connect(usbHandleFor(port));
  await until(state => state.phase === 'ready' && state.canInstall);

  assert.equal(await link.installFirmware(goImage), false);
  assert.equal(link.state.notice?.key, 'wrong_product');
  assert.equal(await link.installFirmware(unknownImage), false);
  assert.equal(link.state.notice?.key, 'wrong_product');
  assert.equal(await link.installFirmware(unmarkedImage), false);
  assert.equal(link.state.notice?.key, 'unmarked_image');
  assert.ok(!station.commands.includes('dfu'));

  assert.equal(await link.installFirmware(skypostImage), true);
  const installing = await until(state => state.phase === 'installing');
  assert.equal(installing.phase, 'installing');
  link.disconnect();

  const bleStation = new FakeStation({ usb: false });
  Object.defineProperty(globalThis, 'navigator', {
    value: { bluetooth: { requestDevice: async () => bleStation.bleDevice() } },
    configurable: true,
    writable: true,
  });
  const ble = harness();
  await ble.link.connect(bleStation.bleDevice());
  await ble.until(state => state.phase === 'ready' && state.canInstall);
  await ble.link.installFirmware(skypostImage);
  await ble.until(state => state.phase === 'confirming');
  bleStation.press();
  const bleInstalling = await ble.until(state => state.phase === 'installing');
  assert.equal(bleInstalling.phase, 'installing');
  ble.link.disconnect();
});

test('SkypostLink blocks operations for wrong product or mismatched expectedSlug', async () => {
  const wrongProductStation = new FakeStation({ usb: true, product: 'go' });
  const goPort = wrongProductStation.usbPort();
  const otherStation = new FakeStation({ usb: true });
  otherStation.address = 0x0002bb;
  const otherPort = otherStation.usbPort();
  Object.defineProperty(globalThis, 'navigator', {
    value: { serial: { getPorts: async () => [goPort, otherPort] } },
    configurable: true,
    writable: true,
  });

  const wrongProduct = harness();
  await wrongProduct.link.connect(usbHandleFor(goPort));
  await wrongProduct.until(state => state.phase === 'ready');
  assert.equal(wrongProduct.link.state.wrongProduct, true);
  assert.equal(wrongProduct.link.state.canSave, false);
  assert.equal(wrongProduct.link.state.canInstall, false);
  assert.equal(await wrongProduct.link.saveSettings({ station_name: 'NOPE' }), false);
  wrongProduct.link.disconnect();

  const wrongSlug = harness({ expectedSlug: 'post-00012a' });
  await wrongSlug.link.connect(usbHandleFor(otherPort));
  await wrongSlug.until(state => state.phase === 'ready');
  assert.equal(wrongSlug.link.state.wrongStation, true);
  assert.equal(wrongSlug.link.state.canSave, false);
  assert.equal(wrongSlug.link.state.canInstall, false);
  assert.equal(await wrongSlug.link.saveSettings({ station_name: 'NOPE' }), false);
  wrongSlug.link.disconnect();
});

test('offeredReleaseOf selects a newer release matching the station track, and sameOriginAssetPath + verifyReleaseBytes guard downloads', async () => {
  const manifest = {
    latest: {
      production: { version: '0.9.0+4000', url: 'https://skyblip.eu/releases/v0.9.0/skypost-0.9.0.signed.bin' },
      development: { version: '0.8.5+3952', url: 'https://skyblip.eu/releases/dev-3952/skypost-dev-3952.signed.bin' },
    },
  };
  assert.equal(
    offeredReleaseOf(manifest, { product: 'skypost', release: false, version: '0.8.5+3950' }, '0.8.5+3950')?.version,
    '0.8.5+3952',
  );
  assert.equal(
    offeredReleaseOf(manifest, { product: 'skypost', release: false, version: '0.8.5+3952' }, '0.8.5+3952'),
    null,
  );
  assert.equal(
    offeredReleaseOf(manifest, { product: 'skypost', release: true, version: '0.8.5+3950' }, '0.8.5+3950')?.version,
    '0.9.0+4000',
  );
  assert.equal(
    offeredReleaseOf(manifest, { product: 'go', release: false, version: '0.8.5+3950' }, '0.8.5+3950'),
    null,
  );

  assert.equal(
    sameOriginAssetPath('https://skyblip.eu/releases/dev-3952/skypost-dev-3952.signed.bin', 'https://skyblip.eu'),
    '/releases/dev-3952/skypost-dev-3952.signed.bin',
  );
  assert.equal(
    sameOriginAssetPath('https://evil.example/releases/dev-3952/skypost-dev-3952.signed.bin', 'https://skyblip.eu'),
    null,
  );
  assert.equal(
    sameOriginAssetPath('https://skyblip.eu/other/file.bin', 'https://skyblip.eu'),
    null,
  );

  const bytes = Uint8Array.of(1, 2, 3, 4);
  const expected = '9f64a747e1b97f131fabb6b447296c9b6f0201e79fb3c5356e6c77e89b6a806a';
  assert.equal(await verifyReleaseBytes(bytes, expected), true);
  assert.equal(await verifyReleaseBytes(bytes, expected.toUpperCase()), true);
  assert.equal(await verifyReleaseBytes(bytes, '0'.repeat(64)), false);
  assert.equal(await verifyReleaseBytes(bytes, null), true);
});

test('skyPost name helpers and single-use device handoff resolve station slugs and install routes', () => {
  assert.equal(isSkypostName('skyPost Deck 000020'), true);
  assert.equal(isSkypostName('activate 0A44 skyPost'), true);
  assert.equal(isSkypostName('skyPost Deck'), true);
  assert.equal(isSkypostName('skyBlip Go 000020'), false);
  assert.equal(isSkypostName('activate 0A44 skyBlip'), false);
  assert.equal(stationSlugOfName('skyPost Deck 000020'), 'post-000020');
  assert.equal(stationSlugOfName('activate 0A44 skyPost'), null);
  assert.equal(stationPathOf({ name: 'skyPost Deck 000020' }), '/briefing/skypost/stations/post-000020');
  assert.equal(stationPathOf({ address: '000020' }), '/briefing/skypost/stations/post-000020');
  assert.equal(stationPathOf({ name: 'activate 0A44 skyPost' }), '/briefing/skypost/install');
  assert.equal(stationPathOf({ address: null }), '/briefing/skypost/install');

  const marker = { name: 'skyPost Deck 000020' };
  handOffStationDevice(marker, { slug: 'post-000020' });
  assert.equal(takeHandedOffStationDevice('post-00012a'), null);
  assert.equal(takeHandedOffStationDevice('post-000020'), marker);
  assert.equal(takeHandedOffStationDevice('post-000020'), null);
});

test('SkypostLink exposes device and ignores late close events from a replaced connection', async () => {
  const stationA = new FakeStation({ usb: false });
  const devA = stationA.bleDevice();
  let staleClose = null;
  const origAdd = devA.addEventListener;
  devA.addEventListener = (type, fn) => {
    if (type === 'gattserverdisconnected') staleClose = fn;
    origAdd(type, fn);
  };
  devA.gatt.disconnect = () => {
    devA.gatt.connected = false;
  };

  const stationB = new FakeStation({ usb: false });
  stationB.address = 0x000020;
  const devB = stationB.bleDevice();
  Object.defineProperty(globalThis, 'navigator', {
    value: { bluetooth: { requestDevice: async () => devA } },
    configurable: true,
    writable: true,
  });

  const { link, until } = harness();
  await link.connect(devA);
  await until(state => state.phase === 'ready' && state.address === '00012A');
  assert.equal(link.device, devA);

  await link.connect(devB);
  await until(state => state.phase === 'ready' && state.address === '000020');
  assert.equal(link.device, devB);

  staleClose();
  assert.equal(link.linked, true);
  assert.equal(link.state.address, '000020');
  link.disconnect();
});

test('SkypostLink disconnects a connection that finishes opening after disconnect was called', async () => {
  const station = new FakeStation({ usb: false });
  const dev = station.bleDevice();
  let releaseConnect;
  let markStarted;
  const connectStarted = new Promise(resolve => (markStarted = resolve));
  const realConnect = dev.gatt.connect;
  dev.gatt.connect = () => {
    markStarted();
    return new Promise(resolve => {
      releaseConnect = () => resolve(realConnect());
    });
  };
  Object.defineProperty(globalThis, 'navigator', {
    value: { bluetooth: { requestDevice: async () => dev } },
    configurable: true,
    writable: true,
  });

  const { link } = harness();
  const pending = link.connect(dev);
  await connectStarted;
  link.disconnect();
  releaseConnect();
  await pending;

  assert.equal(link.linked, false);
  assert.equal(dev.gatt.connected, false);
});

test('SkypostLink blocks all writes when an unassigned station B connects on station A named page', async () => {
  const unassignedB = new FakeStation({ usb: true, activated: false });
  const portB = unassignedB.usbPort();
  Object.defineProperty(globalThis, 'navigator', {
    value: { serial: { getPorts: async () => [portB] } },
    configurable: true,
    writable: true,
  });

  const { link, until } = harness({ expectedSlug: 'post-00012a' });
  await link.connect(usbHandleFor(portB));
  await until(state => state.phase === 'ready');

  assert.equal(link.state.wrongProduct, false);
  assert.equal(link.state.unassignedStation, true);
  assert.equal(link.state.wrongStation, true);
  assert.equal(link.state.canSave, false);
  assert.equal(link.state.canActivate, false);
  assert.equal(link.state.canInstall, false);

  assert.equal(await link.saveSettings({ station_name: 'HIJACK' }), false);
  assert.equal(await link.activate(new FakeServer()), false);
  const skypostImage = signedImage({ major: 0, minor: 5, revision: 0, build: 200 }, 2048, { product: 'skypost' });
  assert.equal(await link.installFirmware(skypostImage), false);
  assert.ok(!unassignedB.commands.includes('set'));
  assert.ok(!unassignedB.commands.includes('challenge'));
  assert.ok(!unassignedB.commands.includes('dfu'));
  link.disconnect();
});

test('SkypostLink blocks writes when live hardware identity does not match expectedDeviceId', async () => {
  const station = new FakeStation({ usb: true });
  const port = station.usbPort();
  Object.defineProperty(globalThis, 'navigator', {
    value: { serial: { getPorts: async () => [port] } },
    configurable: true,
    writable: true,
  });

  const { link, until } = harness();
  const mismatch = new SkypostLink({
    expectedSlug: 'post-00012a',
    expectedDeviceId: 'deadbeefdeadbeef',
    onChange: () => {},
  });
  await mismatch.connect(usbHandleFor(port));
  await new Promise(resolve => setTimeout(resolve, 20));
  assert.equal(mismatch.state.wrongIdentity, true);
  assert.equal(mismatch.state.wrongStation, true);
  assert.equal(mismatch.state.canSave, false);
  assert.equal(mismatch.state.canInstall, false);
  assert.equal(await mismatch.saveSettings({ station_name: 'NOPE' }), false);
  assert.ok(!station.commands.includes('set'));
  mismatch.disconnect();
  void link;
  void until;
});

test('SkypostLink rechecks live identity and session generation after await before sending DFU or writes', async () => {
  const stationA = new FakeStation({ usb: true });
  const portA = stationA.usbPort();
  const stationB = new FakeStation({ usb: true });
  stationB.address = 0x00012a;
  const portB = stationB.usbPort();
  Object.defineProperty(globalThis, 'navigator', {
    value: { serial: { getPorts: async () => [portA, portB] } },
    configurable: true,
    writable: true,
  });

  const { link, until } = harness({ expectedSlug: 'post-00012a' });
  await link.connect(usbHandleFor(portA));
  await until(state => state.phase === 'ready' && state.canInstall);
  const targetA = link.target();
  assert.equal(link.matchesTarget(targetA), true);

  // Swap to a new session while a file read / download was awaiting with targetA.
  await link.connect(usbHandleFor(portB));
  await until(state => state.phase === 'ready' && state.canInstall);
  assert.equal(link.matchesTarget(targetA), false);
  const skypostImage = signedImage({ major: 0, minor: 5, revision: 0, build: 200 }, 2048, { product: 'skypost' });
  assert.equal(await link.installFirmware(skypostImage, targetA), false);
  assert.equal(await link.saveSettings({ station_name: 'STALE' }, targetA), false);
  assert.ok(!stationB.commands.includes('dfu'));
  assert.ok(!stationB.commands.includes('set'));

  // Intercept crypto.subtle.digest to simulate a reconnect during await sha256(bytes) inside installFirmware.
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
    const installPromise = link.installFirmware(skypostImage);
    await hashGate;
    await link.connect(usbHandleFor(portA));
    await until(state => state.phase === 'ready' && state.canInstall);
    releaseHash();
    assert.equal(await installPromise, false);
    assert.ok(!stationA.commands.includes('dfu'));
    assert.ok(!stationB.commands.includes('dfu'));
  } finally {
    crypto.subtle.digest = origDigest;
    link.disconnect();
  }
});
