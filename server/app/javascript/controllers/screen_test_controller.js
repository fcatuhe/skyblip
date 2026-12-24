import { profileOf } from "#skyblip/capture_upload"
import { localStorageOrNull, sharedJournal } from "#skyblip/journal"
import { drawSending, sendFetched } from "controllers/briefing/capture_send"
import { DeviceController } from "controllers/briefing/device"
import { inSection } from "controllers/briefing/notices"
import { SCREEN_TEST_RECORDS_MAX, UNCOUNTED_DRIVES, answeredAll, answersIn, fillAnswers, furthest, missingQuestions, nextAction, sayAction, sayUnderWay, screenRunOf, wayOnGlass, waysShown } from "controllers/briefing/screen_test"
import { say, sayNotice } from "controllers/briefing/words"

const GOOD_NOTICES = new Set(["capture_stopped"])
const SAID_BY_THE_STATE = new Set(["screen_test_armed"])
const SENDABLE = new Set(["send", "stopped_send", "stopped_before"])

export default class extends DeviceController {
  static targets = ["panel", "state", "message", "start", "stop", "way", "reference", "underWay", "sendSection", "progress", "progressBar", "progressText", "sendMessage", "send"]

  connect() {
    this.run = 0
    this.look = 0
    this.started = false
    this.watched = false
    this.reached = null
    this.reference = false
    this.drives = UNCOUNTED_DRIVES
    this.sending = null
    this.scrolledToMissing = false
    this.#forgetCapture()
    this.storage = localStorageOrNull("it will not keep a screen test's answers across a reload")
    super.connect()
  }

  disconnect() {
    this.run++
    super.disconnect()
  }

  start() {
    this.run++
    this.panelTarget.reset()
    this.started = true
    this.watched = false
    this.reached = null
    this.reference = false
    this.drives = UNCOUNTED_DRIVES
    this.sending = null
    this.scrolledToMissing = false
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
    const run = this.run
    const answers = answersIn(this.panelTarget, waysShown(null, true, this.reached, this.drives))
    this.sending = { key: "uploading" }
    this.render()
    const fetched = this.fetched ?? await this.#fetchScreenTest()
    if (run !== this.run) return
    const result = fetched ? await this.#sendWith(fetched, answers) : { key: "empty" }
    if (run !== this.run) return
    this.sending = result
    if (this.sending.good) this.#remember({ session: fetched.session.session, kept: true, answered: true })
    this.render()
  }

