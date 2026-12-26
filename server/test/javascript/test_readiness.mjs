import test from 'node:test';
import assert from 'node:assert/strict';

import { BluetoothReadiness, browserProfile, browserSupport, hasUsbLink, hasWebSerial, onAndroid, onDesktopLinux, productCapabilities, profileCapabilities } from '#skyblip/readiness';

const CHROME = [{ brand: 'Chromium', version: '142' }, { brand: 'Google Chrome', version: '142' }];

function browser({ platform = 'Linux', brands = CHROME, bluetooth = null } = {}) {
  return { userAgent: 'Mozilla/5.0 (X11; Linux x86_64)', userAgentData: { platform, brands, mobile: false }, ...(bluetooth && { bluetooth }) };
}

function adapter({ present = true, getDevices = false } = {}) {
  const bluetooth = new EventTarget();
  bluetooth.getAvailability = async () => present;
  bluetooth.requestDevice = async () => null;
  if (getDevices) bluetooth.getDevices = async () => [];
  bluetooth.plug = value => bluetooth.dispatchEvent(Object.assign(new Event('availabilitychanged'), { value }));
  return bluetooth;
}

async function settled(readiness) {
  readiness.listen(() => {});
  await new Promise(resolve => setImmediate(resolve));
  return readiness;
}

test('Chrome on Linux without the flag lacks Web Bluetooth, and the adapter waits for it', async () => {
  const readiness = await settled(new BluetoothReadiness(browser()));
  assert.deepEqual(readiness.checks, { flag: 'missing', adapter: 'unknown', remember: 'unknown' });
  assert.equal(readiness.ready, false);
  assert.equal(readiness.fixable, true);
});

test('Chrome on Linux with the flag and an adapter is ready, and names the optional flag still off', async () => {
  const readiness = await settled(new BluetoothReadiness(browser({ bluetooth: adapter() })));
  assert.deepEqual(readiness.checks, { flag: 'ok', adapter: 'ok', remember: 'missing' });
  assert.equal(readiness.ready, true);
  assert.equal(readiness.fixable, false);
});

test('an adapter plugged in later clears the last line and tells the listeners', async () => {
  const bluetooth = adapter({ present: false, getDevices: true });
  const readiness = new BluetoothReadiness(browser({ bluetooth }));
  const heard = [];
  readiness.listen(each => heard.push(each.checks.adapter));
  await new Promise(resolve => setImmediate(resolve));
  assert.deepEqual(readiness.checks, { flag: 'ok', adapter: 'missing', remember: 'ok' });
  assert.equal(readiness.ready, false);
  assert.equal(readiness.fixable, true);

  bluetooth.plug(true);
  assert.deepEqual(heard, ['missing', 'ok']);
  assert.equal(readiness.ready, true);
});

test('an adapter not answered yet does not hold the connect button back', () => {
  const readiness = new BluetoothReadiness(browser({ platform: 'macOS', bluetooth: adapter() }));
  assert.deepEqual(readiness.checks, { flag: null, adapter: 'unknown', remember: 'missing' });
  assert.equal(readiness.ready, true);
});

