import { decodeFrame, encodeFrame } from '#skyblip/link';
import { nmeaChecksum, nmeaLines } from '#skyblip/nmea';

export const UUID = {
  nus: '6e400001-b5a3-f393-e0a9-e50e24dcca9e',
  nusRx: '6e400002-b5a3-f393-e0a9-e50e24dcca9e',
  nusTx: '6e400003-b5a3-f393-e0a9-e50e24dcca9e',
  hm10: 0xffe0,
  hm10Chr: 0xffe1,
  skyblip: '69c21301-0187-4204-a91d-02eb8858b440',
  config: '69c21302-0187-4204-a91d-02eb8858b440',
  log: '69c21303-0187-4204-a91d-02eb8858b440',
  smp: '8d53dc1d-1db7-4cd3-868b-8a527460aa84',
  smpChr: 'da2e7828-fbce-4e01-ae9e-261174997c48',
};

export const GATT_WRITE_BYTES = 20;
export const CONNECT_TIMEOUT_MS = globalThis.__skyblipTestTimings?.connectTimeoutMs ?? 15_000;
export const ANDROID_RECONNECT_COOLDOWN_MS = globalThis.__skyblipTestTimings?.androidReconnectCooldownMs ?? 4_500;

const encoder = new TextEncoder();

function isAndroid() {
  return globalThis.navigator?.userAgentData?.platform === 'Android' || /Android/i.test(globalThis.navigator?.userAgent ?? '');
}

export function nmeaSentence(text) {
  const line = text.trim();
  if (!line.startsWith('$') || line.includes('*')) return line;
  return line + '*' + nmeaChecksum(line.slice(1));
}

async function serviceOrNull(server, uuid) {
  try {
    return await server.getPrimaryService(uuid);
  } catch (error) {
    if (error.name === 'NotFoundError') return null;
    throw error;
  }
}

export function addressOf(config) {
  return 'address' in config ? config.address.toString(16).toUpperCase().padStart(6, '0') : null;
}

export function hasWebBluetooth() {
  return Boolean(globalThis.navigator && navigator.bluetooth);
}

export function* chunks(bytes, size = GATT_WRITE_BYTES) {
  for (let at = 0; at < bytes.length; at += size) yield bytes.slice(at, at + size);
}

function gattQueue() {
  let tail = Promise.resolve();
  return operation => {
    const run = tail.then(operation);
    tail = run.then(settled, settled);
    return run;
  };
}

function settled() {}

function bytesOf(event) {
  const view = event.target.value;
  return new Uint8Array(view.buffer, view.byteOffset, view.byteLength);
}

export function reassembleLines(onLine) {
  const feed = nmeaLines(onLine);
  return event => feed(bytesOf(event));
}

async function startNotifications(chr, reset, signal) {
  if (reset) {
    await chr.stopNotifications();
    if (signal?.aborted) return false;
  }
  await chr.startNotifications();
  return !signal?.aborted;
}

async function subscribe(chr, listener, reset, signal) {
  if (!(await startNotifications(chr, reset, signal))) return null;
  chr.addEventListener('characteristicvaluechanged', listener);
  return async () => {
    chr.removeEventListener('characteristicvaluechanged', listener);
    await chr.stopNotifications();
  };
}

async function openStream(server, onLine, reset, signal) {
  const nus = await serviceOrNull(server, UUID.nus);
  if (signal?.aborted) return null;
  if (nus) {
    const tx = await nus.getCharacteristic(UUID.nusTx);
    if (signal?.aborted) return null;
    const rx = await nus.getCharacteristic(UUID.nusRx);
    if (signal?.aborted) return null;
    const stop = await subscribe(tx, reassembleLines(onLine), reset, signal);
    return stop ? { write: rx, transport: 'Nordic UART', stop } : null;
  }
  const hm10 = await serviceOrNull(server, UUID.hm10);
  if (!hm10 || signal?.aborted) return null;
  const chr = await hm10.getCharacteristic(UUID.hm10Chr);
  if (signal?.aborted) return null;
  const stop = await subscribe(chr, reassembleLines(onLine), reset, signal);
  return stop ? { write: chr, transport: 'HM-10', stop } : null;
}

async function openFrames(server, uuid, onFrame, reset, signal) {
  const svc = await serviceOrNull(server, UUID.skyblip);
  if (!svc || signal?.aborted) return null;
  const chr = await svc.getCharacteristic(uuid);
  if (signal?.aborted) return null;
  const stop = await subscribe(chr, event => {
    const bytes = bytesOf(event);
    let frame;
    try {
      frame = decodeFrame(bytes);
    } catch (error) {
      return onFrame(null, bytes, error);
    }
    onFrame(frame, bytes);
  }, reset, signal);
  return stop ? { chr, stop } : null;
}

const openConfig = (server, onReply, reset, signal) => openFrames(server, UUID.config, onReply, reset, signal);
const openLog = (server, onLog, reset, signal) => openFrames(server, UUID.log, onLog, reset, signal);

