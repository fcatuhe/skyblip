import { decodeFrame, encodeFrame } from '#skyblip/link';
import { chunks, overheard as notifyTaps, serialQueue, settled, stageError, timed as timedWork, written as trackWrite } from '#skyblip/link_shared';
import { hasWebSerial } from '#skyblip/readiness';
import { CHANNEL, MAX_PAYLOAD_BYTES, decodeWireFrames, encodeWireFrame } from '#skyblip/wire_frame';

export { hasWebSerial };

export const SKYBLIP_USB_VENDOR = 0x1209;
export const SKYBLIP_USB_PRODUCT = 0x5afe;
export const SKYBLIP_USB_FILTER = { usbVendorId: SKYBLIP_USB_VENDOR, usbProductId: SKYBLIP_USB_PRODUCT };
export const USB_BAUD_RATE = 115200;
export const USB_BUFFER_SIZE = 4096;

const DEFAULT_CONNECT_TIMEOUT_MS = 15_000;
const DEFAULT_OPEN_RETRY_MS = 3_000;
const DEFAULT_OPEN_INTERVAL_MS = 250;
const DECODED_CHANNELS = {
  [CHANNEL.config]: { endpoint: 'config', callback: 'onReply' },
  [CHANNEL.log]: { endpoint: 'log', callback: 'onLog' },
};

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
  generation = 0;

  constructor(port) {
    this.port = port;
  }

  rebind(port) {
    if (this.port !== port) this.generation++;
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

function timed(stage, ms, work) {
  return timedWork(stage, ms, work, 'USB');
}

function delay(ms) {
  return new Promise(resolve => setTimeout(resolve, ms));
}

async function rebindPort(handle, { allowRebind = true } = {}) {
  if (!hasWebSerial() || typeof navigator.serial.getPorts !== 'function') return null;
  const ports = await navigator.serial.getPorts();
  if (handle.port && ports.includes(handle.port) && handle.port.connected !== false && !openPorts.has(handle.port)) {
    const owner = handles.get(handle.port);
    if (!owner || owner === handle) {
      disconnectedPorts.delete(handle.port);
      return handle.port;
    }
  }
  if (!allowRebind) return null;
  const candidates = ports.filter(port => {
    if (port === handle.port) return false;
    if (!isSkyblipPort(port) || openPorts.has(port) || disconnectedPorts.has(port) || port.connected === false) return false;
    const owner = handles.get(port);
    return !owner || owner === handle;
  });
  if (candidates.length !== 1) return null;
  const [replacement] = candidates;
  handle.rebind(replacement);
  return replacement;
}

async function openPort(handle, { timeoutMs, openRetryMs, openIntervalMs, allowRebind = true }) {
  const deadline = Date.now() + timeoutMs;
  const retryUntil = Date.now() + Math.min(openRetryMs, timeoutMs);
  for (;;) {
    let port = handle.port;
    if (!port || disconnectedPorts.has(port) || port.connected === false) {
      port = await rebindPort(handle, { allowRebind });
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
    if (pendingClose) {
      await timed('serial', Math.max(1, deadline - Date.now()), () => pendingClose.catch(settled));
    }
    let opening;
    let opened = false;
    openPorts.add(port);
    try {
      const remaining = Math.max(1, deadline - Date.now());
      opening = Promise.resolve().then(() => port.open({ baudRate: USB_BAUD_RATE, bufferSize: USB_BUFFER_SIZE }));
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
        if (disconnectedPorts.has(port) || port.connected === false) await rebindPort(handle, { allowRebind });
        await delay(Math.min(openIntervalMs, remaining));
        continue;
      }
      throw stageError('serial', error);
    }
  }
}

function overheard(link, entry) {
  notifyTaps(taps, link.handle, link, entry);
}

function dispatchFrame(link, { channel, payload }) {
  const decoded = DECODED_CHANNELS[channel];
  if (decoded) {
    let frame;
    try {
      frame = decodeFrame(payload);
    } catch (error) {
      overheard(link, { endpoint: decoded.endpoint, direction: 'in', frame: null, bytes: payload, error });
      for (const client of link.clients) client[decoded.callback]?.(null, payload, error);
      return;
    }
    overheard(link, { endpoint: decoded.endpoint, direction: 'in', frame, bytes: payload });
    for (const client of link.clients) client[decoded.callback]?.(frame, payload);
    return;
  }
  if (channel === CHANNEL.smp) {
    overheard(link, { endpoint: 'smp', direction: 'in', bytes: payload });
    for (const client of link.clients) client.onSmp?.(payload);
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
    await writer.write(Uint8Array.of(0));
  } catch (error) {
    try { reader?.releaseLock?.(); } catch {}
    try { writer?.releaseLock?.(); } catch {}
    try { await port.close?.(); } catch {}
    openPorts.delete(port);
    throw stageError('serial', error);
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
  };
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
  rebind = true,
  timeoutMs = globalThis.__skyblipTestTimings?.connectTimeoutMs ?? DEFAULT_CONNECT_TIMEOUT_MS,
  openRetryMs = globalThis.__skyblipTestTimings?.usbOpenRetryMs ?? DEFAULT_OPEN_RETRY_MS,
  openIntervalMs = globalThis.__skyblipTestTimings?.usbOpenIntervalMs ?? DEFAULT_OPEN_INTERVAL_MS,
} = {}) {
  const handle = device ? usbHandleFor(device) : await requestUsbHandle();
  const link = await linkOf(handle, { timeoutMs, openRetryMs, openIntervalMs, allowRebind: rebind });
  if (link.closed) {
    const error = new Error('USB link closed before connecting.');
    error.name = 'NetworkError';
    throw stageError('serial', error);
  }
  const client = { onLine, onReply, onLog, onSmp, onClose };
  link.clients.add(client);

  const { exclusive } = link;
  const notify = entry => overheard(link, entry);
  const sent = (endpoint, bytes) => notify({ endpoint, direction: 'out', bytes });
  const written = (endpoint, write) => trackWrite(notify, endpoint, write);
  const writeWire = (channel, payload) => {
    if (link.closed) throw new Error('USB link is closed.');
    return link.writer.write(encodeWireFrame(channel, payload));
  };
  const sendEncoded = (endpoint, channel, fields) => {
    const bytes = encodeFrame(fields);
    return exclusive(() => {
      sent(endpoint, bytes);
      return written(endpoint, () => writeWire(channel, bytes));
    });
  };

  return {
    device: handle,
    port: link.port,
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

    sendConfig(fields) {
      return sendEncoded('config', CHANNEL.config, fields);
    },

    sendLog(fields) {
      return sendEncoded('log', CHANNEL.log, fields);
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
      if (link.clients.size === 0) return closeLink(link);
    },

    disconnect() {
      return closeLink(link);
    },
  };
}
