const STORAGE_KEY = 'skyblip.reconnect_tip.dismissed.v1';

export class ReconnectTip {
  #readiness;
  #storage;
  #dismissed;

  constructor({ readiness, storage = null }) {
    this.#readiness = readiness;
    this.#storage = storage;
    this.#dismissed = this.#recall();
  }

  get useful() {
    return this.#readiness.ready && this.#readiness.checks.remember === 'missing';
  }

  get dismissed() {
    return this.#dismissed;
  }

  dismiss() {
    this.#dismissed = true;
    try {
      this.#storage?.setItem(STORAGE_KEY, 'yes');
    } catch (error) {
      console.warn('This browser could not remember the dismissed tip:', error.message);
    }
  }

  #recall() {
    try {
      return this.#storage?.getItem(STORAGE_KEY) === 'yes';
    } catch (error) {
      console.warn('The dismissed tip could not be read:', error.message);
      return false;
    }
  }
}
