import test from 'node:test';
import assert from 'node:assert/strict';

import { decodeFrame, encodeFrame } from '#skyblip/link';
import { lineOf } from '#skyblip/terminal';
import { canConnect, connect, tap } from '#skyblip/transport';
import {
  SKYBLIP_USB_FILTER,
  SKYBLIP_USB_PRODUCT,
  SKYBLIP_USB_VENDOR,
  USB_BAUD_RATE,
  USB_BUFFER_SIZE,
  connectUsb,
  hasWebSerial,
  isSkyblipPort,
  isUsbHandle,
  permittedUsbHandles,
  requestUsbHandle,
  tapUsb,
  usbHandleFor,
} from '#skyblip/usb_link';
import { CHANNEL, MAX_PAYLOAD_BYTES, decodeWireFrames, encodeWireFrame } from '#skyblip/wire_frame';

function fakeSerialPort({ vendorId = SKYBLIP_USB_VENDOR, productId = SKYBLIP_USB_PRODUCT, failOpens = 0, failName = 'NetworkError' } = {}) {
  const port = new EventTarget();
  let controller = null;
  let openAttempts = 0;
  let open = false;
  let writing = false;
  const received = [];
  const rawWrites = [];
  const signals = [];

  port.connected = true;
  port.overlaps = 0;
  port.closedCount = 0;
  port.forgotten = false;
  port.received = received;
  port.rawWrites = rawWrites;
  port.signals = signals;
  port.openedWith = null;
  port.getInfo = () => ({ usbVendorId: vendorId, usbProductId: productId });
  port.setSignals = async value => {
    signals.push(value);
  };
  port.forget = async () => {
    port.forgotten = true;
  };
  port.sendFrame = (channel, payload) => {
    controller?.enqueue(encodeWireFrame(channel, payload));
  };
  port.sendRaw = bytes => {
    controller?.enqueue(bytes);
  };
  port.unplug = () => {
    port.connected = false;
    open = false;
    port.dispatchEvent(new Event('disconnect'));
    try {
      controller?.close();
    } catch {}
    controller = null;
  };

  const feed = decodeWireFrames(frame => received.push(frame));

  port.open = async options => {
    openAttempts++;
    if (openAttempts <= failOpens) {
      throw Object.assign(new Error('Device busy during ModemManager probe.'), { name: failName });
    }
    if (!port.connected) throw Object.assign(new Error('Port is disconnected.'), { name: 'NetworkError' });
    port.openedWith = options;
    open = true;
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
      async write(chunk) {
        if (writing) port.overlaps++;
        writing = true;
        rawWrites.push(Uint8Array.from(chunk));
        await new Promise(resolve => setImmediate(resolve));
        writing = false;
        feed(chunk);
      },
    });
  };
  port.close = async () => {
    if (open) open = false;
    port.closedCount++;
    try {
      controller?.close();
    } catch {}
    controller = null;
  };
  port.openAttempts = () => openAttempts;
  return port;
}

function installSerial({ ports = [], request = null } = {}) {
  const asked = [];
  const serial = Object.assign(new EventTarget(), {
    ports,
    asked,
    getPorts: async () => [...serial.ports],
    requestPort: async options => {
      asked.push(options);
      if (request) return request(options);
      const match = serial.ports.find(isSkyblipPort);
      if (!match) throw Object.assign(new Error('No port selected.'), { name: 'NotFoundError' });
      return match;
    },
  });
  Object.defineProperty(globalThis, 'navigator', { value: { serial }, configurable: true, writable: true });
  return serial;
}

const tick = () => new Promise(resolve => setTimeout(resolve, 10));

test('USB handle wraps a SerialPort stably in a WeakMap and filters permitted ports to 1209:5afe', async () => {
  const skyblip = fakeSerialPort();
  const other = fakeSerialPort({ vendorId: 0x239a, productId: 0x4405 });
  const serial = installSerial({ ports: [other, skyblip] });

  assert.equal(hasWebSerial(), true);
  assert.equal(isSkyblipPort(skyblip), true);
  assert.equal(isSkyblipPort(other), false);

  const h1 = usbHandleFor(skyblip);
  const h2 = usbHandleFor(skyblip);
  assert.equal(h1, h2);
  assert.equal(isUsbHandle(h1), true);
  assert.equal(h1.kind, 'usb');

  const permitted = await permittedUsbHandles();
  assert.deepEqual(permitted, [h1]);

  const picked = await requestUsbHandle();
  assert.equal(picked, h1);
  assert.deepEqual(serial.asked, [{ filters: [SKYBLIP_USB_FILTER] }]);

  await h1.forget();
  assert.equal(skyblip.forgotten, true);
});

