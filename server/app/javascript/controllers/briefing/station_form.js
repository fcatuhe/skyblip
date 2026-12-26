import { stationChanges } from "#skyblip/settings"
import { say, sayCount } from "controllers/briefing/words"

const NUMBERS = new Set(["ogn_port", "adsbfi_port"])
const CENTI = new Set(["antenna_gain_centi_dbd", "cable_loss_centi_db"])

export class StationForm {
  constructor(form) {
    this.form = form
    this.passphrase = form.querySelector("[data-station-passphrase]")
    this.open = form.querySelector("[data-station-open]")
    this.saved = form.querySelector("[data-station-saved]")
    this.keep = form.querySelector("[data-station-keep]")
    this.entry = form.querySelector("[data-station-entry]")
    this.wide = form.querySelector("[data-station-wide]")
  }

  render(state) {
    const settings = state?.settings ?? null
    if (!settings) return this.clearSecret()
    if (JSON.stringify(settings) !== this.held) this.#fill(settings)
    if (state.notice?.key === "saved" && state.notice !== this.savedNotice) {
      this.savedNotice = state.notice
      this.clearSecret()
    }
    const known = state.passphraseSaved === true && !this.replacing && !this.open.checked
    this.saved.hidden = !known
    this.entry.hidden = known
    this.keep.hidden = known || !settings.wifi_ssid || state.passphraseSaved === false || this.open.checked
    this.passphrase.disabled = this.open.checked
    if (this.wide) this.wide.hidden = this.form.elements.relay_mode.value !== "wide"
  }

  get changes() {
    return this.settings ? stationChanges(this.settings, this.values) : {}
  }

  get values() {
    const values = { clear_wifi_passphrase: this.open.checked }
    if (!this.open.checked) values.wifi_passphrase = this.passphrase.value
    for (const field of this.#fields) values[field.name] = this.#read(field)
    return values
  }

  get button() {
    const count = Object.keys(this.changes).length
    return count === 0 ? null : sayCount("words.save_count", count)
  }

  replace() {
    this.#openEntry()
    this.passphrase.focus()
  }

  toggleOpen() {
    this.passphrase.value = ""
  }

  clearSecret() {
    this.passphrase.value = ""
    this.open.checked = false
    this.replacing = false
  }

  editWifi(joinError = null) {
    this.#openEntry()
    const field = joinError === "wrong_password" ? this.passphrase : this.form.elements.wifi_ssid
    field.scrollIntoView({ block: "center" })
    field.focus()
  }

  get #fields() {
    return [...this.form.elements].filter(field => field.name && this.settings && field.name in this.settings)
  }

  #openEntry() {
    this.replacing = true
    this.entry.hidden = false
    this.saved.hidden = true
  }

  #fill(settings) {
    const before = this.settings
    this.settings = settings
    this.held = JSON.stringify(settings)
    for (const row of this.form.querySelectorAll("[data-setting]")) {
      row.hidden = !(row.dataset.setting in settings)
      row.querySelector("[name]").disabled = row.hidden
    }
    for (const field of this.#fields) {
      const edited = before && field.name in before && this.#read(field) !== before[field.name]
      if (edited && settings[field.name] === before[field.name]) continue
      field.value = CENTI.has(field.name) ? String(settings[field.name] / 100) : String(settings[field.name])
    }
  }

  #read(field) {
    if (CENTI.has(field.name)) return Math.round(Number(field.value) * 100)
    if (NUMBERS.has(field.name)) return Number(field.value)
    if (field.name === "station_name") return field.value.trim()
    return field.value
  }
}

export function stationLabel(unit) {
  return unit?.state?.settings?.station_name || unit?.record.settings?.station_name || say("words.none")
}
