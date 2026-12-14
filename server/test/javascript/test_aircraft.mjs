import test from 'node:test';
import assert from 'node:assert/strict';

import {
  addChange, aircraftAsked, aircraftLabel, aircraftName, aircraftOf, deleteChange, editChange, fleetOf, flarmOffer, heardAircraft, listFrame, transponderOffer, useChange,
} from '#skyblip/aircraft';

const D_EFLY = { aircraft_type: 1, callsign: 'D-EFLY', aircraft_address: '3C6586', flarm_id: 'DD1234' };
const F_CABC = { aircraft_type: 4, callsign: 'F-CABC', aircraft_address: '', flarm_id: '' };
const UNNAMED = { aircraft_type: 3, callsign: '', aircraft_address: '3A4B5C', flarm_id: '' };
const CLUB = { list: [D_EFLY, F_CABC, UNNAMED], inUse: 0, revision: 41, several: true };
const FULL = { ...CLUB, list: [...CLUB.list, ...Array.from({ length: 5 }, (_, n) => ({ ...F_CABC, callsign: `D-EAA${n}` }))] };
const HEARD = { aircraft_address: '4B1234', callsign: 'HB-XYZ', aircraft_type: 1 };

test('an aircraft is named by its callsign, else its ADS-B address, else its FLARM ID, and never by its type', () => {
  assert.equal(aircraftName(D_EFLY), 'D-EFLY');
  assert.equal(aircraftName(UNNAMED), 'ADS-B 3A4B5C');
  assert.equal(aircraftName({ ...F_CABC, callsign: '', flarm_id: 'DD9999' }), 'FLARM DD9999');
  assert.equal(aircraftName({ aircraft_type: 4, callsign: '', aircraft_address: '', flarm_id: '' }), null);
  assert.equal(aircraftLabel({ aircraft_type: 4, callsign: '', aircraft_address: '', flarm_id: '' }), 'NEW');
  assert.equal(aircraftLabel(UNNAMED), 'ADS-B 3A4B5C');
});

test('an aircraft frame reads its addresses as the form shows them', () => {
  const frame = { command: 'aircraft', index: 2, aircraft_count: 3, aircraft_revision: 41, aircraft_type: 3, callsign: '', aircraft_address: 0x3a4b5c, flarm_id: 0 };
  assert.deepEqual(aircraftOf(frame), UNNAMED);
});

test('firmware without the list shows the aircraft in use as its only aircraft, and the list waits for its read', () => {
  const settings = { aircraft_type: 3, callsign: 'F-JXYZ', aircraft_address: '', flarm_id: '', alarm: 'soft' };
  assert.deepEqual(fleetOf({ settings }), { list: [{ aircraft_type: 3, callsign: 'F-JXYZ', aircraft_address: '', flarm_id: '' }], inUse: 0, revision: null, several: false });
  assert.deepEqual(fleetOf({ settings: { aircraft_address: '', alarm: 'soft' } }).list, [{ aircraft_address: '' }]);
  assert.equal(fleetOf({ settings, keepsSeveral: true, aircraft: null }), null);
  assert.equal(fleetOf({ settings: { alarm: 'soft' } }), null);
  assert.equal(fleetOf({ settings, keepsSeveral: true, aircraft: { list: [D_EFLY], inUse: 0, revision: 7 } }).several, true);
});

test('a heard transponder switches to the stored aircraft that has its address', () => {
  assert.deepEqual(transponderOffer(CLUB, { ...HEARD, aircraft_address: '3A4B5C' }), { verb: 'use', index: 2 });
  assert.deepEqual(transponderOffer(CLUB, { ...HEARD, aircraft_address: '3C6586' }), { verb: 'same' });
});

test('a heard transponder fills the aircraft in use only when it has no address and the same callsign or none', () => {
  const inUseCabc = { ...CLUB, inUse: 1 };
  assert.deepEqual(transponderOffer(inUseCabc, { ...HEARD, callsign: 'F-CABC' }), { verb: 'set' });
  assert.deepEqual(transponderOffer(inUseCabc, HEARD), { verb: 'add' });
  assert.deepEqual(transponderOffer({ ...CLUB, list: [{ ...F_CABC, callsign: '' }] }, HEARD), { verb: 'set' });
  assert.deepEqual(transponderOffer(CLUB, HEARD), { verb: 'add' });
  assert.deepEqual(transponderOffer(FULL, HEARD), { verb: 'full' });
});

