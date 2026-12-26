const CHANNEL_NAME = 'skyblip.briefing.tabs.v1';
const ACTIVE_PREFIX = 'skyblip.briefing.active:';
const USB_PREFIX = 'skyblip.briefing.usb:';
const FLASH_PREFIX = 'skyblip.briefing.flash:';
const OWNER_LOCK = 'skyblip.briefing.owner';
const RELEASE_TIMEOUT_MS = 350;
const HANDOVER_WITHIN_MS = 150;

function randomId() {
  if (typeof globalThis.crypto?.randomUUID === 'function') return globalThis.crypto.randomUUID();
  return `tab-${Math.random().toString(36).slice(2)}-${Date.now().toString(36)}`;
}

export class TabLease {
  #id;
  #locks;
  #channel = null;
  #isBusy;
  #isActive;
  #onRelease;
  #timeoutMs;
  #activeLock = null;
  #usbLock = null;
  #flashLock = null;
  #ownerLock = null;
  #acquiring = null;
  #reserved = false;
  #pending = new Map();
  #seq = 0;
  #closed = false;

  constructor({
    id = randomId(),
    Channel = globalThis.BroadcastChannel ?? null,
    locks = globalThis.navigator?.locks ?? null,
    isActive = () => false,
    isBusy = () => false,
    onRelease = async () => {},
    timeoutMs = RELEASE_TIMEOUT_MS,
  } = {}) {
    this.#id = id;
    this.#locks = locks;
    this.#isActive = isActive;
    this.#isBusy = isBusy;
    this.#onRelease = onRelease;
    this.#timeoutMs = timeoutMs;
    if (typeof Channel === 'function') {
      try {
        this.#channel = new Channel(CHANNEL_NAME);
        this.#channel.addEventListener('message', event => this.#receive(event.data));
      } catch {
        this.#channel = null;
      }
    }
  }

  get id() {
    return this.#id;
  }

