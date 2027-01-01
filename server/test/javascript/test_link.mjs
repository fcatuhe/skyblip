import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

import { decode } from '#skyblip/cbor';
import { FrameError, decodeFrame, encodeFrame, hex, printable } from '#skyblip/link';
import { LINK_REGISTRY } from '#skyblip/link_registry';

const bytes = text => Uint8Array.from(text.match(/../g) ?? [], pair => parseInt(pair, 16));
const VECTORS = JSON.parse(readFileSync(new URL('../../../schemas/link.v1.vectors.json', import.meta.url), 'utf8'));

test('the widest status without the transponder is the twenty bytes the firmware pins', () => {
  const status = {
    command: 'status', flight: 'airborne', upload: false, battery_percent: 100, charging: false, power_level: 'critical',
    went_dark_flat: false, bravo: 'no_utc', no_tx: 'pps',
  };
  const frame = encodeFrame(status);
  assert.equal(frame.length, 20);
  assert.equal(hex(frame), 'a900050102' + '02f4031864' + '04f40502' + '06f4' + '0805' + '0c06');
  assert.deepEqual(decodeFrame(frame), status);
});

const WIDEST_UNSIGNED = 2 ** 32 - 1;
const WIDEST_INTEGER = -(2 ** 31);
const PEER_FRAMES_AT_THEIR_WIDEST = [
  [
    {
      command: 'observation', address: 0xffffff, boot_epoch: WIDEST_UNSIGNED, sequence: WIDEST_UNSIGNED, at_s: WIDEST_UNSIGNED, into_ms: 999,
      latitude_1e7: -900000000, longitude_1e7: -1800000000, altitude_m: WIDEST_INTEGER, altitude_age_ms: WIDEST_INTEGER,
      pressure_altitude_ft: WIDEST_INTEGER, pressure_altitude_age_ms: WIDEST_INTEGER, speed_q: 65535, track_c9: 511,
      speed_age_ms: WIDEST_INTEGER, climb_e8: -32768, climb_source: 'barometric', climb_age_ms: WIDEST_INTEGER, flight_state: 'airborne',
      flight_state_age_ms: WIDEST_INTEGER, aircraft_category: 17, adsb_version: 7, gva: 3, callsign: 'ABCD1234',
      callsign_heard_s: WIDEST_UNSIGNED, rssi_dbm: -128, address_mapping_table: 63,
    },
    'b81b00181a011a00ffffff021affffffff031affffffff041affffffff051903e7063a35a4e8ff073a6b49d1' +
      'ff083a7fffffff093a7fffffff0a3a7fffffff0b3a7fffffff0c19ffff0d1901ff0e3a7fffffff0f397fff' +
      '1002113a7fffffff1202133a7fffffff1411150716031768414243443132333418181affffffff1819387f181a183f',
  ],
  [
    {
      command: 'health', protocol_version: 2, boot_epoch: WIDEST_UNSIGNED, listening: true, utc_valid: true, last_sequence: WIDEST_UNSIGNED,
      aircraft_address_set: true, export_reference: 'own', paired: true, own_transponder: 0xffffff,
      own_transponder_callsign: 'ABCD1234', own_transponder_category: 17, firmware: '9.99.99+99999', battery_percent: 100,
      charging: true, power_level: 'low', frame_rate_hz: WIDEST_UNSIGNED, dismissed_announcement: WIDEST_UNSIGNED,
      gnss_stage: 'fixed', satellites: 255, utc_source: 'go', latitude_1e7: -900000000, longitude_1e7: -1800000000,
      position_age_ms: 0xffff, altitude_m: -32768, speed_q: 0xffff, track_c9: 511, charged: true, power_off: true,
      utc_s: WIDEST_UNSIGNED, altitude_msl_m: -32768, hdop_e2: 0xffff, vdop_e2: 0xffff, flight_state: 'airborne',
    },
    'b82200181b0102021affffffff03f504f5051affffffff06f50b020cf50d1a00ffffff0e6841424344313233340f' +
      '11106d392e39392e39392b393939393911186412f51304141affffffff151affffffff16031718ff18180118193a' +
      '35a4e8ff181a3a6b49d1ff181b19ffff181c397fff181d19ffff181e1901ff181ff51820f518211affffffff1822' +
      '397fff182319ffff182419ffff182502',
  ],
  [
    {
      command: 'peer_claim', boot_epoch: WIDEST_UNSIGNED, at_s: WIDEST_UNSIGNED, into_ms: 999, latitude_1e7: -900000000,
      longitude_1e7: -1800000000, position_age_ms: WIDEST_UNSIGNED, altitude_hae_mm: WIDEST_INTEGER, altitude_hae_age_ms: WIDEST_UNSIGNED,
      pressure_altitude_mm: WIDEST_INTEGER, pressure_altitude_age_ms: WIDEST_UNSIGNED, aircraft_address: 0xffffff, paired: true,
      alarm: 'loud', announcing: 'advisory', announcement: WIDEST_UNSIGNED, undismissed: 'advisory', power_off: true,
      backlight_permille: 1000,
    },
    'b300181c011affffffff021affffffff031903e7043a35a4e8ff053a6b49d1ff061affffffff073a7fffffff' +
      '081affffffff093a7fffffff0a1affffffff0b1a00ffffff12f513031401151affffffff160117f518181903e8',
  ],
];

