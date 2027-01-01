import test from 'node:test';
import assert from 'node:assert/strict';
import { changesSince } from '../../app/javascript/controllers/briefing/changelog.js';

const section = (version, track = 'release', build = '', group = '') => ({ dataset: { version, track, build, ...(group ? { group } : {}) } });

test('the changes are those of every release past the running version, up to the offered one', () => {
  const sections = [section('0.4.0'), section('0.3.0'), section('0.2.0'), section('0.1.0')];

  const shown = changesSince(sections, { track: 'release', running: '0.1.0+1700', offered: '0.3.0+1900' });

  assert.deepEqual(shown.map(({ dataset }) => dataset.version), ['0.3.0', '0.2.0']);
});

test('the release the unit already runs is not among the changes', () => {
  const shown = changesSince([section('0.2.0')], { track: 'release', running: '0.2.0+1800', offered: '0.2.0+1800' });

  assert.deepEqual(shown, []);
});

test('only the releases of the offered image\'s track count, and an unknown version shows nothing', () => {
  const sections = [section('0.1.0+1693', 'development'), section('0.1.0+1690', 'release')];

  assert.deepEqual(changesSince(sections, { track: 'development', running: '0.1.0+1677', offered: '0.1.0+1693' }), [sections[0]]);
  assert.deepEqual(changesSince(sections, { track: 'development', running: null, offered: '0.1.0+1693' }), []);
});

test('a development build offered a release lists the release\'s news, and none of the builds of main', () => {
  const sections = [section('0.8.0'), section('0.1.0+2403', 'development'), section('0.1.0+2399', 'development')];

  const shown = changesSince(sections, { track: 'release', running: '0.1.0+2328', offered: '0.8.0+2405' });

  assert.deepEqual(shown.map(({ dataset }) => dataset.version), ['0.8.0']);
});

test('a beta offered lists the news of the betas and the releases since the running build, by their builds', () => {
  const sections = [section('0.8.3-beta.1', 'beta', '0.8.3+3246'), section('0.8.2', 'release', '0.8.2+3014'), section('0.8.1', 'release', '0.8.1+2708')];

  const shown = changesSince(sections, { track: 'beta', running: '0.8.1+2708', offered: '0.8.3+3246' });

  assert.deepEqual(shown.map(({ dataset }) => dataset.version), ['0.8.3-beta.1', '0.8.2']);
});

test('each product sees only its group\'s release notes, while development notes stay shared', () => {
  const sections = [
    section('0.8.6', 'release', '0.8.6+4320', 'skyblip'),
    section('0.8.6', 'release', '0.8.6+4320', 'skypost'),
    section('0.8.5', 'release', '0.8.5+3795', 'skyblip'),
    section('0.8.5+4315', 'development')
  ];

  const forGo = changesSince(sections, { track: 'release', running: '0.8.4+3552', offered: '0.8.6+4320', product: 'go' });
  const forBravo = changesSince(sections, { track: 'release', running: '0.8.4+3552', offered: '0.8.6+4320', product: 'bravo' });
  const forSkypost = changesSince(sections, { track: 'release', running: '0.8.4+3552', offered: '0.8.6+4320', product: 'skypost' });
  const devForSkypost = changesSince(sections, { track: 'development', running: '0.8.5+4200', offered: '0.8.5+4315', product: 'skypost' });

  assert.deepEqual(forGo.map(({ dataset }) => [dataset.version, dataset.group]), [['0.8.6', 'skyblip'], ['0.8.5', 'skyblip']]);
  assert.deepEqual(forBravo.map(({ dataset }) => [dataset.version, dataset.group]), [['0.8.6', 'skyblip'], ['0.8.5', 'skyblip']]);
  assert.deepEqual(forSkypost.map(({ dataset }) => [dataset.version, dataset.group]), [['0.8.6', 'skypost']]);
  assert.deepEqual(devForSkypost.map(({ dataset }) => dataset.version), ['0.8.5+4315']);
});
