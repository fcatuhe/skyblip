import { attestationServer } from '#skyblip/attestation';
import { hasWebBluetooth, permittedDevices, requestDevice } from '#skyblip/ble';
import { bootloaderOf, channelOf, settling, trackOf } from '#skyblip/channel';
import { ActivationWitness, DeviceWitness } from '#skyblip/device_journal';
import { releaseHasUsbLink } from '#skyblip/image';
import { journalOrNull, localStorageOrNull } from '#skyblip/journal';
import { bluetoothReadiness, hasUsbLink } from '#skyblip/readiness';
import { isSkypostName, stationPathOf, stationSlugOf, stationSlugOfName } from '#skyblip/skypost';
import { TabLease } from '#skyblip/tab_lease';
import { LINKED_PHASES, RETURN_EVERY_MS, Updater, productOf } from '#skyblip/update';
import { isSkyblipPort, isUsbHandle, permittedUsbHandles, requestUsbHandle, usbHandleFor } from '#skyblip/usb_link';

export { bluetoothReadiness, hasUsbLink, hasWebBluetooth };

const STORAGE_KEY = 'skyblip.devices.v1';
const BETAS_KEY = 'skyblip.betas.v1';
const PRODUCT_NAME = /^skyBlip (Go\+?|Bravo) ([0-9A-F]+)$/;
const ACTIVATION_NAME = /^activate ([0-9A-F]+) skyBlip$/;
const SLUG = /^(go|bravo|activate)-([0-9a-f]+)$/;
const USB_IDENTITY_TIMEOUT_MS = 5_000;
const TAKEOVER_RELEARN_RETRY_MS = 50;
const TAKEOVER_RELEARN_TIMEOUT_MS = 2_000;
const PROTECTED_PHASES = new Set(['asking', 'confirming', 'uploading', 'installing', 'rebooting']);
const ACTIVATING_PHASES = new Set(['asking', 'confirming', 'registering', 'unlocking']);
const CHOOSER_EVENTS = {
  bluetooth: { picked: 'bluetooth.chooser_picked', closed: 'bluetooth.chooser_closed', failed: 'bluetooth.chooser_failed' },
  usb: { picked: 'usb.chooser_picked', closed: 'usb.chooser_closed', failed: 'usb.chooser_failed' },
};

export function slugFromState(state) {
  const product = productOf(state);
  if (product === 'skypost') return null;
  if (state?.address) return `go-${state.address.toLowerCase()}`;
  const tag = state?.identity?.bluetoothTag;
  if (tag === undefined || tag === null) return null;
  const code = tag.toString(16).toLowerCase().padStart(4, '0');
  if (product === 'go' && state?.settings) return `activate-${code}`;
  if (product === 'bravo') return `bravo-${code}`;
  return null;
}

function skypostRedirect({ handle, address = null, name = null }) {
  const slug = stationSlugOf(address) ?? stationSlugOfName(name);
  const label = name ?? (address ? `skyPost Deck ${address.toUpperCase()}` : 'skyPost');
  return {
    product: 'skypost',
    name: label,
    slug,
    skypostSlug: slug,
    skypostPath: stationPathOf({ address, slug, name }),
    handle,
    linked: false,
    remembered: false,
    state: null,
    disconnect() {
      return Promise.resolve();
    },
  };
}

export function protectFlashNavigation({ document: doc = globalThis.document ?? null, window: win = globalThis.window ?? null } = {}) {
  const vetoReload = event => event.preventDefault();
  const vetoVisit = event => event.preventDefault();
  const warnUnload = event => {
    event.preventDefault();
    event.returnValue = '';
  };
  doc?.addEventListener?.('skyblip:before-reload', vetoReload);
  doc?.addEventListener?.('turbo:before-visit', vetoVisit);
  win?.addEventListener?.('beforeunload', warnUnload);
  return () => {
    doc?.removeEventListener?.('skyblip:before-reload', vetoReload);
    doc?.removeEventListener?.('turbo:before-visit', vetoVisit);
    win?.removeEventListener?.('beforeunload', warnUnload);
  };
}

function displayNameOf(slug, state, fallback = null) {
  if (slugOf(state?.device) === slug) return state.device;
  if (slug.startsWith('go-') && state?.identity?.variant === 'plus') return `skyBlip Go+ ${slug.slice(3).toUpperCase()}`;
  return fallback ?? nameOf(slug);
}

export function slugOf(name) {
  const product = name?.match(PRODUCT_NAME);
  if (product) return `${product[1].startsWith('Go') ? 'go' : 'bravo'}-${product[2].toLowerCase()}`;
  const activation = name?.match(ACTIVATION_NAME);
  if (activation) return `activate-${activation[1].toLowerCase()}`;
  return null;
}

