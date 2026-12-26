import { bluetoothReadiness, hasUsbLink, nameOf } from "#skyblip/fleet"
import { installCause, reportShown } from "#skyblip/install_report"
import { canReachPair, connectPair, sharedPairUpdate } from "#skyblip/pair_update"
import { partnerSlugOf } from "#skyblip/tango"
import { DeviceController } from "controllers/briefing/device"
import { changesSince } from "controllers/briefing/changelog"
import { factsOf, imageName, productWord, runningName, shortName, startedText, trackOf } from "controllers/briefing/facts"
import { heldForLanding, inNotes, refusedHere } from "controllers/briefing/notices"
import { byCable, fitting, offerNewest, pick, picked, planFor, shelfIn, take, taken, trackOfImage } from "controllers/briefing/shelf"
import { say, sayNotice } from "controllers/briefing/words"

const RECHECK_MS = globalThis.__skyblipTestTimings?.recheckMs ?? 5000
const KILOBYTE = 1000
const MS_PER_MINUTE = 60_000
const ESTIMATE_AFTER_SHARE = 0.05
const IMAGE_NOTES = { probation: "probation", reverted: "reverted", refused: "image_refused" }
const WORKING = new Set(["asking", "confirming", "uploading", "installing", "rebooting", "recovering"])
const UNSAID = new Set(["needs_full", "low_power"])

const busy = state => Boolean(state) && (WORKING.has(state.phase) || state.image?.state === "probation" || state.image?.imu === "writing")
const preview = () => document.documentElement.hasAttribute("data-turbo-preview")
const doneOf = state => Boolean(state?.attempt?.restarted) && state.running === state.attempt.version && state.image?.state === "confirmed" && state.image.imu !== "writing" && !state.motionSensorWithoutFirmware
const restoresImu = state => Boolean(state?.motionSensorWithoutFirmware && state.file?.full && state.file.version === state.running)
const needsUpdate = state => Boolean(state?.file) && (state.upgrade === true || restoresImu(state))

export default class extends DeviceController {
  static targets = [
    "channel", "channelValue", "cable", "cableRelease", "panel", "primaryName", "doneActions", "extras", "extrasTitle", "status", "progress", "bar", "progressText",
    "message", "report", "changes", "changeList", "tryAgain", "installBoth", "install", "track", "trial", "later", "back", "other", "file", "release", "recovery", "recover",
    "partner", "partnerLink", "partnerFacts", "partnerStatus", "partnerProgress", "partnerBar", "partnerProgressText",
    "partnerMessage", "partnerReport", "partnerActions", "partnerConnect", "partnerReconnect", "partnerInstall", "partnerCable", "partnerCableRelease",
  ]
  static values = { devices: String }
  static outlets = ["glass"]

  connect() {
    this.preview = preview()
    this.pairUpdate = sharedPairUpdate()
    this.estimates = new WeakMap()
    this.shelfFailed = new WeakMap()
    this.framed = () => {
      this.shelfLanded = true
      this.render()
    }
    this.element.addEventListener("turbo:frame-load", this.framed)
    this.element.addEventListener("turbo:fetch-request-error", this.framed)
    super.connect()
  }

  disconnect() {
    clearTimeout(this.recheck)
    clearTimeout(this.partnerRecheck)
    if (!this.preview && !location.pathname.endsWith("/firmware")) this.pairUpdate.clear()
    this.element.removeEventListener("turbo:frame-load", this.framed)
    this.element.removeEventListener("turbo:fetch-request-error", this.framed)
    super.disconnect()
  }

  get shelf() {
    return shelfIn(this.element)
  }

  async take() {
    const option = this.shelf.selectedOptions[0]
    this.fileTarget.value = ""
    this.cablePicked = byCable(this.shelf, this.unit).includes(option)
    if (!option?.value || this.cablePicked) {
      this.unit.updater.clearImage()
      return this.render()
    }
    await this.#taking(this.unit, pick(this.unit, option))
  }

  async choose() {
    const [file] = this.fileTarget.files
    if (!file) return
    this.cablePicked = false
    if (this.shelf) this.shelf.value = ""
    await this.#taking(this.unit, pick(this.unit, { value: file.name }, async () => new Uint8Array(await file.arrayBuffer())))
  }

  install() {
    if (taken(this.unit)) return
    this.estimates.delete(this.unit)
    this.fileTarget.value = ""
    this.unit.updater.install()
  }

