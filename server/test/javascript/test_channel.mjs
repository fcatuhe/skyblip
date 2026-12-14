import test from 'node:test';
import assert from 'node:assert/strict';
import { bootloaderOf, channelOf, plan, settling, trackOf } from '../../app/javascript/skyblip/channel.js';

const DEVELOPMENT = '212602F2';
const RELEASE = '88A4BEF5';
const PRODUCTION_BOOTLOADER = { key: RELEASE, bootloaderKeys: [RELEASE] };
const DEVELOPMENT_BOOTLOADER = { key: RELEASE, bootloaderKeys: [DEVELOPMENT, RELEASE] };
const DEVELOPMENT_FIRMWARE = { key: DEVELOPMENT, downgrade: true, bootloaderKeys: [DEVELOPMENT, RELEASE] };

const image = (track, build, extra = {}) => ({
  value: `/releases/${track}-${build}`,
  dataset: { track, build, version: build, key: track === 'development' ? DEVELOPMENT : RELEASE, product: 'go', kind: 'base', ...extra },
});
const shelf = [image('beta', '0.8.3+3246'), image('release', '0.8.2+3014'), image('development', '0.8.3+3315'), image('development', '0.8.3+3330', { branch: 'feat-x' })];
const betas = ['0.8.3+3246'];
const unit = (running, img, channel = null) => ({ running, image: img, identity: { product: 'go' }, channel });
const said = (state, record = null, options = shelf) => {
  const { say, offer } = plan({ state, record, options, betas });
  return [say, offer?.dataset.build ?? null];
};

test('Briefing names the track, a beta by its build, and the bootloader by the keys it verifies', () => {
  assert.equal(trackOf(unit('0.8.3+3246', DEVELOPMENT_BOOTLOADER), betas), 'beta');
  assert.equal(trackOf(unit('0.8.2+3014', PRODUCTION_BOOTLOADER), betas), 'release');
  assert.equal(trackOf(unit('0.8.3+3315', DEVELOPMENT_FIRMWARE), betas), 'development');
  assert.equal(bootloaderOf(DEVELOPMENT_BOOTLOADER), 'development');
  assert.equal(bootloaderOf(PRODUCTION_BOOTLOADER), 'production');
  assert.equal(bootloaderOf({ key: RELEASE }), 'production');
});

test('a unit nobody chose for follows the track it runs, and is up to date', () => {
  assert.deepEqual(channelOf(unit('0.8.3+3246', PRODUCTION_BOOTLOADER), null, betas), { channel: 'beta', from: 'track' });
  assert.deepEqual(said(unit('0.8.2+3014', PRODUCTION_BOOTLOADER)), ['current', '0.8.2+3014']);
});

test('choosing beta offers the newest of betas and releases, and a release that overtook the beta is up to date on beta', () => {
  const record = { channel: 'beta', chosenAt: 10, pending: false };

  assert.deepEqual(said(unit('0.8.2+3014', PRODUCTION_BOOTLOADER), record), ['update', '0.8.3+3246']);
  const overtaken = [image('beta', '0.8.3+3246'), image('release', '0.8.3+3400')];
  assert.deepEqual(said(unit('0.8.3+3400', PRODUCTION_BOOTLOADER), record, overtaken), ['current', '0.8.3+3400']);
});

test('development on the production bootloader asks for the cable, not up to date', () => {
  assert.deepEqual(said(unit('0.8.2+3014', PRODUCTION_BOOTLOADER), { channel: 'development', chosenAt: 10 }), ['cable', null]);
});

test('development offers the newest build of main, never a branch build', () => {
  assert.deepEqual(said(unit('0.8.2+3014', DEVELOPMENT_BOOTLOADER), { channel: 'development', chosenAt: 10 }), ['update', '0.8.3+3315']);
});

test('on the development bootloader, a beta goes back to an older release through the newest development build', () => {
  const beta = unit('0.8.3+3246', DEVELOPMENT_BOOTLOADER);
  assert.deepEqual(said(beta, { channel: 'release', chosenAt: 10 }), ['hop', '0.8.3+3315']);
  assert.deepEqual(said(unit('0.8.3+3315', DEVELOPMENT_FIRMWARE), { channel: 'release', chosenAt: 10 }), ['update', '0.8.2+3014']);
});

test('on the production bootloader, a beta newer than every release waits, and is never up to date', () => {
  assert.deepEqual(said(unit('0.8.3+3246', PRODUCTION_BOOTLOADER), { channel: 'release', chosenAt: 10 }), ['wait', null]);
});

test('a release without its build in the title compares by version alone', () => {
  const titled = [image('release', '', { version: '0.8.2' })];

  assert.deepEqual(said(unit('0.8.2+3014', PRODUCTION_BOOTLOADER), null, titled), ['current', '']);
  assert.deepEqual(said(unit('0.8.1+2708', PRODUCTION_BOOTLOADER), null, titled), ['update', '']);
});

test('firmware without the key keeps the choice in the browser', () => {
  const old = unit('0.8.2+3014', PRODUCTION_BOOTLOADER);
  const record = { channel: 'beta', chosenAt: 10, pending: true };

  assert.deepEqual(channelOf(old, record, betas), { channel: 'beta', from: 'browser' });
  assert.equal(settling(old, record), null);
  assert.deepEqual(said(old, record), ['update', '0.8.3+3246']);
});

test('a pending choice is written to firmware with the key, then counts as sent', () => {
  const record = { channel: 'beta', chosenAt: 10, pending: true };

  assert.deepEqual(settling(unit('0.8.3+3246', PRODUCTION_BOOTLOADER, { held: null, at: 0 }), record), { write: { channel: 'beta', at: 10 } });
  assert.deepEqual(settling(unit('0.8.3+3246', PRODUCTION_BOOTLOADER, { held: 'beta', at: 10 }), record), { sent: true });
});

test('a pending choice older than the unit\'s gives way to it', () => {
  const state = unit('0.8.3+3315', DEVELOPMENT_FIRMWARE, { held: 'development', at: 20 });
  const record = { channel: 'beta', chosenAt: 10, pending: true };

  assert.deepEqual(channelOf(state, record, betas), { channel: 'development', from: 'unit' });
  assert.deepEqual(settling(state, record), { adopt: { channel: 'development', at: 20 } });
});

test('nothing is offered until the browser has settled the channel with the unit', () => {
  const state = unit('0.8.3+3315', DEVELOPMENT_FIRMWARE, { held: 'release', at: 20 });
  const stale = { channel: 'beta', chosenAt: 10, pending: false };

  assert.deepEqual(said(state, stale), [null, null]);
  assert.deepEqual(said(state, { channel: 'release', chosenAt: 20, pending: false }), ['update', '0.8.2+3014']);
});
