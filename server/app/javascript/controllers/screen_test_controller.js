import { Controller } from "@hotwired/stimulus"
import { joinFleet } from "#skyblip/fleet"
import { drawSending, sendLastCapture } from "controllers/briefing/capture_send"
import { inSection } from "controllers/briefing/notices"
import { answeredAll, answersIn, screenStateText, waysShown } from "controllers/briefing/screen_test"
import { startedText } from "controllers/briefing/facts"
import { say, sayNotice } from "controllers/briefing/words"

const GOOD_NOTICES = new Set(["screen_test_armed", "capture_stopped"])

export default class extends Controller {
  static targets = ["panel", "state", "message", "start", "stop", "way", "sendSection", "progress", "progressBar", "progressText", "sendMessage", "send"]
  static values = { slug: String }

  connect() {
    this.step = null
    this.watched = false
    this.sending = null
    this.session = joinFleet(() => this.render())
    this.fleet = this.session.fleet
    this.render()
  }

  disconnect() {
    this.session.leave()
  }

  get unit() {
    return this.fleet.unit(this.slugValue)
  }

  start() {
    this.panelTarget.reset()
    this.watched = false
    this.sending = null
    this.unit.updater.orderCapture("screen")
  }

  stop() {
    this.unit.updater.orderCapture("stop")
  }

  answer() {
    this.render()
  }

  async send(event) {
    event.preventDefault()
    const { scores, observations } = answersIn(this.panelTarget)
    const token = document.querySelector('meta[name="csrf-token"]')?.content ?? null
    this.sending = { key: "uploading" }
    this.render()
    this.sending = await sendLastCapture(this.unit.updater, { url: this.panelTarget.dataset.url, token, scores, observations })
    this.render()
  }

  render() {
    const unit = this.unit
    const state = unit?.state
    this.panelTarget.hidden = !unit?.linked || !state?.capture
    if (this.panelTarget.hidden) return
    const capture = state.capture
    const step = state.status?.screenTest ?? null
    if (this.step && !step) unit.updater.readDiagnostics()
    this.step = step
    this.watched = this.watched || Boolean(step)
    const done = this.watched && !step && !capture.armed
    const idle = state.phase === "ready" && state.status?.flight !== "airborne" && !state.refusedOnDevice
    this.startTarget.hidden = capture.armed
    this.startTarget.disabled = !idle
    this.stopTarget.hidden = !capture.armed
    this.stopTarget.disabled = !idle
    this.#state(capture, step, done)
    this.#message(state, done)
    const shown = waysShown(step, done)
    for (const way of this.wayTargets) {
      way.hidden = !shown.includes(way.dataset.way)
      way.classList.toggle("is-current", way.dataset.way === step)
    }
    this.sendSectionTarget.hidden = !done
    const answers = answersIn(this.panelTarget)
    this.sendTarget.disabled = !idle || !answeredAll(answers) || Boolean(state.fetching) || this.sending?.key === "uploading" || this.sending?.good === true
    drawSending({ progress: this.progressTarget, bar: this.progressBarTarget, text: this.progressTextTarget, message: this.sendMessageTarget }, state, this.sending)
  }

  #state(capture, step, done) {
    const running = capture.armed && capture.profile === "screen" && !step
    this.stateTarget.textContent = running ? say("capture.screen_running", { since: startedText(capture.startedAt) }) : screenStateText(step, done)
  }

  #message(state, done) {
    const notice = state.notice
    const shown = inSection(notice, "capture", state) && !(done && notice.key === "screen_test_armed")
    this.messageTarget.hidden = !shown
    this.messageTarget.textContent = shown ? sayNotice(notice, "capture_notices", "notices") : ""
    this.messageTarget.classList.toggle("is-good", GOOD_NOTICES.has(notice?.key))
  }
}
