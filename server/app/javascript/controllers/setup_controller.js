import { Controller } from "@hotwired/stimulus"
import { Turbo } from "@hotwired/turbo-rails"
import { Activator, httpServer } from "#skyblip/activation"
import { bluetoothReadiness, hasUsbLink, installedNames } from "#skyblip/fleet"
import { joinFleet } from "#skyblip/legacy_station"
import { handOffStationDevice } from "#skyblip/skypost"
import { DRIVE_NAMES, Installer } from "#skyblip/installer"
import { sharedJournal } from "#skyblip/journal"
import { browserSupport, onDesktopLinux } from "#skyblip/readiness"
import { readSetting, settingsFrame, showSetting } from "#skyblip/settings"
import { PARTNER, PairingFailed, pairTango, sides, tagText } from "#skyblip/tango"
import { storedBrowserKey } from "#skyblip/trust"
import { shortName } from "controllers/briefing/facts"
import { say, sayNotice } from "controllers/briefing/words"

const PANELS = {
  idle: "start", choosing_port: "start", reading: "start", running_skyblip: "start", esp_rom: "start",
  drive: "drive", choosing_drive: "drive", downloading: "writing", writing: "writing",
}
const STEPS = { start: "install", drive: "install", writing: "install", connect: "connect", phone: "connect", finish: "connect", aircraft: "aircraft", done: "aircraft" }
const INSTALLED_KEY = "skyblip.setup.installed.v1"
const SETUP_NOTICES = ["setup_notices", "notices"]
const ACTIVATING = { asking: "words.asking_server", registering: "words.registering", unlocking: "words.registering" }
const PRODUCT_WORDS = { go: "Go", bravo: "Bravo" }
const RECONNECT = new Set(["cancelled", "refused_on_device", "claimed", "usb_link_lost"])
const AUTO_RETRY = new Set(["link_lost", "failed"])
const PHONE_FAILURES = new Set(["link_lost", "usb_link_lost", "unreachable", "usb_unreachable", "usb_unreachable_linux", "failed"])
const RETRY_DELAY_MS = globalThis.__skyblipTestTimings?.retryDelayMs ?? 400
const FIELDS = { go: ["aircraft_type", "callsign", "aircraft_address"], tango: ["aircraft_type", "callsign", "aircraft_address"], bravo: ["aircraft_address"] }

export default class extends Controller {
  static targets = ["steps", "panel", "install", "driveText", "byHand", "chooseDrive", "writingText", "connectText", "connectPrimary", "connect", "connectSecondary", "connectHint",
                    "choices", "androidCard", "usbCard", "usbCardConnect", "handoff", "handoffCode", "handoffText", "handoffNote",
                    "finishText", "pressBravo", "retry", "reconnect", "useUsb", "aircraftText", "aircraftFields", "transponder", "transponderSummary", "save", "editNow", "later",
                    "doneText", "open", "setUpPartner", "phoneCard", "phoneOffer", "phoneOfferText", "disconnectForPhone", "phoneHandoff", "doneCode", "doneHandoffText", "guides",
                    "unsupportedText", "message", "messageText", "connectRunning", "enterDrive", "noDevice", "downgradedBootloader", "installers",
                    "linux", "bluetoothFirst", "phoneAhead", "another", "copyLink", "byHandLink", "usePhone", "activationHandoff", "activationCode"]
  static values = { devices: String, setup: String, partner: String, channel: String, challenges: String, registrations: String, installed: String, tag: String, handoff: String, build: String }
  static outlets = ["glass"]