export function namesOf(slug) {
  const [, kind, tag] = slug.match(SLUG) ?? [];
  const code = tag?.toUpperCase();
  if (kind === 'go') return [`skyBlip Go ${code}`, `skyBlip Go+ ${code}`];
  if (kind === 'bravo') return [`skyBlip Bravo ${code}`];
  if (kind === 'activate') return [`activate ${code} skyBlip`];
  return [];
}

function tagOfSlug(slug) {
  const [, kind, tag] = slug.match(SLUG) ?? [];
  return kind === 'bravo' || kind === 'activate' ? Number.parseInt(tag, 16) : null;
}

function productOfSlug(slug) {
  const [, kind] = slug.match(SLUG) ?? [];
  return kind === 'activate' ? 'go' : kind ?? null;
}

export function installedNames(product, tag) {
  const code = tag?.toString(16).toUpperCase().padStart(4, '0');
  if (product === 'go') return code ? { names: [`activate ${code} skyBlip`], namePrefixes: ['skyBlip Go'] } : { namePrefixes: ['activate', 'skyBlip Go'] };
  return code ? { names: [`skyBlip Bravo ${code}`] } : { namePrefixes: ['skyBlip Bravo'] };
}

export function nameOf(slug) {
  return namesOf(slug)[0] ?? slug;
}

function tapStillActive() {
  return navigator.userActivation?.isActive ?? true;
}

function waitForDisconnectOrDelay(device, ms) {
  return new Promise(resolve => {
    const finish = () => {
      clearTimeout(timer);
      device?.removeEventListener?.('gattserverdisconnected', finish);
      resolve();
    };
    const timer = setTimeout(finish, ms);
    if (device?.gatt?.connected && typeof device.addEventListener === 'function') {
      device.addEventListener('gattserverdisconnected', finish, { once: true });
    }
  });
}

function newestOf({ upgrade, file, running }, track, before) {
  if (upgrade === true) return { newest: file.version, newestRelease: file.track === 'release' };
  if (upgrade === false) return { newest: running, newestRelease: track === 'release' };
  return { newest: before.newest ?? null, newestRelease: before.newestRelease ?? false };
}

function recordOf(slug, state, before = {}, betas = []) {
  const { running, settings, address } = state;
  const track = trackOf(state, betas) ?? before.track ?? null;
  const usbLink = state.transport === 'usb' ? true
    : state.identity ? Boolean(state.identity.usbLink)
    : state.identityRefused === 'unknown_command' ? false
    : before.usbLink ?? null;
  return {
    slug,
    name: displayNameOf(slug, state, before.name),
    product: productOf(state) ?? before.product ?? null,
    tag: state.identity?.bluetoothTag ?? before.tag ?? null,
    address: address ?? before.address ?? null,
    running: running ?? before.running ?? null,
    usbLink,
    ...newestOf(state, track, before),
    track,
    settings: settings ?? before.settings ?? null,
    aircraftCount: settings ? state.aircraft?.list.length ?? null : before.aircraftCount ?? null,
    pairedTag: settings ? state.pairedTag ?? null : before.pairedTag ?? null,
    channel: before.channel ?? null,
    chosenAt: before.chosenAt ?? null,
    pending: before.pending ?? false,
    seen: before.seen ?? null,
  };
}

export class Unit {
  witness = new DeviceWitness();
  #fleet;
  #updater = null;
  #activator = null;
  #fallbackBluetooth = null;

  constructor(fleet, slug, record = null) {
    this.#fleet = fleet;
    this.slug = slug;
    this.record = record ?? { slug, name: nameOf(slug) };
  }

  get updater() {
    this.#updater ??= this.#fleet.updaterFor(this, null);
    return this.#updater;
  }

  get state() {
    return this.#updater?.state ?? null;
  }

  get name() {
    return displayNameOf(this.slug, this.state, this.record.name);
  }

  get product() {
    return (this.state && productOf(this.state)) ?? this.record.product ?? productOfSlug(this.slug);
  }

  get tag() {
    return this.state?.identity?.bluetoothTag ?? this.record.tag ?? tagOfSlug(this.slug);
  }

  get plus() {
    return this.state?.identity?.variant === 'plus' || this.name.startsWith('skyBlip Go+');
  }

  get pairedTag() {
    return this.state?.settings ? this.state.pairedTag ?? null : this.record.pairedTag ?? null;
  }

  get provisional() {
    return this.slug.startsWith('usb-');
  }

  get remembered() {
    return this.product !== 'skypost' && !this.slug.startsWith('activate-') && !this.provisional && slugOf(this.name) !== null;
  }

  get linked() {
    return LINKED_PHASES.has(this.state?.phase);
  }

  get busy() {
    return ['connecting', 'rebooting'].includes(this.state?.phase);
  }

  get handle() {
    return this.#updater?.bluetoothDevice ?? null;
  }

