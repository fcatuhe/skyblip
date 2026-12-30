import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

import { DRIVE_FILE, Installer, USB_FILTERS } from '#skyblip/installer';
import { LAYOUTS, RECORD_BYTES, parseUf2, readSpan, recordPage, trustRecord } from '#skyblip/uf2';
import { FakeNode } from './fake_meshtastic.mjs';
import { releaseUf2 } from './fake_uf2.mjs';

const T_ECHO_INFO = readFileSync(new URL('../../../firmware/boards/lilygo/t_echo_plus/factory/INFO_UF2.TXT', import.meta.url), 'utf8');
const X1_INFO = readFileSync(new URL('../../../firmware/boards/seeed/meshtracker_x1/factory/INFO_UF2.TXT', import.meta.url), 'utf8');
const KEY = { publicKey: Uint8Array.from({ length: 32 }, (_, at) => 255 - at), label: 'Chrome on Linux' };

function namedError(name, message = name) {
  return Object.assign(new Error(message), { name });
}

class FakePort extends EventTarget {
  constructor(node, info = { usbVendorId: 0x239a, usbProductId: 0x4405 }) {
    super();
    this.node = node;
    this.info = info;
    this.opened = null;
    this.closed = false;
  }

  getInfo() {
    return this.info;
  }

  async open(options) {
    this.opened = options;
    this.readable = this.node.readable;
    this.writable = this.node.writable;
  }

  async close() {
    this.closed = true;
  }
}

class FakeDrive {
  constructor(info, { failWrite = false, restartIn = null } = {}) {
    this.files = new Map(info === null ? [] : [['INFO_UF2.TXT', new TextEncoder().encode(info)]]);
    Object.assign(this, { failWrite, restartIn, flashed: false });
  }

  async getFileHandle(name, { create = false } = {}) {
    if (!this.files.has(name) && !create) throw namedError('NotFoundError');
    const drive = this;
    let landed = new Uint8Array();
    const cut = () => namedError('InvalidStateError', 'An operation that depends on state cached in an interface object was made but the state had changed since it was read from disk.');
    return {
      getFile: async () => new Blob([drive.files.get(name)]),
      createWritable: async () => ({
        write: async bytes => {
          if (drive.failWrite) throw namedError('NoModificationAllowedError', 'The drive is read-only.');
          landed = Uint8Array.from([...landed, ...bytes]);
          drive.flashed = new DataView(landed.buffer).getUint32(24, true) * 512 === landed.length;
          if (drive.flashed && drive.restartIn === 'write') throw cut();
        },
        close: async () => {
          if (drive.flashed && drive.restartIn === 'close') throw cut();
          drive.files.set(name, landed);
        },
        abort: async () => {},
      }),
    };
  }
}

function installer({ node = new FakeNode(), drive = new FakeDrive(T_ECHO_INFO), key = KEY, port = null, release = null, beginFlash = null } = {}) {
  const states = [];
  const fakePort = port ?? new FakePort(node);
  const asked = [];
  const serial = {
    requestPort: async options => {
      asked.push(options);
      const chosen = Array.isArray(fakePort) ? fakePort.shift() : fakePort;
      return chosen instanceof Error ? Promise.reject(chosen) : chosen;
    },
  };
  const pickDrive = async () => (drive instanceof Error ? Promise.reject(drive) : drive);
  const download = async product => ({ bytes: (release ?? releaseUf2(product)).bytes, version: '0.1.0+1858' });
  const recorded = [];
  const journal = { record: (name, properties) => recorded.push([name, properties]) };
  const unit = new Installer({ onChange: state => states.push(state), serial, pickDrive, download, browserKey: async () => key, identifyWithinMs: 20, journal, beginFlash });
  return { unit, node, drive, port: fakePort, asked, states, recorded };
}

function written(drive) {
  return parseUf2(drive.files.get(DRIVE_FILE)).blocks;
}

