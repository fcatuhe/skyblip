import { compareVersions, parseVersion } from '#skyblip/image';

export const DEVELOPMENT_KEY = '212602F2';

const TRACKS = { release: ['release'], beta: ['beta', 'release'], development: ['development'] };

export function tracksOf(channel) {
  return TRACKS[channel] ?? [];
}

export function bootloaderOf(image) {
  if (!image?.key) return null;
  const trusted = image.bootloaderKeys ?? [image.key];
  return trusted.includes(DEVELOPMENT_KEY) ? 'development' : 'production';
}

export function trackOf(state, betas = []) {
  const image = state?.image;
  if (!image?.key) return null;
  if (image.downgrade || image.key === DEVELOPMENT_KEY) return 'development';
  return betas.includes(state.running) ? 'beta' : 'release';
}

export function holds(state) {
  return Boolean(state?.channel);
}

function unsent(state, record) {
  return Boolean(record?.pending) && !(holds(state) && state.channel.at > (record.chosenAt ?? 0));
}

export function channelOf(state, record, betas = []) {
  if (hasFixedChannel(state)) return trackChannel(state, betas);
  if (unsent(state, record)) return { channel: record.channel, from: 'browser' };
  if (holds(state) && state.channel.held) return { channel: state.channel.held, from: 'unit' };
  if (record?.channel) return { channel: record.channel, from: 'browser' };
  return trackChannel(state, betas);
}

export function hasFixedChannel(state) {
  return state?.identity?.product === 'skypost';
}

function trackChannel(state, betas) {
  const track = trackOf(state, betas) ?? (hasFixedChannel(state) && typeof state?.identity?.release === 'boolean' ? (state.identity.release ? 'release' : 'development') : null);
  return track ? { channel: track, from: 'track' } : null;
}

export function settling(state, record) {
  if (!holds(state)) return null;
  const { held, at } = state.channel;
  if (record?.pending) {
    if (held === record.channel && at === record.chosenAt) return { sent: true };
    return unsent(state, record) ? { write: { channel: record.channel, at: record.chosenAt } } : { adopt: { channel: held, at } };
  }
  if (held && (record?.channel !== held || record?.chosenAt !== at)) return { adopt: { channel: held, at } };
  return null;
}

export function plan({ state, record, options = [], betas = [] }) {
  const track = trackOf(state, betas);
  const chosen = channelOf(state, record, betas);
  const bootloader = bootloaderOf(state?.image);
  const base = { track, bootloader, channel: chosen?.channel ?? null, from: chosen?.from ?? null, say: null, offer: null, target: null };
  if (!track || !chosen || !state.running || settling(state, record)) return base;
  const running = parseVersion(state.running);
  if (!running) return base;
  const product = state.identity?.product;
  const images = options.filter(option => option.value && option.dataset.kind === 'base' && option.dataset.product === product && !option.dataset.branch);
  const target = newest(images.filter(option => tracksOf(chosen.channel).includes(option.dataset.track)));
  if (!target) return { ...base, say: 'none' };
  const trusted = option => (state.image.bootloaderKeys ?? [state.image.key]).includes(option.dataset.key);
  const accepts = option => trusted(option) && (state.image.downgrade || against(option, running) >= 0);
  const said = { ...base, target };
  if (tracksOf(chosen.channel).includes(track) && against(target, running) <= 0) return { ...said, say: 'current', offer: trusted(target) ? target : null };
  if (!trusted(target)) return { ...said, say: 'cable' };
  if (accepts(target)) return { ...said, say: 'update', offer: target };
  const hop = bootloader === 'development' ? newest(images.filter(option => option.dataset.track === 'development' && accepts(option))) : null;
  if (hop) return { ...said, say: 'hop', offer: hop };
  return { ...said, say: 'wait' };
}

function versionOf(option) {
  return parseVersion(option.dataset.build || option.dataset.version);
}

function against(option, running) {
  const version = versionOf(option);
  if (!version) return -1;
  return compareVersions(version, option.dataset.build ? running : { ...running, build: 0 });
}

function newest(options) {
  return options.filter(versionOf).reduce((best, option) => (!best || compareVersions(versionOf(option), versionOf(best)) > 0 ? option : best), null);
}
