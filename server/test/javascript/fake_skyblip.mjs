import { decode, encode } from '#skyblip/cbor';
import { UUID } from '#skyblip/ble';
import { compareVersions, parseVersion, readImage, versionText } from '#skyblip/image';
import { decodeFrame, encodeFrame, hex } from '#skyblip/link';
import { signedMessage } from '#skyblip/trust';
import { CHANNEL, MAX_PAYLOAD_BYTES, decodeWireFrames, encodeWireFrame } from '#skyblip/wire_frame';
import { PRODUCTION_KEY } from './fake_image.mjs';
import { FakeLogStore } from './fake_log.mjs';

export { PRODUCTION_KEY, imageClass, signedImage } from './fake_image.mjs';

const SMP_HEADER_BYTES = 8;
export const ATT_HEADER_BYTES = 3;
const PREPARE_HEADER_BYTES = 5;
const PREPARE_COUNT = 3;
const MGMT_ERR_EMSGSIZE = 7;
const MGMT_ERR_ENOTSUP = 8;
const MGMT_ERR_EACCESSDENIED = 11;
const IMAGE_GROUP = 1;
export const IMG_MGMT_ERR_INVALID_TLV = 5;
export const IMG_MGMT_ERR_CURRENT_VERSION_IS_NEWER = 27;
export const DEVELOPMENT_KEY = 0xa1;
export const DEFAULTS = { aircraft_type: 1, units: 'nautical', callsign: '', aircraft_address: 0, alarm: 'loud', flarm_id: 0 };
export const BLOB_PIN = '9f86d081884c7d659a2feaa0c55ad015a3bf4f1b2b0b822cd15d6c15b0f00a08';
const DIGEST = /^[0-9a-f]{16}$/;

const tick = () => new Promise(resolve => setImmediate(resolve));

class Characteristic {
  constructor(link, onWrite) {
    this.link = link;
    this.onWrite = onWrite;
    this.listeners = [];
    this.notifying = false;
    this.orphaned = false;
    this.longestAttempt = 0;
  }

  async startNotifications() {
    if (this.link.writing) this.link.overlaps++;
    this.link.writing = true;
    await tick();
    this.link.writing = false;
    if (this.orphaned) return;
    this.notifying = true;
  }

  async stopNotifications() {
    this.notifying = false;
    this.orphaned = false;
  }

  dropped(keepsSession) {
    this.orphaned = keepsSession && this.notifying;
    this.notifying = this.orphaned;
  }

  addEventListener(type, listener) {
    if (type === 'characteristicvaluechanged') this.listeners.push(listener);
  }

  removeEventListener(type, listener) {
    this.listeners = this.listeners.filter(each => each !== listener);
  }

  notify(bytes) {
    if (!this.notifying || this.orphaned) return;
    if (bytes.length > this.link.mtu - ATT_HEADER_BYTES) {
      this.link.refusedNotifications++;
      return;
    }
    const value = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    for (const listener of this.listeners) listener({ target: { value } });
  }

  writeValueWithResponse(bytes) {
    return this.link.write(this, bytes, { long: true });
  }

  writeValueWithoutResponse(bytes) {
    return this.link.write(this, bytes);
  }
}

const AIRCRAFT_FIELDS = ['aircraft_type', 'callsign', 'aircraft_address', 'flarm_id'];
const BLANK_AIRCRAFT = { aircraft_type: 1, callsign: '', aircraft_address: 0, flarm_id: 0 };

function createTransport(kind) {
  return {
    kind,
    connected: false,
    config: null,
    smp: null,
    log: null,
    listeners: [],
    held: new Uint8Array(0),
    writesInPacket: 0,
  };
}

