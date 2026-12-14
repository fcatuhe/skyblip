import { heardSettings } from "#skyblip/settings"
import { labelOf, optionOf, shownIn } from "controllers/briefing/fields"

const SHOWN_IN = ["aircraft_type", "callsign", "aircraft_address"]

export function heardChanges(form, heard, aircraft) {
  const proposed = Object.fromEntries(Object.entries(heardSettings(heard, aircraft)).filter(([key, value]) => key in aircraft && offers(form.elements[key], value)))
  const changed = Object.fromEntries(Object.entries(proposed).filter(([key, value]) => value !== aircraft[key]))
  const rows = SHOWN_IN.filter(key => key in changed).map(key => [labelOf(form, key), shownIn(form, key, aircraft[key]), shownIn(form, key, changed[key])])
  return { changed, rows }
}

export function heardText(form, heard) {
  const type = heard.aircraft_type === 0 ? null : optionOf(form.elements.aircraft_type, heard.aircraft_type)?.text
  return [type, heard.callsign, `ADS-B ${heard.aircraft_address}`].filter(Boolean).join(" · ")
}

export function heardRow([setting, now, heard]) {
  const row = document.createElement("tr")
  const name = Object.assign(document.createElement("th"), { scope: "row", textContent: setting })
  row.append(name, ...[now, heard].map(text => Object.assign(document.createElement("td"), { textContent: text })))
  return row
}

function offers(field, value) {
  return Boolean(field) && (field.tagName !== "SELECT" || Boolean(optionOf(field, value)))
}