  render() {
    const unit = this.unit
    const state = unit?.state
    if (!unit?.linked) {
      this.started = false
      if (this.looking) this.look++
      this.looking = false
      this.looked = false
    }
    this.panelTarget.hidden = !unit?.linked || !state?.capture || !state?.status
    if (this.panelTarget.hidden) return
    const step = state.status.screenTest
    this.watched = this.watched || Boolean(step)
    if (step) this.drives = state.status.screenDrives ?? UNCOUNTED_DRIVES
    this.reached = step === "electrical" ? null : furthest(this.reached, step, this.drives)
    this.reference = state.status.screenReference || (step !== "electrical" && this.reference)
    const ended = this.watched && !step
    if (!ended) this.scrolledToMissing = false
    const armed = !ended && !step && state.capture.armed
    const starting = !ended && !step && ((this.started && state.notice?.key === "screen_test_armed") || (armed && state.capture.profile === "screen"))
    const other = armed && !starting
    const busy = Boolean(step) || starting || other
    const sent = this.sending?.good === true
    const shown = waysShown(step, ended, this.reached, this.drives)
    const answers = answersIn(this.panelTarget, shown)
    const next = nextAction({ asking: this.#asking(state), ended, sent, step, starting, other, reached: this.reached, answers, reference: this.reference, drives: this.drives })
    const idle = state.phase === "ready" && state.status.flight !== "airborne" && !state.refusedOnDevice
    if (idle && !step && !state.capture.armed && !this.looking && !this.keeping && !this.looked && !this.kept?.saved && (ended || (!this.watched && !this.started))) {
      this.#lookBack()
      if (this.unit?.state !== state) return
    }
    const transferring = this.looking || this.keeping || this.sending?.key === "uploading"
    this.startTarget.hidden = busy || (ended && !sent && !this.kept?.saved)
    this.startTarget.disabled = !idle || transferring
    this.stopTarget.hidden = !busy
    this.stopTarget.textContent = say(other ? "screen_test.stop_capture" : "screen_test.stop")
    this.stopTarget.disabled = !idle
    this.stateTarget.textContent = sayAction(next)
    this.#message(state)
    const due = sent ? [] : ended ? shown : shown.includes(step) ? shown.slice(0, shown.indexOf(step)) : []
    const firstMissing = this.#ways(step, shown, next, missingQuestions(answers, due, this.reference))
    if (ended && !sent && firstMissing && !this.scrolledToMissing) {
      this.scrolledToMissing = true
      firstMissing.scrollIntoView?.({ behavior: "smooth", block: "center" })
    }
    this.sendSectionTarget.hidden = !ended
    this.sendTarget.disabled = !idle || !SENDABLE.has(next.key) || Boolean(state.fetching) || transferring
    drawSending({ progress: this.progressTarget, bar: this.progressBarTarget, text: this.progressTextTarget, message: this.sendMessageTarget }, state, this.sending ?? this.kept)
  }

  async #lookBack() {
    const run = this.run
    const look = this.look
    this.looking = true
    const fetched = await this.#fetchScreenTest()
    if (run !== this.run || look !== this.look) return
    this.looking = false
    if (fetched) {
      if (!this.watched) this.#restore(fetched.lines)
      await this.#keep(fetched, run)
      if (run !== this.run) return
    }
    this.looked = true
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

  async #keep(fetched, run) {
    const session = fetched.session.session
    const saved = this.#saved()
    const ours = saved?.session === session || saved?.session === null
    if (ours) fillAnswers(this.panelTarget, saved)
    this.fetched = fetched
    if (ours && saved.kept) {
      this.kept = { key: "kept", saved: true, good: false }
      if (saved.answered) this.sending = { key: "sent", saved: true, good: true, values: { code: sharedJournal().supportCode } }
      return
    }
    const ways = waysShown(null, true, this.reached, this.drives)
    const answers = answersIn(this.panelTarget, ways)
    this.keeping = true
    this.render()
    const kept = await this.#sendWith(fetched, answers, "kept")
    if (run !== this.run) return
    this.keeping = false
    this.kept = kept
    if (!this.kept.saved) return
    const answered = answeredAll(answers, ways, this.reference)
    this.#remember({ session, kept: true, answered })
    if (answered) this.sending = { ...this.kept, key: "sent", good: true }
  }

  #sendWith(fetched, { scores, observations }, key = "sent") {
    const token = document.querySelector('meta[name="csrf-token"]')?.content ?? null
    return sendFetched(fetched, { url: this.panelTarget.dataset.url, token, scores, observations, key })
  }

  #forgetCapture() {
    this.look++
    this.fetched = null
    this.kept = null
    this.looking = false
    this.keeping = false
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

  #ways(step, shown, next, missing) {
    const missingKeys = new Set(missing.map(({ way, question }) => `${way}:${question}`))
    let firstMissing = null
    for (const way of this.wayTargets) {
      const name = way.dataset.way
      way.hidden = !shown.includes(name)
      way.querySelector(":scope > legend").textContent = wayOnGlass(name, this.drives)
      way.classList.toggle("is-current", name === step)
      for (const question of way.querySelectorAll("fieldset.unit-screen-question")) {
        const unanswered = !way.hidden && missingKeys.has(`${name}:${question.dataset.question}`)
        question.classList.toggle("is-missing", unanswered)
        if (unanswered && !firstMissing) firstMissing = question
      }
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
    return firstMissing
  }

  #message(state) {
    const notice = state.notice
    const shown = inSection(notice, "capture", state) && !SAID_BY_THE_STATE.has(notice.key)
    this.messageTarget.hidden = !shown
    this.messageTarget.textContent = shown ? sayNotice(notice, "capture_notices", "notices") : ""
    this.messageTarget.classList.toggle("is-good", GOOD_NOTICES.has(notice?.key))
  }
}
