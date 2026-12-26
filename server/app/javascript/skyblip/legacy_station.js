import { Fleet, joinFleet as joinSharedFleet } from '#skyblip/fleet';
import { isSkypostName, slugOf, stationSlugOfName } from '#skyblip/names';
import { stationPathOf } from '#skyblip/skypost';

function redirectTo({ handle, slug, name }) {
  return {
    product: 'skypost', name, slug, skypostSlug: slug, skypostPath: stationPathOf({ slug }), handle,
    linked: false, remembered: false, state: null,
    disconnect() {
      return Promise.resolve();
    },
  };
}

export class LegacyStationFleet extends Fleet {
  get remembered() {
    return super.remembered.filter(unit => unit.product !== 'skypost');
  }

  async connectNew(options = {}) {
    const device = await this.chooseBluetooth(options);
    if (!device) return null;
    if (isSkypostName(device.name)) return redirectTo({ handle: device, slug: stationSlugOfName(device.name), name: device.name });
    return this.#standAside(await this.connectDevice(device));
  }

  async connectNewUsb(options = {}) {
    const found = await this.#standAside(await super.connectNewUsb(options));
    return options.automatic && found?.skypostPath ? null : found;
  }

  async restore() {
    await super.restore();
    await Promise.all(this.units.filter(unit => unit.product === 'skypost' && unit.linked).map(unit => this.#standAside(unit)));
  }

  async #standAside(unit) {
    if (unit?.product !== 'skypost' || !(unit.linked || slugOf(unit.name))) return unit;
    const { handle, name } = unit;
    const slug = stationSlugOfName(name);
    await this.release(unit);
    return redirectTo({ handle, slug, name: slug ? name : 'skyPost' });
  }
}

export function joinFleet(listener) {
  return joinSharedFleet(listener, { build: options => new LegacyStationFleet(options) });
}