export class FakeSkyblip {
  constructor({
    running = '0.1.0.12',
    image = 'confirmed',
    from = null,
    to = null,
    settings = null,
    imu = BLOB_PIN.slice(0, 16),
    flight = 'ground',
    swapPowered = true,
    bufSize = 2475,
    mtu = 185,
    claimedBy = null,
    smp = true,
    echo = true,
    writeCeiling = mtu - ATT_HEADER_BYTES,
    oversize = 'truncate',
    stored = DEFAULTS,
    verdictFirst = false,
    key = PRODUCTION_KEY,
    downgrade = false,
    bootloaderKeys = null,
    panel = null,
    address = 0x00012a,
    product = 'go',
    variant = 'standard',
    deviceId = '8f3a1c2e9b7d4f60',
    bluetoothTag = 0x5afe,
    release = !downgrade,
    identity = true,
    usbLink = false,
    name = 'skyBlip Go 5B5AFE',
    logStore = new FakeLogStore(),
    installReport = {},
    protocols = product === 'bravo' ? { adsb_version: '0.1.0' } : { adsl_version: '0.1.0', alptas_version: '0.1.0' },
    evictsFlights = 3,
    pairedTag = null,
    pairVerdict = 'paired',
    keepsNotifySessions = false,
    aircraft = null,
    inUse = 0,
    listChangesOnRead = false,
    usedBefore = null,
    channel = null,
  } = {}) {
    Object.assign(this, { running, image, from, to, settings, imu, flight, swapPowered, bufSize, mtu, claimedBy });
    Object.assign(this, { stored: { ...stored }, key, downgrade, bootloaderKeys, panel, address, product, variant, deviceId, bluetoothTag, release, identity, usbLink });
    Object.assign(this, { echo, writeCeiling, oversize, verdictFirst, name, logStore, installReport, protocols, evictsFlights, pairedTag, pairVerdict });
    this.keepsNotifySessions = keepsNotifySessions;
    Object.assign(this, { aircraft: aircraft && aircraft.map(each => ({ ...each })), inUse, usedBefore, revision: 1, listChangesOnRead });
    this.channel = channel;
    this.hasSmp = smp;
    this.ble = createTransport('ble');
    this.usb = createTransport('usb');
    this.claim = null;
    this.currentTransport = null;
    this.uploadWrites = [];
    this.pending = null;
    this.refusedOnDevice = false;
    this.staged = null;
    this.capturing = false;
    this.staleDumps = 0;
    this.linkDropReason = 0;
    this.windowOpen = false;
    this.slot = null;
    this.finished = false;
    this.installHeld = false;
    this.upload = null;
    this.commands = [];
    this.uploadOffsets = [];
    this.longestWrite = 0;
    this.longestAttempt = 0;
    this.longestPacket = 0;
    this.refusedNotifications = 0;
    this.linkDrops = 0;
    this.smallMtuRefusals = 0;
    this.overlaps = 0;
    this.writing = false;
    this.approved = null;
    this.refuseInstall = null;
    this.landedCheck = 'matched';
    this.landing = null;
    this.refuseUpload = null;
    this.refuseAfterPackets = Infinity;
    this.closeWindowAfterPackets = Infinity;
    this.dropAfterPackets = Infinity;
    this.lostReplies = 0;
    this.trustedBrowsers = [];
    this.forgetSession();
  }

  get connected() {
    return this.ble.connected || this.usb.connected;
  }

  set connected(value) {
    this.ble.connected = value;
    if (!value) this.usb.connected = false;
  }

  transportOf(kind) {
    return kind === 'usb' ? this.usb : this.ble;
  }

  defaultTransport() {
    if (this.currentTransport) return this.currentTransport;
    if (this.claim && this[this.claim].connected) return this.claim;
    if (this.usb.connected) return 'usb';
    return 'ble';
  }

  mtuOf(kind) {
    return kind === 'usb' ? MAX_PAYLOAD_BYTES + ATT_HEADER_BYTES : this.mtu;
  }

  forgetSession() {
    this.nonce = null;
    this.proven = null;
    this.sessionTrusted = false;
  }

  install() {
    const fake = this;
    Object.defineProperty(globalThis, 'navigator', {
      value: { bluetooth: { requestDevice: async () => fake.device() } },
      configurable: true,
      writable: true,
    });
    return this;
  }

  device() {
    const fake = this;
    this.ble.config = new Characteristic(this, bytes => this.onConfig(bytes, 'ble'));
    this.ble.smp = new Characteristic(this, bytes => this.onSmp(bytes, 'ble'));
    this.ble.log = new Characteristic(this, bytes => this.onLog(bytes, 'ble'));
    this.config = this.ble.config;
    this.smp = this.ble.smp;
    this.log = this.ble.log;
    const services = {
      [UUID.skyblip]: { [UUID.config]: this.ble.config, [UUID.log]: this.ble.log },
      ...(this.hasSmp ? { [UUID.smp]: { [UUID.smpChr]: this.ble.smp } } : {}),
    };
    const server = {
      async getPrimaryService(uuid) {
        const chars = services[uuid];
        if (!chars) throw new DOMException(`No Services matching UUID ${uuid} found in Device.`, 'NotFoundError');
        return { getCharacteristic: async id => chars[id] };
      },
    };
    return {
      name: this.name,
      addEventListener: (type, listener, options) => {
        if (type === 'gattserverdisconnected') this.ble.listeners.push({ listener, once: Boolean(options?.once) });
      },
      gatt: {
        get connected() {
          return fake.ble.connected;
        },
        connect: async () => {
          fake.ble.connected = true;
          fake.linkUp('ble');
          return server;
        },
        disconnect: () => fake.drop(0x13, 'ble'),
      },
    };
  }