  async tryAgain() {
    this.estimates.delete(this.unit)
    this.fileTarget.value = ""
    try {
      await this.unit.tryAgain(updater => updater.install())
    } catch (error) {
      console.warn("The device could not reconnect to ask again:", error.message)
    }
    this.render()
  }

  installBoth() {
    const partnerSlug = partnerSlugOf(this.unit, this.fleet.units)
    if (!partnerSlug) return this.install()
    this.estimates.delete(this.unit)
    this.fileTarget.value = ""
    this.pairUpdate.arm([this.slugValue, partnerSlug])
    connectPair(this.fleet, [this.slugValue, partnerSlug])
    this.render()
  }

  async connectPartner() {
    const partnerSlug = partnerSlugOf(this.unit, this.fleet.units)
    if (!partnerSlug) return
    this.partnerFailure = null
    this.pairUpdate.arm([partnerSlug])
    try {
      await this.fleet.connect(partnerSlug)
    } catch (error) {
      this.partnerFailure = { key: "failed", detail: error.message }
    }
    this.render()
  }

  async reconnectPartner() {
    const partnerSlug = partnerSlugOf(this.unit, this.fleet.units)
    const partner = partnerSlug ? this.fleet.unit(partnerSlug) : null
    if (!partner) return this.connectPartner()
    this.partnerFailure = null
    try {
      if (partner.linked) await partner.reconnect()
      else await this.fleet.connect(partnerSlug)
    } catch (error) {
      this.partnerFailure = { key: "failed", detail: error.message }
    }
    this.render()
  }

  installPartner() {
    const partnerSlug = partnerSlugOf(this.unit, this.fleet.units)
    const partner = partnerSlug ? this.fleet.unit(partnerSlug) : null
    if (!partner || taken(partner)) return
    this.estimates.delete(partner)
    partner.updater.install()
  }

  recover() {
    this.unit.updater.recover()
  }

