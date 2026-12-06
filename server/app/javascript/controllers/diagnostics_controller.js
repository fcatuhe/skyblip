import { Controller } from "@hotwired/stimulus"
import { joinFleet } from "#skyblip/fleet"
import { sharedJournal } from "#skyblip/journal"
import { CaptureCard } from "controllers/briefing/capture_card"
import { prompting } from "controllers/briefing/notices"
import { say } from "controllers/briefing/words"

export default class extends Controller {
  static targets = ["capture", "captureState", "captureFields", "captureProfile", "captureArm", "captureStop", "captureMessage",
                    "captureSendSection", "captureSendHint", "captureSend", "captureProgress", "captureProgressBar", "captureProgressText", "captureSendMessage",
                    "screenTest", "screenTestState", "screenWays", "report", "reportMessage"]
  static values = { slug: String }

  connect() {
    this.captureCard = new CaptureCard(this)
    this.session = joinFleet(() => this.render())
    this.fleet = this.session.fleet
    this.render()
  }

  disconnect() {
    this.captureCard.disconnect()
    this.session.leave()
  }

  get unit() {
    return this.fleet.unit(this.slugValue)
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

  scoreScreen({ params: { way }, target }) {
    this.captureCard.score(way, target.value)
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
    this.captureCard.render(unit, state, prompting(state))
    this.#report(unit, state)
  }

  #report(unit, state) {
    this.reportTarget.hidden = !(unit?.linked ?? false) || !state?.dump || prompting(state)
    this.reportMessageTarget.hidden = !this.reported
    this.reportMessageTarget.textContent = this.reported ? say(`report.${this.reported.key}`, this.reported.values) : ""
    this.reportMessageTarget.classList.toggle("is-good", this.reported?.good === true)
  }
}