  usbPort({ vendorId = 0x1209, productId = 0x5afe } = {}) {
    const fake = this;
    const port = new EventTarget();
    let controller = null;
    let open = false;
    let dropEntry = null;

    const enqueue = (channel, bytes) => {
      if (!open || !controller) return;
      try {
        controller.enqueue(encodeWireFrame(channel, bytes));
      } catch {}
    };

    const feed = decodeWireFrames(({ channel, payload }) => {
      if (!fake.usb.connected) return;
      if (channel === CHANNEL.config) fake.onConfig(payload, 'usb');
      else if (channel === CHANNEL.log) fake.onLog(payload, 'usb');
      else if (channel === CHANNEL.smp) fake.onSmp(payload, 'usb');
    });

    port.connected = true;
    port.openedWith = null;
    port.signals = [];
    port.forgotten = false;
    port.closedCount = 0;
    port.getInfo = () => ({ usbVendorId: vendorId, usbProductId: productId });
    port.setSignals = async signals => {
      port.signals.push(signals);
    };
    port.forget = async () => {
      port.forgotten = true;
    };
    port.open = async options => {
      if (!port.connected) throw Object.assign(new Error('Port is disconnected.'), { name: 'NetworkError' });
      port.openedWith = options;
      open = true;
      fake.usb.config = { notify: bytes => enqueue(CHANNEL.config, bytes), dropped() {} };
      fake.usb.log = { notify: bytes => enqueue(CHANNEL.log, bytes), dropped() {} };
      fake.usb.smp = { notify: bytes => enqueue(CHANNEL.smp, bytes), dropped() {} };
      port.readable = new ReadableStream({
        start(c) {
          controller = c;
        },
        cancel() {
          open = false;
          controller = null;
        },
      });
      port.writable = new WritableStream({
        write(chunk) {
          feed(chunk);
        },
      });
      dropEntry = {
        listener: () => {
          if (!open) return;
          open = false;
          const c = controller;
          controller = null;
          try {
            c?.close();
          } catch {}
        },
        once: false,
      };
      fake.usb.listeners.push(dropEntry);
      fake.usb.connected = true;
      fake.linkUp('usb');
    };
    port.close = async () => {
      open = false;
      port.closedCount++;
      const c = controller;
      controller = null;
      try {
        c?.close();
      } catch {}
      if (dropEntry) {
        fake.usb.listeners = fake.usb.listeners.filter(each => each !== dropEntry);
        dropEntry = null;
      }
      if (fake.usb.connected) fake.drop(0x13, 'usb');
    };
    port.unplug = () => {
      port.connected = false;
      port.dispatchEvent(new Event('disconnect'));
      port.close();
    };
    return port;
  }

  async write(characteristic, bytes, { long = false } = {}) {
    if (!this.ble.connected) throw new Error('GATT Server is disconnected.');
    if (long && bytes.length > this.mtu - ATT_HEADER_BYTES) return this.longWrite(characteristic, bytes);
    if (this.writing) this.overlaps++;
    this.writing = true;
    this.longestAttempt = Math.max(this.longestAttempt, bytes.length);
    characteristic.longestAttempt = Math.max(characteristic.longestAttempt, bytes.length);
    await tick();
    this.writing = false;
    if (bytes.length > this.writeCeiling && this.oversize === 'reject') throw new Error('GATT operation failed for unknown reason.');
    const landed = Uint8Array.from(bytes.subarray(0, this.writeCeiling));
    this.longestWrite = Math.max(this.longestWrite, landed.length);
    characteristic.onWrite(landed);
  }

  async longWrite(characteristic, bytes) {
    const segment = this.mtu - PREPARE_HEADER_BYTES;
    if (this.writing) this.overlaps++;
    this.writing = true;
    this.longestAttempt = Math.max(this.longestAttempt, Math.min(bytes.length, segment));
    await tick();
    this.writing = false;
    if (Math.ceil(bytes.length / segment) > PREPARE_COUNT) throw new Error('GATT Error: Prepare queue full.');
    this.longestWrite = Math.max(this.longestWrite, Math.min(bytes.length, segment));
    characteristic.onWrite(Uint8Array.from(bytes));
  }

