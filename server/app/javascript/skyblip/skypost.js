import { ServerRefusal, relayed } from '#skyblip/activation';
import { GATT_WRITE_BYTES, addressOf } from '#skyblip/ble';
import { readImage, sha256, versionText } from '#skyblip/image';
import { hex } from '#skyblip/link';
import { SmpClient, SmpWriteRejected, dataRoom, packetBudget, probeWriteBytes, runningVersion, upload } from '#skyblip/smp';
import { canConnect, connect, isUsbHandle } from '#skyblip/transport';
import { noticeOf } from '#skyblip/update';

export const SKYPOST_SETTING_KEYS = [
  'station_name', 'wifi_ssid', 'relay_mode', 'feed_source',
  'ogn_host', 'ogn_port', 'adsbfi_host', 'adsbfi_port',
  'antenna_gain_centi_dbd', 'cable_loss_centi_db',
];

const SMALLER_WRITES = [244, 182, GATT_WRITE_BYTES];
const BUSY_PHASES = new Set(['asking', 'confirming', 'registering', 'unlocking', 'uploading']);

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

export function stationSlugOf(address) {
  return address ? `post-${address.toLowerCase()}` : null;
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

function imageOf(reply) {
  return {
    state: reply.image,
    from: reply.from ?? null,
    to: reply.to ?? null,
    swapPowered: reply.swap_powered !== false,
    downgrade: reply.downgrade === true,
    key: reply.key ? hex(reply.key).toUpperCase() : null,
  };
}

function statusOf(reply) {
  return {
    upload: reply.upload === true,
    batteryPercent: reply.battery_percent ?? null,
    charging: reply.charging === true,
    powerLevel: reply.power_level ?? null,
  };
}

export class SkypostLink {
  #onChange;
  #conn = null;
  #handle = null;
  #leaving = false;
  #server = null;
  #serverNonce = null;
  #pendingUpload = null;
  #packetBytes = null;
  #writeBytes = GATT_WRITE_BYTES;
  #probed = false;
  #smp = new SmpClient(async bytes => {
    if (!this.#conn) throw new Error('The station link dropped.');
    return this.#conn.sendSmp(bytes, this.#writeBytes);
  });
  #state = {
    phase: 'offline',
    task: null,
    transport: null,
    deviceName: null,
    hasSmp: false,
    identity: null,
    address: null,
    settings: null,
    status: null,
    image: null,
    running: null,
    progress: null,
    notice: null,
  };

  constructor({ onChange }) {
    this.#onChange = onChange;
  }

  get state() {
    return this.#state;
  }

  get linked() {
    return this.#conn !== null;
  }

  async connect(device = null) {
    if (!canConnect(device)) return this.#set({ notice: { key: 'no_bluetooth' } });
    if (this.#conn) this.disconnect();
    this.#leaving = false;
    this.#handle = device;
    this.#server = null;
    this.#serverNonce = null;
    this.#pendingUpload = null;
    this.#packetBytes = null;
    const transport = isUsbHandle(device) ? 'usb' : 'ble';
    this.#set({
      phase: 'connecting',
      task: null,
      transport,
      deviceName: null,
      hasSmp: false,
      identity: null,
      address: null,
      settings: null,
      status: null,
      image: null,
      running: null,
      progress: null,
      notice: null,
    });
    let conn;
    try {
      conn = await connect({
        device,
        onReply: reply => this.#receive(reply),
        onSmp: bytes => this.#smp.receive(bytes),
        onClose: () => this.#closed(),
      });
    } catch (error) {
      return this.#set({
        phase: 'offline',
        transport: null,
        notice: error.name === 'NotFoundError' ? null : { key: 'failed', detail: error.message },
      });
    }
    if (!conn.hasConfig) {
      this.#leaving = true;
      conn.disconnect();
      return this.#set({ phase: 'offline', transport: null, notice: { key: 'not_skyblip' } });
    }
    this.#conn = conn;
    this.#handle = conn.device;
    this.#probed = false;
    this.#writeBytes = conn.writeBytes ?? GATT_WRITE_BYTES;
    this.#set({
      phase: 'ready',
      transport: conn.kind === 'usb' ? 'usb' : 'ble',
      deviceName: conn.name,
      hasSmp: Boolean(conn.hasSmp),
    });
    await this.#learn();
  }

  disconnect() {
    this.#leaving = true;
    this.#conn?.disconnect();
  }

  async saveSettings(values) {
    if (!this.#conn || this.#state.phase !== 'ready') return false;
    const changes = stationChanges(this.#state.settings, values);
    if (Object.keys(changes).length === 0) return false;
    this.#set({ phase: 'asking', task: 'set', notice: null });
    return this.#send({ command: 'set', ...changes });
  }

  async activate(server) {
    if (!this.#conn || this.#state.phase !== 'ready') return false;
    this.#server = server;
    this.#serverNonce = null;
    this.#set({ phase: 'asking', task: 'activate', notice: null });
    return this.#send({ command: 'challenge' });
  }

  async installFirmware(bytes, name) {
    if (!this.#conn || this.#state.phase !== 'ready') return false;
    if (!this.#state.hasSmp) {
      this.#set({ notice: { key: 'not_skyblip', during: 'dfu' } });
      return false;
    }
    const parsed = readImage(bytes);
    if (!parsed) {
      this.#set({ notice: { key: 'not_image', during: 'dfu' } });
      return false;
    }
    const sha = await sha256(bytes);
    const version = versionText(parsed.version);
    this.#pendingUpload = { bytes, sha, version, name };
    this.#set({ phase: 'asking', task: 'dfu', notice: null, progress: null });
    return this.#send({ command: 'dfu', version });
  }

  async #learn() {
    for (const command of ['identity', 'get', 'status', 'update', 'install_report']) {
      if (!this.#conn) return;
      await this.#send({ command });
    }
    if (!this.#conn || !this.#conn.hasSmp) return;
    try {
      this.#packetBytes = await packetBudget(this.#smp);
      const running = await runningVersion(this.#smp);
      if (this.#conn) this.#set({ running });
    } catch (error) {
      if (this.#conn && !this.#leaving) this.#set({ notice: noticeOf(error) });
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
    } else if (reply.command === 'config') {
      this.#set({ settings: stationSettingsOf(reply), address: addressOf(reply) });
    } else if (reply.command === 'status') {
      this.#set({ status: statusOf(reply) });
    } else if (reply.command === 'update') {
      this.#set({ image: imageOf(reply) });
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
    if (!BUSY_PHASES.has(phase)) return;
    if (reply.pending) return this.#set({ phase: 'confirming', notice: { key: reply.reason } });
    if (reply.acknowledge && task === 'set' && !reply.reason) {
      this.#set({ phase: 'ready', task: null, notice: { key: 'saved', during: 'set' } });
      return this.#send({ command: 'get' });
    }
    if (reply.acknowledge && task === 'activate' && reply.reason === 'unlock') {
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
    this.#set({
      phase: 'ready',
      task: null,
      progress: null,
      notice: { key: reply.reason || 'refused', during: task },
    });
  }

  async #challenge({ nonce, server_key_id }) {
    const conn = this.#conn;
    const answer = await this.#askServer(conn, () =>
      this.#server.challenge({ unit_nonce: hex(nonce), server_key_id: hex(server_key_id) }),
    );
    if (!answer) return;
    this.#serverNonce = answer.server_nonce;
    await this.#send({ command: 'register', server_nonce: answer.server_nonce, signature: answer.signature });
  }

  async #register({ command, ...frame }) {
    const conn = this.#conn;
    const registration = relayed(frame);
    this.#set({ phase: 'registering' });
    const answer = await this.#askServer(conn, () =>
      this.#server.register({ ...registration, server_nonce: this.#serverNonce }),
    );
    if (!answer) return;
    this.#set({ phase: 'unlocking' });
    await this.#send({ command: 'unlock', serial: answer.serial, signature: answer.signature });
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
    const total = pending.bytes.length;
    this.#set({ phase: 'uploading', task: 'install', progress: { sent: 0, total } });
    try {
      await this.#measureWrites();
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
    if (this.#conn?.writeBytes) {
      this.#writeBytes = this.#conn.writeBytes;
      this.#probed = true;
      return;
    }
    try {
      this.#writeBytes = await probeWriteBytes(this.#smp, this.#packetBytes);
    } catch {
      this.#writeBytes = GATT_WRITE_BYTES;
    }
    this.#probed = true;
  }

  async #sendImage(pending, total) {
    for (;;) {
      try {
        return await upload(this.#smp, pending.bytes, pending.sha, this.#uploadPacketBytes(pending), sent => {
          this.#set({ progress: { sent, total } });
        });
      } catch (error) {
        const smaller = this.#conn?.writeBytes ? null : SMALLER_WRITES.find(size => size < this.#writeBytes);
        if (!(error instanceof SmpWriteRejected) || !this.#conn || !smaller) throw error;
        this.#writeBytes = smaller;
      }
    }
  }

  #uploadPacketBytes(pending) {
    if (this.#conn?.writeBytes) return this.#packetBytes;
    const oneWrite = this.#writeBytes > GATT_WRITE_BYTES && dataRoom(pending.bytes, pending.sha, 0, this.#writeBytes) > 0;
    return oneWrite ? Math.min(this.#packetBytes, this.#writeBytes) : this.#packetBytes;
  }

  #closed() {
    const lostKey = this.#state.transport === 'usb' ? 'usb_link_lost' : 'link_lost';
    const expected = this.#leaving || this.#state.phase === 'installing';
    const notice = !expected && BUSY_PHASES.has(this.#state.phase) ? { key: lostKey } : this.#state.notice;
    this.#conn = null;
    this.#server = null;
    this.#serverNonce = null;
    this.#pendingUpload = null;
    this.#packetBytes = null;
    this.#smp.close(new Error('The station link dropped.'));
    this.#set({
      phase: 'offline',
      task: null,
      transport: null,
      deviceName: null,
      hasSmp: false,
      identity: null,
      address: null,
      settings: null,
      status: null,
      image: null,
      running: null,
      progress: null,
      notice,
    });
  }

  #set(patch) {
    this.#state = { ...this.#state, ...patch };
    this.#onChange(this.#state);
  }
}