  get transport() {
    return this.state?.transport ?? (isUsbHandle(this.handle) ? 'usb' : null);
  }

  get usbKnownMissing() {
    if (this.transport === 'usb' || isUsbHandle(this.handle)) return false;
    if (typeof this.state?.identity?.usbLink === 'boolean') return !this.state.identity.usbLink;
    if (typeof this.record?.usbLink === 'boolean') return !this.record.usbLink;
    const known = this.record?.running;
    if (!known || this.record?.track === 'development') return false;
    return !releaseHasUsbLink(known);
  }

  get needsActivation() {
    const state = this.state;
    return Boolean(state?.settings) && state.address === null && productOf(state) === 'go';
  }

  get activating() {
    return Boolean(this.#activator && ACTIVATING_PHASES.has(this.#activator.state?.phase));
  }

  get fallbackBluetooth() {
    return this.#fallbackBluetooth;
  }

  takeFallbackBluetooth() {
    const device = this.#fallbackBluetooth;
    this.#fallbackBluetooth = null;
    return device;
  }

  activator(build) {
    if (!this.#activator) {
      const witness = new ActivationWitness();
      this.#activator = build({ device: this.handle, onChange: state => this.#fleet.activationChanged(this, witness, state) });
    }
    return this.#activator;
  }

  attach(device) {
    if (this.handle === device) return;
    const previous = this.#updater;
    this.#activator = null;
    if (!isUsbHandle(device)) this.#fallbackBluetooth = null;
    this.#updater = this.#fleet.updaterFor(this, device);
    if (previous) this.#fleet.releaseUpdater(previous);
  }

  detach() {
    const previous = this.#updater;
    this.#activator = null;
    this.#updater = null;
    this.#fallbackBluetooth = null;
    if (previous) this.#fleet.releaseUpdater(previous);
  }

  takeOver(other) {
    const previous = this.#updater;
    const previousHandle = previous?.bluetoothDevice ?? null;
    this.#activator = null;
    this.#updater = other.#updater;
    other.#updater = null;
    this.witness = other.witness;
    if (previousHandle && !isUsbHandle(previousHandle) && isUsbHandle(this.#updater?.bluetoothDevice)) {
      this.#fallbackBluetooth = previousHandle;
    }
    if (previous && previous !== this.#updater) this.#fleet.releaseUpdater(previous);
  }

  connect() {
    return this.updater.connect();
  }

  async reconnect() {
    await new Promise(resolve => {
      const finish = () => {
        if (!this.linked) {
          stop();
          resolve();
        }
      };
      const stop = this.#fleet.listen(finish);
      this.disconnect();
      finish();
    });
    return this.#fleet.connectUnit(this);
  }

  disconnect() {
    return this.#updater?.disconnect();
  }

  chooseChannel(channel, now = Date.now()) {
    this.#fleet.chooseChannel(this, channel, now);
  }
}

export class Fleet {
  #storage;
  #units = new Map();
  #listeners = new Set();
  #returnEveryMs;
  #restored = null;
  #seenThisSession = new WeakSet();
  #journal;
  #attestations;
  #betas;
  #usbSeq = 0;
  #watchingSerial = false;
  #merged = new WeakMap();
  #pendingEntries = new WeakMap();
  #automaticUsb = new WeakSet();
  #skypostRedirects = new WeakMap();
  #deferredUsbPorts = new Set();
  #relearning = new WeakMap();
  #flashGuards = new Set();
  #autoUsb = true;
  #tabs;

  constructor({ storage = null, returnEveryMs = RETURN_EVERY_MS, journal = journalOrNull(), attestations = null, tabs = undefined } = {}) {
    this.#storage = storage;
    this.#returnEveryMs = returnEveryMs;
    this.#journal = journal;
    this.#attestations = attestations;
    this.#tabs = tabs === undefined
      ? (globalThis.navigator?.locks ? new TabLease({
          isActive: () => this.holdsLink,
          isBusy: () => this.#anyProtected(),
          onRelease: () => this.disconnectAll(),
        }) : null)
      : tabs;
    for (const record of this.#recall()) this.#units.set(record.slug, new Unit(this, record.slug, record));
    this.#betas = this.#recallBetas();
  }

  get units() {
    return [...this.#units.values()];
  }

  get remembered() {
    return this.units.filter(unit => unit.remembered);
  }

  get hasProtectedWork() {
    return this.#anyProtected();
  }

  get flashing() {
    return this.#flashGuards.size > 0;
  }

  setAutoUsb(enabled) {
    this.#autoUsb = Boolean(enabled);
    if (!this.#autoUsb) this.#deferredUsbPorts.clear();
  }

  get holdsLink() {
    return this.flashing || this.units.some(unit => unit.linked || unit.busy);
  }

  async beginFlash({ document: doc = globalThis.document ?? null, window: win = globalThis.window ?? null } = {}) {
    if (this.#tabs) {
      const { status } = await this.#tabs.claimForConnect({ transport: 'usb' });
      if (status === 'busy') return { ok: false, reason: 'other_tab_busy' };
      if (status === 'usb_held') return { ok: false, reason: 'other_tab_usb' };
    }
    const token = Symbol('flash');
    this.#flashGuards.add(token);
    const releaseNav = protectFlashNavigation({ document: doc, window: win });
    this.#syncTabs();
    this.changed();
    let released = false;
    const release = () => {
      if (released) return;
      released = true;
      releaseNav();
      this.#flashGuards.delete(token);
      this.#syncTabs();
      this.changed();
      this.#drainDeferredUsb();
    };
    return { ok: true, release };
  }

  async disconnectAll() {
    const live = this.units.filter(unit => unit.linked || unit.busy);
    if (live.length === 0) return;
    await Promise.allSettled(live.map(unit => Promise.resolve(unit.disconnect())));
    this.#syncTabs();
  }

  #syncTabs() {
    if (!this.#tabs) return;
    const flash = this.flashing;
    const active = this.holdsLink;
    const usb = flash || this.units.some(unit => (unit.linked || unit.busy) && isUsbHandle(unit.handle));
    this.#tabs.sync({ active, usb, flash });
  }

  async #claimTab(unit, transport, { automatic = false } = {}) {
    if (!this.#tabs) return true;
    if (automatic) return !(await this.#tabs.otherTabActive());
    const { status } = await this.#tabs.claimForConnect({ transport });
    if (status === 'busy') {
      unit.updater.refuse({ key: 'other_tab_busy' });
      return false;
    }
    if (status === 'usb_held' && transport === 'usb') {
      unit.updater.refuse({ key: 'other_tab_usb' });
      return false;
    }
    return true;
  }

  async #connectUnit(unit, transport, { automatic = false, claimed = false } = {}) {
    if (unit.linked) return;
    if (!claimed && !(await this.#claimTab(unit, transport, { automatic }))) return;
    await unit.connect();
    if (transport === 'usb' && !unit.linked && ['usb_unreachable', 'usb_unreachable_linux'].includes(unit.state?.notice?.key) && await this.#tabs?.otherTabHoldsUsb()) {
      unit.updater.refuse({ key: 'other_tab_usb' });
    }
  }

  connectUnit(unit) {
    return this.#connectUnit(unit, isUsbHandle(unit.handle) ? 'usb' : 'ble');
  }

  get betas() {
    return this.#betas;
  }

  knowBetas(builds) {
    if (JSON.stringify(builds) === JSON.stringify(this.#betas)) return;
    this.#betas = builds;
    try {
      this.#storage?.setItem(BETAS_KEY, JSON.stringify(builds));
    } catch (error) {
      console.warn('This browser could not remember the betas:', error.message);
    }
    this.changed();
  }

  chooseChannel(unit, channel, now) {
    const from = channelOf(unit.state, unit.record, this.betas)?.channel ?? null;
    unit.record = { ...unit.record, channel, chosenAt: Math.floor(now / 1000), pending: true };
    this.#remember();
    const state = unit.state;
    this.#journal?.record('device.channel_chosen', {
      from, to: channel, track: trackOf(state, this.betas), bootloader: bootloaderOf(state?.image), held: Boolean(state?.channel), device_id: state?.identity?.deviceId,
    }, { device: unit.slug });
    this.#settle(unit, state);
    this.changed();
  }

  unit(slug) {
    return this.#units.get(slug) ?? null;
  }

  listen(listener) {
    this.#listeners.add(listener);
    return () => this.#listeners.delete(listener);
  }

  changed() {
    this.#syncTabs();
    for (const listener of this.#listeners) listener(this);
  }

  activationChanged(unit, witness, state) {
    this.#record(unit, witness.witness(state));
    this.changed();
    this.#drainDeferredUsb();
  }

  async connectNew({ activation = false, names = [], namePrefixes = [] } = {}) {
    const options = activation ? { namePrefixes: ['activate'] } : { names, namePrefixes };
    const filter = activation ? 'activation' : names.length > 0 || namePrefixes.length > 0 ? 'installed' : 'new';
    const device = await this.#choose('bluetooth', filter, null, options);
    if (!device) return null;
    if (isSkypostName(device.name)) return skypostRedirect({ handle: device, name: device.name });
    const unit = this.#unitFor(device);
    if (!unit.linked) await this.#connectUnit(unit, 'ble');
    if (unit.product === 'skypost') return this.#evictSkypost(unit);
    return unit;
  }

  async connectNewUsb({ port = null, filter = 'new', automatic = false, claimed = false } = {}) {
    const handle = port ? usbHandleFor(port) : await this.#choose('usb', filter);
    if (!handle) return null;
    const unit = this.#usbUnitFor(handle);
    if (automatic && unit.provisional) this.#automaticUsb.add(unit);
    else this.#automaticUsb.delete(unit);
    if (!unit.linked) await this.#connectUnit(unit, 'usb', { automatic, claimed });
    let resolved = this.#resolve(unit);
    if (resolved.linked && resolved.provisional && !this.#skypostRedirects.has(resolved)) {
      await this.#waitForIdentity(resolved);
    }
    resolved = this.#resolve(resolved);
    const redirected = this.#skypostRedirects.get(resolved);
    if (redirected) {
      this.#skypostRedirects.delete(resolved);
      await redirected.closing;
      if (automatic) return null;
      return redirected.claimed ? resolved : skypostRedirect({ handle: redirected.handle, address: redirected.address });
    }
    if (resolved.product === 'skypost') {
      const handoff = await this.#evictSkypost(resolved);
      return automatic ? null : handoff;
    }
    await this.#relearning.get(resolved);
    return this.#resolve(resolved);
  }

  async connect(slug, { via = null } = {}) {
    const unit = this.unit(slug) ?? this.#add(new Unit(this, slug));
    if (via === 'usb') return this.#connectUsb(unit);
    if (isUsbHandle(unit.handle) && !unit.linked && bluetoothReadiness().ready && unit.fallbackBluetooth) {
      unit.attach(unit.takeFallbackBluetooth());
    }
    const skipDisconnectedUsb = isUsbHandle(unit.handle) && !unit.linked && bluetoothReadiness().ready;
    const skipDisconnectedBle = unit.handle && !isUsbHandle(unit.handle) && !unit.linked && !bluetoothReadiness().ready && hasUsbLink();
    const skipHandle = skipDisconnectedUsb || skipDisconnectedBle;
    if (unit.handle && !skipHandle) {
      await this.#connectUnit(unit, isUsbHandle(unit.handle) ? 'usb' : 'ble');
      if (unit.linked || unit.state?.notice?.key !== 'unreachable' || !tapStillActive()) return unit;
    }
    if (!bluetoothReadiness().ready && hasUsbLink()) return this.#connectUsb(unit);
    if (!tapStillActive()) return unit;
    const device = await this.#choose('bluetooth', 'named', slug, { names: namesOf(slug) });
    if (!device) return null;
    unit.attach(device);
    await this.#connectUnit(unit, 'ble');
    return unit;
  }

  async #connectUsb(unit) {
    if (!(await this.#claimTab(unit, 'usb'))) return unit;
    if (isUsbHandle(unit.handle)) {
      await this.#connectUnit(unit, 'usb', { claimed: true });
      if (unit.linked || ['other_tab_busy', 'other_tab_usb'].includes(unit.state?.notice?.key)) return unit;
    }
    const handles = await permittedUsbHandles();
    const free = handles.filter(handle => !this.units.some(other => other.handle === handle && (other.linked || other.busy)));
    let lastFailure = null;
    for (const candidate of free) {
      const connected = await this.connectNewUsb({ port: candidate, automatic: true, claimed: true });
      if (unit.linked) return unit;
      if (connected && !connected.linked) lastFailure = connected;
    }
    if (tapStillActive()) {
      const handle = await this.#choose('usb', 'named', unit.slug);
      if (!handle) return lastFailure ?? null;
      return (await this.connectNewUsb({ port: handle })) ?? unit;
    }
    return lastFailure ?? unit;
  }

  watchSerial() {
    this.#watchSerial();
  }

  restore() {
    this.#restored ??= this.#restore();
    return this.#restored;
  }

  async #restore() {
    this.#watchSerial();
    if (this.#anyProtected() || await this.#tabs?.otherTabActive()) return;
    if (this.#autoUsb) {
      const usbHandles = await permittedUsbHandles();
      const freshUsb = usbHandles.filter(handle => !this.units.some(unit => unit.handle === handle && (unit.linked || unit.busy)));
      await Promise.allSettled(freshUsb.map(handle => this.connectNewUsb({ port: handle, automatic: true })));
    }
    const devices = await permittedDevices();
    const known = devices.filter(device => {
      const unit = this.unit(slugOf(device.name));
      return unit && unit.handle === null && !unit.linked && !unit.busy;
    });
    for (const device of known) this.unit(slugOf(device.name)).attach(device);
    await Promise.allSettled(known.map(device => this.#connectUnit(this.unit(slugOf(device.name)), 'ble', { automatic: true })));
  }

  #watchSerial() {
    if (this.#watchingSerial || !hasUsbLink()) return;
    const serial = globalThis.navigator?.serial;
    if (typeof serial?.addEventListener !== 'function') return;
    this.#watchingSerial = true;
    serial.addEventListener('connect', event => {
      if (!this.#autoUsb) return;
      const port = event.port ?? (event.target !== serial ? event.target : null);
      if (!port || !isSkyblipPort(port)) return;
      if (this.#anyProtected()) {
        this.#deferredUsbPorts.add(port);
        return;
      }
      this.#connectPluggedPort(port);
    });
  }

  #connectPluggedPort(port) {
    if (!port || port.connected === false || !isSkyblipPort(port)) return;
    const handle = usbHandleFor(port);
    const existing = this.units.find(unit => unit.handle === handle);
    if (existing && (existing.linked || existing.busy)) return;
    this.connectNewUsb({ port: handle, automatic: true }).catch(error => console.warn('A plugged-in skyBlip could not connect:', error.message));
  }

  #isProtected(unit) {
    if (unit.activating) return true;
    const state = unit.state;
    if (!state) return false;
    if (PROTECTED_PHASES.has(state.phase)) return true;
    return unit.linked && Boolean(state.attempt?.restarted) && (!state.running || !state.image || state.settling);
  }

  #anyProtected() {
    return this.flashing || this.units.some(unit => this.#isProtected(unit));
  }

  #drainDeferredUsb() {
    if (!this.#autoUsb) {
      this.#deferredUsbPorts.clear();
      return;
    }
    if (this.#deferredUsbPorts.size === 0 || this.#anyProtected()) return;
    const ports = [...this.#deferredUsbPorts];
    this.#deferredUsbPorts.clear();
    for (const port of ports) this.#connectPluggedPort(port);
  }

  forget(slug) {
    const unit = this.unit(slug);
    if (!unit) return;
    unit.disconnect();
    unit.handle?.forget?.().catch(error => console.warn('The browser kept its permission for this device:', error.message));
    this.#journal?.record('device.forgotten', {}, { device: slug });
    this.#units.delete(slug);
    this.#remember();
    this.changed();
  }

  updaterFor(unit, device) {
    const updater = new Updater({
      device,
      returnEveryMs: this.#returnEveryMs,
      attestations: this.#attestations,
      onChange: state => {
        const owner = this.#ownerOf(updater);
        if (owner) this.#heard(owner, state);
      },
    });
    return updater;
  }

  releaseUpdater(updater) {
    updater?.disconnect();
  }

  #ownerOf(updater) {
    for (const unit of this.#units.values()) {
      if (unit.state === updater.state) return unit;
    }
    return null;
  }

  async #choose(via, filter, slug = null, options = undefined) {
    const events = CHOOSER_EVENTS[via];
    const started = performance.now();
    try {
      const picked = via === 'usb' ? await requestUsbHandle() : await requestDevice(options);
      const matched = via === 'usb' ? null : (slugOf(picked.name) ?? stationSlugOfName(picked.name));
      const known = via === 'usb' ? isSkyblipPort(picked.port) : (matched !== null || isSkypostName(picked.name));
      this.#journal?.record(events.picked, {
        filter, lasted_ms: Math.round(performance.now() - started), known,
      }, { device: matched ?? slug });
      return picked;
    } catch (error) {
      const closed = error.name === 'NotFoundError';
      this.#journal?.record(closed ? events.closed : events.failed, {
        filter, error: error.name, detail: error.message, lasted_ms: Math.round(performance.now() - started),
      }, { device: slug });
      if (closed) return null;
      throw error;
    }
  }

  #usbUnitFor(handle) {
    const existing = this.units.find(unit => unit.handle === handle);
    if (existing) return existing;
    const slug = `usb-${++this.#usbSeq}`;
    const unit = this.#add(new Unit(this, slug));
    unit.attach(handle);
    return unit;
  }

  #resolve(unit) {
    return this.#merged.get(unit) ?? unit;
  }

  #waitForIdentity(unit) {
    return new Promise(resolve => {
      const done = () => {
        const current = this.#resolve(unit);
        return !current.provisional || !current.linked || current.state?.notice?.key === 'claimed' || this.#skypostRedirects.has(current);
      };
      if (done()) return resolve();
      const timer = setTimeout(() => {
        stop();
        resolve();
      }, USB_IDENTITY_TIMEOUT_MS);
      const stop = this.listen(() => {
        if (!done()) return;
        clearTimeout(timer);
        stop();
        resolve();
      });
    });
  }

  #matchByIdentity(unit, identity) {
    if (!identity || identity.bluetoothTag === undefined || identity.bluetoothTag === null) return null;
    return this.units.find(other =>
      other !== unit && !other.provisional && (other.linked || other.busy || PROTECTED_PHASES.has(other.state?.phase)) &&
      other.product === identity.product && other.tag === identity.bluetoothTag
    ) ?? null;
  }

  #scheduleRelearn(unit, { previousDevice = null, retryClaimed = false } = {}) {
    const updater = unit.updater;
    const work = this.#relearnAfterTakeover(unit, updater, { previousDevice, retryClaimed })
      .catch(error => console.warn('The USB link could not refresh after takeover:', error.message))
      .finally(() => {
        if (this.#relearning.get(unit) === work) this.#relearning.delete(unit);
      });
    this.#relearning.set(unit, work);
  }

  async #relearnAfterTakeover(unit, updater, { previousDevice, retryClaimed }) {
    const deadline = performance.now() + TAKEOVER_RELEARN_TIMEOUT_MS;
    if (previousDevice?.gatt?.connected) {
      await waitForDisconnectOrDelay(previousDevice, Math.min(TAKEOVER_RELEARN_RETRY_MS, TAKEOVER_RELEARN_TIMEOUT_MS));
    }
    for (;;) {
      if (!unit.linked || unit.updater !== updater) return;
      await updater.relearn({ ifNeeded: true });
      if (!retryClaimed || !unit.linked || unit.updater !== updater) return;
      if (unit.state?.notice?.key !== 'claimed') return;
      const remaining = deadline - performance.now();
      if (remaining <= 0) return;
      await waitForDisconnectOrDelay(previousDevice, Math.min(TAKEOVER_RELEARN_RETRY_MS, remaining));
    }
  }

  #unitFor(device) {
    const slug = slugOf(device.name) ?? `device-${device.id ?? this.#units.size}`;
    const unit = this.unit(slug) ?? this.#add(new Unit(this, slug));
    unit.attach(device);
    return unit;
  }

