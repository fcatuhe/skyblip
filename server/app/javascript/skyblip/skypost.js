import { ActivationExchange, ServerRefusal } from '#skyblip/activation';
import { GATT_WRITE_BYTES, addressOf } from '#skyblip/ble';
import { compareVersions, imageProductRefusal, parseVersion, readImage, sha256, versionText } from '#skyblip/image';
import { hex } from '#skyblip/link';
import { LINK_REGISTRY } from '#skyblip/link_registry';
import { SmpClient, measureWriteBytes, packetBudget, runningVersion, uploadImage } from '#skyblip/smp';
import { canConnect, connect, isUsbHandle } from '#skyblip/transport';
import { identityOf, noticeOf } from '#skyblip/update';

export const SKYPOST_SETTING_KEYS = Object.freeze(
  LINK_REGISTRY.frames
    .find(frame => frame.command === 'config')
    .keys
    .filter(key => key.product === 'skypost' && !key.write_only)
    .map(key => key.name),
);

const BUSY_PHASES = new Set(['connecting', 'learning', 'asking', 'confirming', 'registering', 'unlocking', 'uploading']);
const ACTION_PHASES = new Set(['asking', 'confirming', 'registering', 'unlocking', 'uploading']);

export function stationSettingsOf(reply) {
  const held = SKYPOST_SETTING_KEYS.filter(key => key in reply);
  return Object.fromEntries(held.map(key => [key, reply[key]]));
}

export function stationChanges(stored, values) {
  const changes = {};
  for (const key of SKYPOST_SETTING_KEYS) {
    if (key in values && values[key] !== undefined && stored?.[key] !== values[key]) {
      changes[key] = values[key];
    }
  }
  if (values.clear_wifi_passphrase) {
    changes.wifi_passphrase = '';
  } else if (typeof values.wifi_passphrase === 'string' && values.wifi_passphrase.length > 0) {
    changes.wifi_passphrase = values.wifi_passphrase;
  }
  return changes;
}

const SKYPOST_NAME = /^skyPost\b.* ([0-9A-F]{6})$/;
const SKYPOST_ACTIVATION_NAME = /^activate [0-9A-F]+ skyPost$/;

let handedOffStation = null;

export function isSkypostName(name) {
  return typeof name === 'string' && (SKYPOST_NAME.test(name) || SKYPOST_ACTIVATION_NAME.test(name) || /^skyPost\b/.test(name));
}

export function stationSlugOfName(name) {
  const match = typeof name === 'string' ? name.match(SKYPOST_NAME) : null;
  return match ? `post-${match[1].toLowerCase()}` : null;
}

export function stationSlugOf(address) {
  return address ? `post-${address.toLowerCase()}` : null;
}

export function offeredReleaseOf(manifest, identity, running) {
  if (!manifest?.latest || !identity || identity.product !== 'skypost') return null;
  const entry = identity.release ? manifest.latest.production : manifest.latest.development;
  if (!entry?.version || !entry?.url) return null;
  const offered = parseVersion(entry.version);
  const current = parseVersion(running ?? identity.version);
  if (!offered || !current) return null;
  return compareVersions(offered, current) > 0 ? entry : null;
}

export function sameOriginAssetPath(url, origin = globalThis.location?.origin) {
  if (!url) return null;
  try {
    const base = origin || 'https://skyblip.eu';
    const parsed = new URL(url, base);
    if (origin && parsed.origin !== origin) return null;
    if (!parsed.pathname.startsWith('/releases/')) return null;
    return parsed.pathname;
  } catch {
    return null;
  }
}

export async function verifyReleaseBytes(bytes, expectedSha256) {
  if (!expectedSha256) return true;
  const digest = hex(await sha256(bytes));
  return digest === expectedSha256.toLowerCase();
}

export function stationPathOf({ address = null, slug = null, name = null } = {}) {
  const resolved = slug ?? stationSlugOf(address) ?? stationSlugOfName(name);
  return resolved ? `/briefing/skypost/stations/${resolved}` : '/briefing/skypost/install';
}

export function handOffStationDevice(device, { slug = null } = {}) {
  handedOffStation = device ? { device, slug } : null;
}

export function takeHandedOffStationDevice(expectedSlug = null) {
  if (!handedOffStation) return null;
  const handed = handedOffStation;
  if (expectedSlug && handed.slug && handed.slug !== expectedSlug) return null;
  handedOffStation = null;
  return handed.device;
}

