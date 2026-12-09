import { Controller } from "@hotwired/stimulus"
import { joinFleet } from "#skyblip/fleet"
import { betasIn, byCable, fitting, offerNewest, pick, picked, planFor, shelfIn, take, taken, trackOfImage } from "controllers/briefing/shelf"
import { changesSince } from "controllers/briefing/changelog"
import { imageName, productWord, runningName, trackOf } from "controllers/briefing/facts"
import { installCause, reportShown } from "#skyblip/install_report"
import { heldForLanding, inNotes, refusedHere } from "controllers/briefing/notices"
import { say, sayNotice } from "controllers/briefing/words"

const RECHECK_MS = globalThis.__skyblipTestTimings?.recheckMs ?? 5000
const KILOBYTE = 1000
const MS_PER_MINUTE = 60_000
const ESTIMATE_AFTER_SHARE = 0.05
const IMAGE_NOTES = { probation: "probation", reverted: "reverted", refused: "image_refused" }
const WORKING = new Set(["asking", "confirming", "uploading", "installing", "rebooting", "recovering"])
const UNSAID = new Set(["needs_full", "low_power"])

const busy = state => WORKING.has(state.phase) || state.image?.state === "probation" || state.image?.imu === "writing"

export default class extends Controller {
  static targets = ["channel", "channelValue", "cable", "cableRelease", "panel", "status", "progress", "bar", "progressText", "message", "report", "changes", "changeList", "install", "back", "other", "file", "release", "recovery", "recover"]
  static values = { slug: String }
  static outlets = ["glass"]

  connect() {
    this.session = joinFleet(() => this.#render())
    this.fleet = this.session.fleet
    this.framed = () => {
      this.shelfLanded = true
      this.#render()
    }
    this.element.addEventListener("turbo:frame-load", this.framed)
    this.element.addEventListener("turbo:fetch-request-error", this.framed)
    this.#render()
  }

  disconnect() {
    clearTimeout(this.recheck)
    this.element.removeEventListener("turbo:frame-load", this.framed)
    this.element.removeEventListener("turbo:fetch-request-error", this.framed)
    this.session.leave()
  }

  glassOutletConnected(glass) {
    this.glass = glass
  }

  glassOutletDisconnected() {
    this.glass = null
  }

  get unit() {
    return this.fleet.unit(this.slugValue)
  }

  get shelf() {
    return shelfIn(this.element)
  }

  get betas() {
    const known = betasIn(this.shelf)
    if (known) this.fleet.knowBetas(known)
    return this.fleet.betas
  }

  async take() {
    const option = this.shelf.selectedOptions[0]
    this.fileTarget.value = ""
    this.cablePicked = byCable(this.shelf, this.unit).includes(option)
    if (!option?.value || this.cablePicked) {
      this.unit.updater.clearImage()
      return this.#render()
    }
    await this.#taking(pick(this.unit, option))
  }

  async choose() {
    const [file] = this.fileTarget.files
    if (!file) return
    this.cablePicked = false
    if (this.shelf) this.shelf.value = ""
    await this.#taking(pick(this.unit, { value: file.name }, async () => new Uint8Array(await file.arrayBuffer())))
  }

  install() {
    if (taken(this.unit)) return
    this.estimate = null
    this.fileTarget.value = ""
    this.unit.updater.install()
  }

  recover() {
    this.unit.updater.recover()
  }

  async #taking(work) {
    this.#render()
    const { ok } = await work
    this.shelfFailed = !ok
    this.#render()
  }

  #render() {
    const unit = this.unit
    const state = unit?.state
    const shown = Boolean(state) && (unit.linked || WORKING.has(state.phase) || Boolean(state.attempt && state.phase !== "offline"))
    this.panelTarget.hidden = !shown
    clearTimeout(this.recheck)
    if (!shown) return this.glass?.hide()
    const idle = state.phase === "ready" && state.status?.flight !== "airborne"
    const asks = idle && !state.refusedOnDevice
    if (unit.linked) offerNewest(unit, this.shelf, this.betas)?.then(() => this.#render())
    this.#upgradeToFull(unit, state)
    this.#offer(unit, state, idle)
    this.#changes(unit, state)
    this.#channel(unit, busy(state))
    this.#install(unit, state, asks)
    this.recoverTarget.disabled = !asks
    this.otherTarget.hidden = busy(state)
    this.recoveryTarget.hidden = busy(state)
    const done = this.#done(state)
    this.statusTarget.textContent = this.#status(state, unit)
    this.statusTarget.classList.toggle("is-good", done)
    this.backTarget.hidden = !done
    this.fileTarget.disabled = !idle || Boolean(taken(unit))
    this.#progress(unit, state)
    this.#message(state)
    this.#glass(unit, state)
    if (state.settling) this.recheck = setTimeout(() => unit.updater.refresh(), RECHECK_MS)
  }