test('a T-Echo running Meshtastic is named, restarted into its drive, and given skyBlip with this browser trusted', async () => {
  const { unit, node, drive, port, asked } = installer({ node: new FakeNode({ nodeNum: 0x9a3f2a, hwModel: 7 }) });
  await unit.restart();
  assert.deepEqual(asked, [{ filters: USB_FILTERS }]);
  assert.deepEqual(port.opened, { baudRate: 115200 });
  assert.equal(node.restarted, true);
  assert.equal(port.closed, true);
  assert.deepEqual({ phase: unit.state.phase, product: unit.state.product, tag: unit.state.tag }, { phase: 'drive', product: 'go', tag: 0x3f2a });

  await unit.install();
  assert.deepEqual({ phase: unit.state.phase, board: unit.state.board, version: unit.state.version, trusted: unit.state.trusted },
    { phase: 'written', board: 'nRF52840-TEcho-v1', version: '0.1.0+1858', trusted: true });
  const blocks = written(drive);
  const page = recordPage(blocks, LAYOUTS.go);
  assert.deepEqual(readSpan(blocks, page, RECORD_BYTES), trustRecord(KEY));
});

test('an X1 running factory Meshtastic on the shared Adafruit port 0x239a:0x8029 is probed, restarted, and gets the Bravo image at its own slot0', async () => {
  const node = new FakeNode({ nodeNum: 0x9a5c1d, hwModel: 128 });
  const port = new FakePort(node, { usbVendorId: 0x239a, usbProductId: 0x8029 });
  const { unit, drive, recorded } = installer({ port, node, drive: new FakeDrive(X1_INFO) });
  await unit.restart();
  assert.deepEqual(port.opened, { baudRate: 115200 });
  assert.equal(node.restarted, true);
  assert.deepEqual({ phase: unit.state.phase, drive: unit.state.drive, product: unit.state.product, tag: unit.state.tag },
    { phase: 'drive', drive: 'restarted', product: 'bravo', tag: 0x5c1d });
  assert.deepEqual(recorded.find(([name]) => name === 'installer.port_chosen'), ['installer.port_chosen', { usb_vendor: 0x239a, usb_product: 0x8029, firmware: 'adafruit' }]);
  await unit.install();
  assert.equal(unit.state.product, 'bravo');
  assert.equal(unit.state.phase, 'written');
  assert.ok(readSpan(written(drive), LAYOUTS.bravo.slot0, 4).every((byte, at) => byte === [0x3d, 0xb8, 0xf3, 0x96][at]));
});

test('a port that is not Meshtastic leads to unidentified drive mode, without a tag, for the product its USB vendor names', async () => {
  const { unit } = installer({ port: new FakePort(new FakeNode({ answers: false }), { usbVendorId: 0x2886, usbProductId: 0x1234 }) });
  await unit.restart();
  assert.deepEqual({ phase: unit.state.phase, drive: unit.state.drive, product: unit.state.product, tag: unit.state.tag, notice: unit.state.notice },
    { phase: 'drive', drive: 'unidentified', product: 'bravo', tag: null, notice: null });
});

test('a unit already in its bootloader goes straight to its drive, and is never opened', async () => {
  const port = new FakePort(new FakeNode(), { usbVendorId: 0x239a, usbProductId: 0x0029 });
  const { unit, node } = installer({ port });
  await unit.restart();
  assert.deepEqual({ phase: unit.state.phase, drive: unit.state.drive, product: unit.state.product }, { phase: 'drive', drive: 'ready', product: 'go' });
  assert.equal(port.opened, null);
  assert.equal(node.restarted, false);
});

test('an X1 already in its bootloader goes straight to its drive as a Bravo, and is never opened', async () => {
  const port = new FakePort(new FakeNode(), { usbVendorId: 0x2886, usbProductId: 0x0057 });
  const { unit, node, recorded } = installer({ port });
  await unit.restart();
  assert.deepEqual({ phase: unit.state.phase, drive: unit.state.drive, product: unit.state.product }, { phase: 'drive', drive: 'ready', product: 'bravo' });
  assert.equal(port.opened, null);
  assert.equal(node.restarted, false);
  assert.deepEqual(recorded.find(([name]) => name === 'installer.port_chosen'), ['installer.port_chosen', { usb_vendor: 0x2886, usb_product: 0x0057, firmware: 'bootloader' }]);
});

