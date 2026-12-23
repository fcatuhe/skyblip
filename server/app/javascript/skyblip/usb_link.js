import { decodeFrame, encodeFrame } from '#skyblip/link';
import { nmeaLines } from '#skyblip/nmea';
import { CHANNEL, MAX_PAYLOAD_BYTES, decodeWireFrames, encodeWireFrame } from '#skyblip/wire_frame';

export const SKYBLIP_USB_VENDOR = 0x1209;
export const SKYBLIP_USB_PRODUCT = 0x5afe;
export const SKYBLIP_USB_FILTER = { usbVendorId: SKYBLIP_USB_VENDOR, usbProductId: SKYBLIP_USB_PRODUCT };
export const USB_BAUD_RATE = 115200;

const DEFAULT_CONNECT_TIMEOUT_MS = 15_000;
const DEFAULT_OPEN_RETRY_MS = 3_000;
const DEFAULT_OPEN_INTERVAL_MS = 250;

const handles = new WeakMap();
const links = new Map();
const taps = new Map();
const openPorts = new Set();
const disconnectedPorts = new WeakSet();
const closingPorts = new WeakMap();

export function isSkyblipPort(port) {
  const info = port?.getInfo?.() ?? {};
  return info.usbVendorId === SKYBLIP_USB_VENDOR && info.usbProductId === SKYBLIP_USB_PRODUCT;
}

export class UsbDeviceHandle {
  kind = 'usb';
  name = 'skyBlip USB';
  slug = null;
  deviceId = null;

  constructor(port) {
    this.port = port;
  }

  get usbInfo() {
    return this.port?.getInfo?.() ?? {};
  }

  rebind(port) {
    this.port = port;
    if (port) handles.set(port, this);
    return this;
  }

  forget() {
    return this.port?.forget?.() ?? Promise.resolve();
  }
}

export function usbHandleFor(port) {
  if (isUsbHandle(port)) return port;
  let handle = handles.get(port);
  if (!handle) {
    handle = new UsbDeviceHandle(port);
    handles.set(port, handle);
  }
  return handle;
}

export function isUsbHandle(device) {
  return Boolean(device && device.kind === 'usb');
}

export function hasWebSerial(scope = globalThis) {
  return Boolean(scope?.navigator?.serial);
}

export async function requestUsbHandle() {
  if (!hasWebSerial()) throw new Error('This browser has no Web Serial: use Chrome or Edge.');
  const port = await navigator.serial.requestPort({ filters: [SKYBLIP_USB_FILTER] });
  return usbHandleFor(port);
}

export async function permittedUsbHandles() {
  if (!hasWebSerial() || typeof navigator.serial.getPorts !== 'function') return [];
  const ports = await navigator.serial.getPorts();
  return ports.filter(isSkyblipPort).map(usbHandleFor);
}

function serialQueue() {
  let tail = Promise.resolve();
  return operation => {
    const run = tail.then(operation);
    tail = run.then(settled, settled);
    return run;
  };
}

function settled() {}

function* chunks(bytes, size = MAX_PAYLOAD_BYTES) {
  for (let at = 0; at < bytes.length; at += size) yield bytes.subarray(at, at + size);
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
  const deadline = new Promise((_, reject) => {
    timer = setTimeout(() => {
      const error = new Error(`USB timed out during ${stage}.`);
      error.name = 'TimeoutError';
      reject(stageError(stage, error));
    }, ms);
  });
  const attempt = Promise.resolve().then(work).catch(error => {
    throw stageError(stage, error);
  });
  attempt.catch(settled);
  return Promise.race([attempt, deadline]).finally(() => clearTimeout(timer));
}

function delay(ms) {
  return new Promise(resolve => setTimeout(resolve, ms));
}

async function rebindPort(handle) {
  if (!hasWebSerial() || typeof navigator.serial.getPorts !== 'function') return null;
  const ports = await navigator.serial.getPorts();
  const replacement = ports.find(port => {
    if (port === handle.port) return false;
    if (!isSkyblipPort(port) || openPorts.has(port) || disconnectedPorts.has(port) || port.connected === false) return false;
    const owner = handles.get(port);
    return !owner || owner === handle;
  });
  if (replacement) {
    handle.rebind(replacement);
    return replacement;
  }
  if (handle.port && ports.includes(handle.port) && handle.port.connected !== false && !openPorts.has(handle.port)) {
    const owner = handles.get(handle.port);
    if (!owner || owner === handle) {
      disconnectedPorts.delete(handle.port);
      return handle.port;
    }
  }
  return null;
}