  drop(reason = 0x13, transport = null) {
    const targets = transport ? [this.transportOf(transport)] : [this.ble, this.usb];
    const active = targets.filter(each => each.connected);
    if (active.length === 0) return;
    this.linkDropReason = reason;
    for (const each of active) {
      each.connected = false;
      each.held = new Uint8Array(0);
      each.writesInPacket = 0;
      if (this.claim === each.kind) {
        this.claim = null;
        this.pending = null;
        this.refusedOnDevice = false;
        this.windowOpen = false;
        this.forgetSession();
      }
      for (const characteristic of [each.config, each.smp, each.log]) characteristic?.dropped(this.keepsNotifySessions);
      const snapshot = [...each.listeners];
      each.listeners = each.listeners.filter(entry => !entry.once);
      for (const entry of snapshot) entry.listener();
    }
    if (!this.ble.connected && !this.usb.connected) {
      this.claim = null;
      this.pending = null;
      this.refusedOnDevice = false;
      this.windowOpen = false;
      this.forgetSession();
    }
  }

  linkUp(transport = this.defaultTransport()) {
    setImmediate(() => {
      if (!this.transportOf(transport).connected) return;
      if (this.claimedBy !== null) return;
      if (this.claim !== null && this.claim !== transport) return;
      if (this.image !== 'confirmed' || this.settings) this.sendUpdate({ asked: false, transport });
    });
  }

  reply(fields, { asked = true, transport = this.defaultTransport() } = {}) {
    const link = this.transportOf(transport);
    const frame = encodeFrame(fields);
    const maxPayload = this.mtuOf(transport) - ATT_HEADER_BYTES;
    setImmediate(() => {
      if (!link.connected) return;
      if (this.lostReplies > 0) return this.lostReplies--;
      if (frame.length <= maxPayload) return link.config?.notify(frame);
      this.linkDrops++;
      if (!asked) return;
      this.smallMtuRefusals++;
      link.config?.notify(encodeFrame({ command: 'acknowledgement', acknowledge: false, reason: 'small_mtu' }));
    });
  }

  channelFields() {
    if (!this.channel) return {};
    return { firmware_channel: this.channel.held ?? 'none', ...(this.channel.at ? { firmware_channel_at: this.channel.at } : {}) };
  }

  holdChannel({ firmware_channel: held, firmware_channel_at: at, ...others }, transport = this.defaultTransport()) {
    if (Object.keys(others).length > 0) return this.acknowledge(false, 'invalid', transport);
    this.channel = { held, at };
    return this.acknowledge(true, undefined, transport);
  }

  acknowledge(ok, reason, transport = this.defaultTransport()) {
    this.reply({ command: 'acknowledgement', acknowledge: ok, reason }, { transport });
  }

  onConfig(bytes, transport = 'ble') {
    const previous = this.currentTransport;
    this.currentTransport = transport;
    try {
      this.answer(decodeFrame(bytes), transport);
    } finally {
      this.currentTransport = previous;
    }
  }

  onLog(bytes, transport = 'ble') {
    const link = this.transportOf(transport);
    const maxPayload = this.mtuOf(transport) - ATT_HEADER_BYTES;
    for (const reply of this.logStore.answer(decodeFrame(bytes), maxPayload)) {
      setImmediate(() => link.connected && link.log?.notify(encodeFrame(reply)));
    }
  }

  answer({ command, ...fields }, transport = this.defaultTransport()) {
    this.commands.push(command);
    if (command === 'identity' && this.identity === 'dropped') return;
    if (command === 'identity' && this.identity) return this.sendIdentity(transport);
    if (this.claimedBy !== null) return this.reply({ command: 'acknowledgement', acknowledge: false, reason: 'claimed', by: this.claimedBy }, { transport });
    if (this.claim !== null && this.claim !== transport) return this.reply({ command: 'acknowledgement', acknowledge: false, reason: 'claimed', by: this.claim === 'usb' ? 2 : 1 }, { transport });
    this.claim = transport;
    if (command === 'update') return this.sendUpdate({ transport });
    if (command === 'status') return this.sendStatus(transport);
    if (command === 'get') return this.reply({ command: 'config', version: 1, ...this.addressFields(), ...this.stored, ...this.listFields(), ...(this.pairedTag === null ? {} : { paired_tag: this.pairedTag }), ...this.channelFields() }, { transport });
    if (command === 'aircraft_list' && this.aircraft) return this.listAircraft(fields.index, transport);
    if (command === 'set' && this.channel && 'firmware_channel' in fields) return this.holdChannel(fields, transport);
    if (command === 'pair') return this.askToPair(fields, transport);
    if (command === 'defaults') return this.reply({ command: 'defaults', ...DEFAULTS }, { transport });
    if (command === 'capture') return this.stageCapture(fields, transport);
    if (command === 'diagnostics') return this.sendDiagnostics(transport);
    if (command === 'install_report') return this.reply({ command, ...this.installReport, ...this.landing }, { transport });
    if (command === 'protocols') return this.reply({ command, ...this.protocols }, { transport });
    if (BROWSER_COMMANDS.has(command)) return this.answerBrowser(command, fields, transport);
    if (!['set', 'dfu', 'recovery'].includes(command)) return this.acknowledge(false, 'unknown_command', transport);
    if (this.refusedOnDevice) return this.acknowledge(false, 'refused_on_device', transport);
    if (this.flight === 'airborne' && !(command === 'set' && this.sessionTrusted)) return this.acknowledge(false, 'in_flight', transport);
    if (command !== 'recovery' && !this.swapPowered) return this.acknowledge(false, 'low_power', transport);
    if (command === 'dfu' && !fields.version) return this.acknowledge(false, 'no_version', transport);
    if (command === 'dfu' && this.older(parseVersion(fields.version))) return this.acknowledge(false, 'older', transport);
    if (command === 'dfu') this.approved = fields.version;
    this.pending = command;
    if (command === 'set' && this.aircraft && fields.aircraft_revision !== undefined && fields.aircraft_revision !== this.revision) return this.acknowledge(false, 'aircraft_changed', transport);
    if (command === 'set') this.staged = fields;
    if (this.sessionTrusted && command !== 'recovery') return this.carryOut(transport);
    if (command === 'set') return this.reply({ command: 'acknowledgement', acknowledge: false, pending: true, reason: 'confirm' }, { transport });
    this.reply({ command: 'acknowledgement', acknowledge: false, pending: true, reason: `confirm_${command}` }, { transport });
  }

