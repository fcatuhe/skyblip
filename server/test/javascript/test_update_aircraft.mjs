import test from 'node:test';
import assert from 'node:assert/strict';

import { asking, connected, settled } from './update_session.mjs';

const CLUB = [
  { aircraft_type: 1, callsign: 'D-EFLY', aircraft_address: 0x3c6586, flarm_id: 0xdd1234 },
  { aircraft_type: 4, callsign: 'F-CABC', aircraft_address: 0, flarm_id: 0 },
];
const listed = state => state.aircraft !== null;

test('a Go that keeps several aircraft has its list read after its settings, in order', async () => {
  const { device, until } = await connected({ aircraft: CLUB, inUse: 1, usedBefore: 0 });
  const { aircraft, keepsSeveral } = await until(listed);
  assert.equal(keepsSeveral, true);
  assert.deepEqual(aircraft, {
    list: [{ aircraft_type: 1, callsign: 'D-EFLY', aircraft_address: '3C6586', flarm_id: 'DD1234' }, { aircraft_type: 4, callsign: 'F-CABC', aircraft_address: '', flarm_id: '' }],
    inUse: 1,
    usedBefore: 0,
    revision: 1,
  });
  assert.equal(device.commands.filter(command => command === 'aircraft_list').length, 2);
});

test('a list that changes while it is read is read again from the settings', async () => {
  const { device, until } = await connected({ aircraft: CLUB, listChangesOnRead: true });
  const { aircraft } = await until(state => state.aircraft?.revision === 2);
  assert.equal(aircraft.list.length, 2);
  assert.ok(device.commands.filter(command => command === 'get').length >= 2);
});

test('a Go without the list is never asked for it', async () => {
  const { device, updater, until } = await connected();
  await until(state => state.settings && state.defaults);
  assert.equal(updater.state.keepsSeveral, false);
  assert.equal(updater.state.aircraft, null);
  assert.ok(!device.commands.includes('aircraft_list'));
});

test('an aircraft change asks on the glass, and the list is read again once it is saved', async () => {
  const { device, updater, until } = await connected({ aircraft: CLUB });
  await until(listed);
  updater.changeAircraft({ use_aircraft: 1, aircraft_revision: 1 });
  await until(asking('set'));
  assert.deepEqual(updater.state.asked, { command: 'set', use_aircraft: 1, aircraft_revision: 1 });
  device.press();
  const saved = await until(state => state.notice?.key === 'saved' && state.aircraft?.revision === 2);
  assert.equal(saved.aircraft.inUse, 1);
  assert.equal(saved.settings.callsign, 'F-CABC');
});

test('an aircraft change that quotes a stale list is refused, and the list is read again', async () => {
  const { device, updater, until } = await connected({ aircraft: CLUB });
  await until(listed);
  device.revision = 5;
  updater.changeAircraft({ edit_aircraft: 1, callsign: 'F-CABD', aircraft_revision: 1 });
  assert.deepEqual((await until(settled)).notice, { key: 'aircraft_changed', during: 'set' });
  await until(state => state.aircraft?.revision === 5);
  assert.equal(device.aircraft[1].callsign, 'F-CABC');
});

test('an aircraft change in flight waits for the landing', async () => {
  const { updater, until } = await connected({ aircraft: CLUB, flight: 'airborne' });
  await until(listed);
  updater.changeAircraft({ use_aircraft: 1, aircraft_revision: 1 });
  assert.deepEqual(updater.state.notice, { key: 'in_flight', during: 'set' });
  assert.equal(updater.state.phase, 'ready');
});

test('a list changed on the Go is read again when the status it pushes names another revision', async () => {
  const { device, until } = await connected({ aircraft: CLUB });
  await until(listed);
  device.switchOnGo(1);
  const { aircraft } = await until(state => state.aircraft?.revision === 2);
  assert.equal(aircraft.inUse, 1);
  assert.equal(aircraft.usedBefore, 0);
});

test('a routine status leaves a list it already read alone', async () => {
  const { device, until } = await connected({ aircraft: CLUB });
  await until(listed);
  const reads = device.commands.filter(command => command === 'get').length;
  device.sendStatus();
  await until(state => state.status);
  await new Promise(resolve => setImmediate(resolve));
  assert.equal(device.commands.filter(command => command === 'get').length, reads);
});