test('connectUsb opens at 115200 with DTR, multiplexes config/log/smp frames, and chunks SMP packets at 495 B', async () => {
  const port = fakeSerialPort();
  installSerial({ ports: [port] });
  const handle = usbHandleFor(port);
  const replies = [];
  const logs = [];
  const smps = [];

  const client = await connectUsb({
    device: handle,
    onReply: (frame, bytes, error) => replies.push({ frame, bytes, error }),
    onLog: (frame, bytes, error) => logs.push({ frame, bytes, error }),
    onSmp: bytes => smps.push(bytes),
  });

  assert.deepEqual(port.openedWith, { baudRate: USB_BAUD_RATE, bufferSize: USB_BUFFER_SIZE });
  assert.deepEqual(port.signals, [{ dataTerminalReady: true }]);
  assert.deepEqual(port.rawWrites[0], Uint8Array.of(0));
  assert.equal(client.transport, 'USB');
  assert.equal(client.kind, 'usb');
  assert.equal(client.hasConfig, true);
  assert.equal(client.hasLog, true);
  assert.equal(client.hasSmp, true);
  assert.equal(client.hasStream, false);
  assert.equal(client.writeBytes, MAX_PAYLOAD_BYTES);

  const bigSmp = Uint8Array.from({ length: 1100 }, (_, i) => i & 0xff);
  await Promise.all([
    client.sendConfig({ command: 'status' }),
    client.sendLog({ command: 'list' }),
    client.sendSmp(bigSmp),
  ]);
  assert.equal(port.overlaps, 0);

  const configFrames = port.received.filter(f => f.channel === CHANNEL.config);
  const logFrames = port.received.filter(f => f.channel === CHANNEL.log);
  const smpFrames = port.received.filter(f => f.channel === CHANNEL.smp);
  assert.deepEqual(decodeFrame(configFrames[0].payload), { command: 'status' });
  assert.deepEqual(decodeFrame(logFrames[0].payload), { command: 'list' });
  assert.deepEqual(smpFrames.map(f => f.payload.length), [495, 495, 110]);
  const reassembled = Uint8Array.from(smpFrames.flatMap(f => [...f.payload]));
  assert.deepEqual(reassembled, bigSmp);

  port.sendFrame(CHANNEL.config, encodeFrame({ command: 'status', flight: 'ground' }));
  port.sendFrame(CHANNEL.log, encodeFrame({ command: 'log', acknowledge: true, sessions: 1 }));
  port.sendFrame(CHANNEL.smp, Uint8Array.of(1, 2, 3, 4));
  await tick();

  assert.equal(replies.length, 1);
  assert.equal(replies[0].frame.command, 'status');
  assert.equal(logs.length, 1);
  assert.equal(logs[0].frame.sessions, 1);
  assert.deepEqual(smps, [Uint8Array.of(1, 2, 3, 4)]);

  await assert.rejects(() => client.sendLine('$PFLAU'), /no serial endpoint/);

  client.disconnect();
  await tick();
  assert.deepEqual(port.signals.at(-1), { dataTerminalReady: false });
  assert.equal(port.closedCount, 1);
});

test('two clients share one open USB port, release keeps it open until the last leaves, and disconnect closes for both', async () => {
  const port = fakeSerialPort();
  installSerial({ ports: [port] });
  const handle = usbHandleFor(port);
  const closed = [];
  const r1 = [];
  const r2 = [];

  const c1 = await connectUsb({ device: handle, onReply: f => r1.push(f), onClose: () => closed.push('c1') });
  const c2 = await connectUsb({ device: handle, onReply: f => r2.push(f), onClose: () => closed.push('c2') });
  assert.equal(port.openAttempts(), 1);

  port.sendFrame(CHANNEL.config, encodeFrame({ command: 'status', flight: 'ground' }));
  await tick();
  assert.equal(r1.length, 1);
  assert.equal(r2.length, 1);

  c1.release();
  await tick();
  assert.equal(port.closedCount, 0);
  assert.deepEqual(closed, []);

  port.sendFrame(CHANNEL.config, encodeFrame({ command: 'status', flight: 'airborne' }));
  await tick();
  assert.equal(r1.length, 1);
  assert.equal(r2.length, 2);

  c2.release();
  await tick();
  assert.equal(port.closedCount, 1);
  assert.deepEqual(closed, []);

  const c3 = await connectUsb({ device: handle, onClose: () => closed.push('c3') });
  const c4 = await connectUsb({ device: handle, onClose: () => closed.push('c4') });
  c3.disconnect();
  await tick();
  assert.deepEqual(closed, ['c3', 'c4']);
});

