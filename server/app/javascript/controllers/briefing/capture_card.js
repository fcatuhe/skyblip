import { sendCapture } from "#skyblip/capture_upload"
import { sharedJournal } from "#skyblip/journal"
import { startedText } from "controllers/briefing/facts"
import { inSection } from "controllers/briefing/notices"
import { span } from "controllers/briefing/span"
import { say, sayCount, sayNotice } from "controllers/briefing/words"

const CAPTURE_NOTICES = ["capture_notices", "notices"]
const CAPTURE_DONE = new Set(["capture_armed", "capture_stopped"])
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
    const { updater } = this.#controller.unit
    const journal = sharedJournal()
    this.#sending = { key: "uploading" }
    const fetched = await updater.fetchCapture()
    if (!fetched) {
      this.#sending = updater.state.notice ? null : { key: "empty" }
      return this.#controller.render()
    }
    this.#controller.render()
    try {
      await sendCapture({ url: this.#controller.captureSendTarget.dataset.url, fetched, browser: journal.browser, token: this.#controller.token })
      this.#sending = { key: "sent", good: true, values: { code: journal.supportCode } }
    } catch (error) {
      this.#sending = { key: "not_sent", values: { detail: error.message } }
    }
    this.#controller.render()
  }

  render(unit, state, prompting) {
    const c = this.#controller
    const linked = unit?.linked ?? false
    c.captureTarget.hidden = !linked || !state?.capture || prompting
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
    const lines = capture.armed
      ? [say("capture.running", {
          profile: say(`capture.profile_names.${capture.profile}`), records: capture.records, keeps: span(capture.keeps),
          elapsed: span(Math.max(60, (Date.now() - capture.startedAt) / 1000)), since: startedText(capture.startedAt),
        })]
      : [say("capture.idle"), say("capture.price", { full: span(capture.keepsFull), run: span(capture.keepsPowerRun) }),
         capture.keepsModeS > 0 ? say("capture.price_mode_s", { mode_s: span(capture.keepsModeS) }) : null,
         capture.evictsFlights > 0 ? sayCount("capture.erases", capture.evictsFlights) : null]
    this.#controller.captureStateTarget.textContent = lines.filter(Boolean).join(" ")
  }

  #sendSection(state, idle) {
    const c = this.#controller
    const fetching = state.fetching
    c.captureSendSectionTarget.hidden = !state.capture || state.capture.armed
    c.captureSendTarget.disabled = !idle || Boolean(fetching) || this.#sending?.key === "uploading"
    c.captureProgressTarget.hidden = !fetching
    if (fetching) {
      c.captureProgressBarTarget.max = fetching.total ?? 1
      c.captureProgressBarTarget.value = fetching.at
      c.captureProgressTextTarget.textContent = say("capture.fetching", { at: fetching.at, total: fetching.total ?? "?" })
    }
    const unread = inSection(state.notice, "fetch", state) ? { key: "not_read", values: { detail: state.notice.key } } : null
    const sending = fetching ? null : unread ?? this.#sending
    c.captureSendMessageTarget.hidden = !sending
    c.captureSendMessageTarget.textContent = sending ? say(`capture.${sending.key}`, sending.values) : ""
    c.captureSendMessageTarget.classList.toggle("is-good", sending?.good === true)
  }
}