test('a unit already running skyBlip is handed over as running_skyblip without opening it as Meshtastic', async () => {
  const port = new FakePort(new FakeNode(), { usbVendorId: 0x1209, usbProductId: 0x5afe });
  const { unit, node, recorded } = installer({ port });
  await unit.restart();
  assert.equal(unit.state.phase, 'running_skyblip');
  assert.equal(unit.state.port, port);
  assert.equal(port.opened, null);
  assert.equal(node.restarted, false);
  assert.deepEqual(recorded.find(([name]) => name === 'installer.port_chosen'), ['installer.port_chosen', { usb_vendor: 0x1209, usb_product: 0x5afe, firmware: 'skyblip' }]);
});

test('a non-Meshtastic firmware on the shared Adafruit port (SoftRF, MeshCore, or custom) lands in unidentified drive mode with no product', async () => {
  for (const usbProductId of [0x8029, 0x802a, 0x1234]) {
    const port = new FakePort(new FakeNode({ answers: false }), { usbVendorId: 0x239a, usbProductId });
    const { unit, recorded } = installer({ port });
    await unit.restart();
    assert.deepEqual({ phase: unit.state.phase, drive: unit.state.drive, product: unit.state.product }, { phase: 'drive', drive: 'unidentified', product: null });
    assert.deepEqual(port.opened, { baudRate: 115200 });
    assert.equal(recorded.find(([name]) => name === 'installer.port_chosen')[1].firmware, usbProductId === 0x1234 ? 'unknown' : 'adafruit');
  }
});

test('enterDrive defaults to by_hand with no product', () => {
  const { unit } = installer();
  unit.enterDrive();
  assert.deepEqual({ phase: unit.state.phase, drive: unit.state.drive, product: unit.state.product, notice: unit.state.notice },
    { phase: 'drive', drive: 'by_hand', product: null, notice: null });
});

test('a unit that leaves the USB port it was chosen on is recorded with the step it left at, once', async () => {
  const port = new FakePort(new FakeNode({ answers: false }), { usbVendorId: 0x239a, usbProductId: 0x8029 });
  const { unit, recorded } = installer({ port, drive: namedError('AbortError', 'The user aborted a request.') });
  await unit.restart();
  await unit.install();
  port.dispatchEvent(new Event('disconnect'));
  port.dispatchEvent(new Event('disconnect'));
  assert.deepEqual(recorded.filter(([name]) => name === 'installer.port_lost'), [['installer.port_lost', { phase: 'drive' }]]);
});

test('a port chosen before the last one is no longer recorded when it goes away', async () => {
  const first = new FakePort(new FakeNode({ answers: false }), { usbVendorId: 0x239a, usbProductId: 0x8029 });
  const second = new FakePort(new FakeNode(), { usbVendorId: 0x239a, usbProductId: 0x0029 });
  const { unit, recorded } = installer({ port: [first, second] });
  await unit.restart();
  await unit.restart();
  first.dispatchEvent(new Event('disconnect'));
  second.dispatchEvent(new Event('disconnect'));
  assert.deepEqual(recorded.filter(([name]) => name === 'installer.port_lost'), [['installer.port_lost', { phase: 'drive' }]]);
});

test('a port picked again after it was busy is recorded once when it goes away', async () => {
  const port = new FakePort(new FakeNode());
  let busy = true;
  const open = port.open.bind(port);
  port.open = async options => {
    if (busy) {
      busy = false;
      throw namedError('NetworkError', 'Failed to open serial port.');
    }
    return open(options);
  };
  const { unit, recorded } = installer({ port });
  await unit.restart();
  await unit.restart();
  port.dispatchEvent(new Event('disconnect'));
  assert.deepEqual(recorded.filter(([name]) => name === 'installer.port_lost'), [['installer.port_lost', { phase: 'drive' }]]);
});

