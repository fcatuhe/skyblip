import { LINK_REGISTRY } from '#skyblip/link_registry';

export const SETTING_KEYS = ['aircraft_type', 'units', 'callsign', 'aircraft_address', 'alarm', 'flarm_id', 'panel_drive', 'power_switch', 'plot', 'mode_s'];

const HEX_KEYS = new Set(['aircraft_address', 'flarm_id']);

const NUMBERS = new Set(['aircraft_type']);
const HEX_DIGITS = /^[0-9A-F]{6}$/;

export function settingsOf(reply, keys = SETTING_KEYS) {
  const held = keys.filter(key => key in reply && !(key === 'alarm' && reply.alarm_from_go === true));
  return Object.fromEntries(held.map(key => [key, HEX_KEYS.has(key) ? hexText(reply[key]) : reply[key]]));
}

export const SKYPOST_SETTING_KEYS = Object.freeze(
  LINK_REGISTRY.frames
    .find(frame => frame.command === 'config')
    .keys
    .filter(key => key.product === 'skypost' && !key.write_only)
    .map(key => key.name),
);

export function stationSettingsOf(reply) {
  return settingsOf(reply, SKYPOST_SETTING_KEYS);
}

export function stationChanges(stored, values) {
  const changes = {};
  for (const key of SKYPOST_SETTING_KEYS) {
    if (key in values && values[key] !== undefined && stored?.[key] !== values[key]) {
      changes[key] = values[key];
    }
  }
  if (values.clear_wifi_passphrase) {
    changes.wifi_passphrase = '';
  } else if (typeof values.wifi_passphrase === 'string' && values.wifi_passphrase.length > 0) {
    changes.wifi_passphrase = values.wifi_passphrase;
  }
  return changes;
}

export function askedOf(command) {
  if (!('wifi_passphrase' in command)) return command;
  return { ...command, wifi_passphrase: command.wifi_passphrase.length > 0 };
}

const AIRBORNE = {
  read: reply => settingsOf(reply),
  changes: (stored, values) => settingsFrame(changedSettings(stored, values)),
  keys: SETTING_KEYS,
};
const STATION = { read: stationSettingsOf, changes: stationChanges, keys: SKYPOST_SETTING_KEYS };

export function settingsCodec(product) {
  return product === 'skypost' ? STATION : AIRBORNE;
}

export function cachedSettings(product, settings) {
  if (!settings) return null;
  const { keys } = settingsCodec(product);
  return Object.fromEntries(Object.entries(settings).filter(([key]) => keys.includes(key)));
}

export function soundsOf(reply) {
  return reply.annunciator_fitted ?? null;
}

export function goAlarmOf(reply) {
  return reply.alarm_from_go === true ? reply.alarm : null;
}

export function settingsFrame(settings) {
  return Object.fromEntries(Object.entries(settings).map(([key, value]) => [key, HEX_KEYS.has(key) ? hexNumber(value) : value]));
}

function hexNumber(text) {
  return text === '' ? 0 : HEX_DIGITS.test(text) ? Number.parseInt(text, 16) : text;
}

export function hexText(value) {
  return value === 0 ? '' : value.toString(16).toUpperCase().padStart(6, '0');
}

export function changedSettings(stored, values, keys = SETTING_KEYS) {
  return Object.fromEntries(Object.entries(values).filter(([key, value]) => keys.includes(key) && stored?.[key] !== value));
}

export function statusOf(reply) {
  return {
    flight: reply.flight ?? null,
    upload: reply.upload === true,
    batteryPercent: reply.battery_percent ?? null,
    charging: reply.charging === true,
    charged: reply.charged === true,
    powerLevel: reply.power_level ?? null,
    wentDarkFlat: reply.went_dark_flat === true,
    bravo: reply.bravo ?? null,
    ownTransponder: ownTransponderOf(reply),
    ownFlarm: reply.own_flarm === undefined ? null : hexText(reply.own_flarm),
    noTx: reply.no_tx ?? null,
    screenTest: reply.screen_test ?? null,
    screenReference: reply.screen_reference === true,
    screenDrives: reply.screen_drives ?? null,
  };
}

export function noTxMark(status) {
  if (!status?.noTx) return null;
  return `NO TX ${status.noTx.toUpperCase()}`;
}

function ownTransponderOf({ own_transponder: address, own_transponder_callsign: callsign, own_transponder_category: type }) {
  if (address === undefined) return null;
  return { aircraft_address: hexText(address), callsign: callsign ?? '', aircraft_type: type ?? 0 };
}

export function heardSettings(heard, settings) {
  const next = { aircraft_address: heard.aircraft_address };
  if ('callsign' in settings && heard.callsign) next.callsign = heard.callsign;
  else if ('callsign' in settings && heard.aircraft_address !== settings.aircraft_address) next.callsign = '';
  if ('aircraft_type' in settings && heard.aircraft_type !== 0) next.aircraft_type = heard.aircraft_type;
  return next;
}

export function readSetting(field) {
  if (field.type === 'checkbox') return field.checked;
  if (NUMBERS.has(field.name)) return Number(field.value);
  if (field.tagName === 'SELECT') return field.value;
  return field.value.toUpperCase().trimEnd();
}

export function showSetting(field, value) {
  if (field.type === 'checkbox') {
    field.checked = value;
    return;
  }
  if (field.tagName === 'SELECT' && ![...field.options].some(option => option.value === String(value))) {
    field.add(new Option(String(value), value));
  }
  field.value = value;
}