async function openSmp(server, onSmp, reset, signal) {
  const svc = await serviceOrNull(server, UUID.smp);
  if (!svc || signal?.aborted) return null;
  const chr = await svc.getCharacteristic(UUID.smpChr);
  if (signal?.aborted || !(await startNotifications(chr, reset, signal))) return null;
  chr.addEventListener('characteristicvaluechanged', event => onSmp(bytesOf(event)));
  return chr;
}

const DEVICE_FILTERS = [
  { services: [UUID.nus] },
  { services: [UUID.hm10] },
  { namePrefix: 'skyBlip' },
  { namePrefix: 'SoftRF' },
];
const OPTIONAL_SERVICES = [UUID.nus, UUID.hm10, UUID.skyblip, UUID.smp];

export function requestDevice({ names = [], namePrefixes = [] } = {}) {
  if (!hasWebBluetooth()) throw new Error('This browser has no Web Bluetooth: use Chrome or Edge.');
  const filters = [...names.map(name => ({ name })), ...namePrefixes.map(namePrefix => ({ namePrefix }))];
  return navigator.bluetooth.requestDevice({ filters: filters.length > 0 ? filters : DEVICE_FILTERS, optionalServices: OPTIONAL_SERVICES });
}

export async function permittedDevices() {
  if (!hasWebBluetooth() || typeof navigator.bluetooth.getDevices !== 'function') return [];
  return navigator.bluetooth.getDevices();
}

const links = new Map();
const taps = new Map();
const reconnected = new WeakSet();
const disconnectedAt = new Map();

function deviceKey(device) {
  return device.id ?? device;
}

function markDisconnected(device) {
  disconnectedAt.set(deviceKey(device), Date.now());
}

function disconnectGatt(device) {
  if (!device.gatt.connected) return;
  markDisconnected(device);
  device.gatt.disconnect();
}

async function waitForAndroidCooldown(device, cooldownMs) {
  if (!isAndroid() || cooldownMs <= 0) return;
  const at = disconnectedAt.get(deviceKey(device));
  if (at === undefined) return;
  const wait = cooldownMs - (Date.now() - at);
  if (wait > 0) await new Promise(resolve => setTimeout(resolve, wait));
}

function linkOf(device, timeoutMs, reconnectCooldownMs) {
  let link = links.get(device);
  if (!link) {
    link = openLink(device, () => {
      if (links.get(device) !== link) return false;
      links.delete(device);
      return true;
    }, timeoutMs, reconnectCooldownMs);
    links.set(device, link);
    link.catch(() => links.delete(device));
  }
  return link;
}

function stageError(stage, error) {
  if (error && typeof error === 'object' && !('stage' in error)) {
    try {
      error.stage = stage;
    } catch {}
  }
  return error;
}

function timed(stage, ms, work) {
  let timer;
  const controller = new AbortController();
  const deadline = new Promise((_, reject) => {
    timer = setTimeout(() => {
      controller.abort();
      const error = new Error(`Bluetooth timed out during ${stage}.`);
      error.name = 'TimeoutError';
      reject(stageError(stage, error));
    }, ms);
  });
  const attempt = Promise.resolve().then(() => work(controller.signal)).catch(error => {
    throw stageError(stage, error);
  });
  attempt.catch(settled);
  return Promise.race([attempt, deadline]).finally(() => clearTimeout(timer));
}

async function openLink(device, forget, timeoutMs, reconnectCooldownMs) {
  await waitForAndroidCooldown(device, reconnectCooldownMs);
  let connecting;
  let server;
  try {
    connecting = Promise.resolve().then(() => device.gatt.connect());
    server = await timed('gatt', timeoutMs, () => connecting);
  } catch (error) {
    connecting?.then(() => {
      if (!links.has(device)) disconnectGatt(device);
    }, settled);
    throw error;
  }
  const link = {
    device, closed: false, server, clients: new Set(), exclusive: gattQueue(),
    tapped: null, stream: null, config: null, log: null, smp: null, forget,
    reset: !isAndroid() && reconnected.has(device), notified: false,
  };
  device.addEventListener('gattserverdisconnected', () => {
    markDisconnected(device);
    if (link.notified) reconnected.add(device);
    if (!forget()) return;
    for (const client of link.clients) client.onClose?.(device.name);
    link.clients.clear();
    overheard(link, { event: 'close' });
    link.closed = true;
  }, { once: true });
  overheard(link, { event: 'open' });
  return link;
}

const CALLBACKS = { stream: 'onLine', config: 'onReply', log: 'onLog', smp: 'onSmp' };
const HEARD = {
  stream: line => ({ line }),
  config: (frame, bytes, error) => ({ frame, bytes, error }),
  log: (frame, bytes, error) => ({ frame, bytes, error }),
  smp: bytes => ({ bytes }),
};

function open(link, endpoint, opener, { queued = true, timeoutMs = CONNECT_TIMEOUT_MS } = {}) {
  const run = () => timed(endpoint, timeoutMs, signal => opener(link.server, (...args) => {
    overheard(link, { endpoint, direction: 'in', ...HEARD[endpoint](...args) });
    for (const client of link.clients) client[CALLBACKS[endpoint]]?.(...args);
  }, link.reset, signal));
  link[endpoint] ??= (queued ? link.exclusive(run) : run()).then(opened => {
    if (opened) link.notified = true;
    return opened;
  }, error => {
    link[endpoint] = null;
    throw stageError(endpoint, error);
  });
  return link[endpoint];
}

