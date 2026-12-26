import { ESP32_S3_USB_FILTER } from '#skyblip/esp_flasher';
import { versionText } from '#skyblip/image';
import { IDENTIFY_WITHIN_MS, MeshtasticLink } from '#skyblip/meshtastic';
import { BLOCK_BYTES, LAYOUTS, Uf2Error, boardOf, encodeUf2, imageOf, parseUf2, trustRecord, withTrustRecord } from '#skyblip/uf2';

import { SKYBLIP_USB_FILTER } from '#skyblip/usb_link';

export const USB_FILTERS = [{ usbVendorId: 0x239a }, { usbVendorId: 0x2886 }, ESP32_S3_USB_FILTER, SKYBLIP_USB_FILTER];
export const BAUD_RATE = 115200;
export const DRIVE_FILE = 'SKYBLIP.UF2';
const INFO_FILE = 'INFO_UF2.TXT';
export const DRIVE_NAMES = { go: 'TECHOBOOT', bravo: 'X1' };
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

export class Installer {
  #onChange;
  #serial;
  #pickDrive;
  #download;
  #browserKey;
  #identifyWithinMs;
  #journal;
  #beginFlash;
  #watching = null;
  #since = performance.now();
  #state = { phase: 'idle', product: null, tag: null, board: null, drive: null, meshtastic: null, version: null, usbLink: false, trusted: false, port: null, notice: null };

  constructor({ onChange, serial, pickDrive, download, browserKey, identifyWithinMs = IDENTIFY_WITHIN_MS, journal = null, beginFlash = null }) {
    this.#onChange = onChange;
    this.#journal = journal;
    this.#beginFlash = beginFlash;
    this.#identifyWithinMs = identifyWithinMs;
    this.#serial = serial;
    this.#pickDrive = pickDrive;
    this.#download = download;
    this.#browserKey = browserKey;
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
    if (usb.firmware === 'esp_rom') return this.#set({ phase: 'esp_rom', port, product: 'skypost', notice: null });
    this.#watch(port);
    if (usb.firmware === 'bootloader') return this.#set({ phase: 'drive', product: usb.product, drive: 'ready' });
    this.#set({ phase: 'reading' });
    try {
      await port.open({ baudRate: BAUD_RATE });
    } catch (error) {
      return this.#set({ phase: 'idle', notice: { key: 'port_busy', detail: error.message } });
    }
    const link = new MeshtasticLink(port);
    let identity = null;
    try {
      identity = await link.identify({ withinMs: this.#identifyWithinMs });
      if (identity?.product) await link.restartIntoDrive(identity.nodeNum);
    } catch (error) {
      console.warn('The node did not answer as Meshtastic:', error.message);
    }
    await link.close();
    await port.close().catch(error => console.warn('The serial port did not close, it is probably gone already:', error.message));
    if (identity) this.#record('installer.identified', { product: identity.product, hw_model: identity.hwModel, version: identity.firmwareVersion });
    if (!identity) return this.#set({ phase: 'drive', product: usb.product, drive: 'unidentified' });
    if (!identity.product) return this.#set({ phase: 'idle', meshtastic: identity, notice: { key: 'other_board' } });
    this.#set({ phase: 'drive', product: identity.product, tag: identity.tag, meshtastic: identity, drive: 'restarted' });
  }

  enterDrive({ product = null, drive = 'by_hand', tag = null } = {}) {
    this.#set({ phase: 'drive', product, drive, tag, port: null, notice: null });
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
    if (!board.fits) {
      const notice = board.downgraded
        ? { key: 'downgraded_bootloader' }
        : board.softdevice === null
          ? { key: 'missing_softdevice' }
          : { key: 'other_softdevice', detail: board.softdevice };
      return this.#set({ phase: 'drive', notice });
    }
    this.#set({ phase: 'downloading', product, board: board.id, tag: product === this.#state.product ? this.#state.tag : null });
    let image;
    try {
      image = await this.#image(product);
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

  async #image(product) {
    const { bytes, version } = await this.#download(product);
    const uf2 = parseUf2(bytes);
    const layout = LAYOUTS[product];
    const image = imageOf(uf2.blocks, layout);
    if (image?.product !== product) throw new Uf2Error('wrong_product');
    const build = versionText(image.version);
    const usbLink = Boolean(image.usbLink);
    const key = await this.#browserKey().catch(error => {
      console.warn('This browser has no key, so the unit will ask for its presses:', error.message);
      return null;
    });
    if (!key) return { bytes, version, build, usbLink, trusted: false };
    return { bytes: encodeUf2(withTrustRecord(uf2, layout, trustRecord(key))), version, build, usbLink, trusted: true };
  }

  async #write(drive, bytes) {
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
        return this.#set({ phase: 'drive', notice: { key: 'write_failed', detail: error.message } });
      }
      cut = error.message;
      console.warn('The drive went away as the last block landed, as a restarting bootloader does:', error.message);
    }
    const { product, version, trusted } = this.#state;
    this.#record('installer.wrote', { product, version, trusted, write_ms: Math.round(performance.now() - started), detail: cut });
    this.#set({ phase: 'written', notice: null });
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
