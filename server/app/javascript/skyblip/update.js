import { GATT_WRITE_BYTES, addressOf, hasWebBluetooth } from '#skyblip/ble';
import { compareVersions, fullImageNeeded, parseVersion, readImage, sha256, versionText } from '#skyblip/image';
import { FirmwareAttestation } from '#skyblip/attestation';
import { installReportOf, landingOf } from '#skyblip/install_report';
import { hex } from '#skyblip/link';
import { LogReader, fetchDiagnostics } from '#skyblip/log';
import { onDesktopLinux } from '#skyblip/readiness';
import { aircraftOf, keepsSeveral } from '#skyblip/aircraft';
import { changedSettings, goAlarmOf, settingsFrame, settingsOf, soundsOf, statusOf } from '#skyblip/settings';
import {
  GROUP, RC, SmpClient, SmpError, SmpTimeout, SmpWriteRejected,
  dataRoom, packetBudget, probeWriteBytes, runningVersion, upload,
} from '#skyblip/smp';
import { canConnect, connect, isUsbHandle } from '#skyblip/transport';
import { BrowserTrust, storedBrowserKey } from '#skyblip/trust';

export { hasWebBluetooth };

const IMAGE_REFUSALS = {
  5: 'wrong_product',
  10: 'flash',
  11: 'flash',
  12: 'flash',
  13: 'flash',
  22: 'not_image',
  23: 'not_image',
  27: 'older',
  30: 'too_large',
};

const SMALLER_WRITES = [244, 182, GATT_WRITE_BYTES];

export const LINKED_PHASES = new Set(['ready', 'asking', 'confirming', 'uploading', 'installing']);
const RETURN_WITHIN_MS = 120_000;
const BOOT_SECONDS_WRAP = 2 ** 32 / 1000;
export const RETURN_EVERY_MS = globalThis.__skyblipTestTimings?.returnEveryMs ?? 3_000;
export const VERDICT_WITHIN_MS = 60_000;
export const SNAPSHOT_SETTLED_MS = globalThis.__skyblipTestTimings?.snapshotSettledMs ?? 1_200;
const EXPECTED_DROP = new Set(['installing', 'rebooting', 'recovering']);
const BUSY = new Set(['asking', 'confirming', 'uploading']);
const AWAITING_VERDICT = new Set(['asking', 'confirming']);
const SELF_TIMED_TASKS = new Set(['fetch', 'browsers']);
const NOTED_TASKS = new Set(['set', 'capture', 'pair']);
const LANDING_REFUSALS = new Set(['nothing_staged', 'not_approved', 'wrong_key']);
export const PROTOCOL_NAMES = { adsb: 'ADS-B', adsl: 'ADS-L', alptas: 'ALP-TAS' };
const IDENTITY_REFUSALS = new Set(['unknown_command', 'small_mtu', 'no_version']);
const MOTION_SENSOR_WITHOUT_FIRMWARE = new Set(['missing', 'corrupt']);

class LinkLost extends Error {
  constructor() {
    super('the link dropped');
  }
}

export function noticeOf(error) {
  if (error instanceof SmpError) {
    if (error.group === null && error.rc === RC.accessDenied) return { key: 'window_closed' };
    if (error.group === GROUP.image && IMAGE_REFUSALS[error.rc]) return { key: IMAGE_REFUSALS[error.rc] };
    return { key: 'smp', detail: error.message };
  }
  if (error instanceof SmpTimeout) return { key: 'timeout' };
  if (error instanceof LinkLost || error.cause instanceof LinkLost) return { key: 'link_lost' };
  return { key: 'failed', detail: error.message };
}

function imageOf(reply) {
  return {
    state: reply.image,
    from: reply.from ?? null,
    to: reply.to ?? null,
    settings: reply.settings ?? null,
    swapPowered: reply.swap_powered !== false,
    imu: reply.imu === 'held' ? hex(reply.imu_digest) : reply.imu,
    downgrade: reply.downgrade === true,
    key: reply.key ? hex(reply.key).toUpperCase() : null,
    bootloaderKeys: reply.bootloader_keys ? hex(reply.bootloader_keys).toUpperCase().match(/.{8}/g) : null,
    panel: reply.panel ? hex(reply.panel) : null,
  };
}

function channelOf(reply) {
  if (!('firmware_channel' in reply)) return null;
  return { held: reply.firmware_channel === 'none' ? null : reply.firmware_channel, at: reply.firmware_channel_at ?? 0 };
}