  sync({ active = false, usb = false, flash = false } = {}) {
    if (this.#closed) return;
    if (flash) this.#holdLock('flash', `${FLASH_PREFIX}${this.#id}`);
    else this.#dropLock('flash');
    if (active || flash) this.#holdLock('active', `${ACTIVE_PREFIX}${this.#id}`);
    else this.#dropLock('active');
    if (usb || flash) this.#holdLock('usb', `${USB_PREFIX}${this.#id}`);
    else this.#dropLock('usb');
    if (!active && !flash && !this.#reserved) this.#disown();
  }

  get owns() {
    return this.#ownerLock !== null;
  }

  unreserve() {
    this.#reserved = false;
  }

  async claimQuietly() {
    if (this.#closed || !this.#locks) return false;
    if (await this.otherTabActive()) return false;
    return this.#own();
  }

  async #own() {
    if (!this.#locks) return true;
    if (!this.#ownerLock) {
      this.#acquiring ??= this.#acquire().finally(() => (this.#acquiring = null));
      if (!(await this.#acquiring)) return false;
    }
    this.#reserved = true;
    return true;
  }

  #acquire() {
    return new Promise(resolve => {
      const attempt = this.#locks.request(OWNER_LOCK, { ifAvailable: true }, lock => {
        if (!lock || this.#closed) return resolve(false);
        return new Promise(release => {
          this.#ownerLock = { release };
          resolve(true);
        });
      });
      attempt.catch(() => resolve(false));
    });
  }

  #disown() {
    const owner = this.#ownerLock;
    this.#ownerLock = null;
    owner?.release();
  }

  async #ownWithin(ms) {
    const deadline = performance.now() + ms;
    for (;;) {
      if (await this.#own()) return true;
      if (performance.now() >= deadline) return false;
      await new Promise(resolve => setTimeout(resolve, 15));
    }
  }

  async otherTabFlashing() {
    return this.#hasForeignLock(FLASH_PREFIX);
  }

  async otherTabActive() {
    return (await this.#hasForeignLock(ACTIVE_PREFIX)) || (await this.#hasForeignLock(FLASH_PREFIX));
  }

  async otherTabHoldsUsb() {
    return (await this.#hasForeignLock(USB_PREFIX)) || (await this.#hasForeignLock(FLASH_PREFIX));
  }

  async claimForConnect({ transport = null } = {}) {
    if (this.#closed) return { status: 'clear' };
    const claim = await this.#negotiate(transport);
    if (!['clear', 'released'].includes(claim.status)) return claim;
    return (await this.#ownWithin(HANDOVER_WITHIN_MS)) ? claim : { status: 'busy' };
  }

  async #negotiate(transport) {
    if (await this.otherTabFlashing()) return { status: 'busy' };
    const foreignActive = await this.otherTabActive();
    const foreignUsb = transport === 'usb' ? await this.otherTabHoldsUsb() : false;
    if (this.#locks && !foreignActive && !foreignUsb) return { status: 'clear' };
    if (!this.#channel) {
      if (foreignUsb) return { status: 'usb_held' };
      return { status: foreignActive ? 'busy' : 'clear' };
    }
    const requestId = `${this.#id}:${++this.#seq}`;
    const result = await new Promise(resolve => {
      const state = { resolved: false, released: false, timer: null };
      const finish = status => {
        if (state.resolved) return;
        state.resolved = true;
        clearTimeout(state.timer);
        this.#pending.delete(requestId);
        resolve(status);
      };
      state.finish = finish;
      state.timer = setTimeout(() => finish(state.released ? 'released' : 'timeout'), this.#timeoutMs);
      this.#pending.set(requestId, state);
      try {
        this.#channel.postMessage({ type: 'release_request', from: this.#id, requestId, transport });
      } catch {
        finish('timeout');
      }
    });
    if (result === 'busy' || (await this.otherTabFlashing())) return { status: 'busy' };
    if (result === 'released') {
      await this.#waitForForeignClear(transport === 'usb' ? USB_PREFIX : ACTIVE_PREFIX);
      if (await this.otherTabFlashing()) return { status: 'busy' };
      if (transport === 'usb' && await this.otherTabHoldsUsb()) return { status: 'usb_held' };
      if (await this.otherTabActive()) return { status: 'busy' };
      return { status: 'released' };
    }
    if (transport === 'usb' && await this.otherTabHoldsUsb()) return { status: 'usb_held' };
    if (await this.otherTabActive()) return { status: 'busy' };
    return { status: 'clear' };
  }

  close() {
    if (this.#closed) return;
    this.#closed = true;
    this.#dropLock('flash');
    this.#dropLock('active');
    this.#dropLock('usb');
    this.#disown();
    for (const state of this.#pending.values()) state.finish('timeout');
    this.#pending.clear();
    try {
      this.#channel?.close?.();
    } catch {}
    this.#channel = null;
  }

  #holdLock(slot, name) {
    if (!this.#locks) return;
    const current = slot === 'active' ? this.#activeLock : slot === 'usb' ? this.#usbLock : this.#flashLock;
    if (current) return;
    let release;
    const held = new Promise(resolve => (release = resolve));
    const entry = { release };
    if (slot === 'active') this.#activeLock = entry;
    else if (slot === 'usb') this.#usbLock = entry;
    else this.#flashLock = entry;
    this.#locks.request(name, () => held).catch(() => {});
  }

  #dropLock(slot) {
    const entry = slot === 'active' ? this.#activeLock : slot === 'usb' ? this.#usbLock : this.#flashLock;
    if (!entry) return;
    if (slot === 'active') this.#activeLock = null;
    else if (slot === 'usb') this.#usbLock = null;
    else this.#flashLock = null;
    entry.release();
  }

  async #hasForeignLock(prefix) {
    if (!this.#locks?.query) return false;
    try {
      const { held = [] } = await this.#locks.query();
      const mine = `${prefix}${this.#id}`;
      return held.some(lock => lock.name?.startsWith(prefix) && lock.name !== mine);
    } catch {
      return false;
    }
  }

  async #waitForForeignClear(prefix) {
    if (!this.#locks?.query) return;
    const deadline = performance.now() + HANDOVER_WITHIN_MS;
    while (performance.now() < deadline) {
      if (!(await this.#hasForeignLock(prefix))) return;
      await new Promise(resolve => setTimeout(resolve, 15));
    }
  }

  async #receive(message) {
    if (this.#closed || !message || message.from === this.#id) return;
    if (message.type === 'release_request') {
      if (this.#flashLock) {
        this.#reply(message, 'busy');
        return;
      }
      if (!this.#isActive()) return;
      if (this.#isBusy()) {
        this.#reply(message, 'busy');
        return;
      }
      try {
        await this.#onRelease();
      } catch {}
      this.#dropLock('active');
      this.#dropLock('usb');
      this.#reserved = false;
      this.#disown();
      this.#reply(message, 'released');
    } else if (message.type === 'release_reply' && message.to === this.#id) {
      const state = this.#pending.get(message.requestId);
      if (!state) return;
      if (message.status === 'busy') {
        state.finish('busy');
      } else if (message.status === 'released') {
        state.released = true;
        if (!(await this.otherTabActive())) state.finish('released');
      }
    }
  }

  #reply(request, status) {
    try {
      this.#channel?.postMessage({ type: 'release_reply', from: this.#id, to: request.from, requestId: request.requestId, status });
    } catch {}
  }
}
