import { canonicalSlug } from '#skyblip/names';

const STORAGE_KEY = 'skyblip.forgotten.v1';
const KEPT = 50;

export class ForgottenDevices {
  #storage;
  #memory = [];

  constructor({ storage = null } = {}) {
    this.#storage = storage;
  }

  get all() {
    if (!this.#storage) return this.#memory;
    try {
      const entries = JSON.parse(this.#storage.getItem(STORAGE_KEY) ?? '[]');
      return Array.isArray(entries) ? entries.filter(entry => entry && (entry.deviceId || entry.slug)) : [];
    } catch (error) {
      console.warn('The devices this browser forgot could not be read:', error.message);
      return this.#memory;
    }
  }

  has({ deviceId = null, slug = null }) {
    return this.all.some(entry => sameDevice(entry, deviceId, slug));
  }

  add({ deviceId = null, slug }) {
    this.#keep([...this.all.filter(entry => !sameDevice(entry, deviceId, slug)), { deviceId, slug: canonicalSlug(slug) }]);
  }

  remove({ deviceId = null, slug = null }) {
    const entries = this.all;
    const kept = entries.filter(entry => !sameDevice(entry, deviceId, slug));
    if (kept.length !== entries.length) this.#keep(kept);
  }

  #keep(entries) {
    this.#memory = entries.slice(-KEPT);
    try {
      this.#storage?.setItem(STORAGE_KEY, JSON.stringify(this.#memory));
    } catch (error) {
      console.warn('This browser could not remember which device it forgot:', error.message);
    }
  }
}

function sameDevice(entry, deviceId, slug) {
  if (entry.deviceId && deviceId) return entry.deviceId === deviceId;
  return Boolean(slug) && entry.slug === canonicalSlug(slug);
}