test('tapUsb mirrors open, in/out frames and close in terminal lineOf format', async () => {
  const port = fakeSerialPort();
  installSerial({ ports: [port] });
  const handle = usbHandleFor(port);
  const heard = [];
  const untap = tap(handle, entry => heard.push(lineOf(entry)));

  const client = await connect({ device: handle, onReply: () => {} });
  await client.sendConfig({ command: 'update' });
  port.sendFrame(CHANNEL.config, encodeFrame({ command: 'update', image: 'confirmed' }));
  await tick();
  client.disconnect();
  await tick();
  untap();

  assert.equal(heard[0].event, 'open');
  assert.equal(heard[1].endpoint, 'config');
  assert.equal(heard[1].direction, 'out');
  assert.match(heard[1].text, /"command":"update"/);
  assert.equal(heard[2].endpoint, 'config');
  assert.equal(heard[2].direction, 'in');
  assert.match(heard[2].text, /"image":"confirmed"/);
  assert.equal(heard.at(-1).event, 'close');
});

test('connectUsb retries transient NetworkError during ModemManager probe', async () => {
  const port = fakeSerialPort({ failOpens: 2, failName: 'NetworkError' });
  installSerial({ ports: [port] });
  const client = await connectUsb({ device: usbHandleFor(port), openRetryMs: 300, openIntervalMs: 5 });
  assert.equal(port.openAttempts(), 3);
  assert.equal(client.transport, 'USB');
  client.disconnect();
  await tick();
});

test('connectUsb rebinds a handle to a returning 1209:5afe port after reboot while keeping tap listeners alive', async () => {
  const firstPort = fakeSerialPort();
  const serial = installSerial({ ports: [firstPort] });
  const handle = usbHandleFor(firstPort);
  const events = [];
  const untap = tapUsb(handle, entry => events.push(entry.event ?? entry.direction));
  let closed = 0;

  const client = await connectUsb({ device: handle, onClose: () => closed++ });
  firstPort.unplug();
  await tick();
  assert.equal(closed, 1);

  const returningPort = fakeSerialPort();
  serial.ports = [returningPort];

  const again = await connectUsb({ device: handle, openRetryMs: 200, openIntervalMs: 5 });
  assert.equal(again.device, handle);
  assert.equal(handle.port, returningPort);
  assert.equal(usbHandleFor(returningPort), handle);

  await again.sendConfig({ command: 'status' });
  await tick();
  assert.deepEqual(events, ['open', 'close', 'open', 'out']);

  again.disconnect();
  untap();
  await tick();
});

test('transport canConnect distinguishes USB handles, BLE handles and absent capabilities', () => {
  const port = fakeSerialPort();
  installSerial({ ports: [port] });
  const handle = usbHandleFor(port);
  assert.equal(canConnect(handle), true);
  assert.equal(canConnect({ gatt: {} }), false);
  assert.equal(canConnect(null), false);

  Object.defineProperty(globalThis, 'navigator', { value: { bluetooth: {} }, configurable: true, writable: true });
  assert.equal(canConnect(handle), false);
  assert.equal(canConnect({ gatt: {} }), true);
  assert.equal(canConnect(null), true);

  Object.defineProperty(globalThis, 'navigator', { value: {}, configurable: true, writable: true });
  assert.equal(canConnect(handle), false);
  assert.equal(canConnect(null), false);
});