async function openPort(handle, { timeoutMs, openRetryMs, openIntervalMs }) {
  const deadline = Date.now() + timeoutMs;
  const retryUntil = Date.now() + Math.min(openRetryMs, timeoutMs);
  for (;;) {
    let port = handle.port;
    if (!port || disconnectedPorts.has(port) || port.connected === false) {
      port = await rebindPort(handle);
      if (!port) {
        const remaining = retryUntil - Date.now();
        if (remaining > 0) {
          await delay(Math.min(openIntervalMs, remaining));
          continue;
        }
        const error = new Error('USB device is disconnected.');
        error.name = 'NetworkError';
        throw stageError('serial', error);
      }
    }
    const pendingClose = closingPorts.get(port);
    if (pendingClose) await pendingClose.catch(settled);
    let opening;
    let opened = false;
    openPorts.add(port);
    try {
      const remaining = Math.max(1, deadline - Date.now());
      opening = Promise.resolve().then(() => port.open({ baudRate: USB_BAUD_RATE }));
      await timed('serial', remaining, () => opening);
      opened = true;
      return port;
    } catch (error) {
      openPorts.delete(port);
      if (!opened && opening) {
        opening.then(() => {
          if (!openPorts.has(port)) return port.close?.().catch(settled);
        }, settled);
      }
      const transient = error?.name === 'NetworkError' || error?.name === 'InvalidStateError';
      const remaining = retryUntil - Date.now();
      if (transient && remaining > 0) {
        if (disconnectedPorts.has(port) || port.connected === false) await rebindPort(handle);
        await delay(Math.min(openIntervalMs, remaining));
        continue;
      }
      throw stageError('serial', error);
    }
  }
}

function overheard(link, entry) {
  if (link.closed) return;
  for (const listener of taps.get(link.handle) ?? []) {
    try {
      listener(entry);
    } catch (error) {
      console.error('A tap failed on a frame, and the link carried on:', error);
    }
  }
}

function dispatchFrame(link, { channel, payload }) {
  if (channel === CHANNEL.config) {
    let frame;
    try {
      frame = decodeFrame(payload);
    } catch (error) {
      overheard(link, { endpoint: 'config', direction: 'in', frame: null, bytes: payload, error });
      for (const client of link.clients) client.onReply?.(null, payload, error);
      return;
    }
    overheard(link, { endpoint: 'config', direction: 'in', frame, bytes: payload });
    for (const client of link.clients) client.onReply?.(frame, payload);
    return;
  }
  if (channel === CHANNEL.log) {
    let frame;
    try {
      frame = decodeFrame(payload);
    } catch (error) {
      overheard(link, { endpoint: 'log', direction: 'in', frame: null, bytes: payload, error });
      for (const client of link.clients) client.onLog?.(null, payload, error);
      return;
    }
    overheard(link, { endpoint: 'log', direction: 'in', frame, bytes: payload });
    for (const client of link.clients) client.onLog?.(frame, payload);
    return;
  }
  if (channel === CHANNEL.smp) {
    overheard(link, { endpoint: 'smp', direction: 'in', bytes: payload });
    for (const client of link.clients) client.onSmp?.(payload);
    return;
  }
  if (channel === CHANNEL.nmea) {
    link.feedNmea(payload);
  }
}

function closeLink(link) {
  if (link.closing) return link.closing;
  const finish = async () => {
    const { port, reader, writer, onDisconnect } = link;
    port.removeEventListener?.('disconnect', onDisconnect);
    try {
      await port.setSignals?.({ dataTerminalReady: false });
    } catch {}
    try {
      await reader?.cancel?.();
    } catch {}
    try {
      reader?.releaseLock?.();
    } catch {}
    try {
      writer?.releaseLock?.();
    } catch {}
    try {
      await port.close?.();
    } catch {}
    openPorts.delete(port);
  };
  link.closing = finish();
  closingPorts.set(link.port, link.closing);
  if (link.forget()) {
    const clients = [...link.clients];
    link.clients.clear();
    for (const client of clients) client.onClose?.(link.handle.name);
    overheard(link, { event: 'close' });
  }
  link.closed = true;
  return link.closing;
}

async function readLoop(link) {
  const feed = decodeWireFrames(
    frame => dispatchFrame(link, frame),
    reason => overheard(link, { event: 'failed', error: new Error(`wire frame ${reason}`) }),
  );
  try {
    for (;;) {
      const { value, done } = await link.reader.read();
      if (done) break;
      if (value?.length) feed(value);
    }
  } catch (error) {
    if (!link.closing) disconnectedPorts.add(link.port);
  } finally {
    try {
      link.reader.releaseLock();
    } catch {}
    if (!link.closing) {
      if (link.port.connected === false) disconnectedPorts.add(link.port);
      closeLink(link);
    }
  }
}

