import { addressOf, hasWebBluetooth } from '#skyblip/ble';
import { hex } from '#skyblip/link';
import { canConnect, connect } from '#skyblip/transport';
import { isUsbHandle } from '#skyblip/usb_link';

export { hasWebBluetooth };

export const PROMPT_CEILING_MS = 30_000;

const BUSY = new Set(['asking', 'confirming', 'registering', 'unlocking']);

export class ServerRefusal extends Error {
  constructor(key, detail = null) {
    super(detail ? `${key}: ${detail}` : key);
    this.key = key;
    this.detail = detail;
  }
}

export async function postJson(url, body, { token = null, browser = null } = {}) {
  let response;
  try {
    response = await fetch(url, {
      method: 'POST',
      headers: {
        'Content-Type': 'application/json', Accept: 'application/json',
        ...(token ? { 'X-CSRF-Token': token } : {}), ...(browser ? { 'X-Briefing-Browser': browser } : {}),
      },
      body: JSON.stringify(body),
    });
  } catch (error) {
    throw new ServerRefusal('unreachable', error.message);
  }
  const reply = await response.json().catch(() => null);
  if (response.ok && reply) return reply;
  if (reply?.error) throw new ServerRefusal(reply.error);
  throw new ServerRefusal('failed', `HTTP ${response.status}`);
}

export function httpServer({ challenges, registrations, token = null, browser = null }) {
  return {
    challenge: body => postJson(challenges, body, { token, browser }),
    register: body => postJson(registrations, body, { token, browser }),
  };
}

export class ActivationExchange {
  #server;
  #serverNonce = null;

  constructor(server) {
    this.#server = server;
  }

  reset() {
    this.#serverNonce = null;
  }

  async answerChallenge({ nonce, server_key_id }) {
    const answer = await this.#server.challenge({
      unit_nonce: hex(nonce),
      server_key_id: hex(server_key_id),
    });
    this.#serverNonce = answer.server_nonce;
    return { command: 'register', server_nonce: answer.server_nonce, signature: answer.signature };
  }

  async answerRegistration({ command, ...frame }) {
    const registration = relayed(frame);
    const answer = await this.#server.register({ ...registration, server_nonce: this.#serverNonce });
    return { command: 'unlock', serial: answer.serial, signature: answer.signature };
  }
}

export function registrationUnit({ command, ...frame }) {
  const registration = relayed(frame);
  return `${registration.device_id} ${registration.public_key.slice(0, 8)}`;
}

export class Activator {
  #onChange;
  #exchange;
  #device = null;
  #bluetoothDevice;
  #leaving = false;
  #lastCommand = null;
  #state = { phase: 'offline', device: null, address: null, read: false, notice: null };

  constructor({ onChange, server, device = null }) {
    this.#onChange = onChange;
    this.#exchange = new ActivationExchange(server);
    this.#bluetoothDevice = device;
  }

  get state() {
    return this.#state;
  }

  async connect() {
    if (!canConnect(this.#bluetoothDevice)) return this.#set({ notice: { key: 'no_bluetooth' } });
    this.#leaving = false;
    this.#set({ phase: 'connecting', notice: null });
    let device;
    try {
      device = await connect({ device: this.#bluetoothDevice, onReply: reply => this.#receive(reply), onClose: () => this.#closed() });
    } catch (error) {
      return this.#set({
        phase: 'offline',
        notice: error.name === 'NotFoundError' ? null : { key: 'failed', detail: error.message, ...(error.stage && { stage: error.stage }) },
      });
    }
    if (!device.hasConfig) {
      this.#leaving = true;
      device.disconnect();
      return this.#set({ phase: 'offline', notice: { key: 'not_skyblip' } });
    }
    this.#device = device;
    this.#set({ phase: 'ready', device: device.name });
    await this.#send({ command: 'get' });
  }

  disconnect() {
    this.#leaving = true;
    if (this.#device) this.#device.disconnect();
  }

  activate() {
    if (this.#state.phase !== 'ready') return;
    this.#set({ phase: 'asking', notice: null });
    return this.#send({ command: 'challenge' });
  }

  async #send(command, device = this.#device) {
    if (!device || device !== this.#device) return false;
    this.#lastCommand = command.command;
    try {
      await device.sendConfig(command);
      return true;
    } catch (error) {
      if (this.#device === device) this.#set({ phase: 'ready', notice: { key: 'failed', detail: error.message, lastCommand: this.#lastCommand } });
      return false;
    }
  }

  #receive(reply) {
    if (!reply) return;
    if (reply.command === 'config') this.#set({ address: addressOf(reply), read: true });
    else if (reply.command === 'challenge' && this.#state.phase === 'asking') return this.#challenge(reply);
    else if (reply.command === 'registration' && ['asking', 'confirming'].includes(this.#state.phase)) return this.#register(reply);
    else if (reply.command === 'acknowledgement') this.#acked(reply);
  }

  #acked(reply) {
    const { phase } = this.#state;
    if (reply.reason === 'small_mtu') return this.#set({ phase: 'ready', notice: { key: 'small_mtu', lastCommand: this.#lastCommand } });
    if (reply.reason === 'claimed') return this.#set({ phase: 'ready', notice: { key: 'claimed' } });
    if (!BUSY.has(phase)) return;
    if (reply.pending && reply.reason === 'confirm_register') return this.#set({ phase: 'confirming' });
    if (reply.acknowledge && reply.reason === 'unlock' && phase === 'unlocking') return this.#unlocked();
    this.#set({ phase: 'ready', notice: { key: reply.reason || 'refused' } });
  }

  async #challenge(reply) {
    const device = this.#device;
    const command = await this.#ask(device, () => this.#exchange.answerChallenge(reply));
    if (!command) return;
    return this.#send(command);
  }

  async #register(reply) {
    const device = this.#device;
    const unit = registrationUnit(reply);
    this.#set({ phase: 'registering' });
    const command = await this.#ask(device, () => this.#exchange.answerRegistration(reply), unit);
    if (!command) return;
    this.#set({ phase: 'unlocking' });
    return this.#send(command);
  }

  async #ask(device, request, unit = null) {
    try {
      const answer = await request();
      return this.#device === device ? answer : null;
    } catch (error) {
      if (!(error instanceof ServerRefusal)) throw error;
      if (this.#device === device) this.#set({ phase: 'ready', notice: { key: `server_${error.key}`, detail: error.detail ?? unit } });
      return null;
    }
  }

  #unlocked() {
    this.#set({ phase: 'ready', notice: { key: 'activated' } });
    return this.#send({ command: 'get' });
  }

  #closed() {
    const lostKey = isUsbHandle(this.#bluetoothDevice) ? 'usb_link_lost' : 'link_lost';
    const notice = BUSY.has(this.#state.phase) && !this.#leaving ? { key: lostKey, lastCommand: this.#lastCommand } : this.#state.notice;
    this.#device = null;
    this.#exchange.reset();
    this.#set({ phase: 'offline', device: null, address: null, read: false, notice });
  }

  #set(patch) {
    this.#state = { ...this.#state, ...patch };
    this.#onChange(this.#state);
  }
}

export function relayed(frame) {
  return Object.fromEntries(Object.entries(frame).map(([name, value]) => [name, value instanceof Uint8Array ? hex(value) : value]));
}