  connect() {
    this.session = joinFleet(() => this.#render())
    this.fleet = this.session.fleet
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
    this.session.leave()
  }

  glassOutletConnected(glass) {
    this.glass = glass
  }

  glassOutletDisconnected() {
    this.glass = null
  }

  restart() {
    this.failure = null
    return this.installer.restart()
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
    return this.restart()
  }

  async connectInstalled({ currentTarget = null, params: { via } = {} } = {}) {
    this.failure = null
    this.autoRetried = false
    const waiting = this.#awaiting() ?? { product: this.unit?.product ?? null, tag: this.unit?.tag ?? null, build: null }
    const useUsb = via === "usb" || (!bluetoothReadiness().ready && hasUsbLink() && this.#imageHasUsb(waiting))
    const button = currentTarget ?? (via === "usb" ? (this.onboarding ? this.useUsbTarget : this.usbCardConnectTarget) : this.connectTarget)
    button.disabled = true
    try {
      const unit = useUsb
        ? await this.fleet.connectNewUsb({ filter: "installed" })
        : await this.fleet.connectNew(installedNames(waiting.product, waiting.tag))
      if (!unit) {
        this.#notListed(useUsb)
      } else if (unit.skypostPath) {
        this.#connectFailed({ key: "not_verified" }, unit.slug)
      } else if (!unit.linked || unit.state?.notice?.key === "claimed") {
        this.#connectFailed(this.#unreached(unit), unit.slug)
      } else if (this.#verified(unit, waiting)) {
        this.connectFailed = false
        this.onboarding = null
        this.#onboard(unit)
      }
    } catch (error) {
      this.#connectFailed({ key: "failed", detail: error.message })
    } finally {
      button.disabled = false
    }
    this.#render()
  }

  async #connectPickedUsb(port) {
    this.failure = null
    this.autoRetried = false
    this.connectingPicked = true
    this.#render()
    try {
      const unit = await this.fleet.connectNewUsb({ port, filter: "new" })
      if (this.left) return
      if (unit?.product === "skypost" || unit?.skypostPath) {
        if (this.channelValue) {
          this.failure = { key: "skypost_fixed_channel" }
        } else if (this.#enterUnit(unit)) {
          return
        }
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

  async connectRunning() {
    this.failure = null
    this.autoRetried = false
    try {
      const unit = await this.fleet.connectNew()
      if (this.#enterUnit(unit)) return
    } catch (error) {
      this.#connectFailed({ key: "failed", detail: error.message })
    }
    this.#render()
  }

  #enterUnit(unit) {
    if (unit?.skypostPath) {
      handOffStationDevice(unit.handle, { slug: unit.skypostSlug })
      Turbo.visit(unit.skypostPath)
      return true
    }
    if (unit && (!unit.linked || unit.state?.notice?.key === "claimed")) {
      this.#connectFailed(this.#unreached(unit), unit.slug)
      return false
    }
    if (unit?.needsActivation || unit?.slug.startsWith("activate-")) {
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
    }
    sharedJournal().record("installer.noticed", { key: failure.key, phase: "connect" })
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
    const unit = this.unit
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

  async #onboard(unit) {
    if (this.onboarding) return
    this.unit = unit
    this.#stage({ stage: unit.product === "go" ? "activating" : "connected", failure: null })
    if (unit.product === "go") {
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
    this.#stage({ stage: "aircraft" })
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
    return { bytes: new Uint8Array(await response.arrayBuffer()), version: choice.dataset.version }
  }

  #render() {
    this.#linux()
    if (this.onboarding) return this.#onboarding()
    const waiting = this.#awaiting()
    if (waiting) return this.#connectPanel(waiting)
    const support = browserSupport()
    const state = this.installer.state
    if (support !== "usb" && state.phase === "idle") return this.#elsewhere(support)
    const panel = PANELS[state.phase]
    const name = this.#name(state)
    if (panel === "start") this.#start(state)
    if (panel === "drive") this.#drive(state, name)
    if (panel === "writing") this.writingTextTarget.textContent = state.version ? say("setup.writing", { version: state.version, name }) : say("setup.downloading", { name })
    this.#show(panel, { notice: this.#onThisSystem(this.failure ?? state.notice) })
  }

  #start(state) {
    const { ready, checks } = bluetoothReadiness()
    const usb = hasUsbLink() && this.#selectedImagesHaveUsb()
    this.installTarget.disabled = !this.installersReady || !["idle", "running_skyblip", "esp_rom"].includes(state.phase) || Boolean(this.connectingPicked)
    this.phoneAheadTarget.hidden = ready || usb || checks.flag === "missing"
  }

  #selectedImagesHaveUsb() {
    const selected = [...this.installersTarget.querySelectorAll("[data-installer] select")].map(select => select.selectedOptions[0]).filter(Boolean)
    return selected.length === 0 || selected.every(option => option.dataset.usbLink === "true")
  }

  #imageHasUsb(waiting) {
    return Boolean(waiting?.usbLink)
  }

  #elsewhere(support) {
    if (support === "phone" && bluetoothReadiness().ready) return this.#show("phone", { notice: this.failure })
    this.#show("unsupported", { text: say(`setup.unsupported_${support}`) })
  }

