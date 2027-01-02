import { Controller } from "@hotwired/stimulus"
import { Turbo } from "@hotwired/turbo-rails"
import { Activator, httpServer } from "#skyblip/activation"
import { UUID } from "#skyblip/ble"
import { bluetoothReadiness, hasUsbLink, installedNames, joinFleet } from "#skyblip/fleet"
import { DRIVE_NAMES, Installer } from "#skyblip/installer"
import { sharedJournal } from "#skyblip/journal"
import { browserSupport, onDesktopLinux } from "#skyblip/readiness"
import { readSetting, settingsFrame, showSetting } from "#skyblip/settings"
import { PARTNER, PairingFailed, pairTango, sides, tagText } from "#skyblip/tango"
import { storedBrowserKey } from "#skyblip/trust"
import { PRODUCT_WORDS, shortName } from "controllers/briefing/facts"
import { StationForm } from "controllers/briefing/station_form"
import { StationReadiness } from "controllers/briefing/station_readiness"
import { say, sayNotice } from "controllers/briefing/words"

const PANELS = {
  idle: "start", choosing_port: "start", reading: "start", running_skyblip: "start",
  identified: "board", confirm_board: "board", choose_product: "board", review: "board", gesture: "gesture",
  drive: "drive", choosing_drive: "drive", downloading: "writing", writing: "writing",
  recover: "recover", blocked: "recover", transfer: "transfer",
}
const STEPS = {
  start: "install", board: "install", gesture: "install", drive: "install", writing: "install", recover: "install", transfer: "install",
  connect: "connect", finish: "connect", aircraft: "setup", station: "setup", done: "done",
}
const INSTALLED_KEY = "skyblip.setup.installed.v1"
const SETUP_NOTICES = ["setup_notices", "notices"]
const BOARD_NOTICES = ["skypost.install.usb", "setup_notices", "notices"]
const ASKED_ON_PANEL = new Set(["confirm_board", "choose_product", "sync_failed"])
const ACTIVATES = new Set(["go", "skypost"])
const ACTIVATING = { asking: "words.asking_server", registering: "words.registering", unlocking: "words.registering" }
const WRONG_BOARD = new Set(["other_board", "wrong_board", "wrong_chip", "wrong_flash_size", "wrong_product"])
const RECONNECT = new Set(["cancelled", "refused_on_device", "claimed", "usb_link_lost"])
const AUTO_RETRY = new Set(["link_lost", "failed"])
const PHONE_FAILURES = new Set(["link_lost", "usb_link_lost", "unreachable", "usb_unreachable", "usb_unreachable_linux", "failed"])
const RETRY_DELAY_MS = globalThis.__skyblipTestTimings?.retryDelayMs ?? 400
const FIELDS = { go: ["aircraft_type", "callsign", "aircraft_address"], tango: ["aircraft_type", "callsign", "aircraft_address"], bravo: ["aircraft_address"] }

export default class extends Controller {
  static targets = ["steps", "panel", "startText", "plugged", "nearby", "lost", "newHere", "newElsewhere", "driveText", "byHand", "chooseDrive", "writingText", "writingBar",
                    "boardText", "boardYes", "boardNo", "boardInstall", "boardWait", "boardCancel", "recoverText", "checkAgain", "installAgain",
                    "connectText", "connectPrimary", "connect", "connectSecondary", "connectHint",
                    "choices", "androidCard", "usbCard", "usbCardConnect", "handoff", "handoffCode", "handoffText", "handoffNote", "continueHere",
                    "finishText", "pressBravo", "activate", "retry", "reconnect", "useUsb", "aircraftText", "aircraftFields", "transponder", "transponderSummary", "save", "editNow", "later",
                    "stationForm", "stationFields", "saveStation", "stationReconnect", "stationLater", "stationDone", "readiness",
                    "doneText", "open", "setUpPartner", "phoneCard", "phoneOffer", "phoneOfferText", "disconnectForPhone", "phoneHandoff", "doneCode", "doneHandoffText", "guides",
                    "unsupportedText", "message", "messageText", "enterDrive", "noDevice", "downgradedBootloader", "installers",
                    "linux", "bluetoothFirst", "phoneAhead", "another", "copyLink", "byHandLink", "usePhone", "activationHandoff", "activationHandoffText", "activationCode"]
  static values = { devices: String, setup: String, product: String, intent: String, partner: String, channel: String, challenges: String, registrations: String, installed: String, tag: String, handoff: String, build: String }
  static outlets = ["glass"]

  connect() {
    this.session = joinFleet(() => this.#render())
    this.fleet = this.session.fleet
    this.stationForm = new StationForm(this.stationFormTarget)
    this.stationReadiness = new StationReadiness(this.readinessTarget)
    this.installer = new Installer({
      onChange: state => this.#installerChanged(state),
      serial: navigator.serial,
      pickDrive: () => window.showDirectoryPicker({ id: "skyblip-drive", mode: "readwrite" }),
      download: product => this.#download(product),
      browserKey: storedBrowserKey,
      journal: sharedJournal(),
      beginFlash: () => this.fleet.beginFlash(),
    })
    this.resumed = this.#handedOver() ?? this.#recalled()
    this.installersReady = this.installersTarget.hasAttribute("complete")
    if (this.resumed) sharedJournal().record("installer.resumed", { product: this.resumed.product, from: this.resumed.from })
    this.#render()
  }

  disconnect() {
    this.left = true
    this.clearSecret()
    this.stationReadiness.stop()
    this.installer.releaseGuard()
    this.session.leave()
  }

  glassOutletConnected(glass) {
    this.glass = glass
  }

  glassOutletDisconnected() {
    this.glass = null
  }

  findPlugged() {
    this.failure = null
    this.boardConfirmed = false
    return this.installer.identify()
  }

  install() {
    this.failure = null
    return this.installer.install()
  }

  enterDrive() {
    this.failure = null
    this.installer.enterDrive({ drive: "by_hand" })
  }

  another() {
    this.#forget()
    return this.findPlugged()
  }

  confirmBoard() {
    this.boardConfirmed = true
    this.#render()
  }

  refuseBoard() {
    this.#startOver({ key: "board_unsure" })
  }

  waitForStable() {
    this.#startOver({ key: "waiting_stable" })
  }

  identifyAgain() {
    this.#startOver(null)
  }

  afterGesture() {
    return this.installer.identify({ port: this.installer.state.port, manual: true })
  }

  async installBoard() {
    const boardConfirmed = Boolean(this.boardConfirmed)
    await this.installer.review({ product: "skypost", boardConfirmed })
    if (this.installer.state.phase === "review") await this.installer.write()
  }

  checkAgain() {
    this.installer.recover("check_again")
  }

  installAgain() {
    const { port, deviceId } = this.installer.state
    if (!port) return this.findPlugged()
    return this.installer.identify({ port, expectedDeviceId: deviceId })
  }

  transfer() {
    this.installer.recover("transfer")
  }

  #startOver(failure) {
    this.boardConfirmed = false
    this.#forget()
    this.failure = failure
    this.installer.recover("identify")
  }

