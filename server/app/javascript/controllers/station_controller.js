import { DeviceController } from "controllers/briefing/device"
import { inSection, prompting } from "controllers/briefing/notices"
import { StationForm } from "controllers/briefing/station_form"
import { StationReadiness } from "controllers/briefing/station_readiness"
import { sayNotice } from "controllers/briefing/words"

export default class extends DeviceController {
  static targets = ["status", "readiness", "title", "form", "fields", "advanced", "message", "save"]

  connect() {
    this.stationForm = new StationForm(this.formTarget)
    this.stationReadiness = new StationReadiness(this.readinessTarget)
    super.connect()
  }

  disconnect() {
    this.clearSecret()
    this.stationReadiness.stop()
    super.disconnect()
  }

  edit({ target }) {
    if (target.hasAttribute("data-station-open")) this.stationForm.toggleOpen()
    this.render()
  }

  save(event) {
    event.preventDefault()
    if (Object.keys(this.stationForm.changes).length > 0) this.unit.updater.saveSettings(this.stationForm.values)
  }

  replacePassphrase() {
    this.stationForm.replace()
  }

  editWifi() {
    this.stationForm.editWifi(this.unit?.state?.stationStatus?.wifiJoinError)
  }

  clearSecret() {
    this.stationForm.clearSecret()
  }

  render() {
    const linked = this.unit?.linked ?? false
    const state = linked ? this.unit.state : null
    const read = Boolean(state?.settings)
    this.statusTarget.hidden = !read
    this.stationReadiness.render(linked ? this.unit : null)
    this.titleTarget.hidden = !read
    this.formTarget.hidden = !read || prompting(state)
    this.stationForm.render(state)
    const notice = inSection(state?.notice, "set", state) ? sayNotice(state.notice, "skypost.station.notices", "set_notices", "notices") : ""
    this.messageTarget.hidden = !notice
    this.messageTarget.textContent = notice
    this.messageTarget.classList.toggle("is-good", state?.notice?.key === "saved")
    if (!read) return
    const idle = state.phase === "ready" && !state.refusedOnDevice
    const count = this.stationForm.button
    this.fieldsTarget.disabled = !idle
    this.saveTarget.hidden = state.refusedOnDevice
    this.saveTarget.disabled = !idle || !count
    this.saveTarget.textContent = count ?? this.saveTarget.dataset.label
  }
}
