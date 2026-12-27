(() => {
  const UUID = {
    nus: '6e400001-b5a3-f393-e0a9-e50e24dcca9e',
    nusRx: '6e400002-b5a3-f393-e0a9-e50e24dcca9e',
    nusTx: '6e400003-b5a3-f393-e0a9-e50e24dcca9e',
    skyblip: '69c21301-0187-4204-a91d-02eb8858b440',
    config: '69c21302-0187-4204-a91d-02eb8858b440',
    log: '69c21303-0187-4204-a91d-02eb8858b440',
    smp: '8d53dc1d-1db7-4cd3-868b-8a527460aa84',
    smpChr: 'da2e7828-fbce-4e01-ae9e-261174997c48',
  };
  const PKCS8_ED25519 = '302e020100300506032b657004220420';
  const SMP_HEADER = 8;
  const RECORD_BYTES = 24;
  const CHUNK_ENVELOPE_BYTES = 20;
  const MAX_RECORDS_PER_CHUNK = 19;
  const MAX_READ_CHUNKS = 8;
  const BROWSER_COMMANDS = ['browser_challenge', 'trust_browser', 'browsers', 'forget_browser'];
  const TRUSTED_TASKS = ['set', 'dfu', 'register', 'pair'];
  const DEFAULTS = { aircraft_type: 1, units: 'nautical', callsign: '', aircraft_address: 0, alarm: 'loud', flarm_id: 0, power_switch: 'button' };
  const LIST_DEFAULTS = { plot: 'all', mode_s: true };
  const AIRCRAFT_FIELDS = ['aircraft_type', 'callsign', 'aircraft_address', 'flarm_id'];
  const LIST_CHANGES = ['edit_aircraft', 'add_aircraft', 'use_aircraft', 'delete_aircraft'];
  const MOST_AIRCRAFT = 8;
  const encoder = new TextEncoder();
  const modules = () => Promise.all([import('#skyblip/link'), import('#skyblip/cbor'), import('#skyblip/image')]);
  const channel = new MessageChannel();
  const queue = [];
  channel.port1.onmessage = () => queue.shift()?.();
  const asap = fn => {
    queue.push(fn);
    channel.port2.postMessage(null);
  };
  const later = (fn, ms = 0) => (ms > 0 ? setTimeout(fn, ms) : asap(fn));
  const bytes = (...hex) => Uint8Array.from(hex.join('').match(/../g), pair => parseInt(pair, 16));
  const hex = buffer => [...new Uint8Array(buffer)].map(byte => byte.toString(16).padStart(2, '0')).join('');
  const join = (...parts) => {
    const out = new Uint8Array(parts.reduce((sum, part) => sum + part.length, 0));
    let at = 0;
    for (const part of parts) {
      out.set(part, at);
      at += part.length;
    }
    return out;
  };
  const label = (purpose, version = 1) => encoder.encode(`skyblip:${purpose}:v${version}`);
  const recordsPerChunk = payload => {
    for (let records = MAX_RECORDS_PER_CHUNK; records > 0; records--) {
      const raw = records * RECORD_BYTES;
      if (CHUNK_ENVELOPE_BYTES + (raw < 24 ? 1 : raw < 256 ? 2 : 3) + raw <= payload) return records;
    }
    return 0;
  };

  const PRODUCT_CODES = { go: 0, bravo: 1, skypost: 2 };
  const VARIANT_CODES = { standard: 0, plus: 1, deck: 2 };
  const CAPABILITY_CODES = { station_status: 0, diagnostics: 1, protocols: 2, browsers: 3, capture: 4, pairing: 5, aircraft_list: 6, flight_log: 7, nmea: 8, recovery: 9, power_off: 10, gnss_cold_start: 11, wifi_update: 12 };
  const deviceIdOf = name => [...name].reduce((hash, char) => (hash * 31n + BigInt(char.charCodeAt(0))) % 2n ** 64n, 7n).toString(16).padStart(16, '0');

  class Unit {
    constructor(options) {
      Object.assign(this, {
        name: 'skyBlip Go 00012A',
        product: 'go',
        variant: 'standard',
        deviceId: null,
        bluetoothTag: 0x3f2a,
        address: 0x00012a,
        running: '0.1.0+1000',
        key: '212602F2',
        downgrade: true,
        bootloaderKeys: null,
        channel: null,
        imu: '318def511fd8eb76',
        image: 'confirmed',
        from: null,
        to: null,
        flight: 'ground',
        drawsReference: true,
        screenDrives: 6,
        battery: 82,
        charging: false,
        stored: { aircraft_type: 3, units: 'nautical', callsign: 'F-JXYZ', aircraft_address: 0, alarm: 'soft', flarm_id: 0, power_switch: 'button' },
        defaults: {},
        mtu: 247,
        pressAfterMs: null,
        holds: [],
        rebootMs: 60,
        probationMs: 80,
        vectors: null,
        diagnostics: [],
        evictsFlights: 3,
        browsers: [],
        installReport: null,
        protocols: null,
        failure: null,
        heard: null,
        sounds: true,
        goAlarm: null,
        bravo: null,
        pairedTag: null,
        pairDelayMs: 20,
        answers: true,
        servicesRead: true,
        dropOn: null,
        dropReason: 0,
        refuses: {},
        wentDarkFlat: false,
        logRefusal: null,
        aircraft: null,
        inUse: 0,
        revision: 1,
        capabilities: null,
        stationStatus: null,
        passphrase: null,
      }, options);
      this.deviceId ??= this.vectors?.device_id ?? deviceIdOf(this.name);
      if (this.aircraft) this.order = [...this.order, ...this.aircraft.keys()].filter((index, at, all) => all.indexOf(index) === at);
      this.connected = false;
      this.rebooting = false;
      this.pending = null;
      this.refused = false;
      this.windowOpen = false;
      this.listeners = { nmea: [], config: [], log: [], smp: [] };
      this.closed = [];
      this.held = new Uint8Array(0);
      this.usb = null;
      this.onRebooted = null;
      this.paused = {};
      this.device = this.#device();
    }

    release(...stages) {
      this.holds = this.holds.filter(stage => !stages.includes(stage));
      for (const stage of stages) {
        this.paused[stage]?.();
        delete this.paused[stage];
      }
    }

    #reach(stage, proceed) {
      if (this.holds.includes(stage)) this.paused[stage] = proceed;
      else proceed();
    }

    #device() {
      const unit = this;
      const characteristic = (kind, write) => ({
        startNotifications: async () => {},
        stopNotifications: async () => {},
        addEventListener: (type, listener) => unit.listeners[kind].push(listener),
        removeEventListener: (type, listener) => {
          unit.listeners[kind] = unit.listeners[kind].filter(each => each !== listener);
        },
        writeValueWithResponse: write,
        writeValueWithoutResponse: write,
      });
      const services = {
        [UUID.nus]: { [UUID.nusTx]: characteristic('nmea', null), [UUID.nusRx]: characteristic('nmea', async () => {}) },
        [UUID.skyblip]: { [UUID.config]: characteristic('config', raw => unit.onConfig(raw)), [UUID.log]: characteristic('log', raw => unit.onLog(raw)) },
        [UUID.smp]: { [UUID.smpChr]: characteristic('smp', raw => unit.onSmp(raw)) },
      };
      const server = {
        getPrimaryService: async uuid => {
          if (!unit.servicesRead) throw Object.assign(new Error('GATT Server is disconnected. Cannot retrieve services. (Re)connect first with `device.gatt.connect`.'), { name: 'NetworkError' });
          const service = services[uuid];
          if (!service) throw new DOMException(`No Services matching UUID ${uuid} found in Device.`, 'NotFoundError');
          return { getCharacteristic: async id => service[id] };
        },
      };
      return {
        id: unit.name,
        get name() { return unit.name; },
        addEventListener: (type, listener) => type === 'gattserverdisconnected' && unit.closed.push(listener),
        gatt: {
          get connected() { return unit.connected; },
          connect: async () => {
            if (unit.rebooting) throw new Error('Connection attempt failed.');
            if (!unit.answers) throw Object.assign(new Error('Connection Error: Connection attempt failed.'), { name: 'NetworkError' });
            unit.connected = true;
            later(() => unit.linkUp());
            return server;
          },
          disconnect: () => unit.drop(),
        },
      };
    }

    linkUp() {
      if (this.image !== 'confirmed') this.sendUpdate();
    }

    drop(reason = 0) {
      if (!this.connected) return;
      if (reason) this.dropReason = reason;
      this.connected = false;
      this.pending = null;
      this.refused = false;
      this.windowOpen = false;
      this.browserNonce = null;
      this.proven = null;
      this.trusted = false;
      this.listeners = { nmea: [], config: [], log: [], smp: [] };
      const usb = this.usb;
      this.usb = null;
      const closed = this.closed.splice(0);
      later(() => {
        usb?.close?.();
        closed.forEach(listener => listener());
      });
    }

    async reply(fields) {
      const [{ encodeFrame }] = await modules();
      const whole = encodeFrame(fields);
      if (this.usb) {
        const usb = this.usb;
        later(() => this.connected && usb.send(0x00, whole));
      }
      if (this.listeners.config.length > 0) {
        const frame = whole.length <= this.mtu - 3 ? whole : encodeFrame({ command: 'acknowledgement', acknowledge: false, reason: 'small_mtu' });
        const value = new DataView(frame.buffer);
        later(() => this.connected && this.listeners.config.forEach(listener => listener({ target: { value } })));
      }
    }

    sentence(line) {
      const value = new DataView(encoder.encode(`${line}\r\n`).buffer);
      later(() => this.connected && this.listeners.nmea.forEach(listener => listener({ target: { value } })));
    }

    acknowledge(acknowledge, reason, pending = undefined) {
      return this.reply({ command: 'acknowledgement', acknowledge, pending, reason });
    }

    status() {
      return this.reply({
        command: 'status', flight: this.flight, upload: this.windowOpen, charging: this.charging,
        ...(this.battery === null ? null : { battery_percent: this.battery }),
        power_level: this.battery === null ? 'normal' : this.battery < 10 ? 'critical' : this.battery < 20 ? 'low' : 'normal',
        went_dark_flat: this.wentDarkFlat, ...(this.charged ? { charged: true } : null),
        ...(this.bravo === null ? null : { bravo: this.bravo }),
        ...(this.flight === 'ground' ? this.heard : null),
        ...(this.screenStep ? { screen_test: this.screenStep } : null),
        ...(this.screenStep && this.drawsReference ? { screen_reference: true } : null),
        ...(this.screenStep && this.screenDrives ? { screen_drives: this.screenDrives } : null),
      });
    }

    showScreenTest(step) {
      this.screenStep = step;
      return this.status();
    }

    async grantCapture() {
      this.capturingNow(this.capture !== 'stop');
      await this.acknowledge(true, 'capture');
      if (this.capture === 'screen' && !this.reportsStepLate) return this.showScreenTest('electrical');
      if (this.screenStep) return this.showScreenTest(null);
    }

    capturingNow(capturing) {
      this.capturedBefore = Boolean(this.capturing);
      this.capturing = capturing;
    }

    dumpedCapturing() {
      if (!this.staleDumps) return Boolean(this.capturing);
      this.staleDumps--;
      return this.capturedBefore;
    }

    finishScreenTest(records) {
      this.screenStep = null;
      this.capturingNow(false);
      this.diagnostics = [...this.diagnostics, { session: 1_785_628_800, records, closed: true }];
      return this.status();
    }

    flat() {
      return this.battery !== null && this.battery < 10;
    }

    sendUpdate() {
      const held = /^[0-9a-f]{16}$/.test(this.imu ?? '');
      const frame = { command: 'update', image: this.image, imu: held ? 'held' : this.imu ?? 'none', swap_powered: !this.flat() };
      if (held) frame.imu_digest = this.imu;
      if (this.image !== 'confirmed') Object.assign(frame, { from: this.from, to: this.to });
      if (this.downgrade) frame.downgrade = true;
      if (this.key) frame.key = this.key;
      if (this.bootloaderKeys) frame.bootloader_keys = Uint8Array.from(this.bootloaderKeys.join('').match(/../g), pair => Number.parseInt(pair, 16));
      return this.reply(frame);
    }

    sendIdentity() {
      return this.reply({
        command: 'identity', product: this.product, variant: this.variant, version: this.running, release: !this.downgrade,
        device_id: this.deviceId, bluetooth_tag: this.bluetoothTag,
        ...((this.usbLink ?? Boolean(this.usb)) ? { usb_link: true } : {}),
        ...(this.capabilities ? { capabilities: this.capabilities.reduce((bits, name) => bits + 2 ** CAPABILITY_CODES[name], 0) } : {}),
      });
    }

    config() {
      const address = this.address === null ? {} : { address: this.address };
      const paired = this.goAlarm !== null;
      const pairedTag = this.pairedTag === null ? {} : { paired_tag: this.pairedTag };
      const stored = this.product === 'bravo'
        ? { aircraft_address: this.stored.aircraft_address, alarm: paired ? this.goAlarm : this.stored.alarm, alarm_from_go: paired, power_switch: this.stored.power_switch }
        : this.product === 'skypost'
          ? { ...this.stored }
          : { ...this.stored, ...this.aircraftInUse(), annunciator_fitted: this.sounds };
      const channel = this.channel ? { firmware_channel: this.channel.held ?? 'none', ...(this.channel.at ? { firmware_channel_at: this.channel.at } : {}) } : {};
      const header = this.product === 'skypost' ? { command: 'config', ...address } : { command: 'config', version: 1, ...address, address_mapping_table: 58 };
      return this.reply({ ...header, ...stored, ...pairedTag, ...channel });
    }

    ask(task, reason) {
      if (this.refused) return this.acknowledge(false, 'refused_on_device');
      const trustedSet = task === 'set' && this.trusted;
      if (this.flight === 'airborne' && task !== 'register' && !trustedSet) return this.acknowledge(false, 'in_flight');
      this.pending = task;
      if (this.trusted && TRUSTED_TASKS.includes(task)) return this.press();
      this.acknowledge(false, reason, true);
      if (this.pressAfterMs !== null) later(() => this.pending === task && this.press(), this.pressAfterMs);
    }

    async onConfig(raw) {
      if (!this.connected) return;
      const [{ decodeFrame }] = await modules();
      const { command, ...fields } = decodeFrame(raw);
      if (this.dropOn === command) {
        this.dropOn = null;
        return this.drop(0x08);
      }
      if (this.refuses[command]) return this.acknowledge(false, this.refuses[command]);
      if (command === 'status') return this.status();
      if (command === 'identity') return this.sendIdentity();
      if (command === 'station_status' && this.stationStatus) return this.reply({ command, ...this.stationStatus });
      if (command === 'update') return this.sendUpdate();
      if (command === 'get') return this.config();
      if (command === 'defaults') return this.reply({ command: 'defaults', ...DEFAULTS, ...(this.aircraft ? LIST_DEFAULTS : {}), ...(this.sounds || this.bravo !== null ? {} : { alarm: 'visual' }), ...this.defaults });
      if (command === 'aircraft_list') return this.listAircraft(fields.index);
      if (command === 'install_report') return this.reply({ command, ...this.installReport });
      if (command === 'protocols') return this.reply({ command, ...(this.protocols ?? this.stacks()) });
      if (command === 'set' && this.channel && 'firmware_channel' in fields) {
        this.channel = { held: fields.firmware_channel, at: fields.firmware_channel_at };
        return this.acknowledge(true);
      }
      if (command === 'set') {
        if (this.flat()) return this.acknowledge(false, 'low_power');
        const refusal = this.aircraftRefusal(fields);
        if (refusal) return this.acknowledge(false, refusal);
        this.staged = fields;
        return this.ask('set', 'confirm');
      }
      if (command === 'dfu') {
        if (this.flight !== 'airborne' && this.flat()) return this.acknowledge(false, 'low_power');
        this.approved = fields.version;
        return this.ask('dfu', 'confirm_dfu');
      }
      if (command === 'recovery') return this.ask('recovery', 'confirm_recovery');
      if (command === 'pair') return this.askToPair(fields.tag);
      if (command === 'capture') return this.orderCapture(fields.profile);
      if (command === 'diagnostics') return this.dump();
      if (command === 'challenge') {
        this.nonce = hex(crypto.getRandomValues(new Uint8Array(16)));
        return this.reply({ command: 'challenge', nonce: this.nonce, server_key_id: this.vectors.server_key_id });
      }
      if (command === 'register') {
        if (this.mtu - 3 < 146) return this.acknowledge(false, 'small_mtu');
        if (!(await this.verifies(fields.signature, join(label('register'), bytes(this.nonce), fields.server_nonce)))) return this.acknowledge(false, 'bad_signature');
        this.serverNonce = hex(fields.server_nonce);
        if (this.usb) return this.register();
        return this.ask('register', 'confirm_register');
      }
      if (command === 'unlock') return this.unlock(fields);
      if (command === 'attest' && this.vectors) return this.attest(fields);
      if (BROWSER_COMMANDS.includes(command)) return this.answerBrowser(command, fields);
      return this.acknowledge(false, 'unknown_command');
    }

    async onLog(raw) {
      const [{ decodeFrame, encodeFrame }] = await modules();
      for (const reply of this.logReplies(decodeFrame(raw))) {
        const frame = encodeFrame({ log: 'diagnostics', ...reply });
        if (this.usb) {
          const usb = this.usb;
          later(() => this.connected && usb.send(0x02, frame));
        }
        if (this.listeners.log.length > 0) {
          const value = new DataView(frame.buffer);
          later(() => this.connected && this.listeners.log.forEach(listener => listener({ target: { value } })));
        }
      }
    }

    logReplies({ command, index, session, from = 0, count = 1 }) {
      const sessions = this.diagnostics.map(each => ({ ...each, held: bytes(each.records) }));
      const refuse = reason => [{ command: 'log', acknowledge: false, reason }];
      if (this.logRefusal) return refuse(this.logRefusal);
      if (command === 'list' && index === undefined) return [{ command: 'log', acknowledge: true, sessions: sessions.length }];
      if (command === 'list') {
        if (!sessions[index]) return refuse('no_session');
        const { closed = true, held } = sessions[index];
        return [{ command: 'session', index, of: sessions.length, session: sessions[index].session, records: held.length / RECORD_BYTES, closed, truncated: false }];
      }
      const entry = sessions.find(each => each.session === session);
      if (!entry) return refuse('no_session');
      const perChunk = recordsPerChunk(this.mtu - 3);
      if (perChunk === 0) return refuse('small_mtu');
      const total = entry.held.length / RECORD_BYTES;
      if (from >= total) return [{ command: 'chunk', session, from, ends_session: true, records: new Uint8Array(0) }];
      const replies = [];
      for (let at = from; at < total && replies.length < Math.min(Math.max(count, 1), MAX_READ_CHUNKS); at += perChunk) {
        const end = Math.min(at + perChunk, total);
        replies.push({ command: 'chunk', session, from: at, ends_session: end >= total, records: entry.held.slice(at * RECORD_BYTES, end * RECORD_BYTES) });
      }
      return replies;
    }

    stacks() {
      return this.product === 'bravo' ? { adsb_version: '0.1.0' } : { adsl_version: '0.1.0', alptas_version: '0.1.0' };
    }

    async dump() {
      const armed = this.dumpedCapturing();
      await this.reply({ command: 'diagnostics', group: 'system', part: 0, more: true, uptime_s: 120, reset: 'power_on', ...(this.dropReason ? { link_drop_reason: this.dropReason } : {}) });
      return this.reply({
        command: 'diagnostics', group: 'capture', part: 1, more: false, armed,
        ...(armed ? { profile: this.capture } : {}), session: armed ? 60 : 0, records: armed ? 960 : 0,
        records_dropped: 0, sectors: 0, keeps_s: armed ? 433500 : 0, takes_sectors: 170, evicts_flights: this.evictsFlights,
        keeps_full_s: 1926, keeps_power_run_s: 433500, ...(this.product === 'bravo' ? { keeps_mode_s_s: 14400 } : {}),
      });
    }

    orderCapture(profile) {
      const stop = profile === 'stop';
      if (!this.refused && this.flight !== 'airborne' && Boolean(this.capturing) !== stop) return this.acknowledge(false, stop ? 'not_capturing' : 'capturing');
      this.capture = profile;
      return this.ask('capture', 'confirm_capture');
    }

    async answerBrowser(command, fields) {
      if (command === 'browser_challenge') {
        this.proven = null;
        this.trusted = false;
        this.browserNonce = crypto.getRandomValues(new Uint8Array(16));
        return this.reply({ command, nonce: this.browserNonce });
      }
      if (command === 'trust_browser') {
        const nonce = this.browserNonce;
        this.browserNonce = null;
        if (!nonce) return this.acknowledge(false, 'no_session');
        if (encoder.encode(fields.label ?? '').length > 24) return this.acknowledge(false, 'invalid');
        const key = await crypto.subtle.importKey('raw', fields.key, { name: 'Ed25519' }, false, ['verify']);
        if (!(await crypto.subtle.verify('Ed25519', key, fields.signature, join(label('browser'), nonce)))) return this.acknowledge(false, 'bad_signature');
        this.proven = { id: hex(fields.key.slice(0, 8)), label: fields.label ?? '' };
        this.trusted = this.browsers.some(({ id }) => id === this.proven.id);
        return this.acknowledge(this.trusted, this.trusted ? 'trusted' : 'untrusted');
      }
      if (!this.trusted) return this.acknowledge(false, 'untrusted');
      if (command === 'browsers') {
        const entry = this.browsers[fields.index];
        return this.reply({ command: 'browser', index: fields.index, count: this.browsers.length, ...(entry ?? {}) });
      }
      const id = hex(fields.id);
      if (!this.browsers.some(entry => entry.id === id)) return this.acknowledge(false, 'unknown_browser');
      this.browsers = this.browsers.filter(entry => entry.id !== id);
      if (id === this.proven.id) {
        this.proven = null;
        this.trusted = false;
      }
      return this.acknowledge(true, 'forgotten');
    }

    async press() {
      const task = this.pending;
      this.pending = null;
      if (TRUSTED_TASKS.includes(task) && this.proven && !this.trusted) {
        this.browsers = [...this.browsers, this.proven];
        this.trusted = true;
      }
      if (task === 'capture') return this.grantCapture();
      if (task === 'set') {
        if (this.aircraftRefusal(this.staged)) return this.acknowledge(false, 'aircraft_changed');
        this.applySet(this.staged);
        return this.reply({ command: 'acknowledgement', acknowledge: true });
      }
      if (task === 'dfu') {
        this.windowOpen = true;
        return this.acknowledge(true, 'dfu');
      }
      if (task === 'recovery') {
        await this.acknowledge(true, 'recovery');
        return later(() => this.drop(), 50);
      }
      if (task === 'register') return this.register();
      if (task === 'pair') {
        this.acknowledge(true, 'pair');
        return this.pairWith(this.pairing);
      }
    }

    get inUse() {
      return this.order[0];
    }

    set inUse(index) {
      this.order = [index, ...(this.order ?? []).filter(each => each !== index)];
    }

    aircraftInUse() {
      if (!this.aircraft) return {};
      const inUse = this.aircraft[this.inUse];
      const before = this.order.length > 1 ? { aircraft_used_before: this.order[1] } : {};
      return { ...Object.fromEntries(AIRCRAFT_FIELDS.map(key => [key, inUse[key]])), aircraft_count: this.aircraft.length, aircraft_in_use: this.inUse, aircraft_revision: this.revision, ...before };
    }

    useOnGo(index) {
      this.inUse = index;
      this.revision += 1;
      return this.reply({ command: 'status', flight: this.flight, upload: false, charging: false, power_level: 'normal', went_dark_flat: false, aircraft_revision: this.revision });
    }

    listAircraft(index) {
      if (!this.aircraft) return this.acknowledge(false, 'unknown_command');
      const entry = this.aircraft[index];
      const fields = entry ? Object.fromEntries(AIRCRAFT_FIELDS.map(key => [key, entry[key]])) : {};
      return this.reply({ command: 'aircraft', index, aircraft_count: this.aircraft.length, aircraft_revision: this.revision, ...fields });
    }

    aircraftRefusal(fields) {
      const change = fields.add_aircraft ? 'add_aircraft' : LIST_CHANGES.find(key => key in fields && fields[key] !== false);
      if (!this.aircraft) return change ? 'invalid' : null;
      const edits = AIRCRAFT_FIELDS.some(key => key in fields);
      if (!change && !edits) return null;
      if (change && fields.aircraft_revision === undefined) return 'invalid';
      if (fields.aircraft_revision !== undefined && fields.aircraft_revision !== this.revision) return 'aircraft_changed';
      const index = change === 'add_aircraft' ? null : change ? fields[change] : this.inUse;
      if (index !== null && index >= this.aircraft.length) return 'out_of_range';
      if (change === 'delete_aircraft' && this.aircraft.length === 1) return 'out_of_range';
      if (change === 'add_aircraft' && this.aircraft.length >= MOST_AIRCRAFT) return 'aircraft_full';
      const address = fields.aircraft_address;
      if (address && this.aircraft.some((entry, at) => at !== index && entry.aircraft_address === address)) return 'aircraft_taken';
      return null;
    }

    applySet({ wifi_passphrase: passphrase, ...fields }) {
      if (passphrase !== undefined) this.passphrase = passphrase;
      const settings = Object.fromEntries(Object.entries(fields).filter(([key]) => !AIRCRAFT_FIELDS.includes(key) && !LIST_CHANGES.includes(key) && key !== 'aircraft_revision'));
      Object.assign(this.stored, settings);
      const edits = Object.fromEntries(AIRCRAFT_FIELDS.filter(key => key in fields).map(key => [key, fields[key]]));
      if (!this.aircraft) return Object.assign(this.stored, edits);
      if (!LIST_CHANGES.some(key => key in fields) && Object.keys(edits).length === 0) return;
      if (fields.add_aircraft) {
        this.aircraft.push({ ...Object.fromEntries(AIRCRAFT_FIELDS.map(key => [key, DEFAULTS[key]])), ...edits });
        this.order.push(this.aircraft.length - 1);
        if ('use_aircraft' in fields) this.inUse = fields.use_aircraft;
      } else if ('use_aircraft' in fields) this.inUse = fields.use_aircraft;
      else if ('delete_aircraft' in fields) this.deleteAircraft(fields.delete_aircraft);
      else if (Object.keys(edits).length > 0) Object.assign(this.aircraft['edit_aircraft' in fields ? fields.edit_aircraft : this.inUse], edits);
      this.revision += 1;
    }

    deleteAircraft(index) {
      this.aircraft.splice(index, 1);
      this.order = this.order.filter(each => each !== index).map(each => (each > index ? each - 1 : each));
    }

    askToPair(tag) {
      if (this.flight === 'airborne') return this.acknowledge(false, 'in_flight');
      if (this.product === 'go') {
        this.pairing = tag;
        return this.ask('pair', 'confirm_pair');
      }
      if (!this.trusted) return this.acknowledge(false, 'untrusted');
      this.armedFor = tag;
      return this.acknowledge(true, 'pair');
    }

    pairWith(tag) {
      const bravo = fleet.units.find(unit => unit.product === 'bravo' && unit.bluetoothTag === tag && !unit.rebooting);
      if (!bravo) return later(() => this.acknowledge(false, 'not_found'), this.pairDelayMs);
      bravo.requestFrom = this;
      if (bravo.armedFor === this.bluetoothTag) later(() => this.#reach('pairing', () => bravo.pressPairing()), this.pairDelayMs);
    }

    pressPairing() {
      const go = this.requestFrom;
      if (!go) return;
      this.requestFrom = null;
      this.armedFor = null;
      go.pairedTag = this.bluetoothTag;
      go.acknowledge(true, 'paired');
      later(() => {
        const left = fleet.units.filter(unit => unit !== go && unit.product === 'go' && unit.pairedTag === this.bluetoothTag);
        this.pairedTag = go.bluetoothTag;
        later(() => left.forEach(other => (other.pairedTag = null)), this.pairDelayMs);
      }, this.pairDelayMs);
    }

    refuse() {
      if (!this.pending) return;
      this.pending = null;
      this.refused = true;
      this.acknowledge(false, 'cancelled');
    }

    takeOff() {
      this.flight = 'airborne';
      if (this.pending && this.pending !== 'register') {
        this.pending = null;
        this.acknowledge(false, 'in_flight');
      }
      this.status();
    }

    land() {
      this.flight = 'ground';
      this.status();
    }

    async register() {
      const { device_id, unit_public_key, unit_seed, server_key_id, release, version } = this.vectors;
      const key = await crypto.subtle.importKey('pkcs8', bytes(PKCS8_ED25519, unit_seed), { name: 'Ed25519' }, false, ['sign']);
      const named = Uint8Array.of(release ? 1 : 0, PRODUCT_CODES[this.product], VARIANT_CODES[this.variant], this.bluetoothTag >> 8, this.bluetoothTag & 0xff);
      const message = join(label('registration', 2), bytes(device_id, unit_public_key, this.nonce, this.serverNonce, server_key_id),
        named, encoder.encode(version));
      const signature = hex(await crypto.subtle.sign('Ed25519', key, message));
      this.reply({
        command: 'registration', device_id, public_key: unit_public_key, version, server_key_id, release, signature,
        product: this.product, variant: this.variant, bluetooth_tag: this.bluetoothTag,
      });
    }

    async unlock(fields) {
      const serial = new Uint8Array([fields.serial >> 8, fields.serial & 0xff]);
      const message = join(label('unlock'), bytes(this.vectors.device_id, this.vectors.unit_public_key), serial, bytes(this.nonce));
      if (!(await this.verifies(fields.signature, message))) return this.acknowledge(false, 'bad_signature');
      this.address = fields.serial;
      this.name = `${this.product === 'skypost' ? 'skyPost Deck' : 'skyBlip Go'} ${fields.serial.toString(16).toUpperCase().padStart(6, '0')}`;
      return this.acknowledge(true, 'unlock');
    }

    async attest({ server_nonce }) {
      const { device_id, unit_public_key, unit_seed } = this.vectors;
      const key = await crypto.subtle.importKey('pkcs8', bytes(PKCS8_ED25519, unit_seed), { name: 'Ed25519' }, false, ['sign']);
      const release = !this.downgrade;
      const codes = Uint8Array.of(release ? 1 : 0, PRODUCT_CODES[this.product], VARIANT_CODES[this.variant]);
      const message = join(label('attestation'), bytes(device_id, unit_public_key), server_nonce, codes, encoder.encode(this.running));
      const signature = hex(await crypto.subtle.sign('Ed25519', key, message));
      this.reply({ command: 'attestation', product: this.product, variant: this.variant, version: this.running, release, device_id, signature });
    }

    async verifies(signature, message) {
      const key = await crypto.subtle.importKey('raw', bytes(this.vectors.server_public_key), { name: 'Ed25519' }, false, ['verify']);
      return crypto.subtle.verify('Ed25519', key, signature, message);
    }

    onSmp(raw) {
      const joined = new Uint8Array(this.held.length + raw.length);
      joined.set(this.held);
      joined.set(raw, this.held.length);
      this.held = joined;
      if (this.held.length < SMP_HEADER) return;
      const end = SMP_HEADER + ((this.held[2] << 8) | this.held[3]);
      if (this.held.length < end) return;
      const request = this.held.slice(0, end);
      this.held = this.held.slice(end);
      this.answerSmp(request);
    }

    async answerSmp(request) {
      const [, { decode, encode }, { readImage, versionText }] = await modules();
      const group = (request[4] << 8) | request[5];
      const id = request[7];
      const body = decode(request.subarray(SMP_HEADER));
      let answer;
      if (group === 0 && id === 0) answer = { r: body.d };
      else if (group === 0 && id === 6) answer = { buf_size: 2475, buf_count: 4 };
      else if (group === 1 && id === 0) answer = { images: [{ slot: 0, version: this.running.replace('+', '.'), active: true, confirmed: true }] };
      else if (group === 1 && id === 1) answer = this.upload(body, readImage, versionText);
      else answer = { rc: 8 };
      const payload = encode(answer);
      const packet = new Uint8Array(SMP_HEADER + payload.length);
      packet.set(request.subarray(0, SMP_HEADER));
      packet[0] = (request[0] & ~0x07) | ((request[0] & 0x07) + 1);
      packet[2] = payload.length >> 8;
      packet[3] = payload.length & 0xff;
      packet.set(payload, SMP_HEADER);
      const send = () => later(() => {
        if (this.usb) {
          const usb = this.usb;
          for (let at = 0; at < packet.length && this.connected; at += 495) {
            usb.send(0x04, packet.subarray(at, Math.min(at + 495, packet.length)));
          }
        }
        if (this.listeners.smp.length > 0) {
          const fragment = this.mtu - 3;
          for (let at = 0; at < packet.length && this.connected; at += fragment) {
            const value = new DataView(packet.buffer, at, Math.min(fragment, packet.length - at));
            this.listeners.smp.forEach(listener => listener({ target: { value } }));
          }
        }
      });
      if (group === 1 && id === 1 && this.slot && this.reached >= this.slot.length / 4) this.#reach('upload', send);
      else send();
    }

    upload({ off, len, data }, readImage, versionText) {
      if (!this.windowOpen) return { rc: 11 };
      if (off === 0) {
        this.slot = new Uint8Array(len);
        this.reached = 0;
      }
      if (off !== this.reached) return { off: this.reached };
      this.slot.set(data, off);
      this.reached += data.length;
      if (this.reached === this.slot.length) later(() => this.installed(readImage, versionText));
      return { off: this.reached };
    }

    async installed(readImage, versionText) {
      this.windowOpen = false;
      const image = readImage(this.slot);
      if (!image || versionText(image.version) !== this.approved) return this.acknowledge(false, 'not_approved');
      this.landed = image;
      await this.acknowledge(true, 'install');
      later(() => this.reboot(this.approved), 20);
    }

    reboot(version) {
      this.drop();
      this.rebooting = true;
      later(() => this.#reach('reboot', () => {
        this.rebooting = false;
        this.from = this.running;
        this.to = version;
        if (this.failure) return Object.assign(this, this.failure);
        this.running = version;
        this.image = 'probation';
        this.onRebooted?.();
        later(() => this.#reach('probation', () => {
          this.image = 'confirmed';
          if (this.imu !== null && this.landed?.imu.full) this.imu = this.landed.imu.pin.slice(0, 16);
          if (this.connected) this.sendUpdate();
        }), this.probationMs);
      }), this.rebootMs);
    }
  }

  const fleet = {
    units: [],
    pick: null,
    asked: [],
    adapter: true,
    add(options) {
      const unit = new Unit(options);
      this.units.push(unit);
      return unit;
    },
    unit(name) {
      return this.units.find(unit => unit.name === name || unit.name.endsWith(name));
    },
  };

  const matches = (unit, filters) => filters.some(({ name, namePrefix, services }) =>
    (name && unit.name === name) || (namePrefix && unit.name.startsWith(namePrefix)) || Boolean(services));

  const bluetooth = Object.assign(new EventTarget(), {
    getAvailability: async () => fleet.adapter,
    requestDevice: async ({ filters }) => {
      fleet.asked.push(filters);
      const unit = (fleet.pick && fleet.unit(fleet.pick)) || fleet.units.find(each => matches(each, filters));
      fleet.pick = null;
      if (!unit || !matches(unit, filters)) throw Object.assign(new Error('User cancelled the requestDevice() chooser.'), { name: 'NotFoundError' });
      return unit.device;
    },
  });
  fleet.remembersGrants = () => {
    bluetooth.getDevices = async () => [];
  };
  fleet.plugAdapter = present => {
    fleet.adapter = present;
    bluetooth.dispatchEvent(Object.assign(new Event('availabilitychanged'), { value: present }));
  };

  window.fakeFleet = fleet;
  Object.defineProperty(navigator, 'bluetooth', { configurable: true, value: bluetooth });
})();
