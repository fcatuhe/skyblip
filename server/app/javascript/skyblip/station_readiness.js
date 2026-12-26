const JOIN_FAILED = error => Boolean(error) && error !== 'none';
const USES = { ogn: ['ogn'], adsbfi: ['adsbfi'], both: ['ogn', 'adsbfi'] };

export function conditionsOf(unit) {
  if (!unit?.linked || !unit.state?.settings) return [];
  const { settings, stationStatus: status, address } = unit.state;
  const known = [link(unit), ...(address ? [] : [{ key: 'activation', is: 'problem', say: 'activation' }]), network(settings)];
  if (!status) return [...known, { key: 'unknown', is: 'unknown', say: 'unknown' }];
  return [
    ...known,
    wifi(status, settings),
    feed(status, settings),
    reported('pps', status.ppsLocked, 'waiting'),
    reported('radio', status.radioHealthy, 'problem'),
    reported('list', status.listFresh, 'problem'),
    reported('airtime', status.airtimeLeft, 'waiting'),
    ...(status.relay === 'battery_flat' ? [{ key: 'power', is: 'problem', say: 'battery_flat' }] : []),
    relay(status),
  ].filter(Boolean);
}

export function wifiFailed(unit) {
  return JOIN_FAILED(unit?.state?.stationStatus?.wifiJoinError);
}

function link(unit) {
  return { key: 'link', is: 'ok', say: unit.transport === 'usb' ? 'link.usb' : 'link.bluetooth' };
}

function network({ wifi_ssid: ssid }) {
  return ssid ? { key: 'network', is: 'ok', say: 'network.saved', ssid } : { key: 'network', is: 'problem', say: 'network.missing', edit: true };
}

function wifi({ wifi: status, wifiJoinError: error, wifiRssiDbm: rssi }, settings) {
  if (status === 'connected') return { key: 'wifi', is: 'ok', say: typeof rssi === 'number' ? 'wifi.signal' : 'wifi.connected', rssi };
  if (JOIN_FAILED(error)) return { key: 'wifi', is: 'problem', say: `wifi.errors.${error}`, edit: true };
  if (status === null) return { key: 'wifi', is: 'unknown', say: 'wifi.unknown' };
  return { key: 'wifi', is: 'waiting', say: `wifi.${status}`, edit: Boolean(settings.wifi_ssid) && status === 'disconnected' };
}

function feed(status, settings) {
  const uses = USES[settings.feed_source ?? status.feedSource] ?? USES.both;
  const connected = { ogn: status.ognConnected, adsbfi: status.adsbfiConnected };
  if (uses.some(source => connected[source] === true)) return { key: 'feed', is: 'ok', say: 'feed.connected' };
  if (status.feedError && status.feedError !== 'none') return { key: 'feed', is: status.feedError === 'no_network' ? 'waiting' : 'problem', say: `feed.errors.${status.feedError}` };
  if (uses.every(source => connected[source] === null)) return { key: 'feed', is: 'unknown', say: 'feed.unknown' };
  return { key: 'feed', is: 'waiting', say: 'feed.disconnected' };
}

function reported(key, value, unmet) {
  if (value === null) return { key, is: 'unknown', say: `${key}.unknown` };
  return value ? { key, is: 'ok', say: `${key}.ok` } : { key, is: unmet, say: `${key}.unmet` };
}

function relay({ relay: state }) {
  if (state === 'relaying') return { key: 'relay', is: 'ok', say: 'relay.relaying' };
  if (state === 'no_aircraft') return { key: 'relay', is: 'ok', say: 'relay.quiet' };
  if (state === null) return { key: 'relay', is: 'unknown', say: 'relay.unknown' };
  return { key: 'relay', is: 'waiting', say: 'relay.stopped' };
}