  async answerBrowser(command, fields, transport = this.defaultTransport()) {
    if (command === 'browser_challenge') {
      this.forgetSession();
      this.nonce = crypto.getRandomValues(new Uint8Array(16));
      return this.reply({ command, nonce: this.nonce }, { transport });
    }
    if (command === 'trust_browser') {
      const nonce = this.nonce;
      this.nonce = null;
      if (!nonce) return this.acknowledge(false, 'no_session', transport);
      if (new TextEncoder().encode(fields.label ?? '').length > 24) return this.acknowledge(false, 'invalid', transport);
      const key = await crypto.subtle.importKey('raw', fields.key, { name: 'Ed25519' }, false, ['verify']);
      if (!(await crypto.subtle.verify({ name: 'Ed25519' }, key, fields.signature, signedMessage(nonce)))) return this.acknowledge(false, 'bad_signature', transport);
      this.proven = { id: hex(fields.key.subarray(0, 8)), label: fields.label ?? '' };
      this.sessionTrusted = this.trustedBrowsers.some(({ id }) => id === this.proven.id);
      return this.acknowledge(this.sessionTrusted, this.sessionTrusted ? 'trusted' : 'untrusted', transport);
    }
    if (!this.sessionTrusted) return this.acknowledge(false, 'untrusted', transport);
    if (command === 'browsers') {
      const entry = this.trustedBrowsers[fields.index];
      const found = entry ? { id: entry.id, label: entry.label } : {};
      return this.reply({ command: 'browser', index: fields.index, count: this.trustedBrowsers.length, ...found }, { transport });
    }
    const id = hex(fields.id);
    const before = this.trustedBrowsers.length;
    this.trustedBrowsers = this.trustedBrowsers.filter(entry => entry.id !== id);
    if (this.trustedBrowsers.length === before) return this.acknowledge(false, 'unknown_browser', transport);
    if (id === this.proven?.id) this.forgetSession();
    this.acknowledge(true, 'forgotten', transport);
  }

  trust(browser) {
    if (this.trustedBrowsers.some(({ id }) => id === browser.id)) return;
    this.trustedBrowsers = [...this.trustedBrowsers, browser].slice(-8);
    this.sessionTrusted = true;
  }

  askToPair({ tag }, transport = this.defaultTransport()) {
    if (this.refusedOnDevice) return this.acknowledge(false, 'refused_on_device', transport);
    if (this.flight === 'airborne') return this.acknowledge(false, 'in_flight', transport);
    if (this.product === 'bravo') {
      if (!this.sessionTrusted) return this.acknowledge(false, 'untrusted', transport);
      this.armedFor = tag;
      return this.acknowledge(true, 'pair', transport);
    }
    this.pending = 'pair';
    this.staged = tag;
    if (this.sessionTrusted) return this.carryOut(transport);
    this.reply({ command: 'acknowledgement', acknowledge: false, pending: true, reason: 'confirm_pair' }, { transport });
  }