async function openLink(handle, forget, options) {
  const port = await openPort(handle, options);
  try {
    await port.setSignals?.({ dataTerminalReady: true });
  } catch {}
  if (disconnectedPorts.has(port) || port.connected === false) {
    try { await port.close?.(); } catch {}
    openPorts.delete(port);
    const error = new Error('USB serial port disconnected while opening.');
    error.name = 'NetworkError';
    throw stageError('serial', error);
  }
  let reader = null;
  let writer = null;
  try {
    reader = port.readable?.getReader?.() ?? null;
    writer = port.writable?.getWriter?.() ?? null;
    if (!reader || !writer) {
      const error = new Error('USB serial port has no readable or writable stream.');
      error.name = 'NetworkError';
      throw stageError('serial', error);
    }
  } catch (error) {
    try { reader?.releaseLock?.(); } catch {}
    try { writer?.releaseLock?.(); } catch {}
    try { await port.close?.(); } catch {}
    openPorts.delete(port);
    throw error;
  }
  const link = {
    handle,
    port,
    reader,
    writer,
    closed: false,
    closing: null,
    clients: new Set(),
    exclusive: serialQueue(),
    forget,
    onDisconnect: null,
    feedNmea: null,
  };
  link.feedNmea = nmeaLines(line => {
    overheard(link, { endpoint: 'stream', direction: 'in', line });
    for (const client of link.clients) client.onLine?.(line);
  });
  link.onDisconnect = () => {
    disconnectedPorts.add(port);
    closeLink(link);
  };
  port.addEventListener?.('disconnect', link.onDisconnect, { once: true });
  overheard(link, { event: 'open' });
  readLoop(link);
  return link;
}

function linkOf(handle, options) {
  let link = links.get(handle);
  if (!link) {
    link = openLink(handle, () => {
      if (links.get(handle) !== link) return false;
      links.delete(handle);
      return true;
    }, options);
    links.set(handle, link);
    link.catch(() => {
      if (links.get(handle) === link) links.delete(handle);
    });
  }
  return link;
}

export function tapUsb(handle, listener) {
  if (!taps.has(handle)) taps.set(handle, new Set());
  taps.get(handle).add(listener);
  return () => {
    const listeners = taps.get(handle);
    listeners?.delete(listener);
    if (listeners?.size === 0) taps.delete(handle);
  };
}

export async function connectUsb({
  device = null,
  onLine,
  onReply,
  onLog,
  onSmp,
  onClose,
  timeoutMs = globalThis.__skyblipTestTimings?.connectTimeoutMs ?? DEFAULT_CONNECT_TIMEOUT_MS,
  openRetryMs = globalThis.__skyblipTestTimings?.usbOpenRetryMs ?? DEFAULT_OPEN_RETRY_MS,
  openIntervalMs = globalThis.__skyblipTestTimings?.usbOpenIntervalMs ?? DEFAULT_OPEN_INTERVAL_MS,
} = {}) {
  const handle = device ? usbHandleFor(device) : await requestUsbHandle();
  const link = await linkOf(handle, { timeoutMs, openRetryMs, openIntervalMs });
  if (link.closed) {
    const error = new Error('USB link closed before connecting.');
    error.name = 'NetworkError';
    throw stageError('serial', error);
  }
  const client = { onLine, onReply, onLog, onSmp, onClose };
  link.clients.add(client);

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
  const writeWire = (channel, payload) => {
    if (link.closed) throw new Error('USB link is closed.');
    return link.writer.write(encodeWireFrame(channel, payload));
  };

  return {
    device: handle,
    name: handle.name || '(unnamed)',
    transport: 'USB',
    kind: 'usb',
    hasStream: false,
    hasConfig: true,
    hasLog: true,
    hasSmp: true,
    writeBytes: MAX_PAYLOAD_BYTES,

    async sendLine() {
      throw new Error('This device has no serial endpoint.');
    },

    async sendConfig(fields) {
      const bytes = encodeFrame(fields);
      await exclusive(() => {
        sent('config', bytes);
        return written('config', () => writeWire(CHANNEL.config, bytes));
      });
    },

    async sendLog(fields) {
      const bytes = encodeFrame(fields);
      await exclusive(() => {
        sent('log', bytes);
        return written('log', () => writeWire(CHANNEL.log, bytes));
      });
    },

    async sendSmp(packet, writeBytes = MAX_PAYLOAD_BYTES) {
      const size = Math.min(writeBytes, MAX_PAYLOAD_BYTES);
      sent('smp', packet);
      for (const chunk of chunks(packet, size)) {
        await exclusive(() => written('smp', () => writeWire(CHANNEL.smp, chunk)));
      }
    },

    release() {
      link.clients.delete(client);
      if (link.clients.size === 0) closeLink(link);
    },

    disconnect() {
      closeLink(link);
    },
  };
}
