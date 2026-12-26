import {
  ESP32_S3_USB_FILTER,
  EspFlashError,
  SKYPOST_FLASH_BYTES,
  flashEsp32S3,
  identifyEsp32S3,
  validateSkypostFactoryImage,
  withEspTrustRecord,
} from '#skyblip/esp_flasher';
import { compareVersions, parseVersion, sha256, versionText } from '#skyblip/image';
import { hex } from '#skyblip/link';
import { IDENTIFY_WITHIN_MS, MeshtasticLink } from '#skyblip/meshtastic';
import { BLOCK_BYTES, LAYOUTS, Uf2Error, boardOf, encodeUf2, imageOf, parseUf2, trustRecord, withTrustRecord } from '#skyblip/uf2';
import { SKYBLIP_USB_FILTER } from '#skyblip/usb_link';

export const USB_FILTERS = [{ usbVendorId: 0x239a }, { usbVendorId: 0x2886 }, ESP32_S3_USB_FILTER, SKYBLIP_USB_FILTER];
export const BAUD_RATE = 115200;
export const DRIVE_FILE = 'SKYBLIP.UF2';
const INFO_FILE = 'INFO_UF2.TXT';
export const DRIVE_NAMES = { go: 'TECHOBOOT', bravo: 'X1' };
export const WRITERS = Object.freeze(['uf2', 'esp_rom']);
const NRF_PRODUCTS = new Set(['go', 'bravo']);
const PORT_INFO = {
  0x239a: {
    0x0029: { firmware: 'bootloader', product: 'go' },
    0x002a: { firmware: 'bootloader', product: 'go' },
    0x4405: { firmware: 'meshtastic', product: 'go' },
    0x8029: { firmware: 'adafruit', product: null },
    0x802a: { firmware: 'adafruit', product: null },
  },
  0x2886: {
    0x0057: { firmware: 'bootloader', product: 'bravo' },
  },
  0x303a: {
    0x1001: { firmware: 'esp_rom', product: 'skypost' },
  },
  0x1209: {
    0x5afe: { firmware: 'skyblip', product: null },
  },
};
const PRODUCT_OF_VENDOR = { 0x2886: 'bravo' };

export function portOf(info = {}) {
  const vendor = info.usbVendorId ?? null;
  const id = info.usbProductId ?? null;
  const known = PORT_INFO[vendor]?.[id];
  const firmware = known?.firmware ?? 'unknown';
  const product = known ? known.product : PRODUCT_OF_VENDOR[vendor] ?? null;
  return { vendor, id, firmware, product };
}

async function textOf(directory, name) {
  try {
    return await (await (await directory.getFileHandle(name)).getFile()).text();
  } catch (error) {
    if (error.name === 'NotFoundError' || error.name === 'TypeMismatchError') return null;
    throw error;
  }
}

function sameVersion(a, b) {
  const [left, right] = [parseVersion(a ?? ''), parseVersion(b ?? '')];
  return Boolean(left && right) && compareVersions(left, right) === 0;
}

function driveNoticeOf(board) {
  if (!board.product) return { key: board.id ? 'other_board' : 'not_drive', detail: board.id };
  if (board.fits) return null;
  if (board.downgraded) return { key: 'downgraded_bootloader' };
  if (board.softdevice === null) return { key: 'missing_softdevice' };
  return { key: 'other_softdevice', detail: board.softdevice };
}