  stageCapture({ profile }, transport = this.defaultTransport()) {
    if (this.refusedOnDevice) return this.acknowledge(false, 'refused_on_device', transport);
    if (this.flight === 'airborne') return this.acknowledge(false, 'in_flight', transport);
    const stop = profile === 'stop';
    if (this.capturing && !stop) return this.acknowledge(false, 'capturing', transport);
    if (!this.capturing && stop) return this.acknowledge(false, 'not_capturing', transport);
    this.pending = 'capture';
    this.staged = profile;
    this.reply({ command: 'acknowledgement', acknowledge: false, pending: true, reason: 'confirm_capture' }, { transport });
  }

  sendDiagnostics(transport = this.defaultTransport()) {
    const armed = this.staleDumps > 0 ? !this.capturing : this.capturing;
    this.staleDumps = Math.max(0, this.staleDumps - 1);
    const groups = [['system', { uptime_s: 120, reset: 'power_on', link_drop_reason: this.linkDropReason }], ['capture', {
      armed, ...(armed ? { profile: this.staged ?? 'full' } : {}), session: armed ? 1785628800 : 0,
      records: armed ? 960 : 0, records_dropped: 0, sectors: 0, keeps_s: 0, takes_sectors: 170, evicts_flights: this.evictsFlights,
      keeps_full_s: 1926, keeps_power_run_s: 433500,
    }]];
    const payload = this.mtuOf(transport) - ATT_HEADER_BYTES;
    const frames = groups.flatMap(([group, fields]) => {
      const whole = { command: 'diagnostics', group, part: 0, more: true, ...fields };
      if (encodeFrame(whole).length <= payload) return [whole];
      return Object.entries(fields).map(([key, value]) => ({ command: 'diagnostics', group, part: 0, more: true, [key]: value }));
    });
    frames.forEach((frame, part) => Object.assign(frame, { part, more: part < frames.length - 1 }));
    for (const frame of frames) this.reply(frame, { transport });
  }

  addressFields() {
    return { ...(this.address === null ? {} : { address: this.address }), address_mapping_table: 58 };
  }

  takeOff() {
    this.flight = 'airborne';
    if (this.pending) {
      this.pending = null;
      this.acknowledge(false, 'in_flight');
    }
    this.sendStatus();
  }

  land() {
    this.flight = 'ground';
    this.sendStatus();
    if (!this.installHeld) return;
    this.installHeld = false;
    this.installLanded();
  }

  landUpload() {
    if (this.flight === 'airborne') this.installHeld = true;
    else this.installLanded();
  }

  installLanded() {
    this.windowOpen = false;
    const image = readImage(this.slot);
    const refusal = this.landingRefusal(image);
    if (refusal) {
      if (LANDING_REFUSALS.has(refusal)) this.landing = { landed_check: this.landedCheck, ...(image?.key && { staged_key: image.key }) };
      return this.acknowledge(false, refusal);
    }
    this.acknowledge(true, 'install');
    setImmediate(() => setImmediate(() => this.drop(0)));
  }

  landingRefusal(image) {
    if (this.refuseInstall) return this.refuseInstall;
    if (!image || versionText(image.version) !== this.approved) return 'not_approved';
    const trusted = this.bootloaderKeys ?? (this.key === null ? null : [this.key]);
    if (trusted && !trusted.map(keyName).includes(image.key)) return 'wrong_key';
    return null;
  }

  older(version) {
    return !this.downgrade && compareVersions(version, parseVersion(this.running)) < 0;
  }

  sendUpdate({ asked = true, transport = this.defaultTransport() } = {}) {
    const frame = { command: 'update', image: this.image };
    if (this.image !== 'confirmed') Object.assign(frame, { from: this.from, to: this.to });
    if (this.settings) frame.settings = this.settings;
    if (DIGEST.test(this.imu)) Object.assign(frame, { imu: 'held', imu_digest: this.imu });
    else frame.imu = this.imu;
    frame.swap_powered = this.swapPowered;
    if (this.downgrade) frame.downgrade = true;
    if (this.key !== null) frame.key = keyName(this.key);
    if (this.bootloaderKeys) frame.bootloader_keys = this.bootloaderKeys.map(keyName).join('');
    if (this.panel) frame.panel = this.panel;
    this.reply(frame, { asked, transport });
  }

  sendIdentity(transport = this.defaultTransport()) {
    this.reply({
      command: 'identity', product: this.product, variant: this.variant, version: versionText(parseVersion(this.running)), release: this.release,
      device_id: this.deviceId, bluetooth_tag: this.bluetoothTag,
      ...(this.usbLink ? { usb_link: true } : {}),
    }, { transport });
  }

  sendStatus(transport = this.defaultTransport()) {
    this.reply({
      command: 'status',
      flight: this.flight,
      upload: this.windowOpen && this.flight !== 'airborne',
      battery_percent: this.swapPowered ? 80 : 12,
      charging: false,
      power_level: this.swapPowered ? 'normal' : 'low',
      went_dark_flat: false,
    }, { transport });
  }

