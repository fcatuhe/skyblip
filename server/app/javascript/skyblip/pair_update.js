const BUSY = new Set(['asking', 'confirming', 'uploading', 'installing', 'rebooting', 'recovering']);

function awaitingPress(unit) {
  const state = unit?.state;
  if (!state) return false;
  if (state.phase === 'confirming') return true;
  return state.phase === 'asking' && state.task === 'dfu' && state.trust !== 'trusted';
}

function evaluate(unit, { shelfSettled, taken, planFor }) {
  const state = unit.state;
  if (!unit.linked) return state && BUSY.has(state.phase) ? 'started' : 'wait';
  if (BUSY.has(state.phase)) return 'started';
  if (state.phase !== 'ready') return 'wait';
  if (state.status?.flight === 'airborne' || state.refusedOnDevice) return 'stopped';
  if (state.image?.state === 'probation' || state.image?.imu === 'writing') return 'wait';
  if (!shelfSettled || taken(unit)) return 'wait';
  if (state.notice?.key === 'needs_full') return 'wait';
  if (state.notice && !state.notice.during) return 'stopped';
  if (state.image && !state.image.swapPowered) return 'stopped';
  if (state.identityRefused && !state.file) return 'stopped';

  const planned = planFor(unit);
  if (['cable', 'wait', 'none'].includes(planned?.say)) return 'stopped';
  if (!state.file) return planned?.say === 'current' && !state.motionSensorWithoutFirmware ? 'current' : 'wait';
  const restoresMotionSensor = state.motionSensorWithoutFirmware && Boolean(state.file.full) && state.file.version === state.running;
  if (state.motionSensorWithoutFirmware && !state.file.full) return 'wait';
  if (state.upgrade === false && !restoresMotionSensor) return 'current';
  if (state.upgrade !== true && !restoresMotionSensor) return 'wait';
  return 'install';
}

export class PairUpdate {
  #states = new Map();

  arm(slugs) {
    for (const slug of slugs) {
      if (slug) this.#states.set(slug, 'armed');
    }
  }

  disarm(slug) {
    this.#states.delete(slug);
  }

  clear() {
    this.#states.clear();
  }

  isArmed(slug) {
    return this.#states.get(slug) === 'armed';
  }

  stateOf(slug) {
    return this.#states.get(slug) ?? null;
  }

  readyToInstall(units, { shelfSettled, taken = () => false, planFor = () => null }) {
    const start = [];
    let promptTaken = units.some(awaitingPress);

    for (const unit of units) {
      if (!unit || this.#states.get(unit.slug) !== 'armed') continue;
      const decision = evaluate(unit, { shelfSettled, taken, planFor });
      if (decision === 'wait') continue;
      if (decision !== 'install') {
        this.#states.set(unit.slug, decision);
        continue;
      }
      const needsPress = unit.state.trust !== 'trusted';
      if (needsPress && promptTaken) continue;
      if (needsPress) promptTaken = true;
      this.#states.set(unit.slug, 'started');
      start.push(unit);
    }
    return start;
  }
}

export function canReachPair(units, { bluetooth, usb }) {
  return units.every(unit => unit?.linked || bluetooth || (usb && !unit?.usbKnownMissing));
}

export function connectPair(fleet, slugs) {
  const unique = [...new Set(slugs.filter(Boolean))];
  const needsPicker = [];
  const hasHandle = [];
  for (const slug of unique) {
    const unit = fleet.unit(slug);
    if (unit?.linked || unit?.busy) continue;
    if (unit?.handle) hasHandle.push(slug);
    else needsPicker.push(slug);
  }
  const work = [];
  const picked = needsPicker[0] ?? null;
  if (picked) work.push(fleet.connect(picked));
  for (const slug of hasHandle) work.push(fleet.connect(slug));
  return { picked, remaining: needsPicker.slice(1), work: Promise.allSettled(work) };
}

let shared = null;

export function sharedPairUpdate() {
  shared ??= new PairUpdate();
  return shared;
}
