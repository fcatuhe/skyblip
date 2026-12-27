import test from 'node:test';
import assert from 'node:assert/strict';

import { conditionsOf, wifiFailed } from '#skyblip/station_readiness';
import { stationStatusOf } from '#skyblip/station_status';

const RELAYING = {
  relay: 'relaying', wifi: 'connected', wifi_join_error: 'none', wifi_rssi_dbm: -61, ogn_connected: true, feed_error: 'none',
  pps_locked: true, radio_healthy: true, airtime_left: true, list_fresh: true,
};

function station({ status = RELAYING, settings = {}, address = 0x20, linked = true, transport = 'ble' } = {}) {
  return {
    linked, transport,
    state: { address, settings: { wifi_ssid: 'Clubhouse', feed_source: 'ogn', ...settings }, stationStatus: status && stationStatusOf(status) },
  };
}

const states = unit => Object.fromEntries(conditionsOf(unit).map(({ key, is }) => [key, is]));
const said = (unit, key) => conditionsOf(unit).find(condition => condition.key === key)?.say;

test('a relaying station has every condition met', () => {
  assert.deepEqual(states(station()), {
    link: 'ok', network: 'ok', wifi: 'ok', feed: 'ok', pps: 'ok', radio: 'ok', list: 'ok', airtime: 'ok', relay: 'ok',
  });
});

test('a refused Wi-Fi password shows next to a missing PPS, whichever reason the relay gives', () => {
  for (const relay of ['no_pps', 'no_wifi']) {
    const unit = station({ status: { ...RELAYING, relay, wifi: 'disconnected', wifi_join_error: 'wrong_password', ogn_connected: false, feed_error: 'no_network', pps_locked: false } });
    assert.equal(said(unit, 'wifi'), 'wifi.errors.wrong_password');
    assert.equal(conditionsOf(unit).find(({ key }) => key === 'wifi').edit, true);
    assert.deepEqual([states(unit).pps, states(unit).feed, states(unit).relay], ['waiting', 'waiting', 'waiting']);
    assert.equal(wifiFailed(unit), true);
  }
});

test('a join error of old does not hide a Wi-Fi that works', () => {
  const unit = station({ status: { ...RELAYING, wifi_join_error: 'timed_out' } });
  assert.equal(said(unit, 'wifi'), 'wifi.signal');
});

test('a quiet sky is a station that works', () => {
  const unit = station({ status: { ...RELAYING, relay: 'no_aircraft' } });
  assert.equal(states(unit).relay, 'ok');
  assert.equal(said(unit, 'relay'), 'relay.quiet');
});

test('only the feeds the station uses decide the feed condition', () => {
  const status = { ...RELAYING, ogn_connected: false, adsbfi_connected: true };
  assert.equal(states(station({ status, settings: { feed_source: 'ogn' } })).feed, 'waiting');
  assert.equal(states(station({ status, settings: { feed_source: 'both' } })).feed, 'ok');
});

test('firmware without station_status leaves its state unknown and claims nothing', () => {
  assert.deepEqual(states(station({ status: null })), { link: 'ok', network: 'ok', unknown: 'unknown' });
});

test('a field the station left out is unknown, never good', () => {
  const unit = station({ status: { relay: 'no_pps' } });
  assert.deepEqual([states(unit).wifi, states(unit).feed, states(unit).pps, states(unit).radio], ['unknown', 'unknown', 'unknown', 'unknown']);
});

test('a station with no network and no address says both', () => {
  const unit = station({ settings: { wifi_ssid: '' }, address: null });
  assert.deepEqual([states(unit).network, states(unit).activation], ['problem', 'problem']);
});

test('an unplugged station has no live condition', () => {
  assert.deepEqual(conditionsOf(station({ linked: false })), []);
  assert.deepEqual(conditionsOf(null), []);
});