  switchOnGo(index) {
    [this.usedBefore, this.inUse] = [this.inUse, index];
    this.revision += 1;
    this.reply({ command: 'status', flight: this.flight, upload: false, charging: false, power_level: 'normal', went_dark_flat: false, aircraft_revision: this.revision });
  }

  press() {
    const remembers = ['set', 'dfu', 'pair'].includes(this.pending) && this.proven;
    this.carryOut();
    if (remembers) this.trust(this.proven);
  }

  listFields() {
    if (!this.aircraft) return {};
    const before = this.usedBefore === null ? {} : { aircraft_used_before: this.usedBefore };
    return { ...this.aircraft[this.inUse], aircraft_count: this.aircraft.length, aircraft_in_use: this.inUse, aircraft_revision: this.revision, ...before };
  }

  listAircraft(index, transport = this.defaultTransport()) {
    if (this.listChangesOnRead) {
      this.listChangesOnRead = false;
      this.revision += 1;
    }
    this.reply({ command: 'aircraft', index, aircraft_count: this.aircraft.length, aircraft_revision: this.revision, ...this.aircraft[index] }, { transport });
  }

  changeList({ command, aircraft_revision: revision, edit_aircraft: edit, add_aircraft: add, use_aircraft: use, delete_aircraft: remove, ...fields }) {
    const aircraft = Object.fromEntries(Object.entries(fields).filter(([key]) => AIRCRAFT_FIELDS.includes(key)));
    Object.assign(this.stored, Object.fromEntries(Object.entries(fields).filter(([key]) => !AIRCRAFT_FIELDS.includes(key))));
    if (add) this.aircraft.push({ ...BLANK_AIRCRAFT, ...aircraft });
    else if (use !== undefined) this.inUse = use;
    else if (remove !== undefined) this.aircraft.splice(remove, 1);
    else if (Object.keys(aircraft).length > 0) Object.assign(this.aircraft[edit ?? this.inUse], aircraft);
    else return;
    this.revision += 1;
  }

  carryOut(transport = this.defaultTransport()) {
    const task = this.pending;
    this.pending = null;
    if (task === 'set' && this.aircraft) {
      this.changeList(this.staged);
      return this.reply({ command: 'acknowledgement', acknowledge: true }, { transport });
    }
    if (task === 'set') {
      Object.assign(this.stored, this.staged);
      return this.reply({ command: 'acknowledgement', acknowledge: true }, { transport });
    }
    if (task === 'capture') {
      this.capturing = this.staged !== 'stop';
      return this.acknowledge(true, 'capture', transport);
    }
    if (task === 'pair') {
      this.acknowledge(true, 'pair', transport);
      return setImmediate(() => {
        if (this.pairVerdict === 'paired') this.pairedTag = this.staged;
        this.acknowledge(this.pairVerdict === 'paired', this.pairVerdict, transport);
      });
    }
    if (task === 'dfu') {
      this.windowOpen = true;
      this.landing = null;
      this.finished = false;
      return this.acknowledge(true, 'dfu', transport);
    }
    this.acknowledge(true, task, transport);
    setImmediate(() => setImmediate(() => this.drop(0)));
  }

  refuse() {
    if (this.pending) this.refusedOnDevice = true;
    this.pending = null;
    this.windowOpen = false;
    this.acknowledge(false, 'cancelled');
  }

  expire() {
    this.pending = null;
    this.acknowledge(false, 'expired');
  }

  push(fields) {
    this.reply(fields, { asked: false });
  }

  onSmp(bytes, transport = 'ble') {
    const link = this.transportOf(transport);
    link.writesInPacket++;
    const joined = new Uint8Array(link.held.length + bytes.length);
    joined.set(link.held);
    joined.set(bytes, link.held.length);
    link.held = joined;
    if (link.held.length < SMP_HEADER_BYTES) return;
    const end = SMP_HEADER_BYTES + ((link.held[2] << 8) | link.held[3]);
    if (link.held.length < end) return;
    const request = link.held.slice(0, end);
    link.held = link.held.slice(end);
    this.longestPacket = Math.max(this.longestPacket, request.length);
    if (request[7] === 1 && ((request[4] << 8) | request[5]) === 1) this.uploadWrites.push(link.writesInPacket);
    link.writesInPacket = 0;
    this.answerSmp(request, transport);
  }

