import { Controller } from "@hotwired/stimulus"
import { joinFleet } from "#skyblip/fleet"
import { drawSending, sendLastCapture } from "controllers/briefing/capture_send"
import { inSection } from "controllers/briefing/notices"
import { UNCOUNTED_DRIVES, answersIn, furthest, nextAction, sayAction, sayUnderWay, wayOnGlass, waysShown } from "controllers/briefing/screen_test"
import { say, sayNotice } from "controllers/briefing/words"

const GOOD_NOTICES = new Set(["capture_stopped"])
const SAID_BY_THE_STATE = new Set(["screen_test_armed"])
const SENDABLE = new Set(["send", "stopped_send", "stopped_before"])

export default class extends Controller {
  static targets = ["panel", "state", "message", "start", "stop", "way", "reference", "underWay", "sendSection", "progress", "progressBar", "progressText", "sendMessage", "send"]
  static values = { slug: String }

  connect() {
    this.started = false
    this.watched = false
    this.reached = null
    this.reference = false
    this.drives = UNCOUNTED_DRIVES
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
    this.started = true
    this.watched = false
    this.reached = null
    this.reference = false
    this.drives = UNCOUNTED_DRIVES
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
    const { scores, observations } = answersIn(this.panelTarget, waysShown(null, true, this.reached))
    const token = document.querySelector('meta[name="csrf-token"]')?.content ?? null
    this.sending = { key: "uploading" }
    this.render()
    this.sending = await sendLastCapture(this.unit.updater, { url: this.panelTarget.dataset.url, token, scores, observations })
    this.render()
  }

  render() {
    const unit = this.unit
    const state = unit?.state
    if (!unit?.linked) this.started = false
    this.panelTarget.hidden = !unit?.linked || !state?.capture || !state?.status
    if (this.panelTarget.hidden) return
    const step = state.status.screenTest
    this.watched = this.watched || Boolean(step)
    this.reached = step === "electrical" ? null : furthest(this.reached, step)
    this.reference = state.status.screenReference || (step !== "electrical" && this.reference)
    if (step) this.drives = state.status.screenDrives ?? UNCOUNTED_DRIVES
    const ended = this.watched && !step
    const armed = !ended && !step && state.capture.armed
    const starting = !ended && !step && ((this.started && state.notice?.key === "screen_test_armed") || (armed && state.capture.profile === "screen"))
    const other = armed && !starting
    const busy = Boolean(step) || starting || other
    const sent = this.sending?.good === true
    const shown = waysShown(step, ended, this.reached)
    const answers = answersIn(this.panelTarget, shown)
    const next = nextAction({ asking: this.#asking(state), ended, sent, step, starting, other, reached: this.reached, answers, reference: this.reference, drives: this.drives })
    const idle = state.phase === "ready" && state.status.flight !== "airborne" && !state.refusedOnDevice
    this.startTarget.hidden = busy || (ended && !sent)
    this.startTarget.disabled = !idle
    this.stopTarget.hidden = !busy
    this.stopTarget.textContent = say(other ? "screen_test.stop_capture" : "screen_test.stop")
    this.stopTarget.disabled = !idle
    this.stateTarget.textContent = sayAction(next)
    this.#message(state)
    this.#ways(step, shown, next)
    this.sendSectionTarget.hidden = !ended
    this.sendTarget.disabled = !idle || !SENDABLE.has(next.key) || Boolean(state.fetching) || this.sending?.key === "uploading"
    drawSending({ progress: this.progressTarget, bar: this.progressBarTarget, text: this.progressTextTarget, message: this.sendMessageTarget }, state, this.sending)
  }

  #asking(state) {
    if (state.task !== "capture" || !["asking", "confirming"].includes(state.phase)) return null
    return state.asked?.profile === "stop" ? "confirm_stop" : "confirm_start"
  }

  #ways(step, shown, next) {
    for (const way of this.wayTargets) {
      way.hidden = !shown.includes(way.dataset.way)
      way.querySelector(":scope > legend").textContent = wayOnGlass(way.dataset.way, this.drives)
      way.classList.toggle("is-current", way.dataset.way === step)
    }
    for (const question of this.referenceTargets) {
      question.hidden = !this.reference
      question.disabled = !this.reference
    }
    for (const under of this.underWayTargets) {
      const said = under.dataset.way === next.way ? sayUnderWay(next) : ""
      under.hidden = !said
      under.textContent = said
    }
  }

  #message(state) {
    const notice = state.notice
    const shown = inSection(notice, "capture", state) && !SAID_BY_THE_STATE.has(notice.key)
    this.messageTarget.hidden = !shown
    this.messageTarget.textContent = shown ? sayNotice(notice, "capture_notices", "notices") : ""
    this.messageTarget.classList.toggle("is-good", GOOD_NOTICES.has(notice?.key))
  }
}