test('a browser no flag fixes names nothing to switch on', async () => {
  const safari = await settled(new BluetoothReadiness({ userAgent: 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) Safari/605.1.15' }));
  assert.deepEqual(safari.checks, { flag: null, adapter: null, remember: null });
  assert.equal(safari.ready, false);
  assert.equal(safari.fixable, false);

  const firefox = new BluetoothReadiness({ userAgent: 'Mozilla/5.0 (X11; Linux x86_64; rv:140.0) Gecko/20100101 Firefox/140.0' });
  assert.equal(firefox.fixable, false);
});

test('only a desktop Linux counts as Linux', () => {
  assert.equal(onDesktopLinux({ userAgentData: { platform: 'Linux' } }), true);
  assert.equal(onDesktopLinux({ userAgentData: { platform: 'Android' } }), false);
  assert.equal(onDesktopLinux({ userAgentData: { platform: 'Chrome OS' } }), false);
  assert.equal(onDesktopLinux({ userAgent: 'Mozilla/5.0 (Linux; Android 14; Pixel 8)' }), false);
  assert.equal(onDesktopLinux({ userAgent: 'Mozilla/5.0 (X11; Linux x86_64; rv:140.0) Firefox/140.0' }), true);
});

test('only Android counts as Android, whether through userAgentData or userAgent', () => {
  assert.equal(onAndroid({ userAgentData: { platform: 'Android' } }), true);
  assert.equal(onAndroid({ userAgentData: { platform: 'Linux' } }), false);
  assert.equal(onAndroid({ userAgentData: { platform: '' }, userAgent: 'Mozilla/5.0 (Linux; Android 14; Pixel 8)' }), true);
  assert.equal(onAndroid({ userAgent: 'Mozilla/5.0 (Linux; Android 14; Pixel 8) AppleWebKit/537.36 Chrome/159.0.0.0 Mobile Safari/537.36 [FB_IAB/FB4A;FBAV/490.0.0.0;]' }), true);
  assert.equal(onAndroid({ userAgent: 'Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X) AppleWebKit/605.1.15' }), false);
  assert.equal(onAndroid({ userAgent: 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15', maxTouchPoints: 5 }), false);
});

test('installing needs Web Serial and the folder chooser, which only Chrome and Edge on a computer have', () => {
  assert.equal(browserSupport({ navigator: { serial: {} }, showDirectoryPicker: () => {} }), 'usb');
  assert.equal(browserSupport({ navigator: { userAgentData: { mobile: true } } }), 'phone');
  assert.equal(browserSupport({ navigator: { userAgent: 'Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X)' } }), 'phone');
  assert.equal(browserSupport({ navigator: { userAgent: 'Mozilla/5.0 (X11; Linux x86_64; rv:140.0) Gecko/20100101 Firefox/140.0' } }), 'other');
});

test('a phone or a tablet installs from a computer, even when its browser has Web Serial and the folder chooser', () => {
  const usb = { serial: {} };
  const scope = navigator => ({ navigator: { ...usb, ...navigator }, showDirectoryPicker: () => {} });
  assert.equal(browserSupport(scope({ userAgentData: { mobile: false, platform: 'Android' } })), 'phone');
  assert.equal(browserSupport(scope({ userAgentData: { mobile: true, platform: 'Android' } })), 'phone');
  assert.equal(browserSupport(scope({ userAgent: 'Mozilla/5.0 (Linux; Android 14; SM-X710) AppleWebKit/537.36 SamsungBrowser/30.0 Safari/537.36' })), 'phone');
  assert.equal(browserSupport(scope({ userAgentData: { mobile: false, platform: 'Windows' } })), 'usb');
});

test('an iPad, whose Safari says it is a Mac, is a tablet by its touch points, and a Mac is not', () => {
  const safari = 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Safari/605.1.15';
  assert.equal(browserSupport({ navigator: { userAgent: safari, maxTouchPoints: 5 } }), 'phone');
  assert.equal(browserSupport({ navigator: { userAgent: safari, maxTouchPoints: 0 } }), 'other');
});

test('hasUsbLink is true on desktop with Web Serial and false on phones, tablets, or without Web Serial', () => {
  assert.equal(hasWebSerial({ navigator: { serial: {} } }), true);
  assert.equal(hasWebSerial({ navigator: {} }), false);
  assert.equal(hasUsbLink({ navigator: { serial: {}, userAgentData: { platform: 'Linux', mobile: false } } }), true);
  assert.equal(hasUsbLink({ navigator: { serial: {}, userAgentData: { platform: 'Windows', mobile: false } } }), true);
  assert.equal(hasUsbLink({ navigator: { serial: {}, userAgentData: { platform: 'Android', mobile: false } } }), false);
  assert.equal(hasUsbLink({ navigator: { serial: {}, userAgentData: { platform: 'Android', mobile: true } } }), false);
  assert.equal(hasUsbLink({ navigator: { userAgentData: { platform: 'Linux', mobile: false } } }), false);
});

test('browserProfile classifies all six Briefing profiles and their capabilities', () => {
  const desktop = { userAgentData: { platform: 'Linux', mobile: false } };
  assert.equal(browserProfile({ navigator: { ...desktop, bluetooth: {}, serial: {} }, showDirectoryPicker: () => {} }, { bluetoothReady: true }), 'full');
  assert.equal(browserProfile({ navigator: { ...desktop, bluetooth: {}, serial: {} }, showDirectoryPicker: () => {} }, { bluetoothReady: false }), 'usb');
  assert.equal(browserProfile({ navigator: { ...desktop, serial: {} } }, { bluetoothReady: false }), 'serial');
  assert.equal(browserProfile({ navigator: { userAgentData: { platform: 'Android', mobile: true }, bluetooth: {} } }, { bluetoothReady: true }), 'ble');
  assert.equal(browserProfile({ navigator: { userAgent: 'Mozilla/5.0 (X11; Linux x86_64; rv:140.0) Firefox/140.0' } }, { bluetoothReady: false }), 'desktop');
  assert.equal(browserProfile({ navigator: { userAgent: 'Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X) Safari/605.1.15' } }, { bluetoothReady: false }), 'ios');

  assert.deepEqual(profileCapabilities('full'), { profile: 'full', bluetooth: true, serial: true, picker: true, guidedUf2: true, guidedEsp: true, manualUf2: false, transfer: true });
  assert.deepEqual(profileCapabilities('usb'), { profile: 'usb', bluetooth: false, serial: true, picker: true, guidedUf2: true, guidedEsp: true, manualUf2: false, transfer: true });
  assert.deepEqual(profileCapabilities('serial'), { profile: 'serial', bluetooth: false, serial: true, picker: false, guidedUf2: false, guidedEsp: true, manualUf2: true, transfer: true });
  assert.deepEqual(profileCapabilities('ble'), { profile: 'ble', bluetooth: true, serial: false, picker: false, guidedUf2: false, guidedEsp: false, manualUf2: false, transfer: true });
  assert.deepEqual(profileCapabilities('desktop'), { profile: 'desktop', bluetooth: false, serial: false, picker: false, guidedUf2: false, guidedEsp: false, manualUf2: true, transfer: true });
  assert.deepEqual(profileCapabilities('ios'), { profile: 'ios', bluetooth: false, serial: false, picker: false, guidedUf2: false, guidedEsp: false, manualUf2: false, transfer: true });

  const serialSkypost = productCapabilities('serial', 'skypost');
  assert.equal(serialSkypost.factory.writer, 'esp_rom');
  assert.equal(serialSkypost.factory.guided, true);
  assert.equal(serialSkypost.factory.manual, false);
  const serialGo = productCapabilities('serial', 'go');
  assert.equal(serialGo.factory.writer, 'uf2');
  assert.equal(serialGo.factory.guided, false);
  assert.equal(serialGo.factory.manual, true);
  const bleSkypost = productCapabilities('ble', 'skypost');
  assert.equal(bleSkypost.running.bluetooth, true);
  assert.equal(bleSkypost.factory.guided, false);
  assert.equal(bleSkypost.factory.transfer, true);
  const desktopSkypost = productCapabilities('desktop', 'skypost');
  assert.equal(desktopSkypost.running.canConnect, false);
  assert.equal(desktopSkypost.factory.guided, false);
  assert.equal(desktopSkypost.factory.manual, true);
  const iosGo = productCapabilities('ios', 'go');
  assert.equal(iosGo.running.canConnect, false);
  assert.equal(iosGo.factory.guided, false);
  assert.equal(iosGo.factory.manual, false);
  assert.equal(iosGo.factory.transfer, true);
});