  async connectInstalled({ params: { via } = {} } = {}) {
    if (this.connecting) return
    this.failure = null
    this.autoRetried = false
    const waiting = this.#awaiting() ?? { product: this.unit?.product ?? null, tag: this.unit?.tag ?? null, build: null }
    const activating = waiting.from === "activate"
    const useUsb = via === "usb" || (!bluetoothReadiness().ready && hasUsbLink() && this.#imageHasUsb(waiting))
    const services = this.missedList ? [UUID.nus] : []
    this.connecting = true
    this.#setConnectButtons(true)
    try {
      const unit = useUsb
        ? await this.fleet.connectNewUsb({ filter: activating ? "activation" : "installed" })
        : await this.fleet.connectNew(activating ? { activation: true, services } : { ...installedNames(waiting.product, waiting.tag), services })
      if (!unit) {
        this.#notListed(useUsb)
      } else if (!unit.linked || unit.state?.notice?.key === "claimed") {
        this.#connectFailed(this.#unreached(unit), unit.slug)
      } else if (activating) {
        this.connectFailed = false
        this.missedList = false
        if (unit.needsActivation || unit.pending) this.onboarding = null
        this.#enterUnit(unit)
      } else if (this.#verified(unit, waiting)) {
        this.connectFailed = false
        this.missedList = false
        this.onboarding = null
        this.#onboard(unit)
      }
    } catch (error) {
      this.#connectFailed({ key: "failed", detail: error.message })
    } finally {
      this.connecting = false
      this.resumedHere = false
      this.#setConnectButtons(false)
    }
    this.#render()
  }

  #setConnectButtons(disabled) {
    for (const button of [this.connectTarget, this.usbCardConnectTarget, this.continueHereTarget, this.useUsbTarget]) {
      button.disabled = disabled
    }
  }