test('an install leaves a trail of steps and facts, with no personal data', async () => {
  const { unit, recorded } = installer({ node: new FakeNode({ nodeNum: 0x9a3f2a, hwModel: 7 }) });
  await unit.restart();
  await unit.install();
  const facts = recorded.filter(([name]) => name !== 'installer.stepped');
  assert.deepEqual(facts.map(([name]) => name), ['installer.port_chosen', 'installer.identified', 'installer.drive_chosen', 'installer.wrote']);
  assert.deepEqual(facts[1][1], { product: 'go', hw_model: 7, version: '2.7.15.567b8ea' });
  assert.deepEqual(facts[2][1], { board: 'nRF52840-TEcho-v1', product: 'go', softdevice: 'S140 version 6.1.1' });
  assert.deepEqual({ ...facts[3][1], write_ms: 0 }, { product: 'go', version: '0.1.0+1858', trusted: true, write_ms: 0, detail: null });
  const steps = recorded.filter(([name]) => name === 'installer.stepped').map(([, { phase, previous }]) => `${previous}>${phase}`);
  assert.deepEqual(steps, ['idle>choosing_port', 'choosing_port>reading', 'reading>drive', 'drive>choosing_drive', 'choosing_drive>downloading', 'downloading>writing', 'writing>written']);
});

test('every notice the page shows is recorded with the step it came at', async () => {
  const { unit, recorded } = installer({ port: namedError('NotFoundError', 'No port selected by the user.') });
  await unit.restart();
  assert.deepEqual(recorded.at(-1), ['installer.noticed', { key: 'port_closed', detail: null, phase: 'idle' }]);
});

test('a Meshtastic board skyBlip does not run on is told so, and is not restarted', async () => {
  const { unit, node } = installer({ node: new FakeNode({ hwModel: 71 }) });
  await unit.restart();
  assert.equal(unit.state.phase, 'idle');
  assert.deepEqual(unit.state.notice, { key: 'other_board' });
  assert.equal(node.restarted, false);
});

test('closing the port chooser goes back to the start, with the cable hint', async () => {
  const { unit } = installer({ port: namedError('NotFoundError', 'No port selected by the user.') });
  await unit.restart();
  assert.deepEqual({ phase: unit.state.phase, notice: unit.state.notice }, { phase: 'idle', notice: { key: 'port_closed' } });
});

test('a port another program holds is said', async () => {
  const port = new FakePort(new FakeNode());
  port.open = async () => { throw namedError('NetworkError', 'Failed to open serial port.'); };
  const { unit } = installer({ port });
  await unit.restart();
  assert.equal(unit.state.notice.key, 'port_busy');
});

test('a drive that is not the bootloader is refused before anything is written', async () => {
  const { unit, drive } = installer({ drive: new FakeDrive(null) });
  await unit.restart();
  await unit.install();
  assert.deepEqual({ phase: unit.state.phase, notice: unit.state.notice }, { phase: 'drive', notice: { key: 'not_drive', detail: null } });
  assert.equal(drive.files.has(DRIVE_FILE), false);
});

test('a UF2 drive of another board is refused, and named', async () => {
  const { unit } = installer({ drive: new FakeDrive('Board-ID: nRF52840-Feather-v1\n') });
  await unit.restart();
  await unit.install();
  assert.deepEqual(unit.state.notice, { key: 'other_board', detail: 'nRF52840-Feather-v1' });
});

test('a bootloader on another or missing SoftDevice than the image needs is refused before anything is written', async () => {
  const cases = [
    [128, X1_INFO.replace('SoftDevice: S140 7.3.0', 'SoftDevice: S140 6.1.1'), 'S140 6.1.1', { key: 'downgraded_bootloader' }],
    [128, X1_INFO.replace('SoftDevice: S140 7.3.0', 'SoftDevice: S140 7.2.0'), 'S140 7.2.0', { key: 'other_softdevice', detail: 'S140 7.2.0' }],
    [128, X1_INFO.replace(/^SoftDevice:.*$/m, ''), null, { key: 'missing_softdevice' }],
    [7, T_ECHO_INFO.replace('S140 version 6.1.1', 'S140 version 7.3.0'), 'S140 version 7.3.0', { key: 'other_softdevice', detail: 'S140 version 7.3.0' }],
    [7, T_ECHO_INFO.replace(/^SoftDevice:.*$/m, ''), null, { key: 'missing_softdevice' }],
  ];
  for (const [hwModel, info, softdevice, notice] of cases) {
    const { unit, drive, recorded } = installer({ node: new FakeNode({ hwModel }), drive: new FakeDrive(info) });
    await unit.restart();
    await unit.install();
    assert.deepEqual({ phase: unit.state.phase, notice: unit.state.notice }, { phase: 'drive', notice });
    assert.equal(drive.files.has(DRIVE_FILE), false);
    assert.equal(recorded.find(([name]) => name === 'installer.drive_chosen')[1].softdevice, softdevice);
  }
});