function statusOf(reply) {
  return {
    upload: reply.upload === true,
    batteryPercent: reply.battery_percent ?? null,
    charging: reply.charging === true,
    powerLevel: reply.power_level ?? null,
  };
}

function initialStationState(overrides = {}) {
  return {
    phase: 'offline',
    task: null,
    transport: null,
    deviceName: null,
    hasSmp: false,
    identity: null,
    address: null,
    settings: null,
    status: null,
    running: null,
    progress: null,
    notice: null,
    wrongProduct: false,
    wrongStation: false,
    wrongIdentity: false,
    unassignedStation: false,
    activatedSlug: null,
    session: 0,
    busy: false,
    canSave: false,
    canActivate: false,
    canInstall: false,
    ...overrides,
  };
}

export class SkypostLink {
  #onChange;
  #expectedSlug;
  #expectedDeviceId;
  #conn = null;
  #attempt = 0;
  #session = 0;
  #leaving = false;
  #learnFinished = false;
  #awaitingActivatedSlug = false;
  #exchange = null;
  #activeTarget = null;
  #pendingUpload = null;
  #packetBytes = null;
  #writeBytes = GATT_WRITE_BYTES;
  #probed = false;
  #smp = new SmpClient(async bytes => {
    if (!this.#conn) throw new Error('The station link dropped.');
    return this.#conn.sendSmp(bytes, this.#writeBytes);
  });
  #state = initialStationState();

  constructor({ onChange, expectedSlug = null, expectedDeviceId = null }) {
    this.#onChange = onChange;
    this.#expectedSlug = expectedSlug || null;
    this.#expectedDeviceId = expectedDeviceId ? expectedDeviceId.toLowerCase() : null;
  }

  get state() {
    return this.#state;
  }

  get linked() {
    return this.#conn !== null;
  }

  get device() {
    return this.#conn?.device ?? null;
  }

  get session() {
    return this.#session;
  }

  target() {
    if (!this.#conn || !this.#state.identity?.deviceId) return null;
    return {
      session: this.#session,
      product: this.#state.identity.product,
      deviceId: this.#state.identity.deviceId,
      address: this.#state.address,
    };
  }

  matchesTarget(expected) {
    if (!expected) return false;
    if (!this.#conn || this.#leaving) return false;
    if (this.#session !== expected.session) return false;
    if (this.#state.wrongProduct || this.#state.wrongStation || this.#state.wrongIdentity) return false;
    if (this.#state.identity?.product !== 'skypost' || expected.product !== 'skypost') return false;
    if (!this.#state.identity?.deviceId || this.#state.identity.deviceId !== expected.deviceId) return false;
    if (this.#state.address !== expected.address) return false;
    if (this.#expectedDeviceId && this.#state.identity.deviceId.toLowerCase() !== this.#expectedDeviceId) return false;
    if (this.#expectedSlug && stationSlugOf(this.#state.address) !== this.#expectedSlug) return false;
    return true;
  }

  async connect(device = null) {
    if (!canConnect(device)) return this.#set({ notice: { key: 'no_bluetooth' } });
    if (this.#conn) await this.disconnect();
    const attempt = ++this.#attempt;
    this.#session++;
    this.#leaving = false;
    this.#learnFinished = false;
    this.#awaitingActivatedSlug = false;
    this.#exchange = null;
    this.#activeTarget = null;
    this.#pendingUpload = null;
    this.#packetBytes = null;
    const transport = isUsbHandle(device) ? 'usb' : 'ble';
    this.#set(initialStationState({ phase: 'connecting', transport }));
    let conn;
    let active = null;
    try {
      conn = await connect({
        device,
        rebind: false,
        onReply: reply => {
          if (this.#conn === active) this.#receive(reply);
        },
        onSmp: bytes => {
          if (this.#conn === active) this.#smp.receive(bytes);
        },
        onClose: () => {
          if (this.#conn === active) this.#closed();
        },
      });
    } catch (error) {
      if (this.#leaving || attempt !== this.#attempt) return;
      return this.#set(initialStationState({
        notice: error.name === 'NotFoundError' ? null : { key: 'failed', detail: error.message },
      }));
    }
    if (this.#leaving || attempt !== this.#attempt) {
      await conn.disconnect();
      return;
    }
    if (!conn.hasConfig) {
      this.#leaving = true;
      await conn.disconnect();
      return this.#set(initialStationState({ notice: { key: 'not_skypost' } }));
    }
    active = conn;
    this.#conn = conn;
    this.#probed = false;
    this.#writeBytes = conn.writeBytes ?? GATT_WRITE_BYTES;
    this.#set({
      phase: 'learning',
      transport: conn.kind === 'usb' ? 'usb' : 'ble',
      deviceName: conn.name,
      hasSmp: Boolean(conn.hasSmp),
    });
    await this.#learn();
  }

  disconnect() {
    this.#attempt++;
    this.#session++;
    this.#leaving = true;
    this.#activeTarget = null;
    this.#pendingUpload = null;
    return this.#conn?.disconnect();
  }

  async saveSettings(values, expected = null) {
    if (!this.#canMutate('save', expected)) return false;
    const changes = stationChanges(this.#state.settings, values);
    if (Object.keys(changes).length === 0) return false;
    this.#set({ phase: 'asking', task: 'set', notice: null });
    return this.#send({ command: 'set', ...changes });
  }

  async activate(server, expected = null) {
    if (!this.#canMutate('activate', expected)) return false;
    const target = expected ?? this.target();
    if (!target) return false;
    this.#exchange = new ActivationExchange(server);
    this.#activeTarget = target;
    this.#awaitingActivatedSlug = false;
    this.#set({ phase: 'asking', task: 'activate', notice: null, activatedSlug: null });
    return this.#send({ command: 'challenge' });
  }

  async installFirmware(bytes, expected = null) {
    if (!this.#canMutate('install', expected)) return false;
    const conn = this.#conn;
    const target = expected ?? this.target();
    if (!target) return false;
    const parsed = readImage(bytes);
    if (!parsed) {
      this.#set({ notice: { key: 'not_image', during: 'dfu' } });
      return false;
    }
    const refusal = imageProductRefusal(parsed.product, this.#state.identity?.product);
    if (refusal) {
      this.#set({ notice: { key: refusal, during: 'dfu' } });
      return false;
    }
    const sha = await sha256(bytes);
    if (this.#conn !== conn || !this.#canMutate('install', target)) return false;
    const version = versionText(parsed.version);
    this.#pendingUpload = { bytes, sha, conn, target };
    this.#set({ phase: 'asking', task: 'dfu', notice: null, progress: null });
    return this.#send({ command: 'dfu', version });
  }

  async #learn() {
    for (const command of ['identity', 'get', 'status']) {
      if (!this.#conn) return;
      await this.#send({ command });
    }
    if (!this.#conn) return;
    if (this.#conn.hasSmp) {
      try {
        this.#packetBytes = await packetBudget(this.#smp);
        const running = await runningVersion(this.#smp);
        if (this.#conn) this.#set({ running });
      } catch (error) {
        if (this.#conn && !this.#leaving) this.#set({ notice: noticeOf(error) });
      }
    }
    if (!this.#conn) return;
    this.#learnFinished = true;
    this.#maybeReady();
  }

  #maybeReady() {
    if (!this.#conn || this.#state.phase !== 'learning' || !this.#learnFinished) return;
    if (!this.#state.identity) return;
    if (this.#state.identity.product !== 'skypost' || this.#state.settings) {
      this.#set({ phase: 'ready' });
    }
  }

  async #send(command) {
    if (!this.#conn) return false;
    try {
      await this.#conn.sendConfig(command);
      return true;
    } catch (error) {
      if (!this.#leaving) {
        this.#set({
          phase: this.#conn ? 'ready' : 'offline',
          task: null,
          notice: { key: 'failed', detail: error.message },
        });
      }
      return false;
    }
  }

  #receive(reply) {
    if (!reply) return;
    if (reply.command === 'identity') {
      this.#set({ identity: identityOf(reply), running: this.#state.running ?? reply.version });
      this.#maybeReady();
    } else if (reply.command === 'config') {
      const address = addressOf(reply);
      const patch = { settings: stationSettingsOf(reply), address };
      if (this.#awaitingActivatedSlug && address) {
        this.#awaitingActivatedSlug = false;
        patch.activatedSlug = stationSlugOf(address);
      }
      this.#set(patch);
      this.#maybeReady();
    } else if (reply.command === 'status') {
      this.#set({ status: statusOf(reply) });
    } else if (reply.command === 'challenge' && this.#state.task === 'activate') {
      this.#challenge(reply);
    } else if (reply.command === 'registration' && this.#state.task === 'activate') {
      this.#register(reply);
    } else if (reply.command === 'acknowledgement') {
      this.#acked(reply);
    }
  }

  #acked(reply) {
    const { phase, task } = this.#state;
    if (reply.reason === 'claimed') {
      return this.#set({ phase: 'ready', task: null, notice: { key: 'claimed', during: task } });
    }
    if (reply.reason === 'small_mtu') {
      return this.#set({ phase: 'ready', task: null, notice: { key: 'small_mtu', during: task } });
    }
    if (!ACTION_PHASES.has(phase)) return;
    if (reply.pending) return this.#set({ phase: 'confirming', notice: { key: reply.reason } });
    if (reply.acknowledge && task === 'set' && !reply.reason) {
      this.#set({ phase: 'ready', task: null, notice: { key: 'saved', during: 'set' } });
      return this.#send({ command: 'get' });
    }
    if (reply.acknowledge && task === 'activate' && reply.reason === 'unlock') {
      this.#awaitingActivatedSlug = true;
      this.#set({ phase: 'ready', task: null, notice: { key: 'activated', during: 'activate' } });
      this.#send({ command: 'identity' });
      return this.#send({ command: 'get' });
    }
    if (reply.acknowledge && task === 'dfu' && reply.reason === 'dfu') {
      return this.#upload();
    }
    if (reply.acknowledge && task === 'install' && reply.reason === 'install') {
      this.#pendingUpload = null;
      return this.#set({ phase: 'installing', task: null, progress: null, notice: null });
    }
    this.#awaitingActivatedSlug = false;
    this.#set({
      phase: 'ready',
      task: null,
      progress: null,
      notice: { key: reply.reason || 'refused', during: task },
    });
  }

  async #challenge(reply) {
    const conn = this.#conn;
    const target = this.#activeTarget;
    if (!target || !this.matchesTarget(target) || this.#expectedSlug || this.#state.address) return;
    const command = await this.#askServer(conn, () => this.#exchange.answerChallenge(reply));
    if (!command || this.#conn !== conn || !this.matchesTarget(target) || this.#expectedSlug || this.#state.address) return;
    await this.#send(command);
  }

  async #register(reply) {
    const conn = this.#conn;
    const target = this.#activeTarget;
    const replyDeviceId = reply.device_id ? hex(reply.device_id) : null;
    if (!target || !this.matchesTarget(target) || this.#expectedSlug || this.#state.address) return;
    if (replyDeviceId && replyDeviceId !== target.deviceId) return;
    this.#set({ phase: 'registering' });
    const command = await this.#askServer(conn, () => this.#exchange.answerRegistration(reply));
    if (!command || this.#conn !== conn || !this.matchesTarget(target) || this.#expectedSlug || this.#state.address) return;
    this.#set({ phase: 'unlocking' });
    await this.#send(command);
  }

  async #askServer(conn, request) {
    try {
      const answer = await request();
      return this.#conn === conn ? answer : null;
    } catch (error) {
      if (!(error instanceof ServerRefusal)) throw error;
      if (this.#conn === conn) {
        this.#set({
          phase: 'ready',
          task: null,
          notice: { key: `server_${error.key}`, detail: error.detail, during: 'activate' },
        });
      }
      return null;
    }
  }

  async #upload() {
    const pending = this.#pendingUpload;
    if (!pending || !this.#packetBytes) {
      return this.#set({ phase: 'ready', task: null, notice: { key: 'no_params', during: 'dfu' } });
    }
    if (this.#conn !== pending.conn || !this.matchesTarget(pending.target)) {
      this.#pendingUpload = null;
      return this.#set({ phase: this.#conn ? 'ready' : 'offline', task: null, progress: null });
    }
    const total = pending.bytes.length;
    this.#set({ phase: 'uploading', task: 'install', progress: { sent: 0, total } });
    try {
      await this.#measureWrites();
      if (this.#conn !== pending.conn || !this.matchesTarget(pending.target)) return;
      await this.#sendImage(pending, total);
    } catch (error) {
      if (this.#state.phase === 'uploading') {
        this.#set({
          phase: this.#conn ? 'ready' : 'offline',
          task: null,
          progress: null,
          notice: { ...noticeOf(error), during: 'dfu' },
        });
      }
      return;
    }
    if (this.#state.phase === 'uploading') this.#set({ phase: 'asking', task: 'install' });
  }

  async #measureWrites() {
    if (this.#probed) return;
    this.#writeBytes = await measureWriteBytes({
      smp: this.#smp,
      packetBytes: this.#packetBytes,
      fixedWriteBytes: this.#conn?.writeBytes ?? null,
      fallbackWriteBytes: GATT_WRITE_BYTES,
    });
    this.#probed = true;
  }

  async #sendImage(pending, total) {
    return uploadImage({
      smp: this.#smp,
      bytes: pending.bytes,
      sha: pending.sha,
      packetBytes: this.#packetBytes,
      writeBytes: this.#writeBytes,
      fixedWriteBytes: this.#conn?.writeBytes ?? null,
      fallbackWriteBytes: GATT_WRITE_BYTES,
      connected: () => this.#conn === pending.conn && this.matchesTarget(pending.target),
      onWriteBytes: size => {
        this.#writeBytes = size;
      },
      onProgress: sent => this.#set({ progress: { sent, total } }),
    });
  }

  #closed() {
    const lostKey = this.#state.transport === 'usb' ? 'usb_link_lost' : 'link_lost';
    const expected = this.#leaving || this.#state.phase === 'installing';
    const notice = !expected && ACTION_PHASES.has(this.#state.phase) ? { key: lostKey } : this.#state.notice;
    this.#session++;
    this.#conn = null;
    this.#learnFinished = false;
    this.#awaitingActivatedSlug = false;
    this.#exchange = null;
    this.#activeTarget = null;
    this.#pendingUpload = null;
    this.#packetBytes = null;
    this.#smp.close(new Error('The station link dropped.'));
    this.#set(initialStationState({ notice }));
  }

  #canMutate(action, expected = null) {
    if (!this.#conn || this.#leaving) return false;
    if (this.#state.wrongProduct || this.#state.wrongStation || this.#state.wrongIdentity) return false;
    if (this.#state.identity?.product !== 'skypost' || !this.#state.identity?.deviceId) return false;
    if (this.#expectedDeviceId && this.#state.identity.deviceId.toLowerCase() !== this.#expectedDeviceId) return false;
    if (this.#expectedSlug && stationSlugOf(this.#state.address) !== this.#expectedSlug) return false;
    if (expected && !this.matchesTarget(expected)) return false;
    if (action === 'save') return this.#state.canSave;
    if (action === 'activate') return this.#state.canActivate && !this.#expectedSlug && !this.#state.address;
    if (action === 'install') return this.#state.canInstall;
    return false;
  }

  #set(patch) {
    const next = { ...this.#state, ...patch };
    const linked = this.#conn !== null;
    const wrongProduct = Boolean(linked && next.identity && next.identity.product !== 'skypost');
    const liveSlug = stationSlugOf(next.address);
    const liveDeviceId = next.identity?.deviceId?.toLowerCase() ?? null;
    const wrongIdentity = Boolean(linked && !wrongProduct && this.#expectedDeviceId && liveDeviceId && liveDeviceId !== this.#expectedDeviceId);
    const unassignedStation = Boolean(linked && this.#expectedSlug && !wrongProduct && next.identity?.product === 'skypost' && next.settings && !next.address);
    const wrongStation = Boolean(linked && !wrongProduct && (wrongIdentity || unassignedStation || (this.#expectedSlug && liveSlug && liveSlug !== this.#expectedSlug)));
    const slugMatched = !this.#expectedSlug || (Boolean(liveSlug) && liveSlug === this.#expectedSlug);
    const deviceIdMatched = Boolean(liveDeviceId) && (!this.#expectedDeviceId || liveDeviceId === this.#expectedDeviceId);
    const ready = linked && next.phase === 'ready' && !wrongProduct && !wrongStation && !wrongIdentity && next.identity?.product === 'skypost' && deviceIdMatched && Boolean(next.settings) && slugMatched;
    this.#state = {
      ...next,
      wrongProduct,
      wrongStation,
      wrongIdentity,
      unassignedStation,
      session: this.#session,
      busy: BUSY_PHASES.has(next.phase),
      canSave: ready,
      canActivate: ready && !this.#expectedSlug && !next.address,
      canInstall: ready && next.hasSmp && Boolean(this.#packetBytes),
    };
    this.#onChange(this.#state);
  }
}