test('firmware without the list always fills its only aircraft, as its AIRCRAFT menu does', () => {
  const single = { list: [D_EFLY], inUse: 0, revision: null, several: false };
  assert.deepEqual(transponderOffer(single, HEARD), { verb: 'set' });
  assert.deepEqual(flarmOffer(single, 'DD9999', '4B1234'), { verb: 'set' });
});

test('a heard FLARM defers to a heard transponder, and fills the aircraft in use only when that transponder is its own', () => {
  const noFlarm = { ...CLUB, list: [{ ...D_EFLY, flarm_id: '' }, F_CABC, UNNAMED] };
  assert.deepEqual(flarmOffer(CLUB, 'DD1234', '3C6586'), { verb: 'same' });
  assert.deepEqual(flarmOffer(noFlarm, 'DD9999', '3C6586'), { verb: 'set' });
  assert.deepEqual(flarmOffer(noFlarm, 'DD9999', '4B1234'), { verb: 'none' });
  assert.deepEqual(flarmOffer(CLUB, 'DD9999', '3C6586'), { verb: 'none' });
});

test('a heard FLARM with no transponder switches to the one aircraft that has it, fills an empty ID, and adds otherwise', () => {
  const inUseCabc = { ...CLUB, inUse: 1 };
  assert.deepEqual(flarmOffer(inUseCabc, 'DD1234', null), { verb: 'use', index: 0 });
  assert.deepEqual(flarmOffer(inUseCabc, 'DD5555', null), { verb: 'set' });
  const shared = { ...CLUB, list: [D_EFLY, { ...F_CABC, flarm_id: 'DD9999' }, { ...UNNAMED, flarm_id: 'DD9999' }] };
  assert.deepEqual(flarmOffer(shared, 'DD9999', null), { verb: 'none' });
  assert.deepEqual(flarmOffer(CLUB, 'DD5555', null), { verb: 'add' });
  assert.deepEqual(flarmOffer(FULL, 'DD5555', null), { verb: 'full' });
});

test('every list change quotes the revision it read, and only one change rides in it', () => {
  assert.deepEqual(useChange(CLUB, 2), { use_aircraft: 2, aircraft_revision: 41 });
  assert.deepEqual(deleteChange(CLUB, 1), { delete_aircraft: 1, aircraft_revision: 41 });
  assert.deepEqual(editChange(CLUB, 1, { aircraft_address: '39A1B2' }), { edit_aircraft: 1, aircraft_address: '39A1B2', aircraft_revision: 41 });
  assert.deepEqual(addChange(CLUB, heardAircraft({ ...HEARD, aircraft_type: 0 })), { add_aircraft: true, callsign: 'HB-XYZ', aircraft_address: '4B1234', aircraft_revision: 41 });
  assert.deepEqual(addChange(CLUB, { flarm_id: 'DD5555' }, { use: true }), { add_aircraft: true, flarm_id: 'DD5555', use_aircraft: 3, aircraft_revision: 41 });
});

test('an edit on firmware without the list sends only the changed fields, as today', () => {
  assert.deepEqual(editChange({ list: [D_EFLY], inUse: 0, revision: null, several: false }, 0, { callsign: 'D-EFLZ' }), { callsign: 'D-EFLZ' });
});

test('a change to an aircraft is told apart from a change to the settings', () => {
  assert.equal(aircraftAsked({ command: 'set', use_aircraft: 1, aircraft_revision: 3 }), true);
  assert.equal(aircraftAsked({ command: 'set', callsign: 'F-ABCD' }), true);
  assert.equal(aircraftAsked({ command: 'set', alarm: 'loud' }), false);
  assert.equal(aircraftAsked(null), false);
});

test('the glass reads the list as the wire carries it, to name the aircraft a change touches', () => {
  assert.deepEqual(listFrame({ aircraft: { list: [D_EFLY, F_CABC], inUse: 1, usedBefore: 0, revision: 4 } }), {
    aircraft: [{ aircraft_type: 1, callsign: 'D-EFLY', aircraft_address: 0x3c6586, flarm_id: 0xdd1234 }, { aircraft_type: 4, callsign: 'F-CABC', aircraft_address: 0, flarm_id: 0 }],
    aircraft_in_use: 1,
    aircraft_used_before: 0,
  });
  assert.equal('aircraft_used_before' in listFrame({ aircraft: { list: [D_EFLY], inUse: 0, usedBefore: null, revision: 4 } }), false);
  assert.deepEqual(listFrame({ aircraft: null }), {});
});
