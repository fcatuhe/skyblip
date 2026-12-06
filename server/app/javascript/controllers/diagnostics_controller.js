import { Controller } from "@hotwired/stimulus"
import { joinFleet } from "#skyblip/fleet"
import { sendCapture } from "#skyblip/capture_upload"
import { sharedJournal } from "#skyblip/journal"
import { startedText } from "controllers/briefing/facts"
import { inSection, prompting } from "controllers/briefing/notices"
import { span } from "controllers/briefing/span"
import { say, sayCount, sayNotice } from "controllers/briefing/words"

const CAPTURE_NOTICES = ["capture_notices", "notices"]
const CAPTURE_DONE = new Set(["capture_armed", "capture_stopped"])
const CAPTURE_TICK_MS = 30_000

export default class extends Controller {
  static targets = ["capture", "captureState", "captureFields", "captureProfile", "captureArm", "captureStop", "captureMessage",
                    "captureSendSection", "captureSend", "captureProgress", "captureProgressBar", "captureProgressText", "captureSendMessage",
                    "report", "reportMessage"]
  static values = { slug: String }

  connect() {
    this.session = joinFleet(() => this.#render())
    this.fleet = this.session.fleet
    this.#render()
  }

  disconnect() {
    clearInterval(this.captureTicker)
    this.session.leave()
  }

  get unit() {
    return this.fleet.unit(this.slugValue)
  }

  arm(event) {
    event.preventDefault()
    this.unit.updater.orderCapture(this.captureProfileTarget.value)
  }

  stop() {
    this.unit.updater.orderCapture("stop")
  }

  async send() {
    const { updater } = this.unit
    const journal = sharedJournal()
    this.sending = { key: "uploading" }
    const fetched = await updater.fetchCapture()
    if (!fetched) {
      this.sending = updater.state.notice ? null : { key: "empty" }
      return this.#render()
    }
    this.sending = { key: "uploading" }
    this.#render()
    try {
      await sendCapture({ url: this.captureSendTarget.dataset.url, fetched, browser: journal.browser, token: this.#token() })
      this.sending = { key: "sent", good: true, values: { code: journal.supportCode } }
    } catch (error) {
      this.sending = { key: "not_sent", values: { detail: error.message } }
    }
    this.#render()
  }

  async report() {
    const journal = sharedJournal()
    journal.record("device.diagnosed", { dump: this.unit.state.dump }, { device: this.slugValue })
    const sent = await journal.flush()
    this.reported = { key: sent ? "sent" : "not_sent", good: sent, values: { code: journal.supportCode } }
    this.#render()
  }

  #token() {
    return document.querySelector('meta[name="csrf-token"]')?.content ?? null
  }

  #render() {
    const unit = this.unit
    this.#capture(unit, unit?.state ?? null)
    this.#report(unit, unit?.state ?? null)
  }

  #capture(unit, state) {
    const linked = unit?.linked ?? false
    this.captureTarget.hidden = !linked || !state?.capture || prompting(state)
    const notice = inSection(state?.notice, "capture", state) ? sayNotice(state.notice, ...CAPTURE_NOTICES) : ""
    this.captureMessageTarget.hidden = !notice
    this.captureMessageTarget.textContent = notice
    this.captureMessageTarget.classList.toggle("is-good", CAPTURE_DONE.has(state?.notice?.key))
    if (this.captureTarget.hidden) return
    const airborne = state.status?.flight === "airborne"
    const idle = state.phase === "ready" && !airborne && !state.refusedOnDevice
    const armed = state.capture.armed
    this.#captureState(state.capture)
    this.captureFieldsTarget.hidden = armed
    this.captureFieldsTarget.disabled = !idle
    this.captureArmTarget.disabled = !idle
    this.captureArmTarget.hidden = armed || state.refusedOnDevice
    this.captureArmTarget.textContent = airborne ? say("words.locked") : this.captureArmTarget.dataset.label
    this.captureStopTarget.disabled = !idle
    this.captureStopTarget.hidden = !armed || airborne || state.refusedOnDevice
    this.#captureSend(state, idle)
  }

  #captureState(capture) {
    if (capture?.armed && !this.captureTicker) this.captureTicker = setInterval(() => this.#captureState(this.unit?.state?.capture), CAPTURE_TICK_MS)
    if (!capture?.armed) this.captureTicker = clearInterval(this.captureTicker)
    if (!capture) return
    const lines = capture.armed
      ? [say("capture.running", {
          profile: say(`capture.profile_names.${capture.profile}`), records: capture.records, keeps: span(capture.keeps),
          elapsed: span(Math.max(60, (Date.now() - capture.startedAt) / 1000)), since: startedText(capture.startedAt),
        })]
      : [say("capture.idle"), say("capture.price", { full: span(capture.keepsFull), run: span(capture.keepsPowerRun) }),
         capture.keepsModeS > 0 ? say("capture.price_mode_s", { mode_s: span(capture.keepsModeS) }) : null,
         capture.evictsFlights > 0 ? sayCount("capture.erases", capture.evictsFlights) : null]
    this.captureStateTarget.textContent = lines.filter(Boolean).join(" ")
  }

  #captureSend(state, idle) {
    const fetching = state.fetching
    this.captureSendSectionTarget.hidden = !state.capture || state.capture.armed
    this.captureSendTarget.disabled = !idle || Boolean(fetching) || this.sending?.key === "uploading"
    this.captureProgressTarget.hidden = !fetching
    if (fetching) {
      this.captureProgressBarTarget.max = fetching.total ?? 1
      this.captureProgressBarTarget.value = fetching.at
      this.captureProgressTextTarget.textContent = say("capture.fetching", { at: fetching.at, total: fetching.total ?? "?" })
    }
    const unread = inSection(state.notice, "fetch", state) ? { key: "not_read", values: { detail: state.notice.key } } : null
    const sending = fetching ? null : unread ?? this.sending
    this.captureSendMessageTarget.hidden = !sending
    this.captureSendMessageTarget.textContent = sending ? say(`capture.${sending.key}`, sending.values) : ""
    this.captureSendMessageTarget.classList.toggle("is-good", sending?.good === true)
  }

  #report(unit, state) {
    this.reportTarget.hidden = !(unit?.linked ?? false) || !state?.dump || prompting(state)
    this.reportMessageTarget.hidden = !this.reported
    this.reportMessageTarget.textContent = this.reported ? say(`report.${this.reported.key}`, this.reported.values) : ""
    this.reportMessageTarget.classList.toggle("is-good", this.reported?.good === true)
  }
}
