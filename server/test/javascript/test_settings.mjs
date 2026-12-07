import test from 'node:test';
import assert from 'node:assert/strict';

import { changedSettings, goAlarmOf, heardSettings, noTxMark, settingsFrame, settingsOf, soundsOf, statusOf } from '#skyblip/settings';

const GO = { aircraft_type: 1, callsign: 'F-JXYZ', aircraft_address: '', units: 'nautical' };
const BRAVO = { alarm_enabled: true, alarm_volume: 'loud', aircraft_address: '' };

test('status reads the transponder Bravo hears in the shape the form shows', () => {
  const status = statusOf({ command: 'status', flight: 'ground', own_transponder: 0x3a4b5c, own_transponder_callsign: 'F-JABC', own_transponder_category: 4 });
  assert.deepEqual(status.ownTransponder, { aircraft_address: '3A4B5C', callsign: 'F-JABC', aircraft_type: 4 });
  assert.deepEqual(statusOf({ command: 'status', own_transponder: 0x3a4b5c }).ownTransponder, { aircraft_address: '3A4B5C', callsign: '', aircraft_type: 0 });
  assert.equal(statusOf({ command: 'status', flight: 'airborne' }).ownTransponder, null);
});

test('status says whether a Go holds a Bravo, and what it makes of it', () => {
  assert.equal(statusOf({ command: 'status', flight: 'ground', bravo: 'live' }).bravo, 'live');
  assert.equal(statusOf({ command: 'status', flight: 'ground' }).bravo, null);
});

test('status names the way a screen test drives the glass, and nothing when none runs', () => {
  assert.equal(statusOf({ command: 'status', flight: 'ground', screen_test: 'held' }).screenTest, 'held');
  assert.equal(statusOf({ command: 'status', flight: 'ground' }).screenTest, null);
});

test('status says whether the screen test draws the reference square, and no firmware that leaves it out says so', () => {
  assert.equal(statusOf({ command: 'status', flight: 'ground', screen_test: 'held', screen_reference: true }).screenReference, true);
  assert.equal(statusOf({ command: 'status', flight: 'ground', screen_test: 'held' }).screenReference, false);
});

test('status says how many drives the screen test runs, and nothing on firmware that does not count them', () => {
  assert.equal(statusOf({ command: 'status', flight: 'ground', screen_test: 'held', screen_drives: 7 }).screenDrives, 7);
  assert.equal(statusOf({ command: 'status', flight: 'ground', screen_test: 'held' }).screenDrives, null);
});

test('status names why a Go does not transmit in the words its glass draws', () => {
  assert.equal(statusOf({ command: 'status', flight: 'airborne', no_tx: 'pps' }).noTx, 'pps');
  assert.equal(noTxMark(statusOf({ command: 'status', no_tx: 'pps' })), 'NO TX PPS');
  assert.equal(noTxMark(statusOf({ command: 'status', no_tx: 'radio' })), 'NO TX RADIO');
  assert.equal(noTxMark(statusOf({ command: 'status', no_tx: 'address' })), 'NO TX ADDRESS');
  assert.equal(noTxMark(statusOf({ command: 'status', flight: 'airborne' })), null);
});

test('a Go takes the address, the callsign and the type, as its AIRCRAFT menu does', () => {
  const heard = { aircraft_address: '3A4B5C', callsign: 'F-JABC', aircraft_type: 4 };
  assert.deepEqual(heardSettings(heard, GO), { aircraft_address: '3A4B5C', callsign: 'F-JABC', aircraft_type: 4 });
});

test('a transponder with no identification clears the callsign, unless its address is already set', () => {
  const heard = { aircraft_address: '3A4B5C', callsign: '', aircraft_type: 0 };
  assert.deepEqual(heardSettings(heard, GO), { aircraft_address: '3A4B5C', callsign: '' });
  assert.deepEqual(heardSettings(heard, { ...GO, aircraft_address: '3A4B5C' }), { aircraft_address: '3A4B5C' });
});

test('a Bravo takes the address alone, since it stores no callsign and no type', () => {
  const heard = { aircraft_address: '3A4B5C', callsign: 'F-JABC', aircraft_type: 4 };
  assert.deepEqual(heardSettings(heard, BRAVO), { aircraft_address: '3A4B5C' });
});

test('a paired Bravo shows its Go\'s alarm and holds no alarm of its own to send', () => {
  const paired = { command: 'config', aircraft_address: 0, alarm: 'soft', alarm_from_go: true };
  assert.deepEqual(settingsOf(paired), { aircraft_address: '' });
  assert.equal(goAlarmOf(paired), 'soft');

  const alone = { command: 'config', aircraft_address: 0, alarm: 'visual', alarm_from_go: false };
  assert.deepEqual(settingsOf(alone), { aircraft_address: '', alarm: 'visual' });
  assert.equal(goAlarmOf(alone), null);
  assert.equal(goAlarmOf({ command: 'config', alarm: 'loud' }), null);
});

test('config says whether a Go can sound itself, and a unit that does not say leaves it unknown', () => {
  assert.equal(soundsOf({ command: 'config', annunciator_fitted: false }), false);
  assert.equal(soundsOf({ command: 'config', annunciator_fitted: true }), true);
  assert.equal(soundsOf({ command: 'config', alarm: 'loud', alarm_from_go: false }), null);
});

test('status reads the FLARM the Go hears aboard as the six hex digits the form shows', () => {
  assert.equal(statusOf({ command: 'status', flight: 'ground', own_flarm: 0xdd1234 }).ownFlarm, 'DD1234');
  assert.equal(statusOf({ command: 'status', flight: 'airborne' }).ownFlarm, null);
});

test('the FLARM ID travels as a number and shows as six hex digits, 0 as an empty field', () => {
  assert.deepEqual(settingsOf({ command: 'config', flarm_id: 0xdd1234, aircraft_address: 0 }), { aircraft_address: '', flarm_id: 'DD1234' });
  assert.deepEqual(settingsOf({ command: 'config', flarm_id: 0 }), { flarm_id: '' });
  assert.deepEqual(settingsFrame({ flarm_id: 'DD1234', callsign: 'F-JABC' }), { flarm_id: 0xdd1234, callsign: 'F-JABC' });
  assert.deepEqual(settingsFrame({ flarm_id: '' }), { flarm_id: 0 });
});

test('the screen drive is read and sent back by its name', () => {
  assert.deepEqual(settingsOf({ command: 'config', panel_drive: 'held', alarm: 'loud' }), { alarm: 'loud', panel_drive: 'held' });
  assert.deepEqual(changedSettings({ panel_drive: 'standard', alarm: 'loud' }, { panel_drive: 'held', alarm: 'loud' }), { panel_drive: 'held' });
});

test('the power switch a Go or a Bravo carries is read and sent back by its name', () => {
  assert.deepEqual(settingsOf({ command: 'config', aircraft_address: 0, alarm: 'loud', alarm_from_go: false, power_switch: 'button' }), { aircraft_address: '', alarm: 'loud', power_switch: 'button' });
  assert.deepEqual(changedSettings({ power_switch: 'button', alarm: 'loud' }, { power_switch: 'cable', alarm: 'loud' }), { power_switch: 'cable' });
  assert.deepEqual(settingsFrame({ power_switch: 'cable' }), { power_switch: 'cable' });
});