test('a cross-product UF2 drive substitution is blocked before downloading or writing', async () => {
  const goToBravo = installer({ node: new FakeNode({ hwModel: 7 }), drive: new FakeDrive(X1_INFO) });
  await goToBravo.unit.restart();
  assert.equal(goToBravo.unit.state.product, 'go');
  await goToBravo.unit.install();
  assert.deepEqual({ phase: goToBravo.unit.state.phase, notice: goToBravo.unit.state.notice }, { phase: 'drive', notice: { key: 'wrong_drive', detail: 'nRF52840-MeshTracker-X1-v1' } });
  assert.equal(goToBravo.drive.files.has(DRIVE_FILE), false);

  const bravoToGo = installer({ node: new FakeNode({ hwModel: 128 }), drive: new FakeDrive(T_ECHO_INFO) });
  await bravoToGo.unit.restart();
  assert.equal(bravoToGo.unit.state.product, 'bravo');
  await bravoToGo.unit.install();
  assert.deepEqual({ phase: bravoToGo.unit.state.phase, notice: bravoToGo.unit.state.notice }, { phase: 'drive', notice: { key: 'wrong_drive', detail: 'nRF52840-TEcho-v1' } });
  assert.equal(bravoToGo.drive.files.has(DRIVE_FILE), false);
});

test('Setup USB picker includes ESP32-S3 0x303a:0x1001 and routes it to esp_rom without probing Meshtastic', async () => {
  assert.ok(USB_FILTERS.some(filter => filter.usbVendorId === 0x303a && filter.usbProductId === 0x1001));
  const node = new FakeNode();
  const port = new FakePort(node, { usbVendorId: 0x303a, usbProductId: 0x1001 });
  const { unit, recorded } = installer({ port, node });
  await unit.restart();
  assert.equal(unit.state.phase, 'esp_rom');
  assert.equal(unit.state.product, 'skypost');
  assert.equal(unit.state.port, port);
  assert.equal(port.opened, null);
  assert.equal(node.restarted, false);
  assert.deepEqual(recorded.find(([name]) => name === 'installer.port_chosen'), ['installer.port_chosen', { usb_vendor: 0x303a, usb_product: 0x1001, firmware: 'esp_rom' }]);
});

test('Installer acquires and releases beginFlash around UF2 writes and blocks when another tab is busy', async () => {
  const events = [];
  const ok = installer({
    beginFlash: async () => {
      events.push('acquired');
      return { ok: true, release: () => events.push('released') };
    },
  });
  await ok.unit.restart();
  await ok.unit.install();
  assert.deepEqual(events, ['acquired', 'released']);
  assert.equal(ok.unit.state.phase, 'written');

  const blocked = installer({
    beginFlash: async () => ({ ok: false, reason: 'other_tab_busy' }),
  });
  await blocked.unit.restart();
  await blocked.unit.install();
  assert.deepEqual({ phase: blocked.unit.state.phase, notice: blocked.unit.state.notice }, { phase: 'drive', notice: { key: 'other_tab_busy' } });
  assert.equal(blocked.drive.files.has(DRIVE_FILE), false);
});

