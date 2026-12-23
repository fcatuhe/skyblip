import { attestationServer } from '#skyblip/attestation';
import { hasWebBluetooth, permittedDevices, requestDevice } from '#skyblip/ble';
import { bootloaderOf, channelOf, settling, trackOf } from '#skyblip/channel';
import { ActivationWitness, DeviceWitness } from '#skyblip/device_journal';
import { journalOrNull, localStorageOrNull } from '#skyblip/journal';
import { bluetoothReadiness, hasUsbLink } from '#skyblip/readiness';
import { LINKED_PHASES, RETURN_EVERY_MS, Updater, productOf } from '#skyblip/update';
import { isSkyblipPort, isUsbHandle, permittedUsbHandles, requestUsbHandle, usbHandleFor } from '#skyblip/usb_link';

export { bluetoothReadiness, hasUsbLink, hasWebBluetooth };

const STORAGE_KEY = 'skyblip.devices.v1';
const BETAS_KEY = 'skyblip.betas.v1';
const PRODUCT_NAME = /^skyBlip (Go\+?|Bravo) ([0-9A-F]+)$/;
const ACTIVATION_NAME = /^activate ([0-9A-F]+) skyBlip$/;
const SLUG = /^(go|bravo|activate)-([0-9a-f]+)$/;
const USB_IDENTITY_TIMEOUT_MS = 5_000;
const ACTIVE_WORK_PHASES = new Set(['asking', 'confirming', 'uploading', 'installing']);