export class Installer {
  #onChange;
  #serial;
  #pickDrive;
  #download;
  #browserKey;
  #identifyWithinMs;
  #journal;
  #beginFlash;
  #identifyEsp;
  #flashEsp;
  #allowEspTrust;
  #watching = null;
  #flashGuard = null;
  #plan = null;
  #writtenTarget = null;
  #since = performance.now();
  #state = {
    phase: 'idle',
    writer: null,
    product: null,
    deviceId: null,
    tag: null,
    board: null,
    boardHint: null,
    flashBytes: null,
    silent: false,
    manual: false,
    drive: null,
    meshtastic: null,
    version: null,
    build: null,
    usbLink: false,
    trusted: false,
    wrote: false,
    verified: false,
    progress: null,
    port: null,
    notice: null,
  };

  constructor({
    onChange,
    serial,
    pickDrive,
    download,
    browserKey,
    identifyWithinMs = IDENTIFY_WITHIN_MS,
    journal = null,
    beginFlash = null,
    identifyEsp = identifyEsp32S3,
    flashEsp = flashEsp32S3,
    allowEspTrust = false,
  }) {
    this.#onChange = onChange;
    this.#journal = journal;
    this.#beginFlash = beginFlash;
    this.#identifyWithinMs = identifyWithinMs;
    this.#serial = serial;
    this.#pickDrive = pickDrive;
    this.#download = download;
    this.#browserKey = browserKey;
    this.#identifyEsp = identifyEsp;
    this.#flashEsp = flashEsp;
    this.#allowEspTrust = Boolean(allowEspTrust);
  }

  get state() {
    return this.#state;
  }

  async restart() {
    this.#set({ phase: 'choosing_port', port: null, notice: null });
    let port;
    try {
      port = await this.#serial.requestPort({ filters: USB_FILTERS });
    } catch (error) {
      if (error.name === 'NotFoundError') return this.#set({ phase: 'idle', notice: { key: 'port_closed' } });
      return this.#set({ phase: 'idle', notice: { key: 'port_failed', detail: error.message } });
    }
    const usb = portOf(port.getInfo?.());
    this.#record('installer.port_chosen', { usb_vendor: usb.vendor, usb_product: usb.id, firmware: usb.firmware });
    if (usb.firmware === 'skyblip') return this.#set({ phase: 'running_skyblip', port, product: null, notice: null });
    if (usb.firmware === 'esp_rom') return this.#set({ phase: 'esp_rom', writer: 'esp_rom', port, product: 'skypost', notice: null });
    this.#watch(port);
    if (usb.firmware === 'bootloader') return this.#set({ phase: 'drive', writer: 'uf2', product: usb.product, drive: 'ready' });
    return this.#probeMeshtastic(port, usb);
  }

  async identify({ port = null, drive = null, expectedProduct = null, expectedDeviceId = null, manual = false } = {}) {
    this.#plan = null;
    this.releaseGuard();
    if (drive) return this.#identifyDrive(drive, expectedProduct);
    let chosen = port;
    if (!chosen) {
      this.#set({ phase: 'choosing_port', port: null, notice: null });
      try {
        chosen = await this.#serial.requestPort({ filters: USB_FILTERS });
      } catch (error) {
        if (error.name === 'NotFoundError') return this.#set({ phase: 'idle', notice: { key: 'port_closed' } });
        return this.#set({ phase: 'idle', notice: { key: 'port_failed', detail: error.message } });
      }
    }
    const usb = portOf(chosen.getInfo?.());
    this.#record('installer.port_chosen', { usb_vendor: usb.vendor, usb_product: usb.id, firmware: usb.firmware });
    if (usb.firmware === 'skyblip') return this.#set({ phase: 'running_skyblip', writer: null, port: chosen, product: null, notice: null });
    if (usb.firmware === 'esp_rom') {
      if (expectedProduct && expectedProduct !== 'skypost') {
        return this.#set({ phase: 'blocked', writer: 'esp_rom', port: chosen, notice: { key: 'wrong_product', detail: 'skypost' } });
      }
      return this.#identifyEspRom(chosen, { manual, expectedDeviceId, expectedProduct });
    }
    this.#watch(chosen);
    if (usb.firmware === 'bootloader') {
      if (expectedProduct && usb.product && usb.product !== expectedProduct) {
        return this.#set({ phase: 'blocked', writer: 'uf2', product: usb.product, notice: { key: 'wrong_product', detail: usb.product } });
      }
      return this.#set({ phase: 'drive', writer: 'uf2', product: usb.product, drive: 'ready', notice: null });
    }
    return this.#probeMeshtastic(chosen, usb, { expectedProduct });
  }

  enterDrive({ product = null, drive = 'by_hand', tag = null } = {}) {
    this.#plan = null;
    this.#set({ phase: 'drive', writer: 'uf2', product, drive, tag, port: null, notice: null });
  }

  async review({ product = null, drive = null, image = null, sha256: expectedSha = null, boardConfirmed = false, expectedDeviceId = null } = {}) {
    this.#plan = null;
    if (this.#state.writer === 'esp_rom' || product === 'skypost') {
      return this.#reviewEsp({ product, image, expectedSha, boardConfirmed, expectedDeviceId });
    }
    return this.#reviewUf2({ product, drive, image, expectedSha });
  }

  async write({ onStage = () => {}, onProgress = () => {} } = {}) {
    const plan = this.#plan;
    if (this.#state.phase !== 'review' || !plan) {
      return this.#set({ notice: { key: 'not_reviewed' } });
    }
    if (this.#beginFlash) {
      const guard = await this.#beginFlash();
      if (!guard?.ok) {
        return this.#set({ phase: 'recover', notice: { key: guard?.reason || 'other_tab_busy' } });
      }
      this.#flashGuard = guard;
    }
    this.#set({
      phase: 'writing',
      writer: plan.writer,
      product: plan.product,
      deviceId: plan.deviceId ?? this.#state.deviceId,
      version: plan.version,
      build: plan.build,
      usbLink: plan.usbLink,
      trusted: plan.trusted,
      progress: null,
      notice: null,
    });
    if (plan.writer === 'esp_rom') {
      return this.#writeEsp(plan, { onStage, onProgress });
    }
    return this.#writeUf2Plan(plan);
  }

  verify(runtime) {
    const expected = this.#writtenTarget;
    this.releaseGuard();
    if (!expected || !this.#state.wrote) {
      return this.#set({ phase: 'recover', verified: false, notice: { key: 'not_written' } });
    }
    const { identity, image, running } = runtime ?? {};
    if (!identity || identity.product !== expected.product) {
      return this.#set({ phase: 'recover', verified: false, notice: { key: 'wrong_product', detail: identity?.product ?? null } });
    }
    if (expected.deviceId && identity.deviceId !== expected.deviceId) {
      return this.#set({ phase: 'recover', verified: false, notice: { key: 'wrong_device', detail: identity.deviceId ?? null } });
    }
    const observedBuild = running ?? identity.version ?? null;
    if (expected.build && observedBuild && !sameVersion(observedBuild, expected.build)) {
      return this.#set({ phase: 'recover', verified: false, notice: { key: 'wrong_build', detail: observedBuild } });
    }
    if (image && (image.confirmed === false || image.state === 'reverted' || image.state === 'refused')) {
      return this.#set({ phase: 'recover', verified: false, notice: { key: 'unconfirmed', detail: image.state ?? null } });
    }
    this.#plan = null;
    return this.#set({
      phase: 'verified',
      verified: true,
      deviceId: identity.deviceId ?? expected.deviceId,
      tag: identity.bluetoothTag ?? this.#state.tag,
      notice: null,
    });
  }

  recover(action = 'reprobe') {
    this.releaseGuard();
    this.#plan = null;
    if ((action === 'reprobe' || action === 'check_again') && this.#state.wrote) {
      return this.#set({ phase: 'written', verified: false, notice: null });
    }
    if (action === 'transfer') {
      return this.#set({ phase: 'transfer', notice: null });
    }
    if (action === 'cancel') {
      return this.#set({ phase: 'idle', notice: null });
    }
    this.#writtenTarget = null;
    return this.#set({
      phase: 'idle',
      writer: null,
      product: null,
      deviceId: null,
      tag: null,
      board: null,
      boardHint: null,
      flashBytes: null,
      silent: false,
      manual: false,
      drive: null,
      meshtastic: null,
      version: null,
      build: null,
      wrote: false,
      verified: false,
      progress: null,
      port: null,
      notice: null,
    });
  }

  releaseGuard() {
    const guard = this.#flashGuard;
    this.#flashGuard = null;
    guard?.release?.();
  }

  async install() {
    this.#set({ phase: 'choosing_drive', notice: null });
    let drive;
    try {
      drive = await this.#pickDrive();
    } catch (error) {
      if (error.name === 'AbortError') return this.#set({ phase: 'drive', notice: { key: 'drive_closed' } });
      const key = error.name === 'NotAllowedError' || error.name === 'SecurityError' ? 'drive_denied' : 'drive_failed';
      return this.#set({ phase: 'drive', notice: { key, detail: error.message } });
    }
    const board = boardOf(await textOf(drive, INFO_FILE));
    if (!board.product) return this.#set({ phase: 'drive', notice: { key: board.id ? 'other_board' : 'not_drive', detail: board.id } });
    const product = board.product;
    this.#record('installer.drive_chosen', { board: board.id, product, softdevice: board.softdevice });
    if (this.#state.product && product !== this.#state.product) {
      return this.#set({ phase: 'drive', notice: { key: 'wrong_drive', detail: board.id } });
    }
    const refusal = driveNoticeOf(board);
    if (refusal) return this.#set({ phase: 'drive', notice: refusal });
    this.#set({ phase: 'downloading', writer: 'uf2', product, board: board.id, tag: product === this.#state.product ? this.#state.tag : null });
    let image;
    try {
      image = await this.#uf2Image(product);
    } catch (error) {
      return this.#set({ phase: 'drive', notice: { key: error instanceof Uf2Error ? `image_${error.key}` : 'download_failed', detail: error.message } });
    }
    let guard = null;
    if (this.#beginFlash) {
      guard = await this.#beginFlash();
      if (!guard?.ok) {
        return this.#set({ phase: 'drive', notice: { key: guard?.reason || 'other_tab_busy' } });
      }
    }
    try {
      this.#set({ phase: 'writing', version: image.version, build: image.build, usbLink: image.usbLink, trusted: image.trusted });
      await this.#write(drive, image.bytes);
    } finally {
      guard?.release?.();
    }
  }

  async #probeMeshtastic(port, usb, { expectedProduct = null } = {}) {
    this.#set({ phase: 'reading' });
    try {
      await port.open({ baudRate: BAUD_RATE });
    } catch (error) {
      return this.#set({ phase: 'idle', notice: { key: 'port_busy', detail: error.message } });
    }
    await port.setSignals?.({ dataTerminalReady: false, requestToSend: false }).catch(() => {});
    const link = new MeshtasticLink(port);
    let identity = null;
    try {
      identity = await link.identify({ withinMs: this.#identifyWithinMs });
      if (identity?.product && NRF_PRODUCTS.has(identity.product)) {
        if (!expectedProduct || identity.product === expectedProduct) {
          await link.restartIntoDrive(identity.nodeNum);
        }
      }
    } catch (error) {
      console.warn('The node did not answer as Meshtastic:', error.message);
    }
    await link.close();
    await port.close().catch(error => console.warn('The serial port did not close, it is probably gone already:', error.message));
    if (identity) this.#record('installer.identified', { product: identity.product, hw_model: identity.hwModel, version: identity.firmwareVersion });
    if (!identity) return this.#set({ phase: 'drive', writer: 'uf2', product: usb.product, drive: 'unidentified' });
    if (!identity.product) return this.#set({ phase: 'idle', meshtastic: identity, notice: { key: 'other_board' } });
    if (expectedProduct && identity.product !== expectedProduct) {
      return this.#set({ phase: 'blocked', meshtastic: identity, notice: { key: 'wrong_product', detail: identity.product } });
    }
    return this.#set({ phase: 'drive', writer: 'uf2', product: identity.product, tag: identity.tag, meshtastic: identity, drive: 'restarted' });
  }

  async #identifyEspRom(port, { manual = false, expectedDeviceId = null, expectedProduct = null } = {}) {
    this.#set({ phase: 'reading', writer: 'esp_rom', port, manual, notice: null });
    try {
      const info = await this.#identifyEsp({
        port,
        autoReset: !manual,
        expectedDeviceId,
        probeMeshtastic: !manual,
        probeWithinMs: this.#identifyWithinMs,
      });
      const boardHint = info.boardHint ?? null;
      const silent = info.silent ?? !boardHint;
      this.#record('installer.esp_identified', { chip_id: info.chipId, flash_bytes: info.flashBytes, board_profile: info.boardProfile, board_hint: boardHint });
      return this.#set({
        phase: 'identified',
        writer: 'esp_rom',
        product: expectedProduct ?? (boardHint ? null : 'skypost'),
        port,
        deviceId: info.deviceId,
        tag: info.bluetoothTag,
        flashBytes: info.flashBytes,
        board: info.boardProfile,
        boardHint,
        meshtastic: info.meshtastic ?? null,
        silent,
        manual,
        notice: null,
      });
    } catch (error) {
      const key = error instanceof EspFlashError ? error.key : 'link_lost';
      if (key === 'sync_failed') {
        return this.#set({ phase: 'gesture', writer: 'esp_rom', port, manual: true, notice: { key } });
      }
      const phase = key === 'port_busy' || key === 'link_lost' ? 'recover' : 'blocked';
      return this.#set({ phase, writer: 'esp_rom', port, notice: { key, detail: error.reason ?? error.message } });
    }
  }

  async #identifyDrive(drive, expectedProduct = null) {
    const board = boardOf(await textOf(drive, INFO_FILE));
    const refusal = driveNoticeOf(board);
    if (refusal) return this.#set({ phase: 'blocked', writer: 'uf2', notice: refusal });
    this.#record('installer.drive_chosen', { board: board.id, product: board.product, softdevice: board.softdevice });
    const pinned = expectedProduct ?? this.#state.product;
    if (pinned && board.product !== pinned) {
      return this.#set({ phase: 'blocked', writer: 'uf2', notice: { key: 'wrong_drive', detail: board.id } });
    }
    return this.#set({
      phase: 'identified',
      writer: 'uf2',
      product: board.product,
      board: board.id,
      tag: board.product === this.#state.product ? this.#state.tag : null,
      silent: false,
      notice: null,
    });
  }

  async #reviewUf2({ product = null, drive = null, image = null, expectedSha = null }) {
    let targetDrive = drive;
    if (!targetDrive) {
      this.#set({ phase: 'choosing_drive', notice: null });
      try {
        targetDrive = await this.#pickDrive();
      } catch (error) {
        if (error.name === 'AbortError') return this.#set({ phase: 'drive', notice: { key: 'drive_closed' } });
        const key = error.name === 'NotAllowedError' || error.name === 'SecurityError' ? 'drive_denied' : 'drive_failed';
        return this.#set({ phase: 'drive', notice: { key, detail: error.message } });
      }
    }
    const board = boardOf(await textOf(targetDrive, INFO_FILE));
    const refusal = driveNoticeOf(board);
    if (refusal) return this.#set({ phase: 'blocked', writer: 'uf2', notice: refusal });
    this.#record('installer.drive_chosen', { board: board.id, product: board.product, softdevice: board.softdevice });
    const pinned = product ?? this.#state.product;
    if (pinned && board.product !== pinned) {
      return this.#set({ phase: 'blocked', writer: 'uf2', notice: { key: 'wrong_drive', detail: board.id } });
    }
    const chosenProduct = board.product;
    this.#set({ phase: 'downloading', writer: 'uf2', product: chosenProduct, board: board.id, notice: null });
    let prepared;
    try {
      prepared = await this.#uf2Image(chosenProduct, { image, expectedSha });
    } catch (error) {
      const key = error instanceof Uf2Error ? `image_${error.key}` : error?.key === 'checksum_mismatch' ? 'checksum_mismatch' : 'download_failed';
      return this.#set({ phase: 'blocked', notice: { key, detail: error.message } });
    }
    this.#plan = { writer: 'uf2', product: chosenProduct, drive: targetDrive, ...prepared };
    return this.#set({
      phase: 'review',
      writer: 'uf2',
      product: chosenProduct,
      board: board.id,
      version: prepared.version,
      build: prepared.build,
      usbLink: prepared.usbLink,
      trusted: prepared.trusted,
      notice: null,
    });
  }

  async #reviewEsp({ product = null, image = null, expectedSha = null, boardConfirmed = false, expectedDeviceId = null }) {
    if (this.#state.writer !== 'esp_rom' || !this.#state.port || !this.#state.deviceId || this.#state.flashBytes !== SKYPOST_FLASH_BYTES) {
      return this.#set({ phase: 'blocked', notice: { key: 'not_identified' } });
    }
    if (expectedDeviceId && this.#state.deviceId !== expectedDeviceId.toLowerCase()) {
      return this.#set({ phase: 'blocked', notice: { key: 'wrong_device', detail: this.#state.deviceId } });
    }
    const chosenProduct = product ?? this.#state.product;
    if (!chosenProduct) {
      return this.#set({ phase: 'choose_product', notice: { key: 'choose_product' } });
    }
    if (chosenProduct !== 'skypost') {
      return this.#set({ phase: 'blocked', notice: { key: 'wrong_product', detail: chosenProduct } });
    }
    if (this.#state.silent && !boardConfirmed) {
      return this.#set({ phase: 'confirm_board', notice: { key: 'confirm_board' } });
    }
    this.#set({ phase: 'downloading', writer: 'esp_rom', product: 'skypost', notice: null });
    let loaded;
    try {
      loaded = image ?? await this.#download('skypost');
    } catch (error) {
      return this.#set({ phase: 'blocked', notice: { key: 'download_failed', detail: error.message } });
    }
    let bytes = loaded.bytes instanceof Uint8Array ? loaded.bytes : new Uint8Array(loaded.bytes);
    const wantSha = expectedSha ?? loaded.sha256 ?? null;
    if (wantSha) {
      const got = hex(await sha256(bytes));
      if (got !== wantSha.toLowerCase()) {
        return this.#set({ phase: 'blocked', notice: { key: 'checksum_mismatch' } });
      }
    }
    let meta;
    try {
      meta = validateSkypostFactoryImage(bytes);
    } catch (error) {
      return this.#set({ phase: 'blocked', notice: { key: error instanceof EspFlashError ? error.key : 'invalid', detail: error.reason ?? error.message } });
    }
    let trusted = false;
    if (this.#allowEspTrust) {
      const key = await this.#browserKey().catch(() => null);
      if (key) {
        try {
          ({ bytes } = withEspTrustRecord(bytes, trustRecord(key)));
          trusted = true;
        } catch (error) {
          console.warn('ESP trust provisioning skipped:', error.message);
        }
      }
    }
    this.#plan = {
      writer: 'esp_rom',
      product: 'skypost',
      port: this.#state.port,
      deviceId: this.#state.deviceId,
      bytes,
      version: loaded.version ?? meta.version,
      build: meta.version,
      usbLink: true,
      trusted,
    };
    return this.#set({
      phase: 'review',
      writer: 'esp_rom',
      product: 'skypost',
      version: this.#plan.version,
      build: meta.version,
      usbLink: true,
      trusted,
      notice: null,
    });
  }

  async #writeEsp(plan, { onStage, onProgress }) {
    const started = performance.now();
    try {
      await this.#flashEsp({
        port: plan.port,
        image: plan.bytes,
        autoReset: !this.#state.manual,
        expectedDeviceId: plan.deviceId,
        onStage,
        onProgress: progress => {
          this.#set({ progress });
          onProgress(progress);
        },
      });
    } catch (error) {
      this.#plan = null;
      this.releaseGuard();
      const key = error instanceof EspFlashError ? error.key : 'write_failed';
      return this.#set({ phase: 'recover', progress: null, notice: { key, detail: error.reason ?? error.message } });
    }
    this.#plan = null;
    this.#writtenTarget = { product: plan.product, deviceId: plan.deviceId, build: plan.build };
    this.#record('installer.wrote', { product: plan.product, version: plan.version, trusted: false, write_ms: Math.round(performance.now() - started), detail: null });
    return this.#set({ phase: 'written', wrote: true, verified: false, progress: null, notice: null });
  }

  async #writeUf2Plan(plan) {
    const ok = await this.#write(plan.drive, plan.bytes, { onFailPhase: 'recover' });
    this.#plan = null;
    if (!ok) {
      this.releaseGuard();
      return;
    }
    this.#writtenTarget = { product: plan.product, deviceId: null, build: plan.build };
  }

  async #uf2Image(product, { image = null, expectedSha = null } = {}) {
    const loaded = image ?? await this.#download(product);
    const bytes = loaded.bytes instanceof Uint8Array ? loaded.bytes : new Uint8Array(loaded.bytes);
    const wantSha = expectedSha ?? loaded.sha256 ?? null;
    if (wantSha) {
      const got = hex(await sha256(bytes));
      if (got !== wantSha.toLowerCase()) throw Object.assign(new Error('checksum_mismatch'), { key: 'checksum_mismatch' });
    }
    const { version } = loaded;
    const uf2 = parseUf2(bytes);
    const layout = LAYOUTS[product];
    const parsed = imageOf(uf2.blocks, layout);
    if (parsed?.product !== product) throw new Uf2Error('wrong_product');
    const build = versionText(parsed.version);
    const usbLink = Boolean(parsed.usbLink);
    const key = await this.#browserKey().catch(error => {
      console.warn('This browser has no key, so the unit will ask for its presses:', error.message);
      return null;
    });
    if (!key) return { bytes, version, build, usbLink, trusted: false };
    return { bytes: encodeUf2(withTrustRecord(uf2, layout, trustRecord(key))), version, build, usbLink, trusted: true };
  }

  async #write(drive, bytes, { onFailPhase = 'drive' } = {}) {
    let writable = null;
    let onLastBlock = false;
    let cut = null;
    const started = performance.now();
    try {
      const file = await drive.getFileHandle(DRIVE_FILE, { create: true });
      writable = await file.createWritable();
      await writable.write(bytes.subarray(0, -BLOCK_BYTES));
      onLastBlock = true;
      await writable.write(bytes.subarray(-BLOCK_BYTES));
      await writable.close();
    } catch (error) {
      if (!onLastBlock) {
        writable?.abort().catch(aborted => console.warn('The half-written file could not be dropped:', aborted.message));
        this.#set({ phase: onFailPhase, notice: { key: 'write_failed', detail: error.message } });
        return false;
      }
      cut = error.message;
      console.warn('The drive went away as the last block landed, as a restarting bootloader does:', error.message);
    }
    const { product, version, trusted } = this.#state;
    this.#record('installer.wrote', { product, version, trusted, write_ms: Math.round(performance.now() - started), detail: cut });
    this.#set({ phase: 'written', wrote: true, verified: false, notice: null });
    return true;
  }

  #watch(port) {
    this.#watching?.abort();
    this.#watching = new AbortController();
    port.addEventListener('disconnect', () => this.#record('installer.port_lost', { phase: this.#state.phase }), { once: true, signal: this.#watching.signal });
  }

  #record(name, properties) {
    this.#journal?.record(name, properties);
  }

  #set(patch) {
    const before = this.#state;
    this.#state = { ...before, ...patch };
    if (this.#state.phase !== before.phase) {
      const now = performance.now();
      this.#record('installer.stepped', { phase: this.#state.phase, previous: before.phase, lasted_ms: Math.round(now - this.#since) });
      this.#since = now;
    }
    const notice = this.#state.notice;
    if (notice && notice !== before.notice) this.#record('installer.noticed', { key: notice.key, detail: notice.detail ?? null, phase: this.#state.phase });
    this.#onChange(this.#state);
  }
}