test('closing the folder chooser records a retryable drive notice, separate from denied permission', async () => {
  const closed = installer({ drive: namedError('AbortError', 'The user aborted a request.') });
  await closed.unit.restart();
  await closed.unit.install();
  assert.deepEqual(closed.unit.state.notice, { key: 'drive_closed' });
  assert.deepEqual(closed.recorded.at(-1), ['installer.noticed', { key: 'drive_closed', detail: null, phase: 'drive' }]);

  const denied = installer({ drive: namedError('NotAllowedError', 'Permission denied.') });
  await denied.unit.restart();
  await denied.unit.install();
  assert.equal(denied.unit.state.notice.key, 'drive_denied');
});

test('a browser with no key writes the release as published, and the unit will ask for its presses', async () => {
  const release = releaseUf2('go');
  const { unit, drive } = installer({ key: null, release });
  await unit.restart();
  await unit.install();
  assert.equal(unit.state.trusted, false);
  assert.deepEqual(drive.files.get(DRIVE_FILE), release.bytes);
});

test('an image of the other product is never written', async () => {
  const { unit, drive } = installer({ release: releaseUf2('go', { imageProduct: 'bravo' }) });
  await unit.restart();
  await unit.install();
  assert.equal(unit.state.notice.key, 'image_wrong_product');
  assert.equal(drive.files.has(DRIVE_FILE), false);
});

test('a write the drive refuses before the last block is said', async () => {
  const { unit } = installer({ drive: new FakeDrive(T_ECHO_INFO, { failWrite: true }) });
  await unit.restart();
  await unit.install();
  assert.deepEqual({ phase: unit.state.phase, key: unit.state.notice.key }, { phase: 'drive', key: 'write_failed' });
});

test('a restart that cuts the last write or close still leaves the build ready to verify', async () => {
  for (const restartIn of ['write', 'close']) {
    const { unit, drive, recorded } = installer({ drive: new FakeDrive(T_ECHO_INFO, { restartIn }) });
    await unit.restart();
    await unit.install();
    assert.equal(drive.flashed, true);
    assert.deepEqual({ phase: unit.state.phase, notice: unit.state.notice }, { phase: 'written', notice: null }, restartIn);
    assert.match(recorded.find(([name]) => name === 'installer.wrote')[1].detail, /state had changed/);
  }
});

test('written state reports usbLink from the UF2 protected TLV, not from the build number', async () => {
  const without = installer({ release: releaseUf2('go', { version: { major: 0, minor: 8, revision: 5, build: 3828 }, usbLink: false }) });
  await without.unit.restart();
  await without.unit.install();
  assert.equal(without.unit.state.usbLink, false);

  const wired = installer({ release: releaseUf2('go', { version: { major: 0, minor: 8, revision: 5, build: 3828 }, usbLink: true }) });
  await wired.unit.restart();
  await wired.unit.install();
  assert.equal(wired.unit.state.usbLink, true);
});

test('Meshtastic probe asserts DTR and keeps RTS low so nRF52840 CDC answers', async () => {
  const signals = [];
  const node = new FakeNode({ nodeNum: 0x9a3f2a, hwModel: 7, answers: false });
  const port = new FakePort(node);
  port.setSignals = async value => {
    signals.push(value);
    node.answers = Boolean(value.dataTerminalReady);
  };
  const { unit } = installer({ port, node });
  await unit.restart();
  assert.deepEqual(signals, [{ dataTerminalReady: true, requestToSend: false }]);
  assert.equal(node.restarted, true);
  assert.deepEqual({ phase: unit.state.phase, drive: unit.state.drive, product: unit.state.product, tag: unit.state.tag },
    { phase: 'drive', drive: 'restarted', product: 'go', tag: 0x3f2a });
});