export function slugFromState(state) {
  const product = productOf(state);
  if (state?.address) return `go-${state.address.toLowerCase()}`;
  const tag = state?.identity?.bluetoothTag;
  if (tag === undefined || tag === null) return null;
  const code = tag.toString(16).toLowerCase().padStart(4, '0');
  if (product === 'go' && state?.settings) return `activate-${code}`;
  if (product === 'bravo') return `bravo-${code}`;
  return null;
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

function newestOf({ upgrade, file, running }, track, before) {
  if (upgrade === true) return { newest: file.version, newestRelease: file.track === 'release' };
  if (upgrade === false) return { newest: running, newestRelease: track === 'release' };
  return { newest: before.newest ?? null, newestRelease: before.newestRelease ?? false };
}

function recordOf(slug, state, before = {}, betas = []) {
  const { running, settings, address } = state;
  const track = trackOf(state, betas) ?? before.track ?? null;
  return {
    slug,
    name: displayNameOf(slug, state, before.name),
    product: productOf(state) ?? before.product ?? null,
    tag: state.identity?.bluetoothTag ?? before.tag ?? null,
    address: address ?? before.address ?? null,
    running: running ?? before.running ?? null,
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

  get remembered() {
    return !this.slug.startsWith('activate-') && !this.slug.startsWith('usb-') && slugOf(this.name) !== null;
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

  get needsActivation() {
    const state = this.state;
    return Boolean(state?.settings) && state.address === null && productOf(state) === 'go';
  }

  activator(build) {
    if (!this.#activator) {
      const witness = new ActivationWitness();
      this.#activator = build({ device: this.handle, onChange: state => this.#fleet.activationChanged(this, witness, state) });
    }
    return this.#activator;
  }

  ownsUpdater(updater) {
    return this.#updater === updater;
  }

  attach(device) {
    if (this.handle === device) return;
    const previous = this.#updater;
    this.#activator = null;
    this.#updater = this.#fleet.updaterFor(this, device);
    if (previous) this.#fleet.releaseUpdater(previous);
  }

  detach() {
    const previous = this.#updater;
    this.#activator = null;
    this.#updater = null;
    if (previous) this.#fleet.releaseUpdater(previous);
  }

  takeOver(other) {
    const previous = this.#updater;
    this.#activator = null;
    this.#updater = other.#updater;
    this.witness = other.witness;
    if (previous && previous !== other.#updater) this.#fleet.releaseUpdater(previous);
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
    return this.connect();
  }

  disconnect() {
    this.#updater?.disconnect();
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
  #updaterOwners = new WeakMap();
  #merged = new WeakMap();
  #pendingEntries = new WeakMap();
  #automaticUsb = new WeakSet();

  constructor({ storage = null, returnEveryMs = RETURN_EVERY_MS, journal = journalOrNull(), attestations = null } = {}) {
    this.#storage = storage;
    this.#returnEveryMs = returnEveryMs;
    this.#journal = journal;
    this.#attestations = attestations;
    for (const record of this.#recall()) this.#units.set(record.slug, new Unit(this, record.slug, record));
    this.#betas = this.#recallBetas();
  }

  get units() {
    return [...this.#units.values()];
  }

  get remembered() {
    return this.units.filter(unit => unit.remembered);
  }

  get holdsLink() {
    return this.units.some(unit => unit.linked || unit.busy);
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
    for (const listener of this.#listeners) listener(this);
  }

  activationChanged(unit, witness, state) {
    this.#record(unit, witness.witness(state));
    this.changed();
  }

  async connectNew({ activation = false, names = [], namePrefixes = [] } = {}) {
    const options = activation ? { namePrefixes: ['activate'] } : { names, namePrefixes };
    const device = await this.#choose(options, activation ? 'activation' : names.length > 0 || namePrefixes.length > 0 ? 'installed' : 'new');
    if (!device) return null;
    const unit = this.#unitFor(device);
    if (!unit.linked) await unit.connect();
    return unit;
  }

  async connectNewUsb({ port = null, filter = 'new', automatic = false } = {}) {
    const handle = port ? usbHandleFor(port) : await this.#chooseUsb(filter);
    if (!handle) return null;
    const unit = this.#usbUnitFor(handle);
    if (automatic && unit.slug.startsWith('usb-')) this.#automaticUsb.add(unit);
    else this.#automaticUsb.delete(unit);
    if (!unit.linked) await unit.connect();
    const resolved = this.#resolve(unit);
    if (resolved.linked && resolved.slug.startsWith('usb-')) await this.#waitForIdentity(resolved);
    return this.#resolve(resolved);
  }

  async connect(slug, { via = null } = {}) {
    const unit = this.unit(slug) ?? this.#add(new Unit(this, slug));
    if (via === 'usb') return this.#connectUsb(unit);
    const skipDisconnectedUsb = isUsbHandle(unit.handle) && !unit.linked && bluetoothReadiness().ready;
    if (unit.handle && !skipDisconnectedUsb) {
      await unit.connect();
      if (unit.linked || unit.state?.notice?.key !== 'unreachable' || !tapStillActive()) return unit;
    }
    if ((unit.handle && !skipDisconnectedUsb) || !tapStillActive()) return unit;
    if (!bluetoothReadiness().ready && hasUsbLink()) return this.#connectUsb(unit);
    const device = await this.#choose({ names: namesOf(slug) }, 'named', slug);
    if (!device) return unit;
    unit.attach(device);
    await unit.connect();
    return unit;
  }

  async #connectUsb(unit) {
    if (isUsbHandle(unit.handle)) {
      await unit.connect();
      if (unit.linked) return unit;
    }
    const handles = await permittedUsbHandles();
    const free = handles.filter(handle => !this.units.some(other => other.handle === handle && (other.linked || other.busy)));
    let lastFailure = null;
    for (const candidate of free) {
      const connected = await this.connectNewUsb({ port: candidate });
      if (unit.linked) return unit;
      if (connected && !connected.linked) lastFailure = connected;
    }
    if (tapStillActive()) {
      const handle = await this.#chooseUsb('named', unit.slug);
      if (handle) return (await this.connectNewUsb({ port: handle })) ?? unit;
    }
    return lastFailure ?? unit;
  }

  restore() {
    this.#restored ??= this.#restore();
    return this.#restored;
  }

  async #restore() {
    this.#watchSerial();
    const tasks = [];
    const devices = await permittedDevices();
    const known = devices.filter(device => this.unit(slugOf(device.name))?.handle === null);
    for (const device of known) this.unit(slugOf(device.name)).attach(device);
    tasks.push(...known.map(device => this.unit(slugOf(device.name)).connect()));
    const usbHandles = await permittedUsbHandles();
    const freshUsb = usbHandles.filter(handle => !this.units.some(unit => unit.handle === handle && (unit.linked || unit.busy)));
    tasks.push(...freshUsb.map(handle => this.connectNewUsb({ port: handle, automatic: true })));
    await Promise.allSettled(tasks);
  }

  #watchSerial() {
    if (this.#watchingSerial || !hasUsbLink()) return;
    const serial = globalThis.navigator?.serial;
    if (typeof serial?.addEventListener !== 'function') return;
    this.#watchingSerial = true;
    serial.addEventListener('connect', event => {
      const port = event.port ?? (event.target !== serial ? event.target : null);
      if (!port || !isSkyblipPort(port)) return;
      if (this.units.some(unit => unit.state?.phase === 'rebooting' && isUsbHandle(unit.handle))) return;
      if (this.units.some(unit => ACTIVE_WORK_PHASES.has(unit.state?.phase))) return;
      const handle = usbHandleFor(port);
      const existing = this.units.find(unit => unit.handle === handle);
      if (existing && (existing.linked || existing.busy)) return;
      this.connectNewUsb({ port: handle, automatic: true }).catch(error => console.warn('A plugged-in skyBlip could not connect:', error.message));
    });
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
    const ref = { unit };
    const updater = new Updater({
      device,
      returnEveryMs: this.#returnEveryMs,
      attestations: this.#attestations,
      onChange: state => {
        if (ref.unit && ref.unit.ownsUpdater(updater)) this.#heard(ref.unit, state);
      },
    });
    this.#updaterOwners.set(updater, ref);
    return updater;
  }

  releaseUpdater(updater) {
    if (!updater) return;
    const ref = this.#updaterOwners.get(updater);
    if (ref) ref.unit = null;
    updater.disconnect();
  }

  async #chooseUsb(filter, slug = null) {
    const started = performance.now();
    try {
      const handle = await requestUsbHandle();
      this.#journal?.record('usb.chooser_picked', {
        filter, lasted_ms: Math.round(performance.now() - started), known: isSkyblipPort(handle.port),
      }, { device: slug });
      return handle;
    } catch (error) {
      const closed = error.name === 'NotFoundError';
      this.#journal?.record(closed ? 'usb.chooser_closed' : 'usb.chooser_failed', {
        filter, error: error.name, detail: error.message, lasted_ms: Math.round(performance.now() - started),
      }, { device: slug });
      if (closed) return null;
      throw error;
    }
  }

  async #choose(options, filter, slug = null) {
    const started = performance.now();
    try {
      const device = await requestDevice(options);
      const matched = slugOf(device.name);
      this.#journal?.record('bluetooth.chooser_picked', {
        filter, lasted_ms: Math.round(performance.now() - started), known: matched !== null,
      }, { device: matched ?? slug });
      return device;
    } catch (error) {
      const closed = error.name === 'NotFoundError';
      this.#journal?.record(closed ? 'bluetooth.chooser_closed' : 'bluetooth.chooser_failed', {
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
        return !current.slug.startsWith('usb-') || !current.linked;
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
    if (unit.slug.startsWith('usb-')) {
      const canonical = slugFromState(state);
      if (canonical) unit = this.#reconcile(unit, canonical);
    } else if (isUsbHandle(unit.handle)) {
      const canonical = slugFromState(state);
      const activating = unit.slug.startsWith('activate-') && Boolean(state.address) && canonical === `go-${state.address.toLowerCase()}`;
      if (canonical && canonical !== unit.slug && !activating) {
        unit.detach();
        this.changed();
        return;
      }
      if (canonical) {
        unit.handle.slug = canonical;
        if (state.identity?.deviceId) unit.handle.deviceId = state.identity.deviceId;
      }
    }
    if (unit.slug.startsWith('activate-') && state.address) this.#rename(unit, `go-${state.address.toLowerCase()}`);
    this.#record(unit, unit.witness.witness(state, { attempted: state.attempt?.version ?? null, record: unit.record, betas: this.betas }));
    if (unit.slug.startsWith('usb-') && state.phase === 'offline' && !unit.linked) {
      this.#flushPending(unit, null);
      this.#units.delete(unit.slug);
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
  }

  #reconcile(unit, canonicalSlug) {
    const existing = this.#units.get(canonicalSlug);
    if (existing && existing !== unit) {
      if (this.#automaticUsb.has(unit) && ACTIVE_WORK_PHASES.has(existing.state?.phase)) {
        this.#automaticUsb.delete(unit);
        this.#units.delete(unit.slug);
        this.#pendingEntries.delete(unit);
        this.#merged.set(unit, existing);
        unit.detach();
        return existing;
      }
      this.#automaticUsb.delete(unit);
      this.#units.delete(unit.slug);
      existing.takeOver(unit);
      const owner = this.#updaterOwners.get(existing.updater);
      if (owner) owner.unit = existing;
      if (isUsbHandle(existing.handle)) {
        existing.handle.slug = canonicalSlug;
        if (existing.state?.identity?.deviceId) existing.handle.deviceId = existing.state.identity.deviceId;
      }
      this.#merged.set(unit, existing);
      this.#flushPending(unit, canonicalSlug);
      return existing;
    }
    this.#units.delete(unit.slug);
    unit.slug = canonicalSlug;
    unit.record = { ...(existing?.record ?? {}), slug: canonicalSlug, name: displayNameOf(canonicalSlug, unit.state) };
    if (isUsbHandle(unit.handle)) {
      unit.handle.slug = canonicalSlug;
      if (unit.state?.identity?.deviceId) unit.handle.deviceId = unit.state.identity.deviceId;
    }
    this.#units.set(canonicalSlug, unit);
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
    if (unit.slug.startsWith('usb-')) {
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
      return Array.isArray(records) ? records.filter(record => SLUG.test(record?.slug)) : [];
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
      if (shared.holdsLink) event.preventDefault();
    });
  }
  const leave = shared.listen(listener);
  return { fleet: shared, leave };
}