  #drive(state, name) {
    const drive = DRIVE_NAMES[state.product] ?? `${DRIVE_NAMES.go}${say("setup.or")}${DRIVE_NAMES.bravo}`
    this.driveTextTarget.textContent = say(this.#driveWords(state), { name, drive })
    this.byHandTarget.hidden = !["unidentified", "by_hand"].includes(state.drive) && state.notice?.key !== "drive_closed"
    for (const item of this.byHandTarget.children) item.hidden = Boolean(state.product) && item.dataset.product !== state.product
    for (const field of this.installersTarget.querySelectorAll("[data-installer]")) {
      field.hidden = field.querySelector("select").options.length < 2 || (Boolean(state.product) && field.dataset.installer !== state.product)
    }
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
    if (unit.linked && this.#matchesInstalled(unit, waiting)) {
      if (waiting.build) sharedJournal().record("installer.verified", { product: waiting.product, build: waiting.build }, { device: unit.slug })
      return true
    }
    this.#connectFailed({ key: "not_verified" }, unit.slug)
    unit.disconnect()
    return false
  }

  #connectPanel(waiting) {
    const name = this.#name(waiting)
    const { ready, checks } = bluetoothReadiness()
    const usb = hasUsbLink() && this.#imageHasUsb(waiting)
    if (!ready && !hasUsbLink()) return this.#show("unsupported", { text: say("setup.resumed_no_bluetooth", { name }), copy: true })
    const code = tagText(waiting.tag) ?? "…"
    const listed = waiting.product === "go" ? `activate ${code} skyBlip` : `skyBlip Bravo ${code}`
    const showChoices = browserSupport() !== "phone" && (!ready || Boolean(this.connectFailed))
    this.connectPrimaryTarget.hidden = !ready
    this.connectTarget.hidden = !ready
    this.connectTarget.textContent = say(waiting.build ? "setup.verify" : "setup.connect")
    this.choicesTarget.hidden = !showChoices
    this.androidCardTarget.hidden = !showChoices
    this.usbCardTarget.hidden = !(showChoices && usb)
    if (showChoices) {
      this.handoffCodeTarget.src = this.#handoffCode(waiting)
      this.handoffTextTarget.textContent = say("setup.choices.android_body")
      this.handoffNoteTarget.textContent = say(waiting.product === "go" ? "setup.choices.android_note_go" : "setup.choices.android_note", { name: listed })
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
    const query = new URLSearchParams({ installed: product })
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
    return state.phase === "idle" ? this.resumed : null
  }