test('unified Installer runs identify -> confirm_board -> review -> write -> verify -> recover for esp_rom with guard held until verify', async () => {
  const { EspFlashError, SKYPOST_FACTORY_BYTES, SKYPOST_SLOT0_OFFSET } = await import('#skyblip/esp_flasher');
  const { signedImage } = await import('./fake_image.mjs');
  const { sha256 } = await import('#skyblip/image');
  const { hex } = await import('#skyblip/link');
  const TRAILER_MAGIC = Uint8Array.of(0x77, 0xc2, 0x95, 0xf3, 0x60, 0xd2, 0xef, 0x7f, 0x35, 0x52, 0x50, 0x0f, 0x2c, 0xb6, 0x79, 0x80);
  const factory = new Uint8Array(SKYPOST_FACTORY_BYTES).fill(0xff);
  factory[0] = 0xe9;
  new DataView(factory.buffer).setUint16(12, 9, true);
  factory.set(signedImage({ major: 0, minor: 9, revision: 0, build: 4000 }, 24000, { product: 'skypost' }), SKYPOST_SLOT0_OFFSET);
  factory[SKYPOST_FACTORY_BYTES - 24] = 0x01;
  factory.set(TRAILER_MAGIC, SKYPOST_FACTORY_BYTES - TRAILER_MAGIC.length);
  const digest = hex(await sha256(factory));

  const espPort = new FakePort(new FakeNode(), { usbVendorId: 0x303a, usbProductId: 0x1001 });
  const guardEvents = [];
  let syncAttempts = 0;
  let flashed = 0;
  const states = [];
  const unit = new Installer({
    onChange: state => states.push(state),
    serial: { requestPort: async () => espPort },
    pickDrive: async () => { throw new Error('unused'); },
    download: async () => ({ bytes: factory, version: '0.9.0+4000', sha256: digest }),
    browserKey: async () => null,
    beginFlash: async () => {
      guardEvents.push('acquired');
      return { ok: true, release: () => guardEvents.push('released') };
    },
    identifyEsp: async ({ autoReset }) => {
      syncAttempts++;
      if (autoReset) throw new EspFlashError('sync_failed');
      return { chipId: 9, deviceId: '0000aabbccdd0a44', bluetoothTag: 0x0a44, flashBytes: 0x800000, boardProfile: 't_beam_supreme_8mb' };
    },
    flashEsp: async ({ expectedDeviceId }) => {
      assert.equal(expectedDeviceId, '0000aabbccdd0a44');
      flashed++;
      return { deviceId: expectedDeviceId };
    },
  });

  await unit.identify();
  assert.equal(unit.state.phase, 'gesture');
  assert.equal(syncAttempts, 1);

  await unit.identify({ port: espPort, manual: true });
  assert.equal(unit.state.phase, 'identified');
  assert.equal(unit.state.deviceId, '0000aabbccdd0a44');
  assert.equal(unit.state.silent, true);

  await unit.review();
  assert.equal(unit.state.phase, 'confirm_board');

  await unit.review({ boardConfirmed: true, sha256: '00'.repeat(32) });
  assert.equal(unit.state.phase, 'blocked');
  assert.equal(unit.state.notice.key, 'checksum_mismatch');

  await unit.review({ boardConfirmed: true });
  assert.equal(unit.state.phase, 'review');
  assert.equal(flashed, 0);

  await unit.write();
  assert.equal(flashed, 1);
  assert.equal(unit.state.phase, 'written');
  assert.equal(unit.state.verified, false);
  assert.deepEqual(guardEvents, ['acquired']);

  unit.verify({ identity: { product: 'skypost', deviceId: '0000112233445566', version: '0.9.0+4000' }, running: '0.9.0+4000' });
  assert.equal(unit.state.phase, 'recover');
  assert.equal(unit.state.notice.key, 'wrong_device');
  assert.deepEqual(guardEvents, ['acquired', 'released']);

  unit.recover('reprobe');
  assert.equal(unit.state.phase, 'written');

  unit.verify({ identity: { product: 'skypost', deviceId: '0000aabbccdd0a44', bluetoothTag: 0x0a44, version: '0.9.0+4000' }, image: { state: 'confirmed', confirmed: true }, running: '0.9.0+4000' });
  assert.equal(unit.state.phase, 'verified');
  assert.equal(unit.state.verified, true);
});