  async #taking(unit, work) {
    this.render()
    const { ok } = await work
    this.shelfFailed.set(unit, !ok)
    this.render()
  }

  render() {
    const unit = this.unit
    const state = unit?.state
    const shown = Boolean(state) && (unit.linked || WORKING.has(state.phase) || Boolean(state.attempt && state.phase !== "offline"))
    const partnerSlug = partnerSlugOf(unit, this.fleet.units)
    const partner = partnerSlug ? this.fleet.unit(partnerSlug) : null

    this.panelTarget.hidden = !shown
    this.extrasTarget.hidden = !shown || busy(state)
    this.extrasTitleTarget.hidden = !partnerSlug
    if (partnerSlug && unit) this.extrasTitleTarget.textContent = shortName(unit)
    clearTimeout(this.recheck)
    clearTimeout(this.partnerRecheck)

    if (shown) this.#renderPrimary(unit, state, partnerSlug, partner)
    this.#renderPartner(unit, partnerSlug, partner)
    this.#renderDone(shown, state, partnerSlug, partner)
    this.#autoInstall(unit, partner)
    this.#glass(unit, partner)
  }

  #renderDone(shown, state, partnerSlug, partner) {
    const showBack = shown && doneOf(state) && !busy(partner?.state)
    this.doneActionsTarget.hidden = !showBack
    this.backTarget.hidden = !showBack
    if (!showBack) return
    const partnerState = partner?.state ?? null
    const partnerSettled = !partnerSlug || doneOf(partnerState) || Boolean(partner?.linked && partnerState?.upgrade === false && !partnerState.motionSensorWithoutFirmware)
    this.backTarget.classList.toggle("button-app--quiet", !partnerSettled)
  }

  #renderPrimary(unit, state, partnerSlug, partner) {
    const idle = state.phase === "ready" && state.status?.flight !== "airborne"
    const asks = idle && !state.refusedOnDevice
    this.primaryNameTarget.hidden = !partnerSlug || state.phase === "confirming"
    if (partnerSlug) this.primaryNameTarget.textContent = shortName(unit)
    if (unit.linked) offerNewest(unit, this.shelf, this.betas)?.then(() => this.render())
    this.#upgradeToFull(unit, state)
    this.#offer(unit, state, idle)
    this.#changes(unit, state, partner)
    this.#channel(unit, busy(state))
    this.#install(unit, state, asks, partnerSlug, partner)
    this.#station(unit, state)
    if (this.hasRecoverTarget) this.recoverTarget.disabled = !asks
    this.otherTarget.hidden = busy(state)
    if (this.hasRecoveryTarget) this.recoveryTarget.hidden = busy(state) || !unit.can("recovery")
    const done = doneOf(state)
    this.statusTarget.textContent = this.#status(unit, state, { planned: this.planned, cablePicked: this.cablePicked, showOffer: false })
    this.statusTarget.classList.toggle("is-good", done)
    this.fileTarget.disabled = !idle || Boolean(taken(unit))
    this.#progress(unit, state, { container: this.progressTarget, bar: this.barTarget, text: this.progressTextTarget })
    this.#message(unit, state, { message: this.messageTarget, report: this.reportTarget, drawnKey: "drawnMessage", includeNotes: false })
    if (state.settling) this.recheck = setTimeout(() => unit.updater.refresh(), RECHECK_MS)
  }

  #renderPartner(unit, partnerSlug, partner) {
    if (!partnerSlug) {
      this.partnerTarget.hidden = true
      return
    }
    this.partnerTarget.hidden = false
    const label = partner ? shortName(partner) : shortName({ name: nameOf(partnerSlug) })
    const state = partner?.state ?? null
    const linked = partner?.linked ?? false
    const working = Boolean(state) && WORKING.has(state.phase)
    const active = linked || working || Boolean(state?.attempt && state.phase !== "offline")

    this.partnerLinkTarget.textContent = label
    this.partnerLinkTarget.href = `${this.devicesValue}/${partnerSlug}/firmware`
    this.#partnerFacts(partner, state)

    if (linked) offerNewest(partner, this.shelf, this.betas)?.then(() => this.render())
    if (state) this.#upgradeToFull(partner, state)

    const planned = linked ? planFor(partner, this.shelf, this.betas) : null
    const idle = state?.phase === "ready" && state.status?.flight !== "airborne"
    const asks = idle && !state.refusedOnDevice
    const done = doneOf(state)
    const primaryBusy = busy(unit?.state)
    const armed = this.pairUpdate.isArmed(partnerSlug)

    if (active) {
      this.partnerStatusTarget.textContent = state.phase === "confirming" && state.task === "dfu"
        ? say("words.partner_press")
        : armed && state.phase === "ready" && needsUpdate(state)
          ? say("words.partner_next")
          : this.#status(partner, state, { planned, cablePicked: false, showOffer: true })
      this.partnerStatusTarget.classList.toggle("is-good", done)
      this.#progress(partner, state, { container: this.partnerProgressTarget, bar: this.partnerBarTarget, text: this.partnerProgressTextTarget })
      this.#message(partner, state, { message: this.partnerMessageTarget, report: this.partnerReportTarget, drawnKey: "partnerDrawnMessage", includeNotes: true, failure: this.partnerFailure })
      if (state.settling) this.partnerRecheck = setTimeout(() => partner.updater.refresh(), RECHECK_MS)
    } else {
      const hasOfflineNotice = Boolean((state?.notice && inNotes(state.notice)) || this.partnerFailure)
      this.partnerStatusTarget.textContent = partner?.busy
        ? say("words.connecting")
        : hasOfflineNotice
          ? ""
          : say(armed || primaryBusy ? "words.partner_connect_updating" : "words.partner_away", { partner: label })
      this.partnerStatusTarget.classList.remove("is-good")
      this.partnerProgressTarget.hidden = true
      this.#partnerOfflineMessage(state)
    }

    const hasOfflineNotice = !active && Boolean((state?.notice && inNotes(state.notice)) || this.partnerFailure)
    const canConnect = this.#reaches(partner) && !linked && state?.phase !== "rebooting"
    this.partnerConnectTarget.hidden = !canConnect
    this.partnerConnectTarget.disabled = Boolean(partner?.busy)
    this.partnerConnectTarget.textContent = partner?.busy
      ? say("words.connecting")
      : say(hasOfflineNotice ? "words.reconnect_partner" : "tango.connect", { partner: label })
    this.partnerConnectTarget.classList.toggle("button-app--quiet", !armed && !primaryBusy && !hasOfflineNotice)

    this.partnerReconnectTarget.hidden = !state?.refusedOnDevice && !(linked && inNotes(state?.notice))

    const cable = linked && !busy(state) && !state.file && planned?.say === "cable"
    const cableRelease = linked && !busy(state) && !state.file && planned?.say === "wait"
    this.partnerCableTarget.hidden = !cable
    this.partnerCableReleaseTarget.hidden = !cableRelease

    const showInstall = linked && !armed && !state.refusedOnDevice && !busy(state) && !done && !cable && needsUpdate(state)
    this.partnerInstallTarget.hidden = !showInstall
    this.partnerInstallTarget.disabled = !asks || !state?.file || Boolean(taken(partner)) || !this.#shelfSettled()
    this.partnerInstallTarget.classList.toggle("button-app--quiet", Boolean(unit?.linked && needsUpdate(unit.state)))
    if (showInstall) {
      this.partnerInstallTarget.textContent = say(state.file.full && state.advice === "full" ? "words.install_full" : "words.install_version", { version: imageName(state.file) })
    }
  }

  #partnerFacts(partner, state) {
    const facts = partner ? factsOf(partner, this.betas) : [say("words.not_connected")]
    const airborne = state?.status?.flight === "airborne" ? say("words.flight.airborne") : null
    this.partnerFactsTarget.replaceChildren(...facts.flatMap((fact, index) => {
      const item = Object.assign(document.createElement("span"), { textContent: fact })
      if (fact === airborne) item.className = "is-airborne"
      return index === 0 ? [item] : [" · ", item]
    }))
  }

  #partnerOfflineMessage(state) {
    const lines = []
    if (state?.notice && inNotes(state.notice)) lines.push(sayNotice(state.notice, "notices"))
    if (this.partnerFailure) lines.push(sayNotice(this.partnerFailure, "notices"))
    this.partnerReportTarget.hidden = true
    this.partnerMessageTarget.hidden = lines.length === 0
    const drawn = lines.join("\n")
    if (drawn === this.partnerDrawnMessage) return
    this.partnerDrawnMessage = drawn
    this.partnerMessageTarget.replaceChildren(...lines.map(line => Object.assign(document.createElement("span"), { textContent: line })))
  }

  #autoInstall(unit, partner) {
    if (this.preview || preview()) return
    const units = [unit, partner].filter(Boolean)
    if (units.length === 0) return
    const ready = this.pairUpdate.readyToInstall(units, {
      shelfSettled: this.#shelfSettled(),
      taken,
      planFor: each => planFor(each, this.shelf, this.betas),
    })
    for (const target of ready) {
      this.estimates.delete(target)
      target.updater.install()
    }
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

  #changes(unit, state, partner) {
    const changelog = this.element.querySelector("template[data-changes]")
    const entries = changelog ? [...changelog.content.querySelectorAll("section[data-version]")] : []
    let sections = entries.length ? changesSince(entries, { track: trackOfImage(state.file, unit, this.betas), running: state.running, offered: state.file?.version }) : []
    if (sections.length === 0 && partner?.linked && partner.state?.file) {
      sections = changesSince(entries, { track: trackOfImage(partner.state.file, partner, this.betas), running: partner.state.running, offered: partner.state.file.version })
    }
    const shown = sections.map(section => section.dataset.version).join(" ")
    if (shown !== this.changesShown) this.changeListTarget.replaceChildren(...sections.map(section => document.importNode(section, true)))
    this.changesShown = shown
    this.changesTarget.hidden = sections.length === 0 || busy(state)
  }

  #channel(unit, working) {
    const planned = planFor(unit, this.shelf, this.betas)
    this.planned = planned
    if (!this.hasChannelTarget) return this.#withoutCable()
    this.channelTarget.hidden = !this.#shelfSettled() || !planned.channel || working
    if (planned.channel) this.channelValueTarget.textContent = say(`channel.names.${planned.channel}`)
    this.channelValueTarget.classList.toggle("is-off-release", planned.channel !== "release")
    const file = unit.state.file
    this.cableTarget.hidden = working || !(this.cablePicked || (!file && planned.say === "cable"))
    this.cableReleaseTarget.hidden = working || Boolean(file) || planned.say !== "wait"
  }

  #withoutCable() {
    this.cableTarget.hidden = true
    this.cableReleaseTarget.hidden = true
  }

  #station(unit, state) {
    if (!this.hasTrackTarget) return
    const { channel } = this.planned
    const { updateCheckedSAgo: ago } = state.stationStatus ?? {}
    const checked = typeof ago === "number" ? say("words.last_check", { at: startedText(Date.now() - ago * 1000) }) : null
    this.trackTarget.hidden = !channel
    this.trackTarget.textContent = [channel && say(`firmware.station_track.${channel === "development" ? "development" : "release"}`), checked].filter(Boolean).join(" ")
    const offered = !this.installTarget.hidden && Boolean(state.file)
    this.trialTarget.hidden = !offered && !(state.refusedOnDevice && state.file)
    this.laterTarget.hidden = this.trialTarget.hidden
  }

  #upgradeToFull(unit, state) {
    if (state.notice?.key !== "needs_full" || taken(unit)) return
    const base = [...(this.shelf?.options ?? [])].find(option => option.value.split("/").pop() === state.file?.name)
    const full = base && [...this.shelf.options].find(option => option.dataset.release === base.dataset.release && option.dataset.product === base.dataset.product && option.dataset.kind === "full")
    if (full) this.#taking(unit, take(unit, full))
  }

  #install(unit, state, asks, partnerSlug, partner) {
    const { file, advice } = state
    const airborne = state.status?.flight === "airborne"
    this.tryAgainTarget.hidden = !state.refusedOnDevice
    this.tryAgainTarget.disabled = !file || Boolean(taken(unit))
    this.installTarget.disabled = !asks || !file || Boolean(taken(unit)) || !this.#shelfSettled()
    const settling = state.image?.state === "probation" || state.image?.imu === "writing"
    const restoresMotionSensor = restoresImu(state)
    this.installTarget.hidden = state.refusedOnDevice || (WORKING.has(state.phase) && state.phase !== "asking") || settling || doneOf(state) || !this.cableTarget.hidden ||
      (state.upgrade === false && !picked(unit) && !restoresMotionSensor)
    if (airborne) this.installTarget.textContent = say("words.locked")
    else if (file) this.installTarget.textContent = say(file.full && advice === "full" ? "words.install_full" : "words.install_version", { version: imageName(file) })
    else this.installTarget.textContent = this.installTarget.dataset.label

    const partnerState = partner?.state ?? null
    const partnerCurrent = Boolean(partner?.linked && partnerState?.upgrade === false && !partnerState.motionSensorWithoutFirmware)
    const partnerReadyForBoth = Boolean(partnerSlug) && this.#reaches(partner) && !busy(partnerState) && !doneOf(partnerState) && !partnerCurrent
    const showBoth = partnerReadyForBoth && !this.installTarget.hidden && !picked(unit) && !airborne
    this.installBothTarget.hidden = !showBoth
    this.installBothTarget.disabled = this.installTarget.disabled
    this.installTarget.classList.toggle("button-app--quiet", showBoth)
    if (showBoth) this.installTarget.textContent = say("words.product_only", { product: productWord(unit) })
  }

  #reaches(partner) {
    return canReachPair([partner], { bluetooth: bluetoothReadiness().ready, usb: hasUsbLink() })
  }

  #shelfSettled() {
    return Boolean(this.shelfLanded || this.element.querySelector("template[data-changes]"))
  }

  #status(unit, state, { planned, cablePicked, showOffer = false }) {
    const { phase, file, upgrade, image } = state
    const running = runningName(state.running, trackOf(state, this.betas))
    if (phase === "uploading") return say("words.sending", { version: file ? imageName(file) : "" })
    if (phase === "installing") return say("words.installing")
    if (phase === "rebooting") return `${say("words.installing")} ${say("words.reconnecting")}`
    if (phase === "recovering") return say(unit.product === "bravo" ? "notices.recovering_bravo" : "notices.recovering")
    if (image?.state === "probation") return say(unit.product === "skypost" ? "words.station_probation" : "words.probation", { version: running ?? image.to ?? "" })
    if (doneOf(state)) return say("words.done", { version: running })
    if (taken(unit)) return ""
    if (state.motionSensorWithoutFirmware) return say("words.motion_sensor_without_firmware", { version: running })
    if (!this.#shelfSettled()) return this.statusTarget.dataset.loading
    if (upgrade === false) return say("words.newest", { version: running })
    if (state.identityRefused && !file) return say("words.no_product")
    if (cablePicked) return say("channel.says.cable")
    if (!file && unit.product !== "skypost" && ["cable", "wait"].includes(planned?.say)) return say(`channel.says.${planned.say}`, { target: planned.target?.dataset.label ?? planned.target?.textContent ?? "", channel: say(`channel.names.${planned.channel}`) })
    if (!file && this.shelf && fitting(this.shelf, unit).length === 0) return say("words.no_image")
    if (showOffer && upgrade === true && file) return say("words.firmware_out", { version: imageName(file) })
    return ""
  }

  #progress(unit, { phase, progress }, { container, bar, text }) {
    const shown = Boolean(progress) && phase === "uploading"
    container.hidden = !shown
    if (!shown) return
    bar.max = progress.total
    bar.value = progress.sent
    const percent = Math.floor(100 * progress.sent / progress.total)
    const sent = say("words.sent", { percent, sent: Math.floor(progress.sent / KILOBYTE), total: Math.ceil(progress.total / KILOBYTE) })
    const minutes = this.#minutesLeft(unit, progress)
    const left = minutes ? say("words.left", { minutes }) : say("words.estimating")
    const product = productWord(unit)
    const keepWord = unit.transport === "usb" ? "words.keep_plugged_in" : "words.keep_close"
    const stops = { go: "words.stops_with_pad", bravo: "words.stops" }[unit.product]
    text.replaceChildren(...[`${sent} · ${left}`, say(keepWord, { product }), stops ? say(stops, { product }) : null].filter(Boolean)
      .map(line => Object.assign(document.createElement("span"), { textContent: line })))
  }

  #minutesLeft(unit, { sent, total }) {
    const now = performance.now()
    let estimate = this.estimates.get(unit)
    if (!estimate || sent < estimate.sent) {
      estimate = { sent, at: now }
      this.estimates.set(unit, estimate)
    }
    const moved = sent - estimate.sent
    if (moved < total * ESTIMATE_AFTER_SHARE) return null
    const perMs = moved / (now - estimate.at)
    return Math.ceil((total - sent) / perMs / MS_PER_MINUTE)
  }

  #message(unit, state, { message, report, drawnKey, includeNotes, failure = null }) {
    const lines = []
    const { notice, image, status } = state
    if (includeNotes && state.refusedOnDevice) lines.push(say("words.reconnect_needed"))
    const said = notice && !notice.during && !UNSAID.has(notice.key) && !refusedHere(notice, state) && !heldForLanding(notice, state) && (includeNotes || !inNotes(notice))
    if (said && (!includeNotes || !state.refusedOnDevice)) lines.push(sayNotice(notice, "notices"))
    if (failure) lines.push(sayNotice(failure, "notices"))
    if (this.shelfFailed.get(unit)) lines.push(say("notices.shelf_failed"))
    const { outcome } = unit
    const attempted = state.attempt?.restarted ? state.attempt.version : outcome?.key === "not_installed" ? outcome.expected : null
    const cause = installCause({ image, report: state.installReport, running: state.running, attempted })
    if (cause) lines.push(say(`notices.install_report.${cause}`, { running: state.running, attempted }))
    else if (IMAGE_NOTES[image?.state] && image.state !== "probation") lines.push(`${say(`notices.${IMAGE_NOTES[image.state]}`)} ${image.to ?? ""}`.trim())
    if (outcome?.key === "rolled_back" && outcome.missing) lines.push(say(`words.missing_proof.${unit.product === "skypost" && outcome.missing === "gnss" ? "satellite_time" : outcome.missing}`))
    if (outcome?.key === "not_finished") lines.push(say("words.update_not_finished", { expected: outcome.expected, running: outcome.running }))
    if (outcome?.key === "superseded") lines.push(say("words.superseded", { running: outcome.running }))
    if (outcome?.key === "updating") lines.push(say("words.self_updating"))
    if (image?.imu === "writing") lines.push(say("notices.imu_writing"))
    const lowPower = (image && !image.swapPowered) || (notice?.key === "low_power" && !notice.during)
    if (lowPower) lines.push(say("notices.low_power"))
    else if (status?.wentDarkFlat) lines.push(say("notices.went_dark_flat"))
    report.hidden = !reportShown({ image: state.image, cause })
    message.hidden = lines.length === 0
    const drawn = lines.join("\n")
    if (drawn === this[drawnKey]) return
    this[drawnKey] = drawn
    message.replaceChildren(...lines.map(line => Object.assign(document.createElement("span"), { textContent: line })))
  }

  #glass(unit, partner) {
    if (!this.glass) return
    for (const candidate of [unit, partner]) {
      const state = candidate?.state
      if (!state) continue
      const { phase, task, file } = state
      const lamp = candidate.product === "bravo"
      const product = productWord(candidate)
      if (phase === "confirming" && task === "dfu") {
        return this.glass.show({ title: "FIRMWARE", prompt: "dfu", argument: file?.version ?? "", product, lamp, station: candidate.product === "skypost", remembers: state.trust === "proven" })
      }
      if (candidate === unit && phase === "confirming" && task === "recovery") {
        return this.glass.show({ title: "RECOVERY", prompt: "recovery", product, lamp })
      }
    }
    if (unit?.state?.task !== "set") this.glass.hide()
  }
}