  #add(unit) {
    this.#units.set(unit.slug, unit);
    this.changed();
    return unit;
  }

  #heard(unit, state) {
    if (unit.provisional) {
      if (productOf(state) === 'skypost') {
        if (this.#automaticUsb.has(unit) || state.settings || state.notice?.key === 'claimed') {
          this.#captureSkypost(unit, state);
          return;
        }
        this.#record(unit, unit.witness.witness(state, { attempted: state.attempt?.version ?? null, record: unit.record, betas: this.betas }));
        this.changed();
        return;
      }
      const canonical = slugFromState(state);
      const matched = (canonical && this.#units.get(canonical)) || this.#matchByIdentity(unit, state.identity);
      if (matched && matched !== unit) {
        const taken = this.#reconcile(unit, matched.slug, matched);
        if (!taken) {
          this.changed();
          return;
        }
        unit = taken;
      } else if (canonical) {
        unit = this.#reconcile(unit, canonical);
      } else if (state.notice?.key === 'claimed' && (state.identity || state.identityRefused || state.phase === 'ready')) {
        unit.disconnect();
        return;
      }
    } else if (isUsbHandle(unit.handle)) {
      const canonical = slugFromState(state);
      const activating = unit.slug.startsWith('activate-') && Boolean(state.address);
      if (productOf(state) === 'skypost' || (canonical && canonical !== unit.slug && !activating)) {
        unit.detach();
        this.changed();
        this.#drainDeferredUsb();
        return;
      }
    }
    if (unit.slug.startsWith('activate-') && state.address) this.#rename(unit, `go-${state.address.toLowerCase()}`);
    this.#record(unit, unit.witness.witness(state, { attempted: state.attempt?.version ?? null, record: unit.record, betas: this.betas }));
    if (unit.provisional && state.phase === 'offline' && !unit.linked) {
      this.#flushPending(unit, null);
      this.#units.delete(unit.slug);
    }
    if (!unit.provisional && state.phase === 'offline' && !state.left && !['usb_upload_lost', 'usb_link_lost'].includes(state.notice?.key) && isUsbHandle(unit.handle) && unit.fallbackBluetooth && bluetoothReadiness().ready) {
      const fallback = unit.takeFallbackBluetooth();
      if (fallback) {
        unit.attach(fallback);
        unit.connect().catch(error => console.warn('Could not return to Bluetooth after USB unplug:', error.message));
      }
    }
    if (unit.remembered && LINKED_PHASES.has(state.phase)) {
      const record = recordOf(unit.slug, state, unit.record, this.betas);
      const changed = JSON.stringify(record) !== JSON.stringify(unit.record);
      unit.record = record;
      if (changed || !this.#seenThisSession.has(unit)) {
        this.#seenThisSession.add(unit);
        unit.record.seen = new Date().toISOString();
        this.#remember();
      }
      this.#settle(unit, state);
    }
    this.changed();
    this.#drainDeferredUsb();
  }

  #captureSkypost(unit, state) {
    if (this.#skypostRedirects.has(unit)) return;
    const address = state.address ?? null;
    const slug = stationSlugOf(address);
    const handle = unit.handle;
    this.#automaticUsb.delete(unit);
    this.#units.delete(unit.slug);
    this.#record(unit, unit.witness.witness(state, { attempted: state.attempt?.version ?? null, record: unit.record, betas: this.betas }));
    this.#flushPending(unit, slug);
    const closing = Promise.resolve(unit.disconnect());
    this.#skypostRedirects.set(unit, { handle, address, closing, claimed: state.notice?.key === 'claimed' });
    this.changed();
    this.#drainDeferredUsb();
  }

  async #evictSkypost(unit) {
    const address = unit.state?.address ?? null;
    const handle = unit.handle;
    this.#automaticUsb.delete(unit);
    this.#units.delete(unit.slug);
    this.#pendingEntries.delete(unit);
    await unit.disconnect();
    this.changed();
    this.#drainDeferredUsb();
    return skypostRedirect({ handle, address, name: handle?.name ?? null });
  }

  #reconcile(unit, canonicalSlug, existing = this.#units.get(canonicalSlug)) {
    if (existing && existing !== unit) {
      if (this.#automaticUsb.has(unit) && this.#isProtected(existing)) {
        this.#automaticUsb.delete(unit);
        this.#units.delete(unit.slug);
        this.#pendingEntries.delete(unit);
        this.#merged.set(unit, existing);
        unit.detach();
        return null;
      }
      const hadLink = existing.linked || existing.busy;
      const previousDevice = !isUsbHandle(existing.handle) ? existing.handle : null;
      this.#automaticUsb.delete(unit);
      this.#units.delete(unit.slug);
      existing.takeOver(unit);
      this.#merged.set(unit, existing);
      this.#flushPending(unit, existing.slug);
      if (hadLink || !existing.state?.settings || existing.state?.notice?.key === 'claimed') {
        this.#scheduleRelearn(existing, { previousDevice, retryClaimed: hadLink });
      }
      return existing;
    }
    this.#automaticUsb.delete(unit);
    this.#rename(unit, canonicalSlug);
    this.#flushPending(unit, canonicalSlug);
    return unit;
  }

  #settle(unit, state) {
    const settle = state && LINKED_PHASES.has(state.phase) ? settling(state, unit.record) : null;
    if (settle?.write && state.phase === 'ready' && !state.task) unit.updater.holdChannel(settle.write);
    if (settle?.sent) unit.record = { ...unit.record, pending: false };
    if (settle?.adopt) unit.record = { ...unit.record, channel: settle.adopt.channel, chosenAt: settle.adopt.at, pending: false };
    if (settle?.sent || settle?.adopt) this.#remember();
  }

  #record(unit, entries) {
    if (entries.length === 0) return;
    if (unit.provisional) {
      const held = this.#pendingEntries.get(unit) ?? [];
      held.push(...entries);
      this.#pendingEntries.set(unit, held);
      return;
    }
    for (const [name, properties] of entries) this.#journal?.record(name, properties, { device: unit.slug });
  }

  #flushPending(unit, device) {
    const held = this.#pendingEntries.get(unit);
    if (!held) return;
    this.#pendingEntries.delete(unit);
    for (const [name, properties] of held) this.#journal?.record(name, properties, { device });
  }

  #rename(unit, slug) {
    this.#units.delete(unit.slug);
    unit.slug = slug;
    unit.record = { ...(this.unit(slug)?.record ?? {}), slug, name: displayNameOf(slug, unit.state) };
    this.#units.set(slug, unit);
  }

  #recallBetas() {
    try {
      const builds = JSON.parse(this.#storage?.getItem(BETAS_KEY) ?? '[]');
      return Array.isArray(builds) ? builds.filter(build => typeof build === 'string') : [];
    } catch (error) {
      console.warn('The betas this browser remembered could not be read:', error.message);
      return [];
    }
  }

  #recall() {
    try {
      const records = JSON.parse(this.#storage?.getItem(STORAGE_KEY) ?? '[]');
      if (!Array.isArray(records)) return [];
      const valid = records.filter(record => SLUG.test(record?.slug) && record?.product !== 'skypost');
      if (valid.length !== records.length) {
        try {
          this.#storage?.setItem(STORAGE_KEY, JSON.stringify(valid));
        } catch {}
      }
      return valid;
    } catch (error) {
      console.warn('The devices this browser remembered could not be read:', error.message);
      return [];
    }
  }

  #remember() {
    try {
      this.#storage?.setItem(STORAGE_KEY, JSON.stringify(this.remembered.map(unit => unit.record)));
    } catch (error) {
      console.warn('This browser could not remember its devices:', error.message);
    }
  }
}

let shared = null;

export function joinFleet(listener) {
  if (!shared) {
    shared = new Fleet({ storage: localStorageOrNull('it will not remember devices'), attestations: attestationServer() });
    bluetoothReadiness().listen(() => shared.changed());
    document.addEventListener('skyblip:before-reload', event => {
      if (shared.holdsLink || shared.hasProtectedWork) event.preventDefault();
    });
  }
  const leave = shared.listen(listener);
  return { fleet: shared, leave };
}