test('rebindPort never steals an idle port owned by another handle', async () => {
  const goPort = fakeSerialPort();
  const bravoPort = fakeSerialPort();
  const serial = installSerial({ ports: [goPort, bravoPort] });
  const goHandle = usbHandleFor(goPort);
  const bravoHandle = usbHandleFor(bravoPort);

  const goClient = await connectUsb({ device: goHandle });
  goPort.unplug();
  await tick();
  serial.ports = [bravoPort];

  await assert.rejects(
    () => connectUsb({ device: goHandle, openRetryMs: 15, openIntervalMs: 5 }),
    error => error.name === 'NetworkError' && error.stage === 'serial',
  );
  assert.equal(goHandle.port, goPort);
  assert.equal(bravoHandle.port, bravoPort);
  assert.equal(bravoPort.openAttempts(), 0);
  goClient.disconnect();
});

test('openPort closes a late-resolving port.open() after timeout instead of leaking it open', async () => {
  const port = fakeSerialPort();
  let finishOpen;
  port.open = () => new Promise(resolve => {
    finishOpen = resolve;
  });
  installSerial({ ports: [port] });

  await assert.rejects(
    () => connectUsb({ device: usbHandleFor(port), timeoutMs: 15, openRetryMs: 0, openIntervalMs: 5 }),
    error => error.name === 'TimeoutError' && error.stage === 'serial',
  );
  assert.equal(port.closedCount, 0);

  finishOpen();
  await tick();
  assert.equal(port.closedCount, 1);
});

test('concurrent connectUsb rejects cleanly if the link closes before resolving', async () => {
  const port = fakeSerialPort();
  let releaseDtr;
  port.setSignals = async signals => {
    port.signals.push(signals);
    if (signals.dataTerminalReady) {
      await new Promise(resolve => {
        releaseDtr = resolve;
      });
    }
  };
  installSerial({ ports: [port] });
  const handle = usbHandleFor(port);

  const untap = tapUsb(handle, entry => {
    if (entry.event === 'open') port.dispatchEvent(new Event('disconnect'));
  });
  const pending = connectUsb({ device: handle });
  await tick();
  releaseDtr();
  await assert.rejects(
    () => pending,
    error => error.name === 'NetworkError' && error.stage === 'serial',
  );
  untap();
  await tick();
});

test('openPort times out if a previous port.close() hangs instead of waiting forever', async () => {
  const port = fakeSerialPort();
  let releaseClose;
  const realClose = port.close.bind(port);
  port.close = () => new Promise(resolve => {
    releaseClose = () => realClose().then(resolve);
  });
  installSerial({ ports: [port] });
  const handle = usbHandleFor(port);

  const client = await connectUsb({ device: handle });
  client.disconnect();

  await assert.rejects(
    () => connectUsb({ device: handle, timeoutMs: 20, openRetryMs: 0, openIntervalMs: 5 }),
    error => error.name === 'TimeoutError' && error.stage === 'serial',
  );
  releaseClose();
  await tick();
});

test('rebindPort refuses ambiguous multi-port rebinding and honors rebind: false', async () => {
  const firstPort = fakeSerialPort();
  const candidateA = fakeSerialPort();
  const candidateB = fakeSerialPort();
  const serial = installSerial({ ports: [firstPort] });
  const handle = usbHandleFor(firstPort);
  const initialGen = handle.generation;

  const client = await connectUsb({ device: handle });
  firstPort.unplug();
  await tick();

  serial.ports = [candidateA, candidateB];
  await assert.rejects(
    () => connectUsb({ device: handle, openRetryMs: 15, openIntervalMs: 5 }),
    error => error.name === 'NetworkError' && error.stage === 'serial',
  );
  assert.equal(handle.port, firstPort);
  assert.equal(handle.generation, initialGen);
  assert.equal(candidateA.openAttempts(), 0);
  assert.equal(candidateB.openAttempts(), 0);

  serial.ports = [candidateA];
  await assert.rejects(
    () => connectUsb({ device: handle, rebind: false, openRetryMs: 15, openIntervalMs: 5 }),
    error => error.name === 'NetworkError' && error.stage === 'serial',
  );
  assert.equal(handle.port, firstPort);
  assert.equal(handle.generation, initialGen);
  assert.equal(candidateA.openAttempts(), 0);

  const rebound = await connectUsb({ device: handle, rebind: true, openRetryMs: 50, openIntervalMs: 5 });
  assert.equal(handle.port, candidateA);
  assert.equal(handle.generation, initialGen + 1);
  rebound.disconnect();
  client.disconnect();
  await tick();
});
