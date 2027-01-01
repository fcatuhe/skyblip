import { sharedJournal } from "#skyblip/journal"
import { CaptureCard } from "controllers/briefing/capture_card"
import { DeviceController } from "controllers/briefing/device"
import { say } from "controllers/briefing/words"

export default class extends DeviceController {
  static targets = ["capture", "captureState", "captureFields", "captureProfile", "captureArm", "captureStop", "captureMessage",
                    "captureSendSection", "captureSend", "captureDownload", "captureProgress", "captureProgressBar", "captureProgressText", "captureSendMessage",
                    "report", "reportMessage"]

  connect() {
    this.captureCard = new CaptureCard(this)
    super.connect()
  }

  disconnect() {
    this.captureCard.disconnect()
    super.disconnect()
  }

  get token() {
    return document.querySelector('meta[name="csrf-token"]')?.content ?? null
  }

  arm(event) {
    event.preventDefault()
    this.captureCard.arm(this.captureProfileTarget.value)
  }

  stop() {
    this.unit.updater.orderCapture("stop")
  }

  send() {
    return this.captureCard.send()
  }

  download() {
    return this.captureCard.download()
  }

  async report() {
    const journal = sharedJournal()
    journal.record("device.diagnosed", { dump: this.unit.state.dump }, { device: this.slugValue })
    const sent = await journal.flush()
    this.reported = { key: sent ? "sent" : "not_sent", good: sent, values: { code: journal.supportCode } }
    this.render()
  }

  render() {
    const unit = this.unit
    const state = unit?.state ?? null
    if (this.hasCaptureTarget) this.captureCard.render(unit, state)
    this.#report(unit, state)
  }

  #report(unit, state) {
    this.reportTarget.hidden = !(unit?.linked ?? false) || !unit.can("diagnostics") || !state?.dump
    this.reportMessageTarget.hidden = !this.reported
    this.reportMessageTarget.textContent = this.reported ? say(`report.${this.reported.key}`, this.reported.values) : ""
    this.reportMessageTarget.classList.toggle("is-good", this.reported?.good === true)
  }
}
