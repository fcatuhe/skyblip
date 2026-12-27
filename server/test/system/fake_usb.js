(() => {
  const encoder = new TextEncoder();
  const hex = bytes => [...bytes].map(byte => byte.toString(16).padStart(2, '0')).join('');
  const later = (fn, ms = 0) => setTimeout(fn, ms);
  const named = (name, message) => Object.assign(new Error(message), { name });
  const MAGIC = encoder.encode('skyblip:trust:v1');
  const BOARDS = { go: 'nRF52840-TEcho-v1', bravo: 'nRF52840-MeshTracker-X1-v1' };
  const SOFTDEVICES = { go: 'S140 version 6.1.1', bravo: 'S140 7.3.0' };
  const SKYBLIP_VID = 0x1209;
  const SKYBLIP_PID = 0x5afe;
  const wireFrame = () => import('#skyblip/wire_frame');

  const varint = value => {
    const bytes = [];
    let rest = value >>> 0;
    while (rest > 0x7f) {
      bytes.push((rest & 0x7f) | 0x80);
      rest >>>= 7;
    }
    bytes.push(rest);
    return bytes;
  };
  const field = (number, bytes) => [...varint((number << 3) | 2), ...varint(bytes.length), ...bytes];
  const number = (key, value) => [...varint(key << 3), ...varint(value)];
  const frame = payload => Uint8Array.of(0x94, 0xc3, payload.length >> 8, payload.length & 0xff, ...payload);

  function trustOf(bytes) {
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    for (let at = 0; at + 512 <= bytes.length; at += 512) {
      const size = view.getUint32(at + 16, true);
      const data = bytes.subarray(at + 32, at + 32 + size);
      if (MAGIC.every((byte, index) => data[index] === byte)) {
        const length = data[48];
        return { id: hex(data.subarray(16, 24)), label: new TextDecoder().decode(data.subarray(49, 49 + length)) };
      }
    }
    return null;
  }

  function portMatches(port, filters = []) {
    if (!filters || filters.length === 0) return true;
    const info = port.getInfo();
    return filters.some(filter =>
      (filter.usbVendorId === undefined || filter.usbVendorId === info.usbVendorId) &&
      (filter.usbProductId === undefined || filter.usbProductId === info.usbProductId));
  }

  function skyblipPortFor(unit) {
    const port = new EventTarget();
    let controller = null;
    let open = false;
    let feed = null;

    port.unit = unit;
    port.connected = true;
    port.signals = [];
    port.getInfo = () => ({ usbVendorId: SKYBLIP_VID, usbProductId: SKYBLIP_PID });
    port.setSignals = async signals => {
      port.signals.push(signals);
    };
    port.forget = async () => {
      fakeUsb.permitted = fakeUsb.permitted.filter(each => each !== port);
    };
    port.open = async () => {
      if (!port.connected || unit.rebooting || !unit.answers) {
        throw named('NetworkError', 'Failed to open serial port.');
      }
      const { CHANNEL, decodeWireFrames, encodeWireFrame } = await wireFrame();
      open = true;
      feed = decodeWireFrames(({ channel, payload }) => {
        if (!unit.connected) return;
        if (channel === CHANNEL.config) unit.onConfig(payload);
        else if (channel === CHANNEL.log) unit.onLog(payload);
        else if (channel === CHANNEL.smp) unit.onSmp(payload);
      });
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
        write(chunk) {
          feed(chunk);
        },
      });
      unit.usb = {
        send: (channel, payload) => {
          if (!open || !controller) return;
          try {
            controller.enqueue(encodeWireFrame(channel, payload));
          } catch {}
        },
        close: () => {
          open = false;
          const c = controller;
          controller = null;
          try {
            c?.close();
          } catch {}
        },
      };
      unit.connected = true;
      later(() => unit.linkUp());
    };
    port.close = async () => {
      open = false;
      const c = controller;
      controller = null;
      try {
        c?.close();
      } catch {}
      if (unit.connected) unit.drop();
    };
    port.unplug = () => {
      port.connected = false;
      port.dispatchEvent(new Event('disconnect'));
      port.close();
    };
    unit.onRebooted = () => {
      const wasPermitted = fakeUsb.permitted.includes(port);
      port.connected = false;
      port.dispatchEvent(new Event('disconnect'));
      fakeUsb.skyblips = fakeUsb.skyblips.filter(each => each !== port);
      fakeUsb.permitted = fakeUsb.permitted.filter(each => each !== port);
      const next = skyblipPortFor(unit);
      fakeUsb.skyblips.push(next);
      if (wasPermitted) {
        fakeUsb.permitted.push(next);
        serial.dispatchEvent(Object.assign(new Event('connect'), { port: next }));
      }
    };
    return port;
  }

  class Drive {
    constructor(device) {
      this.device = device;
      const softdevice = device.softdevice === undefined ? SOFTDEVICES[device.product] : device.softdevice;
      this.files = new Map([['INFO_UF2.TXT', `UF2 Bootloader 0.6.1\nModel: ${device.product === 'go' ? 'LilyGo T-Echo' : 'Seeed MeshTracker X1'}\nBoard-ID: ${BOARDS[device.product]}\n${softdevice ? `SoftDevice: ${softdevice}\n` : ''}`]]);
      this.name = device.product === 'go' ? 'TECHOBOOT' : 'X1';
    }

    async getFileHandle(name, { create = false } = {}) {
      if (!this.files.has(name) && !create) throw named('NotFoundError', 'A requested file or directory could not be found.');
      const drive = this;
      return {
        getFile: async () => new Blob([drive.files.get(name)]),
        createWritable: async () => {
          let written = new Uint8Array();
          return {
            write: async bytes => {
              const next = new Uint8Array(written.length + bytes.length);
              next.set(written);
              next.set(bytes, written.length);
              written = next;
            },
            abort: async () => {},
            close: async () => {
              drive.files.set(name, written);
              await drive.device.flash(written);
              if (drive.device.cutOnClose) throw named('NotFoundError', 'A requested file or directory could not be found.');
            },
          };
        },
      };
    }
  }

  class Device {
    constructor(options) {
      Object.assign(this, { product: 'go', nodeNum: 0x9a3f2a, hwModel: 7, mode: 'meshtastic', unit: null, flashDelayMs: 0, refusesOpen: false, usbPermitted: false, mac: null, jedec: 0x1740ef, needsGesture: false, cutWhileWriting: false }, options);
    }

    port() {
      if (this.mode === 'esp_rom') return this.romPort();
      const device = this;
      let push;
      const readable = new ReadableStream({ start: controller => (push = controller) });
      let held = [];
      const writable = new WritableStream({
        write(bytes) {
          held.push(...bytes);
          for (;;) {
            const start = held.findIndex((byte, index) => byte === 0x94 && held[index + 1] === 0xc3);
            if (start < 0 || held.length < start + 4) return;
            const length = (held[start + 2] << 8) | held[start + 3];
            if (held.length < start + 4 + length) return;
            const payload = held.slice(start + 4, start + 4 + length);
            held = held.slice(start + 4 + length);
            device.hear(payload, bytes => push.enqueue(bytes));
          }
        },
      });
      const ports = {
        go: { meshtastic: [0x239a, 0x4405], silent: [0x239a, 0x4405], softrf: [0x239a, 0x8029], meshcore: [0x239a, 0x8029], bootloader: [0x239a, 0x0029] },
        bravo: { meshtastic: [0x239a, 0x8029], softrf: [0x239a, 0x8029], meshcore: [0x239a, 0x8029], bootloader: [0x2886, 0x0057] },
      };
      const [usbVendorId, usbProductId] = ports[device.product][device.mode] ?? [device.product === 'go' ? 0x239a : 0x2886, 0x1234];
      return (device.served = Object.assign(new EventTarget(), {
        getInfo: () => ({ usbVendorId, usbProductId }),
        open: async () => {
          if (device.refusesOpen) throw named('NetworkError', 'Failed to open serial port.');
        },
        close: async () => {},
        readable,
        writable,
      }));
    }

    romPort() {
      if (this.served) return this.served;
      const device = this;
      const port = new EventTarget();
      const registers = new Map([
        [0x40001000, 9],
        [0x60007044, Number.parseInt(this.mac.slice(4), 16)],
        [0x60007048, Number.parseInt(this.mac.slice(0, 4), 16)],
      ]);
      let input;
      let sent = [];
      const answer = async (op, data) => {
        const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
        const word = at => view.getUint32(at, true);
        let value = 0;
        let status = [0, 0, 0, 0];
        if (op === 0x08 && device.needsGesture) return;
        if (op === 0x0a) value = registers.get(word(0)) ?? 0;
        if (op === 0x09) {
          const [address, written, mask] = [word(0), word(4), word(8)];
          registers.set(address, (((registers.get(address) ?? 0) & ~mask) | (written & mask)) >>> 0);
          if (address === 0x60002000) {
            registers.set(0x60002058, device.jedec);
            registers.set(0x60002000, 0);
          }
        }
        if (op === 0x10) {
          sent = [];
          fakeUsb.erased++;
        }
        if (op === 0x11) {
          sent.push(data.slice(16));
          if (device.cutWhileWriting) {
            device.cutWhileWriting = false;
            return input.close();
          }
        }
        if (op === 0x13) status = [1, 5, 0, 0];
        const reply = new Uint8Array(12);
        reply.set([1, op, 4, 0]);
        new DataView(reply.buffer).setUint32(4, value, true);
        reply.set(status, 8);
        const { slipEncode } = await import('#skyblip/esp_flasher');
        input.enqueue(slipEncode(reply));
        if (op === 0x12) device.flashStation(sent);
      };
      this.served = Object.assign(port, {
        getInfo: () => ({ usbVendorId: 0x303a, usbProductId: 0x1001 }),
        setSignals: async () => {},
        open: async () => {
          if (device.refusesOpen) throw named('NetworkError', 'Failed to open serial port.');
          port.readable = new ReadableStream({ start: controller => (input = controller) });
          port.writable = new WritableStream({
            async write(chunk) {
              if (chunk[0] === 0x94 && chunk[1] === 0xc3) return device.hwModel && device.hear([...chunk.slice(4)], bytes => input.enqueue(bytes));
              if (chunk[0] !== 0xc0 || chunk.length < 10) return;
              const { slipDecode } = await import('#skyblip/esp_flasher');
              const request = slipDecode(chunk);
              await answer(request[1], request.slice(8));
            },
          });
        },
        close: async () => {},
      });
      return this.served;
    }

    async flashStation(chunks) {
      const image = new Uint8Array(await new Response(new Blob(chunks).stream().pipeThrough(new DecompressionStream('deflate'))).arrayBuffer());
      const { readImage, versionText } = await import('#skyblip/image');
      fakeUsb.flashed.push(image.length);
      fakeUsb.build = versionText(readImage(image.subarray(0x20000)).version);
      fakeUsb.plugged = null;
      fakeUsb.plugSkyblip({ ...this.unit, running: fakeUsb.build, usbLink: true });
    }

    hear(payload, push) {
      if (!['meshtastic', 'esp_rom'].includes(this.mode)) return;
      const key = payload[0];
      if (key === 0x18) {
        push(encoder.encode('INFO  | ??:??:?? 2 [Router] Booting\r\n'));
        push(frame(field(3, number(1, this.nodeNum))));
        push(frame(field(13, [...field(1, [...encoder.encode('2.7.15.567b8ea')]), ...number(9, this.hwModel)])));
        push(frame(number(7, 69420)));
      }
      if (key === 0x0a) {
        fakeUsb.restarts++;
        later(() => (fakeUsb.drive = new Drive(this)), 50);
      }
    }

    async flash(bytes) {
      fakeUsb.drive = null;
      fakeUsb.flashed.push(bytes.length);
      const trusted = trustOf(bytes);
      fakeUsb.trusted = trusted;
      const [{ parseUf2, imageOf, LAYOUTS }, { versionText }] = await Promise.all([import('#skyblip/uf2'), import('#skyblip/image')]);
      const image = imageOf(parseUf2(bytes).blocks, LAYOUTS[this.product]);
      fakeUsb.build = versionText(image.version);
      later(() => {
        const unit = fakeFleet.add({ ...this.unit, running: this.bootedBuild ?? fakeUsb.build, usbLink: Boolean(image.usbLink), browsers: trusted ? [trusted] : [] });
        if (image.usbLink) {
          const port = skyblipPortFor(unit);
          fakeUsb.skyblips.push(port);
          if (this.usbPermitted) {
            fakeUsb.permitted.push(port);
            serial.dispatchEvent(Object.assign(new Event('connect'), { port }));
          }
        }
      }, this.flashDelayMs);
    }
  }

  const fakeUsb = {
    plugged: null,
    drive: null,
    asked: [],
    restarts: 0,
    erased: 0,
    flashed: [],
    trusted: null,
    skyblips: [],
    permitted: [],
    pick: null,
    plug(options) {
      this.plugged?.served?.dispatchEvent(new Event('disconnect'));
      this.plugged = options ? new Device(options) : null;
      if (this.plugged?.mode === 'bootloader') this.drive = new Drive(this.plugged);
      return this.plugged;
    },
    plugSkyblip(unitOptions, { permitted = false } = {}) {
      const existing = typeof unitOptions === 'string' ? fakeFleet.unit(unitOptions) : null;
      const unit = existing ?? fakeFleet.add(unitOptions);
      const port = skyblipPortFor(unit);
      this.skyblips.push(port);
      if (permitted) {
        this.permitted.push(port);
        serial.dispatchEvent(Object.assign(new Event('connect'), { port }));
      }
      return port;
    },
  };

  const serial = Object.assign(new EventTarget(), {
    getPorts: async () => [...fakeUsb.permitted],
    requestPort: async ({ filters } = {}) => {
      fakeUsb.asked.push(filters);
      const skyblipOnly = filters?.length === 1 && filters[0].usbVendorId === SKYBLIP_VID && filters[0].usbProductId === SKYBLIP_PID;
      const pickSkyblip = () => {
        if (fakeUsb.pick) {
          const picked = fakeUsb.skyblips.find(port => port.unit.name === fakeUsb.pick || port.unit.name.endsWith(fakeUsb.pick));
          fakeUsb.pick = null;
          return picked ?? null;
        }
        const candidates = fakeUsb.skyblips.filter(port => port.connected && portMatches(port, filters));
        return candidates.findLast(port => !port.unit.connected) ?? candidates.at(-1) ?? null;
      };
      if (skyblipOnly) {
        const chosen = pickSkyblip();
        if (chosen) {
          if (!fakeUsb.permitted.includes(chosen)) fakeUsb.permitted.push(chosen);
          return chosen;
        }
        throw named('NotFoundError', 'No port selected by the user.');
      }
      const device = fakeUsb.plugged;
      if (device && device.mode !== 'skyblip') {
        const port = device.port();
        if (portMatches(port, filters)) return port;
      }
      const chosen = pickSkyblip();
      if (chosen) {
        if (!fakeUsb.permitted.includes(chosen)) fakeUsb.permitted.push(chosen);
        return chosen;
      }
      throw named('NotFoundError', 'No port selected by the user.');
    },
  });

  window.fakeUsb = fakeUsb;
  Object.defineProperty(navigator, 'serial', { configurable: true, value: serial });
  window.showDirectoryPicker = async () => {
    if (fakeUsb.plugged?.closePicker) {
      fakeUsb.plugged.closePicker = false;
      throw named('AbortError', 'The user aborted a request.');
    }
    if (!fakeUsb.drive) {
      throw named('AbortError', 'The user aborted a request.');
    }
    return fakeUsb.drive;
  };
})();
