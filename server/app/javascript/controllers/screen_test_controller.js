import { Controller } from "@hotwired/stimulus"
import { profileOf } from "#skyblip/capture_upload"
import { joinFleet } from "#skyblip/fleet"
import { localStorageOrNull, sharedJournal } from "#skyblip/journal"
import { drawSending, sendFetched } from "controllers/briefing/capture_send"
import { inSection } from "controllers/briefing/notices"
import { SCREEN_TEST_RECORDS_MAX, UNCOUNTED_DRIVES, answeredAll, answersIn, fillAnswers, furthest, nextAction, sayAction, sayUnderWay, screenRunOf, wayOnGlass, waysShown } from "controllers/briefing/screen_test"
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
    this.#forgetCapture()
    this.storage = localStorageOrNull("it will not keep a screen test's answers across a reload")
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
    this.#forgetCapture()
    this.storage?.setItem(this.#storageKey, JSON.stringify({ session: null }))
    this.unit.updater.orderCapture("screen")
  }

  stop() {
    this.unit.updater.orderCapture("stop")
  }

  answer() {
    this.#remember(answersIn(this.panelTarget))
    this.render()
  }

  async send(event) {
    event.preventDefault()
    const answers = answersIn(this.panelTarget, waysShown(null, true, this.reached))
    this.sending = { key: "uploading" }
    this.render()
    const fetched = this.fetched ?? await this.#fetchScreenTest()
    this.sending = fetched ? await this.#sendWith(fetched, answers) : { key: "empty" }
    if (this.sending.good) this.#remember({ session: fetched.session.session, kept: true, answered: true })
    this.render()
  }

  render() {
    const unit = this.unit
    const state = unit?.state
    if (!unit?.linked) {
      this.started = false
      this.looked = false
    }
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
    if (idle && !step && !state.capture.armed && !this.looking && !this.looked && !this.kept?.good && (ended || (!this.watched && !this.started))) this.#lookBack()
    this.startTarget.hidden = busy || (ended && !sent && !this.kept?.good)
    this.startTarget.disabled = !idle
    this.stopTarget.hidden = !busy
    this.stopTarget.textContent = say(other ? "screen_test.stop_capture" : "screen_test.stop")
    this.stopTarget.disabled = !idle
    this.stateTarget.textContent = sayAction(next)
    this.#message(state)
    this.#ways(step, shown, next)
    this.sendSectionTarget.hidden = !ended
    this.sendTarget.disabled = !idle || !SENDABLE.has(next.key) || Boolean(state.fetching) || this.sending?.key === "uploading"
    drawSending({ progress: this.progressTarget, bar: this.progressBarTarget, text: this.progressTextTarget, message: this.sendMessageTarget }, state, this.sending ?? this.kept)
  }

  async #lookBack() {
    this.looking = true
    const fetched = await this.#fetchScreenTest()
    this.looking = false
    this.looked = true
    if (fetched) {
      if (!this.watched) this.#restore(fetched.lines)
      await this.#keep(fetched)
    }
    this.render()
  }

  async #fetchScreenTest() {
    const fetched = await this.unit.updater.fetchCapture({ upTo: SCREEN_TEST_RECORDS_MAX })
    return fetched && profileOf(fetched.lines) === "screen" ? fetched : null
  }

  #restore(lines) {
    const { reached, drives } = screenRunOf(lines)
    this.watched = true
    this.reached = reached
    this.drives = drives
    this.reference = false
  }

  async #keep(fetched) {
    const session = fetched.session.session
    const saved = this.#saved()
    const ours = saved?.session === session || saved?.session === null
    if (ours) fillAnswers(this.panelTarget, saved)
    this.fetched = fetched
    if (ours && saved.kept) {
      this.kept = { key: "kept", good: true }
      if (saved.answered) this.sending = { key: "sent", good: true, values: { code: sharedJournal().supportCode } }
      return
    }
    const ways = waysShown(null, true, this.reached)
    const answers = answersIn(this.panelTarget, ways)
    this.kept = await this.#sendWith(fetched, answers, "kept")
    if (!this.kept.good) return
    const answered = answeredAll(answers, ways, this.reference)
    this.#remember({ session, kept: true, answered })
    if (answered) this.sending = { ...this.kept, key: "sent" }
  }

  #sendWith(fetched, { scores, observations }, key = "sent") {
    const token = document.querySelector('meta[name="csrf-token"]')?.content ?? null
    return sendFetched(fetched, { url: this.panelTarget.dataset.url, token, scores, observations, key })
  }

  #forgetCapture() {
    this.fetched = null
    this.kept = null
    this.looking = false
    this.looked = false
  }

  get #storageKey() {
    return `skyblip.screen_test.${this.slugValue}`
  }

  #saved() {
    return JSON.parse(this.storage?.getItem(this.#storageKey) ?? "null")
  }

  #remember(fields) {
    this.storage?.setItem(this.#storageKey, JSON.stringify({ ...this.#saved(), ...fields }))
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