function identityOf(reply) {
  return {
    product: reply.product,
    variant: reply.variant,
    version: reply.version,
    release: reply.release,
    deviceId: hex(reply.device_id),
    bluetoothTag: reply.bluetooth_tag,
    usbLink: reply.usb_link === true,
  };
}

export function trustedKeys(image) {
  return image?.bootloaderKeys ?? (image?.key ? [image.key] : null);
}

export function protocolsOf(reply) {
  return Object.entries(PROTOCOL_NAMES)
    .filter(([stem]) => typeof reply[`${stem}_version`] === 'string')
    .map(([stem, name]) => ({ name, version: reply[`${stem}_version`] }));
}

export function productOf({ identity } = {}) {
  return identity?.product ?? null;
}

function activationOf(reply) {
  return { address: addressOf(reply) };
}

function adviceOf({ image, file }) {
  if (!image) return null;
  const pin = file ? file.pin : image.imu;
  return fullImageNeeded(image.imu, pin) ? 'full' : 'base';
}

function upgradeOf({ file, running }) {
  if (!file || !running) return null;
  return compareVersions(parseVersion(file.version), parseVersion(running)) > 0;
}

export function captureOf(dump, now = Date.now()) {
  const group = dump?.capture;
  if (!group) return null;
  const armed = group.armed === true;
  return {
    armed,
    profile: group.profile ?? null,
    session: group.session ?? 0,
    startedAt: armed ? startedAtOf(group.session ?? 0, dump.system?.uptime_s, now) : null,
    records: group.records ?? 0,
    keeps: group.keeps_s ?? 0,
    takesSectors: group.takes_sectors ?? 0,
    evictsFlights: group.evicts_flights ?? 0,
    keepsFull: group.keeps_full_s ?? 0,
    keepsPowerRun: group.keeps_power_run_s ?? 0,
    keepsModeS: group.keeps_mode_s_s ?? 0,
  };
}

function startedAtOf(session, uptime, now) {
  if (uptime === undefined) return null;
  if (session >= BOOT_SECONDS_WRAP) return session * 1000;
  const since = (uptime - session + BOOT_SECONDS_WRAP) % BOOT_SECONDS_WRAP;
  return now - (since > BOOT_SECONDS_WRAP / 2 ? 0 : Math.round(since * 1000));
}

function percentOf({ sent, total }) {
  return Math.floor(100 * sent / total);
}

function settlingOf({ phase, image }) {
  return phase === 'ready' && (image?.state === 'probation' || image?.imu === 'writing');
}

function motionSensorWithoutFirmwareOf({ image }) {
  return image?.state === 'confirmed' && MOTION_SENSOR_WITHOUT_FIRMWARE.has(image.imu);
}