function overheard(link, entry) {
  if (link.closed) return;
  for (const listener of taps.get(link.device) ?? []) {
    try {
      listener(entry);
    } catch (error) {
      console.error('A tap failed on a frame, and the link carried on:', error);
    }
  }
}

const TAPPED = { stream: openStream, log: openLog };

function openTapped(link) {
  link.tapped ??= link.exclusive(async () => {
    for (const [endpoint, opener] of Object.entries(TAPPED)) {
      if (link[endpoint]) continue;
      try {
        await open(link, endpoint, opener, { queued: false });
      } catch (error) {
        overheard(link, { event: 'failed', endpoint, error });
      }
    }
  });
  return link.tapped;
}

function closeTapped(link) {
  link.tapped = null;
  return link.exclusive(async () => {
    for (const endpoint of Object.keys(TAPPED)) {
      const wanted = taps.has(link.device) || [...link.clients].some(client => client[CALLBACKS[endpoint]]);
      const opened = link[endpoint];
      if (wanted || link.closed || !opened) continue;
      link[endpoint] = null;
      await (await opened)?.stop();
    }
  });
}

export function tap(device, listener) {
  if (!taps.has(device)) taps.set(device, new Set());
  taps.get(device).add(listener);
  links.get(device)?.then(openTapped, error => listener({ event: 'failed', error }));
  return () => {
    const listeners = taps.get(device);
    listeners?.delete(listener);
    if (listeners?.size !== 0) return;
    taps.delete(device);
    if (device.gatt.connected) {
      links.get(device)?.then(closeTapped).catch(error => console.warn('The terminal could not stop the endpoints it opened:', error.message));
    }
  };
}

export async function connect({ device = null, onLine, onReply, onLog, onSmp, onClose, timeoutMs = CONNECT_TIMEOUT_MS, reconnectCooldownMs = ANDROID_RECONNECT_COOLDOWN_MS }) {
  device ??= await requestDevice();
  const link = await linkOf(device, timeoutMs, reconnectCooldownMs);
  const client = { onLine, onReply, onLog, onSmp, onClose };
  link.clients.add(client);

  let stream, config, log, smp;
  const abandon = () => {
    link.clients.delete(client);
    if (link.clients.size > 0) return;
    disconnectGatt(device);
    link.forget();
  };
  try {
    stream = onLine ? await open(link, 'stream', openStream, { timeoutMs }) : null;
    config = await open(link, 'config', openConfig, { timeoutMs });
    log = onLog ? await open(link, 'log', openLog, { timeoutMs }) : null;
    smp = onSmp ? await open(link, 'smp', openSmp, { timeoutMs }) : null;
  } catch (error) {
    abandon();
    throw error;
  }
  if (!stream && !config) {
    abandon();
    throw stageError('config', new Error('No serial or config service on this device.'));
  }
  if (taps.has(device)) openTapped(link);
  const { exclusive } = link;
  const sent = (endpoint, bytes) => overheard(link, { endpoint, direction: 'out', bytes });
  const written = async (endpoint, write) => {
    try {
      return await write();
    } catch (error) {
      overheard(link, { event: 'failed', endpoint, error });
      throw error;
    }
  };

  return {
    device,
    name: device.name || '(unnamed)',
    transport: stream ? stream.transport : 'none',
    hasStream: Boolean(stream),
    hasConfig: Boolean(config),
    hasLog: Boolean(log),
    hasSmp: Boolean(smp),

    async sendLine(text) {
      if (!stream) throw new Error('This device has no serial endpoint.');
      const bytes = encoder.encode(nmeaSentence(text) + '\r\n');
      sent('stream', bytes);
      for (const chunk of chunks(bytes)) {
        await exclusive(() => written('stream', () => stream.write.writeValueWithoutResponse(chunk)));
      }
    },

    async sendConfig(fields) {
      if (!config) throw new Error('This device has no config endpoint.');
      const bytes = encodeFrame(fields);
      await exclusive(() => {
        sent('config', bytes);
        return written('config', () => config.chr.writeValueWithResponse(bytes));
      });
    },

    async sendLog(fields) {
      if (!log) throw new Error('This device has no log endpoint.');
      const bytes = encodeFrame(fields);
      await exclusive(() => {
        sent('log', bytes);
        return written('log', () => log.chr.writeValueWithResponse(bytes));
      });
    },

    async sendSmp(packet, writeBytes = GATT_WRITE_BYTES) {
      if (!smp) throw new Error('This device has no SMP service.');
      sent('smp', packet);
      for (const chunk of chunks(packet, writeBytes)) {
        await exclusive(() => written('smp', () => smp.writeValueWithoutResponse(chunk)));
      }
    },

    release() {
      link.clients.delete(client);
      if (link.clients.size === 0) disconnectGatt(device);
    },

    disconnect() {
      disconnectGatt(device);
    },
  };
}
