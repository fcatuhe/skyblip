import { aircraftLabel, aircraftName, fleetOf } from "#skyblip/aircraft"
import { labelOf, shownIn } from "controllers/briefing/fields"
import { running } from "controllers/briefing/facts"
import { say, sayCount } from "controllers/briefing/words"

const SETTINGS = ["alarm", "units", "plot", "mode_s", "power_switch", "station_name", "wifi_ssid", "relay_mode", "feed_source"]

export function lastRead(record, form) {
  const settings = record.settings ?? {}
  return [
    [say("words.aircraft"), aircraftLine(record)],
    ...SETTINGS.filter(key => key in settings && form.elements[key]).map(key => [labelOf(form, key), shownIn(form, key, settings[key])]),
    [say("words.firmware"), running(record.running, record.track)],
  ].filter(([, value]) => value)
}

function aircraftLine({ settings, aircraftCount, product }) {
  const fleet = fleetOf({ settings })
  const name = fleet && (product === "bravo" ? aircraftName(fleet.list[0]) : aircraftLabel(fleet.list[0]))
  if (!name) return null
  return aircraftCount > 1 ? `${name} · ${sayCount("aircraft.stored", aircraftCount)}` : name
}