export class Updater {
  #onChange;
  #device = null;
  #smp = new SmpClient(async bytes => {
    if (!this.#device) throw new LinkLost();
    return this.#device.sendSmp(bytes, this.#writeBytes);
  });
  #packetBytes = null;
  #writeBytes = GATT_WRITE_BYTES;
  #probed = false;
  #running = null;
  #image = null;
  #sha = null;
  #version = null;
  #key = null;
  #product = null;
  #captureProfile = null;
  #log = null;
  #dump = {};
  #dumpAsked = false;
  #dumpPending = false;
  #identityPending = false;
  #reading = null;
  #windowVersion = null;
  #leaving = false;
  #choice = 0;
  #connecting = null;
  #opening = null;
  #relearning = null;
  #bluetoothDevice;
  #returnEveryMs;
  #returnWithinMs;
  #returnTimer = null;
  #verdictTimer = null;
  #rereadTimer = null;
  #rereadAfterMs;
  #trust;
  #attestation;
  #channelTried = null;
  #state = {
    phase: 'offline',
    task: null,
    device: null,
    transport: null,
    image: null,
    identity: null,
    identityRefused: null,
    running: null,
    status: null,
    settings: null,
    aircraft: null,
    keepsSeveral: false,
    channel: null,
    goAlarm: null,
    sounds: null,
    address: null,
    pairedTag: null,
    defaults: null,
    refusedOnDevice: false,
    file: null,
    attempt: null,
    advice: null,
    upgrade: null,
    settling: false,
    motionSensorWithoutFirmware: false,
    progress: null,
    notice: null,
    trust: null,
    browsers: null,
    installReport: null,
    landing: null,
    protocols: null,
    dump: null,
    capture: null,
    fetching: null,
    left: false,
  };

  constructor({ onChange, device = null, returnEveryMs = null, returnWithinMs = RETURN_WITHIN_MS, rereadAfterMs = SNAPSHOT_SETTLED_MS, browserKey = storedBrowserKey, attestations = null }) {
    this.#rereadAfterMs = rereadAfterMs;
    this.#onChange = onChange;
    this.#trust = new BrowserTrust({ send: command => this.#device.sendConfig(command), loadKey: browserKey, onChange: patch => this.#set(patch) });
    this.#attestation = attestations && new FirmwareAttestation({
      send: command => this.#device.sendConfig(command), server: attestations, idle: () => this.#state.phase === 'ready' && !this.#state.task,
    });
    this.#bluetoothDevice = device;
    this.#returnEveryMs = returnEveryMs;
    this.#returnWithinMs = returnWithinMs;
  }

  get state() {
    return this.#state;
  }

  get bluetoothDevice() {
    return this.#bluetoothDevice;
  }

  get inFlight() {
    return this.#state.status?.flight === 'airborne';
  }

  connect() {
    if (!canConnect(this.#bluetoothDevice)) return this.#set({ notice: { key: 'no_bluetooth' } });
    if (this.#connecting) return this.#connecting;
    if (this.#device || this.#state.phase === 'connecting') return;
    this.#connecting = this.#connect().finally(() => (this.#connecting = null));
    return this.#connecting;
  }

  refuse(notice) {
    this.#stopReturn();
    this.#set({ phase: 'offline', transport: null, notice });
  }

  async #connect() {
    this.#stopReturn();
    this.#leaving = false;
    const transport = isUsbHandle(this.#bluetoothDevice) ? 'usb' : 'ble';
    this.#set({ phase: 'connecting', transport, notice: null, left: false });
    try {
      await this.#open();
    } catch (error) {
      if (!this.#device && error.name !== 'NotFoundError') this.#bluetoothDevice = null;
      if ((error.name === 'NetworkError' || error.name === 'TimeoutError') && !this.#device) {
        const key = transport === 'usb' ? (onDesktopLinux(globalThis.navigator) ? 'usb_unreachable_linux' : 'usb_unreachable') : 'unreachable';
        return this.#set({ phase: 'offline', transport: null, notice: { key, diagnostic: error.message, stage: error.stage ?? (transport === 'usb' ? 'serial' : 'gatt') } });
      }
      return this.#set({ phase: 'offline', transport: null, notice: error.name === 'NotFoundError' ? null : { ...noticeOf(error), ...(error.stage && { stage: error.stage }) } });
    }
  }

  async #open() {
    this.#opening ??= this.#link().finally(() => (this.#opening = null));
    return this.#opening;
  }

  async #link() {
    const device = await connect({
      device: this.#bluetoothDevice,
      onReply: reply => this.#receive(reply),
      onLog: (frame, bytes, error) => this.#log?.receive(frame, bytes, error),
      onSmp: bytes => this.#smp.receive(bytes),
      onClose: () => this.#closed(),
    });
    this.#bluetoothDevice = device.device;
    if (this.#leaving) {
      await device.release();
      return this.#set({ phase: 'offline', transport: null, left: true });
    }
    if (!device.hasConfig || !device.hasSmp) {
      this.#leaving = true;
      device.disconnect();
      return this.#set({ phase: 'offline', notice: { key: 'not_skyblip' } });
    }
    this.#device = device;
    this.#log = device.hasLog ? new LogReader(fields => device.sendLog(fields)) : null;
    this.#identityPending = true;
    await this.#send({ command: 'identity' });
    if (this.#leaving || !this.#device) return;
    try {
      await this.#trust.prove();
    } catch (error) {
      if (error && typeof error === 'object' && !('stage' in error)) error.stage = 'trust';
      throw error;
    }
    if (this.#leaving || !this.#device) return;
    this.#set({ phase: 'ready', device: device.name, transport: device.kind ?? 'ble' });
    await this.#learn();
  }

  async relearn({ ifNeeded = false } = {}) {
    if (this.#opening) await this.#opening.catch(() => {});
    if (!this.#device) return;
    if (ifNeeded && this.#state.settings && this.#state.notice?.key !== 'claimed') return;
    this.#relearning ??= this.#relearn().finally(() => (this.#relearning = null));
    return this.#relearning;
  }

  async #relearn() {
    if (!this.#device) return;
    this.#set({ notice: null });
    try {
      await this.#trust.prove();
    } catch (error) {
      if (!this.#leaving) this.#fail(error);
      return;
    }
    if (!this.#device || this.#state.notice?.key === 'claimed') return;
    await this.#learn();
  }

  #awaitReturn() {
    const deadline = performance.now() + this.#returnWithinMs;
    const attempt = async () => {
      this.#returnTimer = null;
      if (this.#state.phase !== 'rebooting') return;
      try {
        return await this.#open();
      } catch {
        if (this.#state.phase !== 'rebooting') return;
        if (performance.now() < deadline) this.#returnTimer = setTimeout(attempt, this.#returnEveryMs);
        else this.#set({ phase: 'offline', notice: { key: 'not_back' } });
      }
    };
    this.#returnTimer = setTimeout(attempt, this.#returnEveryMs);
  }

  #stopReturn() {
    clearTimeout(this.#returnTimer);
    this.#returnTimer = null;
  }

  disconnect() {
    this.#leaving = true;
    if (this.#device) return this.#device.disconnect();
    this.#stopReturn();
    if (this.#state.phase === 'rebooting') this.#set({ phase: 'offline' });
    if (this.#connecting) return this.#connecting;
  }

  clearImage() {
    this.#choice++;
    this.#image = null;
    this.#set({ file: null, attempt: null, notice: null });
  }

  async choose(bytes, name, { track = null } = {}) {
    const image = readImage(bytes);
    const choice = ++this.#choice;
    if (!image) {
      this.#image = null;
      return this.#set({ file: null, attempt: null, notice: { key: 'not_image' } });
    }
    const sha = await sha256(bytes);
    if (choice !== this.#choice) return;
    this.#image = bytes;
    this.#sha = sha;
    this.#version = image.version;
    const file = { name, version: versionText(image.version), track, bytes: bytes.length, key: image.key, sha: hex(sha.subarray(0, 8)), ...image.imu };
    this.#key = image.key;
    this.#product = image.product;
    this.#set({ file, attempt: null, notice: this.#needsFull(file) ? { key: 'needs_full' } : null });
  }

  async install() {
    if (!this.#image) return this.#set({ notice: { key: 'no_file' } });
    if (this.inFlight) return this.#set({ notice: { key: 'in_flight' } });
    const refusal = this.#refusal();
    if (refusal) return this.#set({ notice: { key: refusal } });
    const version = versionText(this.#version);
    this.#set({ notice: null, attempt: { version, restarted: false } });
    if (this.#windowVersion === version) return this.#upload();
    this.#windowVersion = null;
    return this.#ask('dfu', { version });
  }

  recover() {
    if (this.inFlight) return this.#set({ notice: { key: 'in_flight' } });
    this.#set({ notice: null });
    return this.#ask('recovery');
  }

  refresh() {
    return this.#send({ command: 'update' });
  }

  saveSettings(values) {
    const changed = changedSettings(this.#state.settings, values);
    if (Object.keys(changed).length === 0) return;
    if (this.inFlight && !this.#trust.trusted) return this.#set({ notice: { key: 'in_flight', during: 'set' } });
    this.#set({ notice: null });
    return this.#ask('set', settingsFrame(changed));
  }

  changeAircraft(change) {
    if (this.inFlight && !this.#trust.trusted) return this.#set({ notice: { key: 'in_flight', during: 'set' } });
    this.#set({ notice: null });
    return this.#ask('set', settingsFrame(change));
  }

  readSettings() {
    return this.#send({ command: 'get' });
  }

  holdChannel({ channel, at }) {
    const asked = { command: 'set', firmware_channel: channel, firmware_channel_at: at };
    const tried = `${channel}@${at}`;
    if (this.#channelTried === tried) return;
    this.#channelTried = tried;
    this.#set({ phase: 'asking', task: 'channel', asked });
    return this.#send(asked);
  }

  pair(tag) {
    if (this.inFlight) return this.#set({ notice: { key: 'in_flight', during: 'pair' } });
    if (productOf(this.#state) === 'bravo' && !this.#trust.trusted) return this.#set({ notice: { key: 'untrusted', during: 'pair' } });
    this.#set({ notice: null });
    return this.#ask('pair', { tag });
  }

  orderCapture(profile) {
    if (this.inFlight) return this.#set({ notice: { key: 'in_flight', during: 'capture' } });
    this.#captureProfile = profile;
    this.#set({ notice: null });
    return this.#ask('capture', { profile });
  }

  readDiagnostics() {
    this.#dumpAsked = true;
    this.#dumpPending = true;
    return this.#send({ command: 'diagnostics' });
  }

  async fetchCapture({ upTo = Infinity } = {}) {
    if (this.#state.phase !== 'ready' || !this.#log) return null;
    this.#set({ phase: 'asking', task: 'fetch', fetching: { at: 0, total: null }, notice: null });
    try {
      const fetched = await fetchDiagnostics(this.#log, { upTo, onProgress: (at, total) => this.#set({ fetching: { at, total } }) });
      if (this.#state.task === 'fetch') this.#set({ phase: 'ready', task: null, fetching: null });
      return fetched;
    } catch (error) {
      if (this.#state.task === 'fetch') this.#set({ phase: this.#device ? 'ready' : 'offline', task: null, fetching: null, notice: { key: error.reason ?? 'failed', detail: error.message, during: 'fetch' } });
      return null;
    }
  }

  listBrowsers() {
    return this.#browsing(() => this.#trust.list());
  }

  forgetBrowsers(ids) {
    return this.#browsing(async () => {
      this.#set({ notice: null });
      const refusal = await this.#trust.forget(ids);
      if (typeof refusal === 'string') this.#set({ notice: { key: refusal, during: 'browsers' } });
    });
  }

  async #browsing(exchange) {
    if (this.#state.phase !== 'ready' || !this.#trust.trusted) return;
    this.#set({ phase: 'asking', task: 'browsers' });
    await exchange();
    if (this.#state.task === 'browsers') this.#set({ phase: 'ready', task: null });
  }

  #refusal() {
    const unit = this.#state.image;
    const product = productOf(this.#state);
    if (this.#product && product && this.#product !== product) return 'wrong_product';
    if (!this.#product && product) return 'unmarked_image';
    const trusted = trustedKeys(unit);
    if (trusted && !trusted.includes(this.#key)) return 'wrong_key';
    if (this.#running && !unit?.downgrade && compareVersions(this.#version, this.#running) < 0) return 'older';
    return null;
  }

  async #learn() {
    if (!this.#device) return;
    if (!this.#state.identity && !this.#state.identityRefused && !this.#identityPending) {
      this.#identityPending = true;
      await this.#send({ command: 'identity' });
    }
    for (const command of ['update', 'install_report', 'protocols', 'status', 'get', 'defaults']) {
      if (!this.#device) return this.#leaving ? undefined : this.#fail(this.#linkLost());
      await this.#send({ command });
    }
    if (!this.#device) return this.#leaving ? undefined : this.#fail(this.#linkLost());
    try {
      this.#packetBytes = await packetBudget(this.#smp);
      this.#running = parseVersion(await runningVersion(this.#smp));
    } catch (error) {
      if (!this.#device && this.#leaving) return;
      return this.#fail(error instanceof LinkLost ? this.#linkLost() : error);
    }
    if (!this.#device) return;
    this.#set({ running: this.#running && versionText(this.#running) });
    await this.listBrowsers();
    if (this.#state.address) this.#attest();
  }

  #attest() {
    this.#attestation?.attest().catch(error => console.error('The unit could not state its firmware:', error));
  }

  #needsFull({ full, pin }) {
    const { image } = this.#state;
    return full === false && Boolean(image) && fullImageNeeded(image.imu, pin);
  }

  async #send(command) {
    if (!this.#device) {
      if (this.#leaving) return;
      return this.#set({ phase: 'offline', task: null, notice: this.#noticeDuring(this.#state.task, { key: this.#lostKey() }) });
    }
    try {
      await this.#device.sendConfig(command);
    } catch (error) {
      if (!this.#leaving) this.#fail(this.#device ? error : this.#linkLost());
    }
  }

  #readCaptureChange() {
    clearTimeout(this.#rereadTimer);
    this.#rereadTimer = setTimeout(() => this.readDiagnostics(), this.#rereadAfterMs);
    return this.readDiagnostics();
  }

  #ask(task, fields = {}) {
    const asked = { command: task, ...fields };
    this.#set({ phase: 'asking', task, asked });
    return this.#send(asked);
  }

  #receive(reply) {
    if (!reply || this.#trust.receive(reply) || this.#attestation?.receive(reply)) return;
    if (reply.command !== 'identity' && reply.command !== 'acknowledgement') this.#identityPending = false;
    if (reply.command === 'identity') this.#identified(reply);
    else if (reply.command === 'update') this.#set({ image: imageOf(reply) });
    else if (reply.command === 'status') this.#statused(reply);
    else if (reply.command === 'config') this.#configured(reply);
    else if (reply.command === 'aircraft') this.#listed(reply);
    else if (reply.command === 'defaults') this.#set({ defaults: settingsOf(reply) });
    else if (reply.command === 'install_report') this.#reported(reply);
    else if (reply.command === 'protocols') this.#set({ protocols: protocolsOf(reply) });
    else if (reply.command === 'diagnostics') this.#dumped(reply);
    else if (reply.command === 'acknowledgement') this.#acked(reply);
  }

  #statused(reply) {
    const leftScreenTest = Boolean(this.#state.status?.screenTest) && !reply.screen_test;
    const wasInFlight = this.inFlight;
    this.#set({ status: statusOf(reply) });
    if (this.inFlight !== wasInFlight && this.#state.task === 'install') this.#awaitVerdict();
    if (leftScreenTest) this.#readCaptureChange();
    const listed = this.#state.aircraft;
    if (listed && !this.#reading && reply.aircraft_revision !== undefined && reply.aircraft_revision !== listed.revision) this.#send({ command: 'get' });
  }

  #configured(reply) {
    const several = keepsSeveral(reply);
    this.#set({ settings: settingsOf(reply), keepsSeveral: several, ...(several ? {} : { aircraft: null }), channel: channelOf(reply), goAlarm: goAlarmOf(reply), sounds: soundsOf(reply), pairedTag: reply.paired_tag ?? null, ...activationOf(reply) });
    if (several) this.#readList(reply);
    if (!this.#dumpAsked) this.readDiagnostics();
  }

  #readList({ aircraft_count: count, aircraft_in_use: inUse, aircraft_revision: revision, aircraft_used_before: usedBefore = null }) {
    this.#reading = { count, inUse, revision, usedBefore, list: [] };
    if (count === 0) return this.#listed({ index: 0, aircraft_count: 0, aircraft_revision: revision });
    return this.#send({ command: 'aircraft_list', index: 0 });
  }

  #listed(reply) {
    const reading = this.#reading;
    if (!reading || reply.index !== reading.list.length) return;
    if (reply.aircraft_revision !== reading.revision || reply.aircraft_count !== reading.count) {
      this.#reading = null;
      return this.#send({ command: 'get' });
    }
    if (reply.index < reading.count) reading.list.push(aircraftOf(reply));
    if (reading.list.length < reading.count) return this.#send({ command: 'aircraft_list', index: reading.list.length });
    this.#reading = null;
    this.#set({ aircraft: { list: reading.list, inUse: reading.inUse, usedBefore: reading.usedBefore, revision: reading.revision } });
  }

  #dumped({ command, group, part, more, ...fields }) {
    this.#dump = { ...this.#dump, [group]: { ...this.#dump[group], ...fields } };
    if (more) return;
    const dump = this.#dump;
    this.#dump = {};
    this.#dumpPending = false;
    this.#set({ dump, capture: captureOf(dump) });
  }

  #identified(reply) {
    this.#identityPending = false;
    this.#set({ identity: identityOf(reply), identityRefused: null });
  }

  #identityRefusedAs(reason) {
    this.#identityPending = false;
    this.#set({ identityRefused: reason });
    if (reason === 'small_mtu') this.#narrow();
  }

  #reported(reply) {
    this.#set({ installReport: installReportOf(reply), landing: landingOf(reply) });
  }

  #acked(reply) {
    const { phase, task } = this.#state;
    if (reply.reason === 'claimed') {
      this.#identityPending = false;
      const nextPhase = phase === 'connecting' ? 'connecting' : 'ready';
      return this.#set({ phase: nextPhase, task: null, notice: this.#noticeDuring(task, { key: 'claimed' }) });
    }
    if (this.#identityPending && IDENTITY_REFUSALS.has(reply.reason)) return this.#identityRefusedAs(reply.reason);
    if (this.#dumpPending && ['small_mtu', 'no_statistics'].includes(reply.reason)) return (this.#dumpPending = false);
    if (reply.reason === 'small_mtu') return this.#narrow();
    if (phase !== 'asking' && phase !== 'confirming' && phase !== 'uploading') return;
    if (reply.pending) return this.#set({ phase: 'confirming' });
    if (reply.acknowledge && task === 'set' && !reply.reason) return this.#saved();
    if (reply.acknowledge && task === 'channel' && !reply.reason) return this.#channelHeld();
    if (reply.acknowledge && task === 'pair' && reply.reason === 'paired') return this.#paired();
    if (reply.acknowledge && reply.reason === task) return this.#granted(task);
    if (task === 'install') this.#windowVersion = null;
    if (reply.reason === 'aircraft_changed') this.#send({ command: 'get' });
    const refusedOnDevice = this.#state.refusedOnDevice || reply.reason === 'refused_on_device' || (reply.reason === 'cancelled' && phase === 'confirming');
    this.#set({ phase: 'ready', task: null, refusedOnDevice, notice: this.#noticeDuring(task, { key: this.#reasonOf(task, reply.reason) }) });
    if (task === 'capture') return this.#readCaptureChange();
    if (task === 'install' && LANDING_REFUSALS.has(reply.reason)) return this.#send({ command: 'install_report' });
  }

  #reasonOf(task, reason) {
    if (task === 'pair' && reason === 'link_lost') return 'bravo_lost';
    return reason || 'refused';
  }

  #narrow() {
    const asked = this.#state.phase === 'asking' ? { phase: 'ready', task: null } : {};
    this.#set({ ...asked, notice: { key: 'small_mtu' } });
    if (!this.#dumpAsked) this.readDiagnostics();
  }

  #granted(task) {
    if (task === 'capture') {
      const key = { stop: 'capture_stopped', screen: 'screen_test_armed' }[this.#captureProfile] ?? 'capture_armed';
      this.#set({ phase: 'ready', task: null, notice: { key, during: 'capture' } });
      return this.#readCaptureChange();
    }
    if (task === 'pair') return this.#pairing();
    if (task === 'dfu') {
      this.#trust.confirmed();
      this.#windowVersion = this.#state.asked.version;
      return this.#upload();
    }
    this.#windowVersion = null;
    return this.#set({ phase: task === 'install' ? 'installing' : 'recovering', task: null });
  }

  #pairing() {
    this.#trust.confirmed();
    if (productOf(this.#state) === 'go') return this.#set({ phase: 'asking', task: 'pair' });
    this.#set({ phase: 'ready', task: null, notice: { key: 'pair_armed', during: 'pair' } });
  }

  async #paired() {
    this.#set({ phase: 'ready', task: null, notice: { key: 'paired', during: 'pair' } });
    await this.#send({ command: 'get' });
  }

  async #channelHeld() {
    this.#set({ phase: 'ready', task: null });
    await this.#send({ command: 'get' });
  }

  async #saved() {
    const trusting = !this.#trust.trusted;
    this.#trust.confirmed();
    this.#set({ phase: 'ready', task: null, notice: { key: 'saved', during: 'set' } });
    await this.#send({ command: 'get' });
    if (trusting) await this.listBrowsers();
  }

  async #upload() {
    if (!this.#packetBytes) return this.#set({ notice: { key: 'no_params' } });
    const total = this.#image.length;
    this.#set({ phase: 'uploading', task: 'install', progress: { sent: 0, total } });
    try {
      await this.#measureWrites();
      await this.#sendImage(total);
    } catch (error) {
      if (error instanceof SmpError && error.rc === RC.accessDenied) this.#windowVersion = null;
      if (this.#state.phase === 'uploading') this.#fail(error);
      return;
    }
    if (this.#state.phase === 'uploading') this.#set({ phase: 'asking' });
  }

  async #measureWrites() {
    if (this.#probed) return;
    if (this.#device?.writeBytes) {
      this.#writeBytes = this.#device.writeBytes;
      this.#probed = true;
      return;
    }
    try {
      this.#writeBytes = await probeWriteBytes(this.#smp, this.#packetBytes);
    } catch (error) {
      if (error instanceof LinkLost) throw error;
      this.#writeBytes = GATT_WRITE_BYTES;
    }
    this.#probed = true;
  }

  async #sendImage(total) {
    for (;;) {
      try {
        return await upload(this.#smp, this.#image, this.#sha, this.#uploadPacketBytes(), sent => this.#progressed(sent, total));
      } catch (error) {
        const smaller = this.#device?.writeBytes ? null : SMALLER_WRITES.find(size => size < this.#writeBytes);
        if (!(error instanceof SmpWriteRejected) || !this.#device || !smaller) throw error;
        this.#writeBytes = smaller;
      }
    }
  }

  #progressed(sent, total) {
    const shown = this.#state.progress;
    if (shown && percentOf(shown) === percentOf({ sent, total })) return;
    this.#set({ progress: { sent, total } });
  }

  #uploadPacketBytes() {
    if (this.#device?.writeBytes) return this.#packetBytes;
    const oneWrite = this.#writeBytes > GATT_WRITE_BYTES && dataRoom(this.#image, this.#sha, 0, this.#writeBytes) > 0;
    return oneWrite ? Math.min(this.#packetBytes, this.#writeBytes) : this.#packetBytes;
  }

  #fail(error) {
    this.#set({ phase: this.#device ? 'ready' : 'offline', task: null, notice: this.#noticeDuring(this.#state.task, this.#noticeOf(error)) });
  }

  #noticeDuring(task, notice) {
    return NOTED_TASKS.has(task) ? { ...notice, during: task } : notice;
  }

  #lostKey(uploading = false) {
    const usb = this.#state.transport === 'usb' || isUsbHandle(this.#bluetoothDevice);
    if (usb) return uploading ? 'usb_upload_lost' : 'usb_link_lost';
    return uploading ? 'upload_lost' : 'link_lost';
  }

  #linkLost() {
    return new LinkLost();
  }

  #noticeOf(error) {
    if (error instanceof LinkLost) return { key: this.#lostKey() };
    const notice = noticeOf(error);
    return notice.key === 'wrong_product' && !this.#product ? { key: 'unmarked_image' } : notice;
  }

  #closed() {
    const { phase, task } = this.#state;
    const leaving = this.#leaving;
    const lostKey = this.#lostKey(phase === 'uploading');
    this.#device = null;
    this.#windowVersion = null;
    this.#running = null;
    this.#packetBytes = null;
    this.#writeBytes = GATT_WRITE_BYTES;
    this.#probed = false;
    this.#log?.close();
    this.#log = null;
    this.#dump = {};
    this.#dumpAsked = false;
    clearTimeout(this.#rereadTimer);
    this.#rereadTimer = null;
    this.#channelTried = null;
    this.#dumpPending = false;
    this.#identityPending = false;
    this.#reading = null;
    this.#smp.close(new LinkLost());
    this.#trust.close();
    this.#attestation?.close();
    const awaitingVerdict = phase === 'asking' && task === 'install';
    if (EXPECTED_DROP.has(phase) || awaitingVerdict) {
      const next = phase === 'recovering' ? 'recovering' : 'rebooting';
      const { attempt } = this.#state;
      this.#set({ phase: next, task: null, transport: null, attempt: attempt && next === 'rebooting' ? { ...attempt, restarted: true } : attempt, identity: null, identityRefused: null, running: null, status: null, settings: null, aircraft: null, keepsSeveral: false, channel: null, goAlarm: null, sounds: null, address: null, pairedTag: null, defaults: null, refusedOnDevice: false, progress: null, installReport: null, landing: null, protocols: null, dump: null, capture: null, fetching: null, left: leaving });
      if (next === 'rebooting' && this.#returnEveryMs !== null && !leaving) this.#awaitReturn();
      return;
    }
    const notice = BUSY.has(phase) && !leaving ? { key: lostKey } : this.#state.notice;
    this.#set({
      phase: 'offline', task: null, device: null, transport: null, identity: null, identityRefused: null, running: null, status: null, settings: null, aircraft: null, keepsSeveral: false, channel: null, goAlarm: null, sounds: null, address: null, pairedTag: null, defaults: null, refusedOnDevice: false,
      progress: null, installReport: null, landing: null, protocols: null, dump: null, capture: null, fetching: null,
      notice, left: leaving,
    });
  }

  #set(patch) {
    const state = { ...this.#state, ...patch };
    this.#state = { ...state, advice: adviceOf(state), upgrade: upgradeOf(state), settling: settlingOf(state), motionSensorWithoutFirmware: motionSensorWithoutFirmwareOf(state) };
    if ('phase' in patch) this.#awaitVerdict();
    this.#onChange(this.#state);
  }

  #awaitVerdict() {
    clearTimeout(this.#verdictTimer);
    const { phase, task } = this.#state;
    const heldForLanding = task === 'install' && this.inFlight;
    const awaiting = AWAITING_VERDICT.has(phase) && !SELF_TIMED_TASKS.has(task) && !heldForLanding;
    this.#verdictTimer = awaiting ? setTimeout(() => this.#unanswered(task), VERDICT_WITHIN_MS) : null;
  }

  #unanswered(task) {
    if (task === 'install') this.#windowVersion = null;
    this.#set({ phase: 'ready', task: null, notice: this.#noticeDuring(task, { key: 'timeout' }) });
    return this.#send({ command: 'get' });
  }
}
