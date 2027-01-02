import { downloadLastCapture, drawSending, sendLastCapture } from "controllers/briefing/capture_send"
import { startedText } from "controllers/briefing/facts"
import { inSection } from "controllers/briefing/notices"
import { span } from "controllers/briefing/span"
import { say, sayCount, sayNotice } from "controllers/briefing/words"

const CAPTURE_NOTICES = ["capture_notices", "notices"]
const CAPTURE_DONE = new Set(["capture_armed", "capture_stopped", "screen_test_armed"])
const CAPTURE_TICK_MS = 30_000

export class CaptureCard {
  #controller
  #ticker = null
  #sending = null

  constructor(controller) {
    this.#controller = controller
  }

  disconnect() {
    this.#ticker = clearInterval(this.#ticker)
  }

  arm(profile) {
    this.#controller.unit.updater.orderCapture(profile)
  }

  async send() {
    this.#sending = { key: "uploading" }
    this.#controller.render()
    this.#sending = await sendLastCapture(this.#controller.unit.updater, { url: this.#controller.captureSendTarget.dataset.url, token: this.#controller.token })
    this.#controller.render()
  }

  async download() {
    this.#sending = null
    this.#controller.render()
    this.#sending = await downloadLastCapture(this.#controller.unit.updater)
    this.#controller.render()
  }

  render(unit, state) {
    const c = this.#controller
    const linked = unit?.linked ?? false
    c.captureTarget.hidden = !linked || !unit.can("capture") || !state?.capture
    const notice = inSection(state?.notice, "capture", state) ? sayNotice(state.notice, ...CAPTURE_NOTICES) : ""
    c.captureMessageTarget.hidden = !notice
    c.captureMessageTarget.textContent = notice
    c.captureMessageTarget.classList.toggle("is-good", CAPTURE_DONE.has(state?.notice?.key))
    if (c.captureTarget.hidden) return
    const airborne = state.status?.flight === "airborne"
    const idle = state.phase === "ready" && !airborne && !state.refusedOnDevice
    const armed = state.capture.armed
    this.#state(state.capture)
    c.captureFieldsTarget.hidden = armed
    c.captureFieldsTarget.disabled = !idle
    c.captureArmTarget.disabled = !idle
    c.captureArmTarget.hidden = armed || state.refusedOnDevice
    c.captureArmTarget.textContent = airborne ? say("words.locked") : c.captureArmTarget.dataset.label
    c.captureStopTarget.disabled = !idle
    c.captureStopTarget.hidden = !armed || airborne || state.refusedOnDevice
    this.#sendSection(state, idle)
  }

  #state(capture) {
    if (capture?.armed && !this.#ticker) this.#ticker = setInterval(() => this.#state(this.#controller.unit?.state?.capture), CAPTURE_TICK_MS)
    if (!capture?.armed) this.#ticker = clearInterval(this.#ticker)
    if (!capture) return
    const since = startedText(capture.startedAt)
    const lines = capture.armed && capture.profile === "screen" ? [say("capture.screen_running", { since })]
      : capture.armed
        ? [say("capture.running", {
            profile: say(`capture.profile_names.${capture.profile}`), records: capture.records, keeps: span(capture.keeps),
            elapsed: span(Math.max(60, (Date.now() - capture.startedAt) / 1000)), since,
          })]
        : [say("capture.idle"), say("capture.price", { full: span(capture.keepsFull), run: span(capture.keepsPowerRun) }),
           capture.keepsModeS > 0 ? say("capture.price_mode_s", { mode_s: span(capture.keepsModeS) }) : null,
           capture.evictsFlights > 0 ? sayCount("capture.erases", capture.evictsFlights) : null]
    this.#controller.captureStateTarget.textContent = lines.filter(Boolean).join(" ")
  }

  #sendSection(state, idle) {
    const c = this.#controller
    const busy = !idle || Boolean(state.fetching) || this.#sending?.key === "uploading"
    c.captureSendSectionTarget.hidden = !state.capture || state.capture.armed
    c.captureSendTarget.disabled = busy
    c.captureDownloadTarget.disabled = busy
    drawSending({ progress: c.captureProgressTarget, bar: c.captureProgressBarTarget, text: c.captureProgressTextTarget, message: c.captureSendMessageTarget }, state, this.#sending)
  }
}