test('the peer frames at their widest are the bytes the firmware pins, every key in each', () => {
  for (const [frame, pinned] of PEER_FRAMES_AT_THEIR_WIDEST) {
    const encoded = encodeFrame(frame);
    assert.equal(hex(encoded), pinned, frame.command);
    assert.deepEqual(decodeFrame(encoded), frame);
    const keys = LINK_REGISTRY.frames.find(each => each.command === frame.command).keys.map(key => key.name);
    assert.deepEqual(Object.keys(frame).sort(), keys.sort(), frame.command);
  }
});

test('a station status is these bytes, compact enums and all, and a value outside the registry stays a number', () => {
  const status = {
    command: 'station_status', relay: 'no_pps', power_level: 'normal', external_power: true, wifi: 'disconnected',
    wifi_join_error: 'wrong_password', feed_source: 'ogn', ogn_connected: false, pps_locked: false, aircraft_count: 0,
    update_stage: 'up_to_date', update_checked_s_ago: 3600,
  };
  const encoded = encodeFrame(status);
  assert.equal(hex(encoded), 'ac00182b0101020103f50600070209000af40ff4150016011818190e10');
  assert.deepEqual(decodeFrame(encoded), status);
  assert.equal(decodeFrame(bytes('a200182b010c')).relay, 12);
});

test('an identity without capabilities leaves them unknown, and one with them numbers its bits by the registry', () => {
  assert.equal('capabilities' in decodeFrame(encodeFrame({ command: 'identity', product: 'go' })), false);
  const { capabilities } = decodeFrame(encodeFrame({ command: 'identity', product: 'skypost', capabilities: 0b1000000000001 }));
  const held = LINK_REGISTRY.enums.capability.values.filter(({ code }) => capabilities & (1 << code)).map(({ name }) => name);
  assert.deepEqual(held, ['station_status', 'wifi_update']);
});

test('a prompt and a dfu write are these bytes', () => {
  const prompt = { command: 'acknowledgement', acknowledge: false, pending: true, reason: 'confirm_dfu' };
  assert.equal(hex(encodeFrame(prompt)), 'a4000001f402f50301');
  assert.equal(hex(encodeFrame({ command: 'dfu', version: '0.2.0+15' })), 'a2000b0168302e322e302b3135');
});

test('keys leave ascending whatever order they were given in', () => {
  const frame = encodeFrame({ callsign: 'F-JXYZ', units: 'metric', command: 'set' });
  assert.equal(hex(frame), 'a3000407010866462d4a58595a');
});

test('text comes back byte for byte, a leading byte order mark included, as the firmware and Python read it', () => {
  const frame = encodeFrame({ command: 'set', callsign: '\ufeffF-ABC' });
  assert.equal(hex(frame), 'a200040868efbbbf462d414243');
  assert.equal(decodeFrame(frame).callsign, '\ufeffF-ABC');
});

