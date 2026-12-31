import { attestationServer } from '#skyblip/attestation';
import { Attempts, isFinalOutcome, updateOutcomeOf } from '#skyblip/attempts';
import { hasWebBluetooth, permittedDevices, requestDevice } from '#skyblip/ble';
import { bootloaderOf, channelOf, settling, trackOf } from '#skyblip/channel';
import { ActivationWitness, DeviceWitness } from '#skyblip/device_journal';
import { ForgottenDevices } from '#skyblip/forgotten';
import { releaseHasUsbLink } from '#skyblip/image';
import { journalOrNull, localStorageOrNull } from '#skyblip/journal';
import {
  assignedSlug, canonicalSlug, installedNames, isDeviceSlug, isPendingSlug, isSkypostName, nameOf, namesOf, pendingSlug, productOfSlug, slugOf, tagOfSlug,
} from '#skyblip/names';
import { bluetoothReadiness, hasUsbLink } from '#skyblip/readiness';
import { cachedSettings } from '#skyblip/settings';
import { TabLease } from '#skyblip/tab_lease';
import { LINKED_PHASES, RETURN_EVERY_MS, Updater, productOf } from '#skyblip/update';
import { isSkyblipPort, isUsbHandle, permittedUsbHandles, requestUsbHandle, usbHandleFor } from '#skyblip/usb_link';

export { bluetoothReadiness, hasUsbLink, hasWebBluetooth, installedNames, nameOf, namesOf, slugOf };

const STORAGE_KEY = 'skyblip.devices.v1';
const BETAS_KEY = 'skyblip.betas.v1';
const USB_IDENTITY_TIMEOUT_MS = 5_000;
const TAKEOVER_RELEARN_RETRY_MS = 50;
const TAKEOVER_RELEARN_TIMEOUT_MS = 2_000;
const PROTECTED_PHASES = new Set(['asking', 'confirming', 'uploading', 'installing', 'rebooting']);
const ACTIVATING_PHASES = new Set(['asking', 'confirming', 'registering', 'unlocking']);
const ACTIVATION_STAGE = { asking: 'asked', confirming: 'confirming', registering: 'writing', unlocking: 'proving' };
const INSTALL_STAGE = { asking: 'asked', confirming: 'confirming', uploading: 'writing', installing: 'restarting', rebooting: 'restarting' };
const UNFINISHED_STAGES = new Set(['asked', 'confirming', 'writing', 'interrupted']);
const DISCOVERY_WITHIN_MS = 20_000;
const CHOOSER_EVENTS = {
  bluetooth: { picked: 'bluetooth.chooser_picked', closed: 'bluetooth.chooser_closed', failed: 'bluetooth.chooser_failed' },
  usb: { picked: 'usb.chooser_picked', closed: 'usb.chooser_closed', failed: 'usb.chooser_failed' },
};

export function slugFromState(state) {
  const product = productOf(state);
  if (state?.address && product !== 'bravo') return assignedSlug(product, state.address);
  const tag = state?.identity?.bluetoothTag;
  if (tag === undefined || tag === null) return null;
  if (product === 'bravo') return `bravo-${tag.toString(16).toLowerCase().padStart(4, '0')}`;
  return (product === 'go' || product === 'skypost') && state.settings ? pendingSlug(product, tag) : null;
}