  async #connectPickedUsb(port) {
    this.failure = null
    this.autoRetried = false
    this.connectingPicked = true
    this.#render()
    try {
      const unit = await this.fleet.connectNewUsb({ port, filter: "new" })
      if (this.left) return
      if (this.channelValue && unit?.product === "skypost") {
        this.failure = { key: "skypost_fixed_channel" }
      } else if (this.channelValue) {
        const product = unit?.linked ? unit.product : null
        const tag = unit?.linked ? unit.tag : null
        unit?.disconnect?.()
        this.installer.enterDrive({ product, drive: "by_hand", tag })
        return
      } else if (this.#enterUnit(unit)) {
        return
      }
    } catch (error) {
      if (!this.left) this.#connectFailed({ key: "failed", detail: error.message })
    } finally {
      this.connectingPicked = false
    }
    if (!this.left) this.#render()
  }

  async findNearby() {
    this.failure = null
    this.autoRetried = false
    try {
      const unit = await this.fleet.connectNew()
      if (!unit) this.#notListed()
      else if (this.#enterUnit(unit)) return
    } catch (error) {
      this.#connectFailed({ key: "failed", detail: error.message })
    }
    this.#render()
  }

  #enterUnit(unit) {
    if (unit && (!unit.linked || unit.state?.notice?.key === "claimed")) {
      this.#connectFailed(this.#unreached(unit), unit.slug)
      return false
    }
    if (unit?.needsActivation || unit?.pending) {
      this.#onboard(unit)
      return true
    }
    if (unit?.remembered) {
      Turbo.visit(this.#path(unit.slug))
      return true
    }
    return false
  }

  #unreached(unit) {
    return unit.state?.notice ?? { key: "unreachable" }
  }

  #connectFailed(failure, device = null) {
    if (this.onboarding) {
      this.onboarding = { ...this.onboarding, failure }
    } else {
      this.failure = failure
      if (!["other_tab_busy", "other_tab_usb"].includes(failure.key)) this.connectFailed = true
      this.installer.releaseGuard()
    }
    sharedJournal().record("installer.noticed", { key: failure.key, detail: failure.detail ?? failure.diagnostic ?? null, phase: "connect" }, { device })
  }

  #notListed(useUsb = false) {
    const failure = { key: useUsb ? "not_listed_usb" : "not_listed" }
    if (this.onboarding) {
      this.onboarding = { ...this.onboarding, failure }
    } else {
      this.failure = failure
      this.connectFailed = true
      if (!useUsb) this.missedList = true
      this.installer.releaseGuard()
    }
    sharedJournal().record("installer.noticed", { key: failure.key, phase: "connect" })
  }

  activate() {
    this.onboarding = null
    this.#onboard(this.unit)
  }

  async continueHere() {
    if (this.connecting) return
    const canContinue = bluetoothReadiness().ready || (hasUsbLink() && this.#imageHasUsb(this.#awaiting()))
    if (!canContinue) return
    this.handedOff = false
    this.handoffCodeTarget.removeAttribute("src")
    this.connectFailed = false
    this.failure = null
    this.resumedHere = true
    this.#render()
    await this.connectInstalled()
  }

  async continueDone() {
    this.doneHandedOff = false
    this.doneCodeTarget.removeAttribute("src")
    const { shown } = this.doneInfo
    this.#render()
    if (shown.handle && !shown.linked) await this.fleet.connectUnit(shown)
    if (!shown.linked) await this.fleet.connect(shown.slug)
    this.#render()
  }

  async retry() {
    this.activationHandoffTarget.hidden = true
    const unit = this.unit
    const failure = this.onboarding?.failure
    this.#recordRetry(unit, failure, false)
    if (failure?.key === "small_mtu") this.mtuRetry = unit
    if ((!unit.linked || failure?.key === "small_mtu") && !(await this.#relink(unit))) return
    this.onboarding = null
    this.#onboard(unit)
  }

  usePhone() {
    const cause = this.onboarding?.failure?.key ?? "small_mtu"
    this.activationCodeTarget.src = this.#handoffCode(this.unit)
    this.activationHandoffTextTarget.textContent = say("setup.handoff.activation", { name: shortName(this.unit) })
    this.activationHandoffTarget.hidden = false
    this.unit.disconnect()
    this.#handOff(this.unit, cause)
    this.#render()
  }

  async handOffDone() {
    if (!this.doneInfo || this.doneHandedOff || this.disconnectingForPhone) return
    this.disconnectingForPhone = true
    this.#render()
    const units = [this.doneInfo.shown, this.doneInfo.partner, this.unit].filter((unit, index, all) => unit && all.indexOf(unit) === index)
    await this.#disconnectAll(units)
    if (this.left) return
    this.disconnectingForPhone = false
    this.doneHandedOff = true
    sharedJournal().record("installer.handed_off", { product: this.doneInfo.product, cause: "settings" }, { device: this.doneInfo.slug })
    this.#render()
  }

  async #disconnectAll(units) {
    const active = units.filter(unit => unit.linked)
    if (active.length === 0) return
    const dropped = new Promise(resolve => {
      const stop = this.fleet.listen(() => {
        if (active.every(unit => !unit.linked)) resolve(stop())
      })
      if (active.every(unit => !unit.linked)) resolve(stop())
    })
    for (const unit of active) unit.disconnect()
    await dropped
  }

  async reconnect() {
    this.activationHandoffTarget.hidden = true
    this.activationCodeTarget.removeAttribute("src")
    const unit = this.unit
    if (["ready", "station"].includes(this.onboarding?.stage)) return this.#relinkInPlace(unit)
    this.#recordRetry(unit, this.onboarding?.failure, false)
    if (!(await this.#relink(unit))) return
    this.onboarding = null
    this.#onboard(unit)
  }

  async #relink(unit) {
    this.#stage({ stage: "activating", failure: null })
    try {
      if (unit.handle) await unit.reconnect()
      if (!unit.linked && !unit.handle) await this.fleet.connect(unit.slug)
    } catch (error) {
      this.#stage({ stage: "activating", failure: { key: "failed", detail: error.message } })
      return false
    }
    if (unit.linked) return true
    this.#stage({ stage: "activating", failure: this.#unreached(unit) })
    return false
  }

  async #relinkInPlace(unit) {
    try {
      if (unit.handle) await unit.reconnect()
      else await this.fleet.connect(unit.slug)
    } catch (error) {
      console.warn("The device could not reconnect:", error.message)
    }
    this.#render()
  }

  #recordRetry(unit, failure, automatic) {
    if (!failure?.key) return
    sharedJournal().record("activation.retried", {
      reason: failure.key, automatic, last_command: failure.lastCommand ?? null,
    }, { device: unit?.slug })
  }

  edited() {
    this.#render()
  }

  installersLoaded() {
    this.installersReady = true
    this.#render()
  }

  editNow() {
    this.editing = true
    this.#render()
  }

  saveAircraft(event) {
    event.preventDefault()
    const target = this.#aircraftUnit()
    const values = this.#typed()
    if (!target || Object.keys(values).length === 0) return this.#finished()
    this.saving = true
    target.updater.saveSettings({ ...target.state.settings, ...values })
    this.#render()
  }

  skipAircraft() {
    this.#finished()
  }

  replacePassphrase() {
    this.stationForm.replace()
  }

  clearSecret() {
    this.stationForm.clearSecret()
  }

  editedStation({ target }) {
    if (target.hasAttribute("data-station-open")) this.stationForm.toggleOpen()
    this.#render()
  }

  saveStation(event) {
    event.preventDefault()
    if (Object.keys(this.stationForm.changes).length === 0) return this.#finished()
    this.saving = true
    this.unit.updater.saveSettings(this.stationForm.values)
    this.#render()
  }

  skipStation() {
    this.clearSecret()
    this.#finished()
  }

  editWifi() {
    this.saving = false
    this.stationReadiness.stop()
    this.#stage({ stage: "station" })
    this.stationForm.editWifi(this.unit.state?.stationStatus?.wifiJoinError)
  }

  async #onboard(unit) {
    if (this.onboarding) return
    this.unit = unit
    const activates = ACTIVATES.has(unit.product)
    this.#stage({ stage: activates ? "activating" : "connected", failure: null })
    if (activates) {
      const result = await this.#activated(unit)
      if (!result.ok) {
        if (this.#shouldAutoRetry(unit, result)) {
          this.autoRetried = true
          this.#recordRetry(unit, result.notice, true)
          await new Promise(resolve => setTimeout(resolve, RETRY_DELAY_MS))
          if (this.left) return
          if (!(await this.#relink(unit))) return
          this.onboarding = null
          return this.#onboard(unit)
        }
        this.#stage({ stage: "activating", failure: result.notice })
        return
      }
    }
    const partner = this.partnerValue ? this.fleet.unit(this.partnerValue) : null
    if (partner?.linked && partner.product === PARTNER[unit.product]) {
      this.#stage({ stage: "pairing", step: "arming", failure: null })
      try {
        await pairTango({ fleet: this.fleet, ...sides(unit, partner), onStep: step => this.#step(step) })
      } catch (error) {
        if (!(error instanceof PairingFailed)) throw error
        this.pairFailure = { key: error.key, detail: error.detail }
        sharedJournal().record("installer.noticed", { key: error.key, detail: error.detail ?? null, phase: "pairing" })
      }
    }
    this.#stage({ stage: unit.product === "skypost" ? "station" : "aircraft" })
  }

  #shouldAutoRetry(unit, { notice, confirmed }) {
    return !confirmed && !this.autoRetried && Boolean(unit.handle) && AUTO_RETRY.has(notice?.key)
  }

  #activated(unit) {
    return new Promise(resolve => {
      const activator = this.#activator(unit)
      const earlier = activator.state.notice
      let asked = false
      let confirmed = false
      const stop = this.fleet.listen(() => check())
      const check = () => {
        const state = activator.state
        if (state.phase === "confirming") confirmed = true
        if (state.address) {
          stop()
          return resolve({ ok: true })
        }
        if (state.notice && state.notice !== earlier && state.notice.key !== "activated") {
          stop()
          return resolve({ ok: false, notice: state.notice, confirmed })
        }
        if (state.phase === "offline") activator.connect()
        if (state.phase === "ready" && state.read && !asked) {
          asked = true
          activator.activate()
        }
      }
      check()
    })
  }

  #stage(onboarding) {
    const previous = this.onboarding?.stage ?? this.installer.state.phase
    if (onboarding.stage !== previous) {
      const now = performance.now()
      sharedJournal().record("installer.stepped", { phase: onboarding.stage, previous, lasted_ms: Math.round(now - (this.steppedAt ?? now)) })
      this.steppedAt = now
    }
    this.onboarding = onboarding
    this.#render()
  }

  #step(step) {
    this.onboarding = { ...this.onboarding, step }
    this.#render()
  }

  #activator(unit) {
    const token = document.querySelector('meta[name="csrf-token"]')?.content
    const server = httpServer({ challenges: this.challengesValue, registrations: this.registrationsValue, token, browser: sharedJournal().browser })
    return unit.activator(({ device, onChange }) => new Activator({ server, device, onChange }))
  }

  async #download(product) {
    const choice = this.installersTarget.querySelector(`[data-installer="${product}"] select`)?.selectedOptions[0]
    if (!choice) throw new Error(say("setup_notices.no_image"))
    const response = await fetch(choice.value)
    if (!response.ok) throw new Error(`HTTP ${response.status}`)
    return { bytes: new Uint8Array(await response.arrayBuffer()), version: choice.dataset.version, sha256: choice.dataset.sha256 || null }
  }

  #render() {
    this.#linux()
    this.#adopt()
    if (this.onboarding) return this.#onboarding()
    const waiting = this.#awaiting()
    if (waiting) return this.#connectPanel(waiting)
    const state = this.installer.state
    if (!hasUsbLink() && !bluetoothReadiness().ready && state.phase === "idle") return this.#elsewhere(browserSupport())
    const panel = PANELS[state.phase]
    const name = this.#name(state)
    if (panel === "start") this.#start(state)
    if (panel === "drive") this.#drive(state, name)
    if (panel === "board") this.#board(state, name)
    if (panel === "writing") this.#writing(state, name)
    if (panel === "recover") this.#recover(state)
    const reason = this.failure ?? state.notice
    const notice = ASKED_ON_PANEL.has(reason?.key) || (panel === "start" && reason?.key === "not_listed") ? null : reason
    this.#show(panel, { notice: this.#onThisSystem(notice), scopes: state.writer === "esp_rom" && !this.failure ? BOARD_NOTICES : SETUP_NOTICES })
  }

  #adopt() {
    if (this.intentValue !== "activate" || this.onboarding || this.unit || this.connecting || this.installer.state.phase !== "idle") return
    const live = this.fleet.units.findLast(unit => unit.linked && unit.needsActivation)
    if (!live) return
    this.unit = live
    this.onboarding = { stage: "ready", failure: null }
  }

  #start(state) {
    const { ready, checks } = bluetoothReadiness()
    const serial = hasUsbLink()
    const usb = serial && this.#selectedImagesHaveUsb()
    const reading = state.phase === "reading" || Boolean(this.connectingPicked)
    const idle = ["idle", "running_skyblip"].includes(state.phase) && !this.connectingPicked
    this.startTextTarget.textContent = say(reading ? "setup.reading" : serial && ready ? "setup.start" : serial ? "setup.start_usb" : "setup.start_nearby")
    this.pluggedTarget.hidden = !serial
    this.pluggedTarget.disabled = !this.installersReady || !idle
    this.nearbyTarget.hidden = !ready
    this.nearbyTarget.disabled = !idle
    this.newHereTarget.hidden = !serial
    for (const each of this.newElsewhereTargets) each.hidden = serial
    this.phoneAheadTarget.hidden = ready || usb || checks.flag === "missing"
    const reason = this.failure ?? state.notice
    if (reason && reason !== this.lostOpenedFor && ["port_closed", "not_listed"].includes(reason.key)) {
      this.lostOpenedFor = reason
      this.lostTarget.open = true
    }
  }

  #board(state, name) {
    const image = this.#boardImage()
    const asking = state.silent && !this.boardConfirmed
    const approving = !asking && Boolean(image)
    const development = image?.dataset.track === "development"
    const tag = image?.dataset.tag
    this.boardYesTarget.hidden = !asking
    this.boardNoTarget.hidden = !asking
    this.boardInstallTarget.hidden = !approving
    this.boardWaitTarget.hidden = asking || (approving && !development)
    this.boardCancelTarget.hidden = asking || !approving || development
    this.boardInstallTarget.textContent = say("setup.board.install", { tag })
    this.boardTextTarget.textContent = asking ? say("setup.board.ask")
      : !approving ? say("setup_notices.no_image")
      : say(development ? "setup.board.development" : "setup.board.approve", { tag, name })
  }

  #boardImage() {
    return this.installersTarget.querySelector('[data-installer="skypost"] select')?.selectedOptions[0] ?? null
  }

  #writing(state, name) {
    this.writingTextTarget.textContent = state.version ? say("setup.writing", { version: state.version, name }) : say("setup.downloading", { name })
    if (state.progress) this.writingBarTarget.value = state.progress.percent / 100
    else this.writingBarTarget.removeAttribute("value")
  }

  #recover(state) {
    this.recoverTextTarget.textContent = say(this.wroteTo === state.port || state.wrote ? "setup.recover.text" : "setup.recover.stopped")
    this.checkAgainTarget.hidden = !state.wrote
    this.installAgainTarget.hidden = WRONG_BOARD.has(state.notice?.key)
    this.installAgainTarget.classList.toggle("button-app--quiet", state.wrote)
  }

  #selectedImagesHaveUsb() {
    const selected = [...this.installersTarget.querySelectorAll("[data-installer] select")].map(select => select.selectedOptions[0]).filter(Boolean)
    return selected.length === 0 || selected.every(option => option.dataset.usbLink === "true")
  }

  #imageHasUsb(waiting) {
    return Boolean(waiting?.usbLink)
  }

  #elsewhere(support) {
    this.#show("unsupported", { text: say(`setup.unsupported_${support}`), copy: true, byHand: true })
  }

  #drive(state, name) {
    const drive = DRIVE_NAMES[state.product] ?? `${DRIVE_NAMES.go}${say("setup.or")}${DRIVE_NAMES.bravo}`
    this.driveTextTarget.textContent = say(this.#driveWords(state), { name, drive })
    this.byHandTarget.hidden = !["unidentified", "by_hand"].includes(state.drive) && state.notice?.key !== "drive_closed"
    for (const item of this.byHandTarget.children) item.hidden = Boolean(state.product) && item.dataset.product !== state.product
    for (const field of this.installersTarget.querySelectorAll("[data-installer]")) {
      field.hidden = field.dataset.installer === "skypost" || field.querySelector("select").options.length < 2 || (Boolean(state.product) && field.dataset.installer !== state.product)
    }
    this.chooseDriveTarget.hidden = typeof window.showDirectoryPicker !== "function"
    this.chooseDriveTarget.disabled = state.phase !== "drive"
    this.chooseDriveTarget.textContent = say(state.notice?.key === "drive_closed" ? "setup.choose_drive_again" : "setup.choose_drive")
  }

  #driveWords(state) {
    if (state.drive === "restarted") return "setup.drive"
    if (state.drive === "ready") return "setup.drive_ready"
    if (state.drive === "unidentified") return state.product ? "setup.drive_unidentified_known" : "setup.drive_unidentified"
    return state.product ? "setup.drive_gesture" : "setup.drive_by_hand"
  }

  #verified(unit, waiting) {
    const matches = unit.linked && this.#matchesInstalled(unit, waiting)
    if (matches && this.#provesWritten(unit)) {
      if (waiting.build) sharedJournal().record("installer.verified", { product: waiting.product, build: waiting.build }, { device: unit.slug })
      return true
    }
    this.#connectFailed(matches ? this.installer.state.notice : { key: "not_verified" }, unit.slug)
    unit.disconnect()
    return false
  }

  #provesWritten(unit) {
    const { phase, writer } = this.installer.state
    if (phase !== "written" || writer !== "esp_rom") return true
    this.installer.verify(unit.state)
    return this.installer.state.verified
  }

  #connectPanel(waiting) {
    if (waiting.from === "activate") return this.#findNew()
    const name = this.#name(waiting)
    const { ready, checks } = bluetoothReadiness()
    const usb = hasUsbLink() && this.#imageHasUsb(waiting)
    if (!ready && !hasUsbLink()) return this.#show("unsupported", { text: say("setup.resumed_no_bluetooth", { name }), copy: true })
    const code = tagText(waiting.tag) ?? "…"
    const listed = { go: `activate ${code} skyBlip`, bravo: `skyBlip Bravo ${code}`, skypost: `activate ${code} skyPost` }[waiting.product]
    const showChoices = browserSupport() !== "phone" && (!ready || Boolean(this.connectFailed)) && !this.resumedHere
    this.connectPrimaryTarget.hidden = !ready
    this.connectTarget.hidden = !ready
    this.connectTarget.textContent = say(waiting.build ? "setup.verify" : "setup.connect")
    this.androidCardTarget.hidden = !showChoices
    this.continueHereTarget.hidden = !(ready || usb)
    this.usbCardTarget.hidden = !usb || !(showChoices || this.resumedHere)
    this.choicesTarget.hidden = !showChoices && this.usbCardTarget.hidden
    this.#setConnectButtons(Boolean(this.connecting))
    if (showChoices) {
      this.installer.releaseGuard()
      this.handoffCodeTarget.src = this.#handoffCode(waiting)
      this.handoffTextTarget.textContent = say("setup.choices.android_body")
      this.handoffNoteTarget.textContent = say({ go: "setup.choices.android_note_go", bravo: "setup.choices.android_note", skypost: "setup.choices.android_note_skypost" }[waiting.product], { name: listed })
      const cause = !ready ? (checks.flag === "missing" ? "flag" : checks.adapter === "missing" ? "adapter" : "browser") : this.failure?.key
      if (cause) this.#handOff(waiting, cause)
    }
    const showAnother = browserSupport() === "usb" && (waiting.from === "tab" || Boolean(this.failure))
    this.anotherTarget.hidden = !showAnother
    this.anotherTarget.textContent = say(this.failure ? "setup.install_again" : "setup.another")
    this.connectSecondaryTarget.hidden = !showAnother
    if (!ready && usb) {
      this.connectTextTarget.textContent = say(waiting.build ? "setup.verify_choose" : "setup.resumed_choose", { name })
      this.connectHintTarget.textContent = ""
    } else if (!ready && !usb) {
      this.connectTextTarget.textContent = say("setup.verify_no_bluetooth", { name })
      const action = say(waiting.build ? "setup.verify" : "setup.connect")
      this.connectHintTarget.textContent = checks.flag === "missing" ? say("setup.connect_after_flag")
        : checks.adapter === "missing" ? say("setup.connect_after_adapter", { action }) : ""
    } else {
      const message = waiting.build ? (waiting.trusted ? "setup.verify_trusted" : "setup.verify_written") : "setup.resumed"
      this.connectTextTarget.textContent = say(message, { name })
      this.connectHintTarget.textContent = say("setup.choose_in_list", { name: listed })
    }
    this.#show("connect", { notice: this.failure })
  }

  #findNew() {
    const { ready } = bluetoothReadiness()
    const usb = hasUsbLink()
    if (!ready && !usb) return this.#show("unsupported", { text: say("activation_notices.no_bluetooth"), copy: true })
    this.connectPrimaryTarget.hidden = false
    this.connectTarget.hidden = false
    this.connectTarget.textContent = say("setup.connect")
    this.choicesTarget.hidden = !(ready && usb && this.connectFailed)
    this.androidCardTarget.hidden = true
    this.usbCardTarget.hidden = this.choicesTarget.hidden
    this.connectSecondaryTarget.hidden = true
    this.connectTextTarget.textContent = say(ready ? "setup.find_new" : "setup.find_new_usb")
    this.connectHintTarget.textContent = ""
    this.#setConnectButtons(Boolean(this.connecting))
    this.#show("connect", { notice: this.failure, scopes: ["activation_notices", "setup_notices", "notices"] })
  }

  #matchesInstalled(unit, { product, tag, build }) {
    if (product && unit.product !== product) return false
    if (tag !== null && tag !== undefined && unit.tag !== tag) return false
    if (build) {
      const { identity, image, running } = unit.state ?? {}
      if ((running ?? identity?.version) !== build || image?.state !== "confirmed") return false
    }
    return true
  }

  #handoffCode({ product, tag, build }) {
    const query = new URLSearchParams({ installed: product ?? this.productValue })
    if (tagText(tag)) query.set("tag", tagText(tag).toLowerCase())
    if (build) query.set("build", build)
    return `${this.handoffValue}?${query}`
  }

  #handOff({ product }, cause) {
    if (this.handedOff === cause) return
    this.handedOff = cause
    sharedJournal().record("installer.handed_off", { product, cause })
  }

  #awaiting() {
    const state = this.installer.state
    if (state.phase === "written") return state
    if (state.phase !== "idle") return null
    return this.resumed ?? (this.intentValue === "activate" && !this.abandoned ? { product: null, tag: null, build: null, usbLink: true, from: "activate" } : null)
  }

  #installerChanged(state) {
    if (state.phase === "writing") this.wroteTo = state.port
    if (state.phase === "running_skyblip" && state.port) {
      this.#connectPickedUsb(state.port)
      return
    }
    if (state.writer === "esp_rom" && this.channelValue && state.phase === "identified") {
      return this.#startOver({ key: "skypost_fixed_channel" })
    }
    if (state.phase === "written" && state.wrote) {
      this.connectFailed = false
      this.missedList = false
      this.resumedHere = false
      const { product, tag, trusted, build, usbLink } = state
      this.#storage()?.setItem(INSTALLED_KEY, JSON.stringify({ product, tag, trusted, build, usbLink: Boolean(usbLink) }))
    }
    this.#render()
  }

  #handedOver() {
    if (!this.installedValue) return null
    return { product: this.installedValue, tag: this.tagValue ? parseInt(this.tagValue, 16) : null, build: this.buildValue, trusted: false, from: "code" }
  }

  #recalled() {
    const stored = this.#storage()?.getItem(INSTALLED_KEY)
    return stored ? { ...JSON.parse(stored), from: "tab" } : null
  }

  #forget() {
    this.resumed = null
    this.handedOff = false
    this.connectFailed = false
    this.missedList = false
    this.resumedHere = false
    this.abandoned = true
    this.#storage()?.removeItem(INSTALLED_KEY)
  }

  #storage() {
    try {
      return window.sessionStorage
    } catch (error) {
      console.warn("This browser blocks site data, so the setup forgets the unit it installed on a reload:", error.message)
      return null
    }
  }

  #onboarding() {
    const { stage, failure } = this.onboarding
    if (stage === "aircraft") return this.#aircraft()
    if (stage === "station") return this.#station()
    if (stage === "done") return this.#done()
    const unit = this.unit
    const station = unit.product === "skypost"
    const ready = stage === "ready"
    const activator = ACTIVATES.has(unit.product) && !ready ? this.#activator(unit) : null
    const confirming = activator?.state.phase === "confirming"
    this.activateTarget.hidden = !ready || !unit.linked
    this.finishTextTarget.textContent = ready ? say("setup.ready_to_activate", { name: shortName(unit) }) : stage === "pairing" ? this.#pairingText() : !activator ? "" : confirming ? say(station ? "setup.confirm_activation_skypost" : "setup.confirm_activation")
      : ACTIVATING[activator.state.phase] ? say(ACTIVATING[activator.state.phase]) : say("setup.activating", { name: this.#name(unit) })
    if (this.glass) confirming ? this.glass.show({ title: "ACTIVATE", prompt: "register", product: PRODUCT_WORDS[unit.product], station }) : this.glass.hide()
    this.pressBravoTarget.hidden = stage !== "pairing" || this.onboarding.step !== "press_bravo"
    this.retryTarget.hidden = !failure || RECONNECT.has(failure.key)
    this.reconnectTarget.hidden = !RECONNECT.has(failure?.key) && !(ready && !unit.linked)
    const waiting = this.#awaiting()
    const unitMayHaveUsb = unit.state?.identity ? Boolean(unit.state.identity.usbLink) : unit.state?.identityRefused !== "unknown_command"
    const canSwitchUsb = Boolean(failure) && unit.transport !== "usb" && hasUsbLink() && (waiting ? this.#imageHasUsb(waiting) : unitMayHaveUsb)
    this.useUsbTarget.hidden = !canSwitchUsb || !this.activationHandoffTarget.hidden
    this.useUsbTarget.disabled = Boolean(this.connecting)
    const canPhone = browserSupport() === "usb" && ((failure?.key === "small_mtu" && this.mtuRetry === unit) || PHONE_FAILURES.has(failure?.key))
    this.usePhoneTarget.hidden = !canPhone || !this.activationHandoffTarget.hidden
    const shownFailure = failure?.key === "small_mtu" && canSwitchUsb ? { ...failure, key: "small_mtu_usb" } : failure
    this.#show("finish", { notice: shownFailure, scopes: ["activation_notices", "notices"] })
  }

  #pairingText() {
    const partner = this.fleet.unit(this.partnerValue)
    const { go, bravo } = sides(this.unit, partner)
    return say(`tango.steps.${this.onboarding.step}`, { go: shortName(go), bravo: shortName(bravo) })
  }

  #station() {
    const unit = this.unit
    const state = unit.linked ? unit.state : null
    if (this.saving && state?.notice?.during === "set" && state.notice.key === "saved") {
      this.clearSecret()
      return this.#finished({ saved: true })
    }
    this.stationForm.render(state)
    const working = Boolean(this.saving) && ["asking", "confirming"].includes(state?.phase)
    const again = !unit.linked || Boolean(state?.refusedOnDevice)
    const changed = Object.keys(this.stationForm.changes).length > 0
    this.stationFieldsTarget.disabled = working || !state?.settings
    this.saveStationTarget.hidden = again
    this.saveStationTarget.disabled = working || !state?.settings
    this.saveStationTarget.textContent = say(changed ? "setup.save" : "setup.done")
    this.stationReconnectTarget.hidden = !again
    this.stationLaterTarget.hidden = working || (!changed && !again)
    const confirming = working && state.phase === "confirming"
    if (this.glass) confirming ? this.glass.show({ title: "SETTINGS", prompt: "set", product: PRODUCT_WORDS.skypost, station: true }) : this.glass.hide()
    this.#show("station", { notice: this.#saveNotice(unit) ?? (unit.linked ? null : unit.state?.notice), scopes: ["skypost.station.notices", "set_notices", "notices"] })
  }

  #case() {
    if (this.unit.product === "skypost") return "skypost"
    const go = this.unit.product === "go" ? this.unit : null
    const paired = this.unit.state?.pairedTag !== null && this.unit.state?.pairedTag !== undefined
    if (paired) return "tango"
    return go ? "go" : "bravo"
  }

  #aircraftUnit() {
    if (this.unit.product === "go") return this.unit
    if (this.#case() === "tango") return this.fleet.units.find(unit => unit.product === "go" && unit.linked && unit.tag === this.unit.state.pairedTag) ?? null
    return this.unit
  }

  #aircraft() {
    const kind = this.#case()
    const target = this.#aircraftUnit()
    const state = target?.state
    if (this.saving && state?.notice?.during === "set" && state.notice.key === "saved") return this.#finished({ saved: true })
    if (state?.settings && this.filled !== target) this.#fill(state.settings, target)
    const shown = kind === "tango" && !this.editing ? [] : FIELDS[kind]
    for (const field of this.aircraftFieldsTarget.querySelectorAll("[data-setting]")) field.hidden = !shown.includes(field.dataset.setting)
    if (kind === "tango" && this.editing) this.transponderTarget.open = true
    this.aircraftTextTarget.textContent = say(`setup.aircraft_${kind === "tango" && this.editing ? "go" : kind}`)
    this.transponderSummaryTarget.textContent = say(kind === "bravo" ? "setup.transponder_known" : "setup.transponder_go")
    const typed = Object.keys(this.#typed()).length > 0
    const working = this.saving && ["asking", "confirming"].includes(state?.phase)
    this.saveTarget.textContent = say(typed ? "setup.save" : "setup.done")
    this.saveTarget.disabled = working
    this.editNowTarget.hidden = kind !== "tango" || this.editing
    this.laterTarget.hidden = !typed || working
    this.aircraftFieldsTarget.disabled = working
    const confirming = this.saving && state?.phase === "confirming" && state.task === "set"
    if (this.glass) confirming ? this.glass.show({ title: "SETTINGS", prompt: "set", product: PRODUCT_WORDS[target.product], lamp: target.product === "bravo",
      argument: JSON.stringify(state.asked), settings: JSON.stringify({ command: "set", ...settingsFrame(state.settings ?? {}) }) }) : this.glass.hide()
    const saveNotice = this.#saveNotice(target)
    this.#show("aircraft", { notice: saveNotice ?? this.pairFailure, scopes: saveNotice ? ["setup_notices", "set_notices", "notices"] : ["pair_notices", "notices"] })
  }

  #saveNotice(target) {
    const notice = target?.state?.notice
    if (!this.saving || !notice || notice.key === "saved") return null
    if (["link_lost", "usb_link_lost"].includes(notice.key) && !target.linked) return { key: "save_dropped" }
    return notice.during === "set" ? notice : null
  }

  #fill(settings, target) {
    this.filled = target
    for (const field of this.aircraftFieldsTarget.querySelectorAll("[name]")) {
      if (field.name in settings) showSetting(field, settings[field.name])
    }
  }

  #typed() {
    const stored = this.#aircraftUnit()?.state?.settings ?? {}
    const typed = {}
    for (const field of this.aircraftFieldsTarget.querySelectorAll("[data-setting]:not([hidden]) [name]")) {
      const value = readSetting(field)
      if (field.name in stored && value !== stored[field.name]) typed[field.name] = value
    }
    return typed
  }

  #finished({ saved = false } = {}) {
    const kind = this.#case()
    const shown = this.#aircraftUnit() ?? this.unit
    const partner = kind === "tango" ? this.fleet.units.find(unit => unit !== shown && unit.linked && unit.product === PARTNER[shown.product]) : null
    this.doneInfo = {
      kind, shown, partner,
      slug: shown.slug,
      product: shown.product,
      name: shortName(shown),
      listName: shown.name,
      partnerName: partner ? shortName(partner) : "",
      other: PARTNER[this.unit.product],
    }
    this.doneInfo.saved = saved
    this.doneHandedOff = false
    sharedJournal().record("installer.finished", { kind, saved })
    this.#forget()
    this.saving = false
    this.#stage({ stage: "done" })
  }

  #done() {
    if (this.glass) this.glass.hide()
    const { kind, shown, saved, slug, name, listName, partnerName, other } = this.doneInfo
    const station = kind === "skypost"
    const unsaved = shown.linked && shown.state?.settings?.wifi_ssid ? "setup.done_skypost_kept" : "setup.done_skypost_later"
    this.doneTextTarget.textContent = say(station && !saved ? unsaved : `setup.done_${kind}`, { name, partner: partnerName })
    this.stationDoneTarget.hidden = !station
    if (station) this.stationReadiness.render(shown)
    this.openTarget.href = this.#path(slug)
    this.openTarget.textContent = say("setup.open", { name })
    const known = this.fleet.units.some(unit => unit.product === other && (unit.remembered || unit.linked))
    this.setUpPartnerTarget.hidden = !other || known || Boolean(this.doneHandedOff)
    this.setUpPartnerTarget.href = `${this.setupValue}?for=${this.unit.slug}`
    this.setUpPartnerTarget.textContent = say("tango.set_up", { other: PRODUCT_WORDS[other] })
    const offerPhone = browserSupport() === "usb" && bluetoothReadiness().ready
    this.phoneCardTarget.hidden = !offerPhone
    if (offerPhone) {
      this.phoneOfferTarget.hidden = Boolean(this.doneHandedOff)
      this.phoneHandoffTarget.hidden = !this.doneHandedOff
      this.phoneOfferTextTarget.textContent = say("setup.done_phone.body", { name })
      this.disconnectForPhoneTarget.disabled = Boolean(this.disconnectingForPhone)
      if (this.doneHandedOff) {
        this.doneCodeTarget.src = `${this.#path(slug)}/handoff`
        this.doneHandoffTextTarget.textContent = say("setup.done_phone.scan", { name: listName })
      }
    }
    for (const item of this.guidesTarget.children) item.hidden = kind !== "tango" && item.dataset.product !== kind
    this.#show("done")
  }

  #linux(state = this.installer.state) {
    const linux = onDesktopLinux(navigator)
    const needBluetooth = !(hasUsbLink() && this.#selectedImagesHaveUsb()) && bluetoothReadiness().checks.flag === "missing"
    for (const each of this.linuxTargets) each.hidden = !linux
    this.bluetoothFirstTarget.hidden = !needBluetooth
    const panel = this.linuxTargets.find(el => el.tagName === "DETAILS")
    const reason = needBluetooth ? "bluetooth" : state?.notice?.key === "port_busy" ? state.notice : null
    if (panel && reason && this.linuxOpenedFor !== reason) {
      this.linuxOpenedFor = reason
      panel.open = true
    } else if (!reason) {
      this.linuxOpenedFor = null
    }
  }

  #onThisSystem(notice) {
    return notice?.key === "port_busy" && onDesktopLinux(navigator) ? { ...notice, key: "port_busy_linux" } : notice
  }

  #name({ product, tag }) {
    if (!product) return say("setup.the_device")
    return [PRODUCT_WORDS[product], tagText(tag)].filter(Boolean).join(" ")
  }

  #show(panel, { text = null, notice = null, scopes = SETUP_NOTICES, copy = false, byHand = !copy } = {}) {
    for (const each of this.panelTargets) each.hidden = each.dataset.panel !== panel
    if (panel === "unsupported") this.unsupportedTextTarget.textContent = text
    this.copyLinkTarget.hidden = !copy
    this.byHandLinkTarget.hidden = !byHand
    const step = STEPS[panel]
    for (const item of this.stepsTarget.children) {
      if (item.dataset.step === step) item.setAttribute("aria-current", "step")
      else item.removeAttribute("aria-current")
    }
    this.stepsTarget.hidden = panel === "unsupported"
    const message = notice ? sayNotice(notice, ...scopes) : ""
    const portClosed = notice?.key === "port_closed"
    const portTrouble = portClosed || notice?.key === "port_busy" || notice?.key === "port_busy_linux"
    this.messageTarget.hidden = !message
    this.messageTextTarget.hidden = !message
    this.messageTextTarget.textContent = message
    this.enterDriveTarget.hidden = !portTrouble || this.installer.state.writer === "esp_rom"
    this.noDeviceTarget.hidden = !portClosed
    for (const each of this.downgradedBootloaderTargets) each.hidden = notice?.key !== "downgraded_bootloader"
  }

  #path(slug) {
    return `${this.devicesValue}/${slug}`
  }
}