  #offer(unit, state, idle) {
    const shelf = this.shelf
    if (!shelf) return
    const fits = new Set(fitting(shelf, unit))
    const cable = new Set(byCable(shelf, unit))
    for (const option of shelf.options) {
      if (!option.value) continue
      option.hidden = !fits.has(option) && !cable.has(option)
      option.dataset.label ??= option.textContent
      option.textContent = cable.has(option) ? say("channel.by_cable", { name: option.dataset.label }) : option.dataset.label
    }
    shelf.disabled = !idle || (fits.size === 0 && cable.size === 0) || Boolean(taken(unit))
    const chosen = [...fits].find(option => option.value.split("/").pop() === state.file?.name)
    if (chosen) shelf.value = chosen.value
    this.releaseTarget.hidden = !chosen
    if (chosen) this.releaseTarget.href = chosen.dataset.release
  }

  #changes(unit, state) {
    const changelog = this.element.querySelector("template[data-changes]")
    const sections = changelog ? changesSince([...changelog.content.querySelectorAll("section[data-version]")], { track: trackOfImage(state.file, unit, this.betas), running: state.running, offered: state.file?.version }) : []
    const shown = sections.map(section => section.dataset.version).join(" ")
    if (shown !== this.changesShown) this.changeListTarget.replaceChildren(...sections.map(section => document.importNode(section, true)))
    this.changesShown = shown
    this.changesTarget.hidden = sections.length === 0
  }

  #channel(unit, working) {
    const planned = planFor(unit, this.shelf, this.betas)
    this.channelTarget.hidden = !this.#shelfSettled() || !planned.channel || working
    if (planned.channel) this.channelValueTarget.textContent = say(`channel.names.${planned.channel}`)
    this.channelValueTarget.classList.toggle("is-off-release", planned.channel !== "release")
    this.planned = planned
    const file = unit.state.file
    this.cableTarget.hidden = working || !(this.cablePicked || (!file && planned.say === "cable"))
    this.cableReleaseTarget.hidden = working || Boolean(file) || planned.say !== "wait"
  }

  #upgradeToFull(unit, state) {
    if (state.notice?.key !== "needs_full" || taken(unit)) return
    const base = [...(this.shelf?.options ?? [])].find(option => option.value.split("/").pop() === state.file?.name)
    const full = base && [...this.shelf.options].find(option => option.dataset.release === base.dataset.release && option.dataset.product === base.dataset.product && option.dataset.kind === "full")
    if (full) this.#taking(take(unit, full))
  }

  #install(unit, state, asks) {
    const { file, advice } = state
    const airborne = state.status?.flight === "airborne"
    this.installTarget.disabled = !asks || !file || Boolean(taken(unit)) || !this.#shelfSettled()
    const settling = state.image?.state === "probation" || state.image?.imu === "writing"
    const restoresMotionSensor = state.motionSensorWithoutFirmware && Boolean(file?.full) && file.version === state.running
    this.installTarget.hidden = state.refusedOnDevice || (WORKING.has(state.phase) && state.phase !== "asking") || settling || this.#done(state) || !this.cableTarget.hidden ||
      (state.upgrade === false && !picked(unit) && !restoresMotionSensor)
    if (airborne) this.installTarget.textContent = say("words.locked")
    else if (file) this.installTarget.textContent = say(file.full && advice === "full" ? "words.install_full" : "words.install_version", { version: imageName(file) })
    else this.installTarget.textContent = this.installTarget.dataset.label
  }

  #shelfSettled() {
    return Boolean(this.shelfLanded || this.element.querySelector("template[data-changes]"))
  }

  #done({ attempt, running, image, motionSensorWithoutFirmware }) {
    return Boolean(attempt?.restarted) && running === attempt.version && image?.state === "confirmed" && image.imu !== "writing" && !motionSensorWithoutFirmware
  }

  #status(state, unit) {
    const { phase, file, upgrade, image } = state
    const running = runningName(state.running, trackOf(state, this.betas))
    if (phase === "uploading") return say("words.sending", { version: file ? imageName(file) : "" })
    if (phase === "installing") return say("words.installing")
    if (phase === "rebooting") return `${say("words.installing")} ${say("words.reconnecting")}`
    if (phase === "recovering") return say(unit.product === "bravo" ? "notices.recovering_bravo" : "notices.recovering")
    if (image?.state === "probation") return say("words.probation", { version: running ?? image.to ?? "" })
    if (this.#done(state)) return say("words.done", { version: running })
    if (taken(unit)) return ""
    if (state.motionSensorWithoutFirmware) return say("words.motion_sensor_without_firmware", { version: running })
    if (!this.#shelfSettled()) return this.statusTarget.dataset.loading
    if (upgrade === false) return say("words.newest", { version: running })
    if (state.identityRefused && !file) return say("words.no_product")
    if (this.cablePicked) return say("channel.says.cable")
    if (!file && ["cable", "wait"].includes(this.planned?.say)) return say(`channel.says.${this.planned.say}`, { target: this.planned.target?.dataset.label ?? this.planned.target?.textContent ?? "", channel: say(`channel.names.${this.planned.channel}`) })
    if (!file && this.shelf && fitting(this.shelf, unit).length === 0) return say("words.no_image")
    return ""
  }

  #progress(unit, { phase, progress }) {
    const shown = Boolean(progress) && phase === "uploading"
    this.progressTarget.hidden = !shown
    if (!shown) return
    this.barTarget.max = progress.total
    this.barTarget.value = progress.sent
    const percent = Math.floor(100 * progress.sent / progress.total)
    const sent = say("words.sent", { percent, sent: Math.floor(progress.sent / KILOBYTE), total: Math.ceil(progress.total / KILOBYTE) })
    const minutes = this.#minutesLeft(progress)
    const left = minutes ? say("words.left", { minutes }) : say("words.estimating")
    const product = productWord(unit)
    this.progressTextTarget.replaceChildren(...[`${sent} · ${left}`, say("words.keep_close", { product }), say(unit.product === "bravo" ? "words.stops" : "words.stops_with_pad", { product })]
      .map(line => Object.assign(document.createElement("span"), { textContent: line })))
  }

  #minutesLeft({ sent, total }) {
    const now = performance.now()
    if (!this.estimate || sent < this.estimate.sent) this.estimate = { sent, at: now }
    const moved = sent - this.estimate.sent
    if (moved < total * ESTIMATE_AFTER_SHARE) return null
    const perMs = moved / (now - this.estimate.at)
    return Math.ceil((total - sent) / perMs / MS_PER_MINUTE)
  }

  #message(state) {
    const lines = []
    const { notice, image, status } = state
    const said = notice && !notice.during && !UNSAID.has(notice.key) && !refusedHere(notice, state) && !heldForLanding(notice, state) && !inNotes(notice)
    if (said) lines.push(sayNotice(notice, "notices"))
    if (this.shelfFailed) lines.push(say("notices.shelf_failed"))
    const attempted = state.attempt?.restarted ? state.attempt.version : null
    const cause = installCause({ image, report: state.installReport, running: state.running, attempted })
    if (cause) lines.push(say(`notices.install_report.${cause}`, { running: state.running, attempted }))
    else if (IMAGE_NOTES[image?.state] && image.state !== "probation") lines.push(`${say(`notices.${IMAGE_NOTES[image.state]}`)} ${image.to ?? ""}`.trim())
    if (image?.imu === "writing") lines.push(say("notices.imu_writing"))
    const lowPower = (image && !image.swapPowered) || (notice?.key === "low_power" && !notice.during)
    if (lowPower) lines.push(say("notices.low_power"))
    else if (status?.wentDarkFlat) lines.push(say("notices.went_dark_flat"))
    this.#report(state, cause)
    this.messageTarget.hidden = lines.length === 0
    const drawn = lines.join("\n")
    if (drawn === this.drawnMessage) return
    this.drawnMessage = drawn
    this.messageTarget.replaceChildren(...lines.map(line => Object.assign(document.createElement("span"), { textContent: line })))
  }

  #report(state, cause) {
    this.reportTarget.hidden = !reportShown({ image: state.image, cause })
  }

  #glass(unit, state) {
    if (!this.glass) return
    const { phase, task, file } = state
    const lamp = unit.product === "bravo"
    const product = productWord(unit)
    if (phase === "confirming" && task === "dfu") this.glass.show({ title: "FIRMWARE", prompt: "dfu", argument: file?.version ?? "", product, lamp, remembers: state.trust === "proven" })
    else if (phase === "confirming" && task === "recovery") this.glass.show({ title: "RECOVERY", prompt: "recovery", product, lamp })
    else if (task !== "set") this.glass.hide()
  }

}
