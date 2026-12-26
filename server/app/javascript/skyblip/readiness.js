export function onDesktopLinux(navigator) {
  const platform = navigator?.userAgentData?.platform;
  if (platform !== undefined) return platform === 'Linux';
  const agent = navigator?.userAgent ?? '';
  return /Linux/.test(agent) && !/Android|CrOS/.test(agent);
}

export function onAndroid(navigator = globalThis.navigator) {
  const platform = navigator?.userAgentData?.platform;
  if (platform) return platform === 'Android';
  return /Android/.test(navigator?.userAgent ?? '');
}

export function onChromium(navigator) {
  return Boolean(navigator?.userAgentData?.brands?.some(({ brand }) => brand === 'Chromium'));
}

function isMobile(scope = globalThis) {
  const agent = scope.navigator?.userAgentData;
  const userAgent = scope.navigator?.userAgent ?? '';
  const ipad = /Macintosh/.test(userAgent) && scope.navigator?.maxTouchPoints > 1;
  return Boolean(agent?.mobile) || ['Android', 'iOS'].includes(agent?.platform) || /Android|iPhone|iPad/.test(userAgent) || ipad;
}

export function hasWebSerial(scope = globalThis) {
  return Boolean(scope?.navigator?.serial);
}

export function hasUsbLink(scope = globalThis) {
  return !isMobile(scope) && hasWebSerial(scope);
}

function hasUsbInstall(scope = globalThis) {
  return Boolean(scope.navigator?.serial && typeof scope.showDirectoryPicker === 'function');
}

export function browserSupport(scope = globalThis) {
  if (isMobile(scope)) return 'phone';
  return hasUsbInstall(scope) ? 'usb' : 'other';
}

export function browserProfile(scope = globalThis, { bluetoothReady } = {}) {
  const bluetooth = bluetoothReady ?? Boolean(scope?.navigator?.bluetooth);
  if (isMobile(scope)) return bluetooth ? 'ble' : 'ios';
  const serial = hasWebSerial(scope);
  const picker = typeof scope?.showDirectoryPicker === 'function';
  if (serial && picker) return bluetooth ? 'full' : 'usb';
  if (serial) return 'serial';
  return bluetooth ? 'ble' : 'desktop';
}

export function profileCapabilities(profile, { bluetoothReady } = {}) {
  const bluetooth = profile === 'full' || profile === 'ble' || (profile === 'serial' && Boolean(bluetoothReady));
  const serial = profile === 'full' || profile === 'usb' || profile === 'serial';
  const picker = profile === 'full' || profile === 'usb';
  return {
    profile,
    bluetooth,
    serial,
    picker,
    guidedUf2: picker,
    guidedEsp: serial,
    manualUf2: profile === 'desktop' || profile === 'serial',
    transfer: true,
  };
}

export function productCapabilities(profile, product, options = {}) {
  const base = profileCapabilities(profile, options);
  const esp = product === 'skypost';
  return {
    ...base,
    product,
    running: {
      bluetooth: base.bluetooth,
      usb: base.serial,
      canConnect: base.bluetooth || base.serial,
    },
    factory: {
      writer: esp ? 'esp_rom' : 'uf2',
      guided: esp ? base.guidedEsp : base.guidedUf2,
      manual: esp ? profile === 'desktop' : base.manualUf2,
      transfer: base.transfer,
    },
  };
}

export class BluetoothReadiness {
  #navigator;
  #adapter = 'unknown';
  #listeners = new Set();
  #watching = false;

  constructor(navigator = globalThis.navigator) {
    this.#navigator = navigator;
  }

  get checks() {
    const bluetooth = this.#bluetooth;
    const chromium = onChromium(this.#navigator);
    const flagged = chromium && onDesktopLinux(this.#navigator);
    return {
      flag: flagged ? (bluetooth ? 'ok' : 'missing') : null,
      adapter: bluetooth ? this.#adapter : flagged ? 'unknown' : null,
      remember: !chromium ? null : !bluetooth ? 'unknown' : typeof bluetooth.getDevices === 'function' ? 'ok' : 'missing',
    };
  }

  get linux() {
    return onDesktopLinux(this.#navigator);
  }

  get ready() {
    return Boolean(this.#bluetooth) && this.#adapter !== 'missing';
  }

  get fixable() {
    const { flag, adapter } = this.checks;
    return flag === 'missing' || adapter === 'missing';
  }

  listen(listener) {
    this.#listeners.add(listener);
    this.#watch();
    return () => this.#listeners.delete(listener);
  }

  get #bluetooth() {
    return this.#navigator?.bluetooth ?? null;
  }

  #watch() {
    const bluetooth = this.#bluetooth;
    if (this.#watching || !bluetooth) return;
    this.#watching = true;
    bluetooth.addEventListener?.('availabilitychanged', event => this.#heard(event.value));
    bluetooth.getAvailability?.().then(
      available => this.#heard(available),
      error => console.warn('The browser did not say whether a Bluetooth adapter is present:', error.message),
    );
  }

  #heard(available) {
    const adapter = available ? 'ok' : 'missing';
    if (adapter === this.#adapter) return;
    this.#adapter = adapter;
    for (const listener of this.#listeners) listener(this);
  }
}

let shared = null;

export function bluetoothReadiness() {
  shared ??= new BluetoothReadiness();
  return shared;
}