function onTurboPreview() {
  return Boolean(globalThis.document?.documentElement?.hasAttribute?.('data-turbo-preview'));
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

function migrated(record) {
  if (!isDeviceSlug(record?.slug)) return null;
  const misfiled = record.product === 'skypost' && record.slug.startsWith('go-');
  const slug = misfiled ? `post-${record.slug.slice(3)}` : canonicalSlug(record.slug);
  const product = record.product ?? productOfSlug(slug);
  return {
    ...record, slug, name: misfiled ? nameOf(slug) : record.name ?? nameOf(slug),
    ...(record.settings ? { settings: cachedSettings(product, record.settings) } : {}),
  };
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
    deviceId: state.identity?.deviceId ?? before.deviceId ?? null,
    tag: state.identity?.bluetoothTag ?? before.tag ?? null,
    address: address ?? before.address ?? null,
    running: running ?? before.running ?? null,
    usbLink,
    ...newestOf(state, track, before),
    track,
    settings: cachedSettings(productOf(state) ?? before.product ?? productOfSlug(slug), settings) ?? before.settings ?? null,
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
  outcome = null;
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

  get deviceId() {
    return this.state?.identity?.deviceId ?? this.record.deviceId ?? null;
  }

  get pending() {
    return isPendingSlug(this.slug);
  }

  get plus() {
    return this.state?.identity?.variant === 'plus' || this.name.startsWith('skyBlip Go+');
  }

  get pairedTag() {
    return this.state?.settings ? this.state.pairedTag ?? null : this.record.pairedTag ?? null;
  }

  get provisional() {
    return !isDeviceSlug(this.slug);
  }

  get remembered() {
    return !this.provisional && !this.pending && slugOf(this.name) !== null;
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
    return Boolean(state?.settings) && state.address === null && ['go', 'skypost'].includes(productOf(state));
  }

  get verified() {
    return this.linked && !this.provisional && Boolean(this.state.settings) && this.state.notice?.key !== 'claimed';
  }

  get destination() {
    return this.needsActivation || this.pending ? { page: 'setup', step: 'connect', product: this.product } : { page: 'device', path: `/briefing/devices/${this.slug}` };
  }

  can(capability) {
    return this.#updater?.can(capability) ?? false;
  }

  get attempt() {
    return this.#fleet.attempts.of(this);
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
    this.outcome = other.outcome;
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

  async tryAgain(request) {
    if (this.state?.refusedOnDevice || !this.linked) await this.reconnect();
    if (!this.linked || this.state.refusedOnDevice || this.state.notice?.key === 'claimed') return false;
    await request(this.updater);
    return true;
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
  #welcome = new WeakSet();
  #queue = new Map();
  #draining = null;
  #arrivals = new Map();
  #arrivalSeq = 0;
  #forgotten;
  #discovered = false;
  #touched = false;
  #visited = false;
  #relearning = new WeakMap();
  #flashGuards = new Set();
  #autoUsb = true;
  #tabs;

  attempts;

  constructor({ storage = null, returnEveryMs = RETURN_EVERY_MS, journal = journalOrNull(), attestations = null, tabs = undefined } = {}) {
    this.#storage = storage;
    this.#forgotten = new ForgottenDevices({ storage });
    this.attempts = new Attempts({ storage });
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
    if (!this.#autoUsb) this.#dropQueuedUsb();
  }

  get holdsLink() {
    return this.flashing || this.units.some(unit => unit.linked || unit.busy);
  }

  async beginFlash({ document: doc = globalThis.document ?? null, window: win = globalThis.window ?? null } = {}) {
    const token = Symbol('flash');
    if (this.#tabs) {
      const { status } = await this.#tabs.claimForConnect({ transport: 'usb' });
      if (status === 'busy') return { ok: false, reason: 'other_tab_busy' };
      if (status === 'usb_held') return { ok: false, reason: 'other_tab_usb' };
    }
    this.#flashGuards.add(token);
    this.#tabs?.unreserve();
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
      this.#drainQueue();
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
    if (automatic) return this.#tabs.claimQuietly();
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
    try {
      await unit.connect();
    } finally {
      if (!claimed) this.#tabs?.unreserve();
      this.#syncTabs();
    }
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
    return this.#units.get(canonicalSlug(slug)) ?? null;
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
    this.#followActivation(unit, state);
    this.changed();
    this.#drainQueue();
  }

  async connectNew(options = {}) {
    const device = await this.chooseBluetooth(options);
    return device ? this.connectDevice(device) : null;
  }

  chooseBluetooth({ activation = false, names = [], namePrefixes = [], services = [] } = {}) {
    this.#touched = true;
    const options = activation ? { namePrefixes: ['activate'], services } : { names, namePrefixes, services };
    const filter = activation ? 'activation' : names.length > 0 || namePrefixes.length > 0 || services.length > 0 ? 'installed' : 'new';
    return this.#choose('bluetooth', filter, null, options);
  }

  async connectDevice(device) {
    const unit = this.#unitFor(device);
    this.#invite(unit);
    if (!unit.linked) await this.#connectUnit(unit, 'ble');
    return this.#resolve(unit);
  }

  async connectNewUsb({ port = null, filter = 'new', automatic = false, claimed = false } = {}) {
    if (!automatic) this.#touched = true;
    const handle = port ? usbHandleFor(port) : await this.#choose('usb', filter);
    if (!handle) return null;
    const unit = this.#usbUnitFor(handle);
    if (automatic && unit.provisional) this.#automaticUsb.add(unit);
    else this.#automaticUsb.delete(unit);
    if (!automatic) this.#invite(unit);
    if (!unit.linked) await this.#connectUnit(unit, 'usb', { automatic, claimed });
    let resolved = this.#resolve(unit);
    if (resolved.linked && resolved.provisional) await this.#waitForIdentity(resolved);
    resolved = this.#resolve(resolved);
    await this.#relearning.get(resolved);
    return this.#resolve(resolved);
  }

  async connect(slug, { via = null } = {}) {
    this.#touched = true;
    const unit = this.unit(slug) ?? this.#add(new Unit(this, canonicalSlug(slug)));
    this.#invite(unit);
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
    const device = await this.#choose('bluetooth', 'named', slug, { names: namesOf(unit.slug) });
    if (!device) return null;
    unit.attach(device);
    await this.#connectUnit(unit, 'ble');
    return unit;
  }

  async #connectUsb(unit) {
    if (!(await this.#claimTab(unit, 'usb'))) return unit;
    try {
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
        return (await this.connectNewUsb({ port: handle, claimed: true })) ?? unit;
      }
      return lastFailure ?? unit;
    } finally {
      this.#tabs?.unreserve();
      this.#syncTabs();
    }
  }

  watchSerial() {
    this.#watchSerial();
  }

  restore() {
    if (onTurboPreview()) return Promise.resolve();
    this.#restored ??= this.#restore().finally(() => {
      this.#discovered = true;
      this.changed();
    });
    return this.#restored;
  }

  async #restore() {
    this.#watchSerial();
    if (await this.#tabs?.otherTabActive()) return this.#explain({ via: null, key: 'other_tab' });
    if (this.#autoUsb) {
      const free = (await permittedUsbHandles()).filter(handle => !this.#holding(handle));
      if (this.#anyProtected()) for (const handle of free) this.#enqueue('usb', handle);
      else await Promise.allSettled(free.map(handle => this.#arrive({ via: 'usb', target: handle })));
    }
    const known = (await permittedDevices()).filter(device => this.#awaited(device));
    if (this.#anyProtected()) for (const device of known) this.#enqueue('ble', device);
    else await Promise.allSettled(known.map(device => this.#arrive({ via: 'ble', target: device })));
  }

  #holding(handle) {
    return this.units.some(unit => (unit.handle === handle || (unit.handle && unit.handle.port === handle)) && (unit.linked || unit.busy));
  }

  #awaited(device) {
    const unit = this.unit(slugOf(device.name));
    return Boolean(unit) && unit.handle === null && !unit.linked && !unit.busy;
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
      if (this.#anyProtected() || this.#draining) return this.#enqueue('usb', port);
      this.#arrive({ via: 'usb', target: port }).catch(error => console.warn('A plugged-in device could not connect:', error.message));
    });
  }

  get arrivals() {
    return [...this.#arrivals.values()].map(({ id, via, key, slug, name, detail }) => ({ id, via, key, slug, name, detail }));
  }

  dismissArrival(id) {
    if (this.#arrivals.delete(id)) this.changed();
  }

  #explain({ via, key, target = null, slug = null, name = null, detail = null }) {
    this.#settleArrival(target, via);
    const id = ++this.#arrivalSeq;
    this.#arrivals.set(id, { id, via, key, target, slug, name, detail });
    this.changed();
  }

  #settleArrival(target, via = null) {
    for (const [id, arrival] of this.#arrivals) {
      const same = target
        ? arrival.target === target || arrival.target === target?.port || arrival.target?.port === target
        : arrival.target === null && arrival.via === via;
      if (same) this.#arrivals.delete(id);
    }
  }

  #enqueue(via, target) {
    if (this.#queue.has(target)) return;
    this.#queue.set(target, { via, target });
    this.#explain({ via, target, key: 'waiting', name: via === 'ble' ? target.name : null });
    this.#drainQueue();
  }

  #dropQueuedUsb() {
    for (const [target, { via }] of this.#queue) {
      if (via !== 'usb') continue;
      this.#queue.delete(target);
      this.#settleArrival(target);
    }
  }

  #drainQueue() {
    if (this.#draining || this.#queue.size === 0 || this.#anyProtected()) return;
    this.#draining = this.#drain().finally(() => {
      this.#draining = null;
      this.changed();
      this.#drainQueue();
    });
  }

  async #drain() {
    while (this.#queue.size > 0 && !this.#anyProtected()) {
      const [target, entry] = this.#queue.entries().next().value;
      this.#queue.delete(target);
      try {
        await this.#arrive(entry);
      } catch (error) {
        this.#explain({ via: entry.via, target, key: 'failed', detail: error.message });
      }
    }
  }

  async #arrive({ via, target }) {
    this.#settleArrival(target);
    if (this.#holding(target)) return;
    if (via === 'ble') return this.#arriveOverBluetooth(target);
    const port = isUsbHandle(target) ? target.port : target;
    if (port?.connected === false) return this.#explain({ via, target, key: 'unplugged' });
    const handle = usbHandleFor(target);
    if (this.#holding(handle)) return;
    const unit = await this.connectNewUsb({ port: handle, automatic: true });
    if (!unit || [...this.#arrivals.values()].some(arrival => arrival.target === target || arrival.target === handle)) return;
    if (unit.linked && !unit.provisional) return;
    const notice = unit.state?.notice?.key ?? null;
    const key = notice ?? (unit.linked ? 'unidentified' : 'other_tab');
    if (unit.provisional) {
      this.#units.delete(unit.slug);
      await unit.disconnect();
    }
    this.#explain({ via, target: handle, key, detail: unit.state?.notice?.diagnostic ?? null });
  }

  async #arriveOverBluetooth(device) {
    if (!this.#awaited(device)) return;
    const unit = this.unit(slugOf(device.name));
    unit.attach(device);
    await this.#connectUnit(unit, 'ble', { automatic: true });
  }

  get discovery() {
    const probing = this.units.some(unit => unit.provisional || unit.busy || (unit.linked && !unit.state.settings && !unit.state.notice));
    return { settled: this.#discovered && this.#queue.size === 0 && !this.#draining && !probing };
  }

  noteInput() {
    this.#touched = true;
  }

  soleLive() {
    if (this.#touched || !this.discovery.settled || this.#anyProtected() || this.attempts.all.length > 0) return null;
    if ([...this.#arrivals.values()].some(({ key }) => key !== 'forgotten')) return null;
    const rows = this.units.filter(unit => unit.remembered || unit.linked);
    return rows.length === 1 && rows[0].verified ? rows[0] : null;
  }

  async homeDestination({ home = true, preview = onTurboPreview(), intent = false, withinMs = DISCOVERY_WITHIN_MS } = {}) {
    if (preview) return null;
    const first = !this.#visited;
    this.#visited = true;
    if (!first || !home || intent || this.#touched) return null;
    if (!(await this.#discoverySettled(withinMs))) return null;
    const unit = this.soleLive();
    return unit ? { unit, slug: unit.slug, ...unit.destination } : null;
  }

  #discoverySettled(withinMs) {
    return new Promise(resolve => {
      const finish = settled => {
        clearTimeout(timer);
        stop();
        resolve(settled);
      };
      const timer = setTimeout(() => finish(false), withinMs);
      const stop = this.listen(() => this.discovery.settled && finish(true));
      this.restore().then(() => this.discovery.settled && finish(true), () => finish(false));
    });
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

  async forget(slug) {
    const unit = this.unit(slug);
    if (!unit) return;
    this.#touched = true;
    this.#welcome.delete(unit);
    const handles = [unit.handle, unit.takeFallbackBluetooth()].filter(Boolean);
    this.#forgotten.add({ deviceId: unit.deviceId, slug: unit.slug });
    this.attempts.clear(unit.attempt);
    this.#journal?.record('device.forgotten', {}, { device: unit.slug });
    const names = new Set(namesOf(unit.slug));
    const closing = this.release(unit);
    await closing;
    const granted = await permittedDevices().catch(() => []);
    const grants = new Set([...handles, ...granted.filter(device => names.has(device.name))]);
    await Promise.all([...grants].map(revoke));
  }

  release(unit) {
    this.#welcome.delete(unit);
    this.#automaticUsb.delete(unit);
    this.#pendingEntries.delete(unit);
    this.#units.delete(unit.slug);
    const closing = Promise.resolve(unit.disconnect());
    this.#remember();
    this.changed();
    this.#drainQueue();
    return closing;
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
      const matched = via === 'usb' ? null : slugOf(picked.name);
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
        return !current.provisional || !current.linked || current.state?.notice?.key === 'claimed' || !this.#units.has(current.slug);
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
      other.product === identity.product && other.tag === identity.bluetoothTag && !this.#isAnother(other, identity)
    ) ?? null;
  }

  #isAnother(unit, identity) {
    const known = unit.record.deviceId ?? unit.state?.identity?.deviceId;
    return Boolean(known && identity?.deviceId) && known !== identity.deviceId;
  }

  #invite(unit) {
    this.#welcome.add(unit);
    this.#settleArrival(unit.handle);
    this.#settleArrival(null);
  }

  #turnAway(unit, key) {
    const { handle, slug, name } = unit;
    const via = isUsbHandle(handle) ? 'usb' : 'ble';
    if (unit.provisional) {
      this.#automaticUsb.delete(unit);
      this.#units.delete(slug);
      this.#pendingEntries.delete(unit);
      unit.disconnect();
    } else unit.detach();
    this.#explain({ via, target: handle, key, slug: unit.provisional ? null : slug, name: unit.provisional ? null : name });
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
      if ((!unit.linked && !unit.busy) || unit.updater !== updater) return;
      await updater.relearn({ ifNeeded: true });
      if (!retryClaimed || !unit.linked || unit.updater !== updater) return;
      if (unit.state?.notice?.key !== 'claimed') return;
      const remaining = deadline - performance.now();
      if (remaining <= 0) return;
      await waitForDisconnectOrDelay(previousDevice, Math.min(TAKEOVER_RELEARN_RETRY_MS, remaining));
    }
  }

  #unitFor(device) {
    const slug = slugOf(device.name) ?? `ble-${device.id ?? this.#units.size}`;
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
      const canonical = slugFromState(state);
      const seen = { deviceId: state.identity?.deviceId ?? null, slug: canonical };
      if (this.#automaticUsb.has(unit) && (seen.deviceId || canonical) && this.#forgotten.has(seen)) return this.#turnAway(unit, 'forgotten');
      const matched = (canonical && this.#units.get(canonical)) || this.#matchByIdentity(unit, state.identity);
      if (matched && matched !== unit && this.#isAnother(matched, state.identity) && !this.#replaced(matched)) return this.#turnAway(unit, 'same_tag');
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
    } else if (this.#isAnother(unit, state.identity) && LINKED_PHASES.has(state.phase)) {
      const canonical = slugFromState(state);
      if (tagOfSlug(unit.slug) !== null || (canonical && canonical !== unit.slug)) return this.#turnAway(unit, tagOfSlug(unit.slug) === null ? 'other_device' : 'same_tag');
      if (canonical) this.#replaced(unit);
    } else if (isUsbHandle(unit.handle)) {
      const canonical = slugFromState(state);
      const activating = unit.pending && Boolean(state.address) && productOf(state) === unit.product;
      if (canonical && canonical !== unit.slug && !activating) {
        unit.detach();
        this.changed();
        this.#drainQueue();
        return;
      }
    } else if (LINKED_PHASES.has(state.phase) && productOf(state) && productOfSlug(unit.slug) && productOf(state) !== productOfSlug(unit.slug)) {
      unit.detach();
      this.changed();
      this.#drainQueue();
      return;
    }
    if (unit.pending && state.address) this.#rename(unit, assignedSlug(unit.product, state.address));
    if (this.#welcome.has(unit) && !unit.provisional && unit.linked) {
      this.#welcome.delete(unit);
      this.#forgotten.remove(unit);
    }
    this.#followInstall(unit, state);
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
    if (unit.pending && state.identity) unit.record = { ...unit.record, deviceId: state.identity.deviceId, tag: state.identity.bluetoothTag, product: state.identity.product };
    this.changed();
    this.#drainQueue();
  }

  #replaced(unit) {
    if (tagOfSlug(unit.slug) !== null) return false;
    unit.record = { slug: unit.slug, name: unit.name };
    return true;
  }

  #followInstall(unit, state) {
    if (unit.provisional) return;
    if (state.phase === 'connecting') unit.outcome = null;
    const asked = state.attempt;
    const kept = this.attempts.of(unit);
    const following = state.task === 'dfu' || state.task === 'install' || ['installing', 'rebooting'].includes(state.phase);
    const landed = state.phase === 'asking' && state.task === 'install';
    const stage = asked && following ? (landed ? 'restarting' : INSTALL_STAGE[state.phase]) : null;
    if (stage) {
      unit.outcome = null;
      const attempt = kept?.kind === 'update' && kept.expectedVersion === asked.version ? kept : this.attempts.begin({ deviceId: unit.deviceId, slug: unit.slug, kind: 'update', expectedVersion: asked.version, stage });
      this.attempts.advance(attempt, { stage });
      return;
    }
    if (kept?.kind === 'activation' && state.address) this.attempts.clear(kept);
    const install = kept?.kind === 'update' ? kept : null;
    if (install && asked && !asked.restarted) return this.#stopInstall(install, state);
    if (!state.learned || unit.outcome?.final) return;
    const outcome = updateOutcomeOf(install, state);
    if (!outcome) return;
    const unfinished = outcome.key === 'not_installed' && UNFINISHED_STAGES.has(install?.stage);
    const final = !unfinished && isFinalOutcome(outcome);
    unit.outcome = { ...outcome, key: unfinished ? 'not_finished' : outcome.key, final };
    if (final) this.attempts.clear(install);
    else if (install && outcome.key === 'proving') this.attempts.advance(install, { stage: 'proving' });
  }

  #stopInstall(install, state) {
    if (install.stage === 'writing' && ['ready', 'offline'].includes(state.phase)) this.attempts.advance(install, { stage: 'interrupted' });
    else if (state.phase === 'ready' && state.notice && install.stage !== 'interrupted') this.attempts.clear(install);
  }

  #followActivation(unit, state) {
    const kept = this.attempts.of(unit);
    const activation = kept?.kind === 'activation' ? kept : null;
    const stage = ACTIVATION_STAGE[state.phase];
    if (stage && activation) this.attempts.advance(activation, { stage });
    else if (stage) this.attempts.begin({ deviceId: unit.deviceId, slug: unit.slug, kind: 'activation', stage });
    else if (activation && (state.address || (state.phase === 'ready' && state.notice && state.notice.key !== 'activated'))) this.attempts.clear(activation);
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
      if (this.#welcome.has(unit)) this.#welcome.add(existing);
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
    const kept = this.attempts.of(unit);
    this.attempts.advance(kept, { slug });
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
      const kept = new Map();
      for (const record of records.map(migrated)) {
        if (record && !kept.has(record.slug) && !this.#forgotten.has(record)) kept.set(record.slug, record);
      }
      return [...kept.values()];
    } catch (error) {
      console.warn('The devices this browser remembered could not be read:', error.message);
      return [];
    }
  }

  #remember() {
    try {
      this.#storage?.setItem(STORAGE_KEY, JSON.stringify(this.units.filter(unit => unit.remembered && !this.#forgotten.has(unit)).map(unit => unit.record)));
    } catch (error) {
      console.warn('This browser could not remember its devices:', error.message);
    }
  }
}

async function revoke(handle) {
  try {
    await handle.forget?.();
  } catch (error) {
    console.warn('The browser kept its permission for this device:', error.message);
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