  answerSmp(request, transport = this.defaultTransport()) {
    const op = request[0] & 0x07;
    const group = (request[4] << 8) | request[5];
    const id = request[7];
    const body = decode(request.subarray(SMP_HEADER_BYTES));
    const upload = group === 1 && id === 1 && op === 2;
    let answer;
    if (request.length > this.bufSize) answer = { rc: MGMT_ERR_EMSGSIZE };
    else if (group === 0 && id === 0) answer = this.echo ? { r: body.d } : { rc: MGMT_ERR_ENOTSUP };
    else if (group === 0 && id === 6) answer = { buf_size: this.bufSize, buf_count: 4 };
    else if (group === 1 && id === 0) answer = { images: [{ slot: 0, version: this.running, active: true, confirmed: true }] };
    else if (upload) answer = this.imageUpload(body);
    else answer = { rc: MGMT_ERR_ENOTSUP };
    this.sendSmp(request, answer, transport);
    if (upload && --this.dropAfterPackets === 0) setImmediate(() => this.drop(0x08, transport));
    if (upload && --this.refuseAfterPackets === 0) this.refuse();
  }

  imageUpload({ off, len, sha, data }) {
    if (!this.windowOpen || this.installHeld) return { rc: MGMT_ERR_EACCESSDENIED };
    if (--this.closeWindowAfterPackets === 0) this.windowOpen = false;
    this.uploadOffsets.push(off);
    if (off === 0) {
      if (this.upload && sha && this.upload.sha.join() === sha.join()) return { off: this.upload.off };
      if (this.refuseUpload) return { err: { group: IMAGE_GROUP, rc: this.refuseUpload } };
      const header = readImage(data);
      if (header && this.older(header.version)) return { err: { group: IMAGE_GROUP, rc: IMG_MGMT_ERR_CURRENT_VERSION_IS_NEWER } };
      this.upload = { sha, len, off: 0, classEnd: classEndOf(data) };
      this.slot = new Uint8Array(len);
      this.finished = false;
    }
    if (!this.upload || off !== this.upload.off) return { off: this.upload ? this.upload.off : 0 };
    if (this.refusesProduct(data, off)) return { err: { group: IMAGE_GROUP, rc: IMG_MGMT_ERR_INVALID_TLV } };
    this.slot.set(data, off);
    this.upload.off += data.length;
    const reached = this.upload.off;
    if (reached === this.upload.len) {
      this.finished = true;
      this.upload = null;
      if (this.verdictFirst) this.landUpload();
      else setImmediate(() => this.landUpload());
    }
    return { off: reached };
  }

  refusesProduct(data, off) {
    const { classEnd, len } = this.upload;
    if (classEnd === null || classEnd > len) return true;
    if (off >= classEnd || off + data.length < classEnd) return false;
    return readImage(this.slotWith(data, off)).product !== this.product;
  }

  slotWith(data, off) {
    const slot = Uint8Array.from(this.slot);
    slot.set(data, off);
    return slot;
  }

  sendSmp(request, answer, transport = this.defaultTransport()) {
    const link = this.transportOf(transport);
    const payload = indefiniteMap(answer);
    const packet = new Uint8Array(SMP_HEADER_BYTES + payload.length);
    packet.set(request.subarray(0, SMP_HEADER_BYTES));
    packet[0] = (request[0] & ~0x07) | ((request[0] & 0x07) + 1);
    packet[2] = payload.length >> 8;
    packet[3] = payload.length & 0xff;
    packet.set(payload, SMP_HEADER_BYTES);
    const fragment = this.mtuOf(transport) - ATT_HEADER_BYTES;
    setImmediate(() => {
      for (let at = 0; at < packet.length && link.connected; at += fragment) link.smp?.notify(packet.slice(at, at + fragment));
    });
  }
}

function indefiniteMap(object) {
  const parts = [Uint8Array.of(0xbf)];
  for (const [key, value] of Object.entries(object)) parts.push(encode(key), encode(value));
  parts.push(Uint8Array.of(0xff));
  const out = new Uint8Array(parts.reduce((sum, part) => sum + part.length, 0));
  let at = 0;
  for (const part of parts) {
    out.set(part, at);
    at += part.length;
  }
  return out;
}

function classEndOf(header) {
  const view = new DataView(header.buffer, header.byteOffset, header.byteLength);
  const protectedBytes = view.getUint16(10, true);
  return protectedBytes === 0 ? null : view.getUint16(8, true) + view.getUint32(12, true) + protectedBytes;
}

const LANDING_REFUSALS = new Set(['nothing_staged', 'not_approved', 'wrong_key']);
const BROWSER_COMMANDS = new Set(['browser_challenge', 'trust_browser', 'browsers', 'forget_browser']);

function keyName(byte) {
  return byte.toString(16).padStart(2, '0').repeat(4).toUpperCase();
}