test('a set and a defaults reply share one key table', () => {
  const defaults = { command: 'defaults', aircraft_type: 1, units: 'nautical', callsign: '', alarm: 'loud' };
  assert.deepEqual(encodeFrame(defaults).slice(3), encodeFrame({ ...defaults, command: 'set' }).slice(3));
});

test('an enumeration goes out by name or by code, and comes back by name', () => {
  assert.deepEqual(encodeFrame({ command: 'set', units: 1 }), encodeFrame({ command: 'set', units: 'metric' }));
  assert.equal(decodeFrame(encodeFrame({ command: 4, units: 1 })).units, 'metric');
});

test('a byte string goes out as bytes or as hex, and comes back as bytes', () => {
  const nonce = '00'.repeat(16);
  const frame = decodeFrame(encodeFrame({ command: 'challenge', nonce, server_key_id: '890026B1' }));
  assert.deepEqual(frame.server_key_id, bytes('890026b1'));
  assert.equal(printable(frame), `{"command":"challenge","nonce":"${nonce}","server_key_id":"890026b1"}`);
  assert.deepEqual(encodeFrame(frame), encodeFrame({ command: 'challenge', nonce, server_key_id: '890026b1' }));
});

test('what the registry does not hold is refused before anything is sent', () => {
  for (const fields of [
    { command: 'apply' },
    { units: 'metric' },
    { command: 'set', region: 3 },
    { command: 'set', units: 'imperial' },
    { command: 'set', aircraft_type: -1 },
    { command: 'set', alarm_enabled: false },
    { command: 'set', alarm: 'quiet' },
    { command: 'unlock', serial: 1, signature: '00' },
    { command: 'register', server_nonce: 'not hex' },
  ]) {
    assert.throws(() => encodeFrame(fields), FrameError, JSON.stringify(fields));
  }
});

test('a code the registry does not hold stays a number for a person to read', () => {
  assert.deepEqual(decodeFrame(bytes('a300000318c80901')), { command: 'acknowledgement', reason: 200, 9: 1 });
  assert.deepEqual(decodeFrame(bytes('a10018c8')), { command: 200 });
});

test('what the shared vectors say is not a frame is refused', () => {
  for (const { hex: frame, why } of [...VECTORS.not_frames, ...VECTORS.no_command]) {
    assert.throws(() => decodeFrame(bytes(frame)), FrameError, why);
  }
});

test('what the shared vectors say is not encodable is refused before anything is sent', () => {
  for (const { fields, why } of VECTORS.not_encodable) {
    assert.throws(() => encodeFrame(fields), FrameError, why);
  }
});

test('the generic decoder still reads what SMP sends: nested maps, indefinite lengths, floats', () => {
  assert.deepEqual(decode(bytes('bf6172a16161f5ff')), { r: { a: true } });
  assert.deepEqual(decode(bytes('a1616183616101f93c00')), { a: ['a', 1, 1] });
});

test('what the deterministic subset does not allow is refused', () => {
  for (const frame of [
    'a1001805', 'a1180005', 'bf0005ff', 'a1007f6161ff', 'a100f93c00', 'a100f6', 'a100c105', 'a201050005', 'a201050106',
    'a12005', 'a1000500', 'a1006261', 'a20005', '05',
  ]) {
    assert.throws(() => decodeFrame(bytes(frame)), Error, frame);
  }
});

const SAMPLES = { unsigned: 70000, integer: -300, boolean: true, text: 'D-KXYZ', unsigned_array: [0, 24, 70000] };

function sampleOf(key) {
  if (key.type === 'enum') return LINK_REGISTRY.enums[key.enum].values.at(-1).name;
  if (key.type === 'bytes') return Uint8Array.from({ length: key.bytes ?? 30 }, (_, at) => at);
  return SAMPLES[key.type];
}

test('every frame and every key round-trips', () => {
  for (const frame of LINK_REGISTRY.frames) {
    const fields = Object.fromEntries(frame.keys.map(key => [key.name, sampleOf(key)]));
    assert.deepEqual(decodeFrame(encodeFrame({ ...fields, command: frame.command })), { ...fields, command: frame.command }, frame.command);
  }
});