  #installerChanged(state) {
    if (state.phase === "running_skyblip" && state.port) {
      this.#connectPickedUsb(state.port)
      return
    }
    if (state.phase === "esp_rom") {
      this.#openSkypostInstall()
      return
    }
    if (state.phase === "written") {
      this.connectFailed = false
      const { product, tag, trusted, build, usbLink } = state
      this.#storage()?.setItem(INSTALLED_KEY, JSON.stringify({ product, tag, trusted, build, usbLink: Boolean(usbLink) }))
    }
    this.#render()
  }

  #openSkypostInstall() {
    const link = this.element.querySelector('a[href*="/skypost/install"]')?.getAttribute("href")
    const path = link || this.setupValue.replace(/\/setup$/, "/skypost/install")
    Turbo.visit(path)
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
    if (stage === "done") return this.#done()
    const unit = this.unit
    const activator = unit.product === "go" ? this.#activator(unit) : null
    const confirming = activator?.state.phase === "confirming"
    this.finishTextTarget.textContent = stage === "pairing" ? this.#pairingText() : !activator ? "" : confirming ? say("setup.confirm_activation")
      : ACTIVATING[activator.state.phase] ? say(ACTIVATING[activator.state.phase]) : say("setup.activating", { name: `Go ${tagText(unit.tag) ?? ""}`.trim() })
    if (this.glass) confirming ? this.glass.show({ title: "ACTIVATE", prompt: "register", product: "Go" }) : this.glass.hide()
    this.pressBravoTarget.hidden = stage !== "pairing" || this.onboarding.step !== "press_bravo"
    this.retryTarget.hidden = !failure || RECONNECT.has(failure.key)
    this.reconnectTarget.hidden = !RECONNECT.has(failure?.key)
    const waiting = this.#awaiting()
    const unitMayHaveUsb = unit.state?.identity ? Boolean(unit.state.identity.usbLink) : unit.state?.identityRefused !== "unknown_command"
    const canSwitchUsb = Boolean(failure) && unit.transport !== "usb" && hasUsbLink() && (waiting ? this.#imageHasUsb(waiting) : unitMayHaveUsb)
    this.useUsbTarget.hidden = !canSwitchUsb || !this.activationHandoffTarget.hidden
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

  #case() {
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
    if (this.saving && state?.notice?.during === "set" && state.notice.key === "saved") return this.#finished()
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

  #finished() {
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
    this.doneHandedOff = false
    sharedJournal().record("installer.finished", { kind, saved: Boolean(this.saving) })
    this.#forget()
    this.saving = false
    this.#stage({ stage: "done" })
  }

  #done() {
    if (this.glass) this.glass.hide()
    const { kind, slug, name, listName, partnerName, other } = this.doneInfo
    this.doneTextTarget.textContent = say(`setup.done_${kind}`, { name, partner: partnerName })
    this.openTarget.href = this.#path(slug)
    this.openTarget.textContent = say("setup.open", { name })
    const known = this.fleet.units.some(unit => unit.product === other && (unit.remembered || unit.linked))
    this.setUpPartnerTarget.hidden = known || Boolean(this.doneHandedOff)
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

  #show(panel, { text = null, notice = null, scopes = SETUP_NOTICES, copy = false } = {}) {
    for (const each of this.panelTargets) each.hidden = each.dataset.panel !== panel
    if (panel === "unsupported") this.unsupportedTextTarget.textContent = text
    this.copyLinkTarget.hidden = !copy
    this.byHandLinkTarget.hidden = copy
    const step = STEPS[panel]
    for (const item of this.stepsTarget.children) {
      if (item.dataset.step === step) item.setAttribute("aria-current", "step")
      else item.removeAttribute("aria-current")
    }
    this.stepsTarget.hidden = panel === "unsupported"
    const message = notice ? sayNotice(notice, ...scopes) : ""
    const portClosed = notice?.key === "port_closed"
    const portTrouble = portClosed || notice?.key === "port_busy" || notice?.key === "port_busy_linux"
    const running = (panel === "unsupported" || portClosed) && bluetoothReadiness().ready
    this.messageTarget.hidden = !message && !running
    this.messageTextTarget.hidden = !message
    this.messageTextTarget.textContent = message
    this.connectRunningTarget.hidden = !running
    this.enterDriveTarget.hidden = !portTrouble
    this.noDeviceTarget.hidden = !portClosed
    for (const each of this.downgradedBootloaderTargets) each.hidden = notice?.key !== "downgraded_bootloader"
  }

  #path(slug) {
    return `${this.devicesValue}/${slug}`
  }
}