test('unified Installer runs review -> write -> verify for uf2 and holds flash guard until verify', async () => {
  const guardEvents = [];
  const drive = new FakeDrive(T_ECHO_INFO);
  const { unit } = installer({
    drive,
    beginFlash: async () => {
      guardEvents.push('acquired');
      return { ok: true, release: () => guardEvents.push('released') };
    },
  });
  await unit.identify({ drive });
  assert.equal(unit.state.phase, 'identified');
  await unit.review({ drive });
  assert.equal(unit.state.phase, 'review');
  await unit.write();
  assert.equal(unit.state.phase, 'written');
  assert.deepEqual(guardEvents, ['acquired']);
  unit.verify({ identity: { product: 'go', deviceId: '8f3a1c2e9b7d4f60', version: unit.state.build }, image: { state: 'confirmed', confirmed: true }, running: unit.state.build });
  assert.equal(unit.state.phase, 'verified');
  assert.deepEqual(guardEvents, ['acquired', 'released']);
});

test('unified Installer keeps T-Beam Supreme board hint separate from product choice, gates ESP trust, and supports recovery actions', async () => {
  const { SKYPOST_FACTORY_BYTES, SKYPOST_SLOT0_OFFSET } = await import('#skyblip/esp_flasher');
  const { signedImage } = await import('./fake_image.mjs');
  const TRAILER_MAGIC = Uint8Array.of(0x77, 0xc2, 0x95, 0xf3, 0x60, 0xd2, 0xef, 0x7f, 0x35, 0x52, 0x50, 0x0f, 0x2c, 0xb6, 0x79, 0x80);
  const factory = new Uint8Array(SKYPOST_FACTORY_BYTES).fill(0xff);
  factory[0] = 0xe9;
  new DataView(factory.buffer).setUint16(12, 9, true);
  factory.set(signedImage({ major: 0, minor: 9, revision: 0, build: 4000 }, 24000, { product: 'skypost' }), SKYPOST_SLOT0_OFFSET);
  factory[SKYPOST_FACTORY_BYTES - 24] = 0x01;
  factory.set(TRAILER_MAGIC, SKYPOST_FACTORY_BYTES - TRAILER_MAGIC.length);

  const espPort = new FakePort(new FakeNode(), { usbVendorId: 0x303a, usbProductId: 0x1001 });
  const buildInstaller = ({ allowEspTrust = false } = {}) => new Installer({
    onChange: () => {},
    serial: { requestPort: async () => espPort },
    pickDrive: async () => { throw new Error('unused'); },
    download: async () => ({ bytes: factory, version: '0.9.0+4000' }),
    browserKey: async () => KEY,
    allowEspTrust,
    identifyEsp: async () => ({
      chipId: 9,
      deviceId: '0000aabbccdd0a44',
      bluetoothTag: 0x0a44,
      flashBytes: 0x800000,
      boardProfile: 't_beam_supreme_8mb',
      boardHint: 't_beam_supreme',
      silent: false,
      meshtastic: { hwModel: 12, boardHint: 't_beam_supreme', product: null },
    }),
    flashEsp: async () => ({ deviceId: '0000aabbccdd0a44' }),
  });

  const gated = buildInstaller({ allowEspTrust: false });
  await gated.identify();
  assert.equal(gated.state.phase, 'identified');
  assert.equal(gated.state.boardHint, 't_beam_supreme');
  assert.equal(gated.state.product, null);
  await gated.review();
  assert.equal(gated.state.phase, 'choose_product');
  await gated.review({ product: 'skypost' });
  assert.equal(gated.state.phase, 'review');
  assert.equal(gated.state.trusted, false);

  gated.recover('transfer');
  assert.equal(gated.state.phase, 'transfer');
  gated.recover('install_again');
  assert.equal(gated.state.phase, 'idle');
  assert.equal(gated.state.boardHint, null);

  const trusted = buildInstaller({ allowEspTrust: true });
  await trusted.identify();
  await trusted.review({ product: 'skypost' });
  assert.equal(trusted.state.phase, 'review');
  assert.equal(trusted.state.trusted, true);
  await trusted.write();
  assert.equal(trusted.state.phase, 'written');
  trusted.recover('check_again');
  assert.equal(trusted.state.phase, 'written');
  trusted.recover('identify_again');
  assert.equal(trusted.state.phase, 'idle');
});
