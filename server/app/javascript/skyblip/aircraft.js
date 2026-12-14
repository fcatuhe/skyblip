import { hexText, settingsFrame } from '#skyblip/settings';

export const AIRCRAFT_FIELDS = ['aircraft_type', 'callsign', 'aircraft_address', 'flarm_id'];
export const LIST_KEYS = ['edit_aircraft', 'add_aircraft', 'use_aircraft', 'delete_aircraft'];
export const MOST_AIRCRAFT = 8;
export const NEW_AIRCRAFT_NAME = 'NEW';

export function keepsSeveral(reply) {
  return typeof reply.aircraft_count === 'number';
}

export function aircraftOf(reply) {
  return Object.fromEntries(AIRCRAFT_FIELDS.filter(key => key in reply).map(key => [key, key === 'aircraft_address' || key === 'flarm_id' ? hexText(reply[key]) : reply[key]]));
}

export function fleetOf(state) {
  if (state?.aircraft) return { ...state.aircraft, several: true };
  if (state?.keepsSeveral) return null;
  const settings = state?.settings;
  if (!settings || !AIRCRAFT_FIELDS.some(key => key in settings)) return null;
  const only = Object.fromEntries(AIRCRAFT_FIELDS.filter(key => key in settings).map(key => [key, settings[key]]));
  return { list: [only], inUse: 0, revision: null, several: false };
}

export function aircraftName(aircraft) {
  if (aircraft.callsign) return aircraft.callsign;
  if (aircraft.aircraft_address) return `ADS-B ${aircraft.aircraft_address}`;
  if (aircraft.flarm_id) return `FLARM ${aircraft.flarm_id}`;
  return null;
}

export function aircraftLabel(aircraft) {
  return aircraftName(aircraft) ?? NEW_AIRCRAFT_NAME;
}

export function full(fleet) {
  return fleet.list.length >= MOST_AIRCRAFT;
}

export function fillsInUse(inUse, heard) {
  return !inUse.aircraft_address && (!inUse.callsign || inUse.callsign === heard.callsign);
}

export function transponderOffer(fleet, heard) {
  const match = fleet.list.findIndex(aircraft => aircraft.aircraft_address === heard.aircraft_address);
  if (match === fleet.inUse) return { verb: 'same' };
  if (match >= 0) return { verb: 'use', index: match };
  if (!fleet.several || fillsInUse(fleet.list[fleet.inUse], heard)) return { verb: 'set' };
  return full(fleet) ? { verb: 'full' } : { verb: 'add' };
}

export function flarmOffer(fleet, heard, transponderAddress) {
  const inUse = fleet.list[fleet.inUse];
  if (inUse.flarm_id === heard) return { verb: 'same' };
  if (!fleet.several) return { verb: 'set' };
  if (transponderAddress) return transponderAddress === inUse.aircraft_address && !inUse.flarm_id ? { verb: 'set' } : { verb: 'none' };
  const sharing = fleet.list.flatMap((aircraft, index) => (aircraft.flarm_id === heard ? [index] : []));
  if (sharing.length === 1) return { verb: 'use', index: sharing[0] };
  if (!inUse.flarm_id) return { verb: 'set' };
  if (sharing.length > 1) return { verb: 'none' };
  return full(fleet) ? { verb: 'full' } : { verb: 'add' };
}

export function heardAircraft(heard) {
  return { aircraft_type: heard.aircraft_type || undefined, callsign: heard.callsign, aircraft_address: heard.aircraft_address };
}

export function useChange(fleet, index) {
  return { use_aircraft: index, aircraft_revision: fleet.revision };
}

export function addChange(fleet, fields, { use = false } = {}) {
  const used = use ? { use_aircraft: fleet.list.length } : {};
  return { add_aircraft: true, ...defined(fields), ...used, aircraft_revision: fleet.revision };
}

export function editChange(fleet, index, changed) {
  if (!fleet.several) return changed;
  return { edit_aircraft: index, ...changed, aircraft_revision: fleet.revision };
}

export function deleteChange(fleet, index) {
  return { delete_aircraft: index, aircraft_revision: fleet.revision };
}

export function listFrame(state) {
  if (!state?.aircraft) return {};
  const { list, inUse, usedBefore } = state.aircraft;
  return { aircraft: list.map(settingsFrame), aircraft_in_use: inUse, ...(usedBefore === null ? {} : { aircraft_used_before: usedBefore }) };
}

export function aircraftAsked(asked) {
  return Boolean(asked) && [...AIRCRAFT_FIELDS, ...LIST_KEYS].some(key => key in asked);
}

function defined(fields) {
  return Object.fromEntries(Object.entries(fields).filter(([, value]) => value !== undefined));
}
