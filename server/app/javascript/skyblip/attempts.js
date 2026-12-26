import { compareVersions, parseVersion, versionText } from '#skyblip/image';
import { installCause } from '#skyblip/install_report';
import { canonicalSlug } from '#skyblip/names';

const STORAGE_KEY = 'skyblip.attempts.v1';
const KEPT = 20;
const DEVICE_ID = /^[0-9a-f]{16}$/;
const FAILED_IMAGES = new Set(['reverted', 'refused']);
const SELF_UPDATING = new Set(['waiting', 'downloading', 'verifying', 'rebooting']);
const FINAL = new Set(['installed', 'superseded', 'rolled_back', 'not_installed']);

export const ATTEMPT_KINDS = Object.freeze(['update', 'factory', 'activation']);
export const ATTEMPT_STAGES = Object.freeze(['asked', 'confirming', 'writing', 'restarting', 'proving', 'interrupted']);

const MISSING_PROOF = {
  skypost: { none: 'start', booted: 'start', started: 'gnss', gnss_heard: 'network', confirm_failed: 'confirm' },
  go: { none: 'start', booted: 'start', started: 'gnss', gnss_heard: 'hub', hub_bootable: 'settling', confirm_failed: 'confirm' },
  bravo: { none: 'start', booted: 'start', started: 'gnss', gnss_heard: 'settling', confirm_failed: 'confirm' },
};

export function sanitizedAttempt(attempt) {
  if (!attempt || !ATTEMPT_KINDS.includes(attempt.kind) || !ATTEMPT_STAGES.includes(attempt.stage)) return null;
  const deviceId = String(attempt.deviceId ?? '').toLowerCase();
  const version = parseVersion(attempt.expectedVersion ?? '');
  return {
    deviceId: DEVICE_ID.test(deviceId) ? deviceId : null,
    slug: typeof attempt.slug === 'string' ? canonicalSlug(attempt.slug) : null,
    kind: attempt.kind,
    expectedVersion: version ? versionText(version) : null,
    stage: attempt.stage,
    startedAt: Number.isFinite(attempt.startedAt) ? attempt.startedAt : null,
  };
}

export function missingProofOf(product, report) {
  return MISSING_PROOF[product]?.[report?.proof] ?? null;
}

function sameVersion(a, b) {
  const [left, right] = [parseVersion(a ?? ''), parseVersion(b ?? '')];
  return Boolean(left && right) && compareVersions(left, right) === 0;
}

function newerThan(a, b) {
  const [left, right] = [parseVersion(a ?? ''), parseVersion(b ?? '')];
  return Boolean(left && right) && compareVersions(left, right) > 0;
}

export function updateOutcomeOf(attempt, state) {
  const { identity, image, running, installReport: report, stationStatus } = state ?? {};
  if (!identity || !image || !running) return null;
  if (attempt?.deviceId && attempt.deviceId !== identity.deviceId) return null;
  const by = attempt ? 'you' : 'device';
  const facts = { by, running, expected: attempt?.expectedVersion ?? null };
  const missing = missingProofOf(identity.product, report);
  if (image.state === 'probation') return { ...facts, by: attempt && !sameVersion(running, attempt.expectedVersion) ? 'device' : by, key: 'proving', missing };
  if (FAILED_IMAGES.has(image.state)) {
    const ours = attempt && (!image.to || sameVersion(image.to, attempt.expectedVersion));
    return { ...facts, by: ours ? 'you' : 'device', key: 'rolled_back', tried: image.to ?? attempt?.expectedVersion ?? null, cause: installCause({ image, report, running, attempted: null }), missing };
  }
  if (attempt && sameVersion(running, attempt.expectedVersion)) return { ...facts, key: 'installed' };
  if (SELF_UPDATING.has(stationStatus?.updateStage)) return { ...facts, by: 'device', key: 'updating', stage: stationStatus.updateStage };
  if (!attempt) return null;
  if (newerThan(running, attempt.expectedVersion)) return { ...facts, by: 'device', key: 'superseded' };
  return { ...facts, key: 'not_installed', cause: installCause({ image, report, running, attempted: attempt.expectedVersion }) };
}

export function isFinalOutcome(outcome) {
  return FINAL.has(outcome?.key);
}

export class Attempts {
  #storage;
  #now;
  #kept;

  constructor({ storage = null, now = () => Date.now() } = {}) {
    this.#storage = storage;
    this.#now = now;
    this.#kept = this.#recall();
  }

  get all() {
    return [...this.#kept];
  }

  of({ deviceId = null, slug = null } = {}) {
    const named = slug === null ? null : canonicalSlug(slug);
    return this.#kept.find(attempt => (deviceId && attempt.deviceId ? attempt.deviceId === deviceId : named !== null && attempt.slug === named)) ?? null;
  }

  begin(fields) {
    const attempt = sanitizedAttempt({ startedAt: this.#now(), stage: 'asked', ...fields });
    if (!attempt) return null;
    const before = this.of(attempt);
    this.#keep([...this.#kept.filter(each => each !== before), attempt]);
    return attempt;
  }

  advance(attempt, patch) {
    if (!this.#kept.includes(attempt)) return null;
    const next = sanitizedAttempt({ ...attempt, ...patch });
    if (!next || JSON.stringify(next) === JSON.stringify(attempt)) return attempt;
    this.#keep(this.#kept.map(each => (each === attempt ? next : each)));
    return next;
  }

  clear(attempt) {
    if (attempt && this.#kept.includes(attempt)) this.#keep(this.#kept.filter(each => each !== attempt));
  }

  #keep(attempts) {
    this.#kept = attempts.slice(-KEPT);
    try {
      this.#storage?.setItem(STORAGE_KEY, JSON.stringify(this.#kept));
    } catch (error) {
      console.warn('This browser could not remember an unfinished install:', error.message);
    }
  }

  #recall() {
    try {
      const attempts = JSON.parse(this.#storage?.getItem(STORAGE_KEY) ?? '[]');
      return Array.isArray(attempts) ? attempts.map(sanitizedAttempt).filter(Boolean) : [];
    } catch (error) {
      console.warn('The unfinished installs this browser remembered could not be read:', error.message);
      return [];
    }
  }
}
