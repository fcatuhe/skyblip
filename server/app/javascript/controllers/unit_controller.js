import { Turbo } from "@hotwired/turbo-rails"
import { bluetoothReadiness, hasUsbLink, nameOf } from "#skyblip/fleet"
import { listFrame } from "#skyblip/aircraft"
import { browserSupport } from "#skyblip/readiness"
import { canReachPair, connectPair, sharedPairUpdate } from "#skyblip/pair_update"
import { settingsFrame } from "#skyblip/settings"
import { DeviceController } from "controllers/briefing/device"
import { factsOf, imageName, newsOf, productWord, protocolsLine, running, runningName, shortName, trackOf } from "controllers/briefing/facts"
import { lastRead } from "controllers/briefing/last_read"
import { offerNewest, shelfIn } from "controllers/briefing/shelf"
import { PROMPTS, inNotes } from "controllers/briefing/notices"
import { alarmOn } from "controllers/briefing/alarm"
import { say, sayNotice } from "controllers/briefing/words"
import { partnerSlugOf, tagText } from "#skyblip/tango"

const WORKING = new Set(["asking", "confirming", "uploading", "installing", "rebooting"])

export default class extends DeviceController {
  static targets = ["name", "facts", "protocols", "menu", "disconnect", "notes", "banner", "bannerText", "bannerBoth", "bannerAction", "offline", "lastRead", "connect", "connectUsb", "oldUsbNotice", "updateOverUsb", "reconnect",
                    "settings", "firmwareRow", "firmware", "diagnosticsRow", "browsersRow", "browsersCount", "terminalRow", "forgetDialog", "forgetQuestion", "gated", "unsupported"]
  static values = { home: String, activation: String, named: Boolean, prompts: Array, needs: String }
  static outlets = ["glass"]

  connect() {
    this.framed = () => this.render()
    this.element.addEventListener("turbo:frame-load", this.framed)
    super.connect()
  }

  disconnect() {
    this.element.removeEventListener("turbo:frame-load", this.framed)
    super.disconnect()
  }

  async link({ params: { via } = {} } = {}) {
    this.failure = null
    const useUsb = via === "usb" || (!bluetoothReadiness().ready && hasUsbLink())
    try {
      const connected = await this.fleet.connect(this.slugValue, via ? { via } : {})
      if (!connected) {
        if (!useUsb) this.bleFailed = true
        const key = useUsb ? "not_listed_usb" : (browserSupport() === "phone" ? "not_listed_phone" : "not_listed")
        this.failure = { key }
      } else if (connected !== this.unit) {
        if (connected.linked) {
          this.failure = { key: "wrong_device", picked: shortName(connected), expected: shortName(this.unit ?? { slug: this.slugValue, name: nameOf(this.slugValue), record: {} }) }
        } else if (connected.state?.notice) {
          this.failure = connected.state.notice
        }
      } else if (!connected.linked) {
        if (!useUsb && !["other_tab_busy", "other_tab_usb"].includes(connected.state?.notice?.key)) this.bleFailed = true
      } else {
        this.bleFailed = false
      }
    } catch (error) {
      if (!useUsb) this.bleFailed = true
      this.failure = { key: "failed", detail: error.message }
    }
    this.render()
  }

  async reconnect() {
    const unit = this.unit
    const via = unit?.transport === "usb" ? "usb" : null
    if (unit.linked) {
      const dropped = new Promise(resolve => {
        const stop = this.fleet.listen(() => {
          if (!unit.linked) resolve(stop())
        })
      })
      unit.disconnect()
      await dropped
    }
    return this.link({ params: via ? { via } : {} })
  }

  unlink() {
    this.menuTarget.open = false
    this.unit?.disconnect()
  }

  askToForget() {
    this.menuTarget.open = false
    this.forgetQuestionTarget.textContent = say("words.forget_question", { name: this.unit.name })
    this.forgetDialogTarget.showModal()
  }

  forget() {
    this.fleet.forget(this.slugValue)
    Turbo.visit(this.homeValue)
  }

  updateBoth() {
    const partnerSlug = partnerSlugOf(this.unit, this.fleet.units)
    if (!partnerSlug) return Turbo.visit(this.bannerActionTarget.href)
    sharedPairUpdate().arm([this.slugValue, partnerSlug])
    connectPair(this.fleet, [this.slugValue, partnerSlug])
    Turbo.visit(this.bannerActionTarget.href)
  }

  render() {
    const unit = this.unit
    const state = unit?.state ?? null
    const linked = unit?.linked ?? false
    const named = this.namedValue
    const working = WORKING.has(state?.phase)
    const asks = this.promptsValue.includes(state?.task)
    if (named) this.nameTarget.textContent = unit?.name ?? nameOf(this.slugValue)
    this.#facts(unit, state)
    this.#protocols(linked, state)
    const settling = !named && state?.image?.state === "probation"
    this.menuTarget.hidden = !unit || settling || (working && !asks)
    this.disconnectTarget.hidden = !linked || settling || working
    this.reconnectTargets.forEach(button => (button.hidden = !state?.refusedOnDevice))
    this.#offline(unit, linked || state?.phase === "rebooting")
    this.#gate(unit, linked)
    this.#notes(unit, state)
    const asking = state?.phase === "confirming" && asks
    if (this.hasBannerTarget) this.#banner(unit, linked, asking || state?.refusedOnDevice || state?.status?.flight === "airborne")
    this.#rows(unit, state, linked && !asking)
    if (this.promptsValue.length > 0) this.#glass(unit, asking)
    if (named && linked) offerNewest(unit, shelfIn(this.element), this.betas)?.then(() => this.render())
  }

  #gate(unit, linked) {
    if (!this.hasGatedTarget) return
    const refused = linked && Boolean(unit.state.settings) && !unit.can(this.needsValue)
    this.gatedTarget.hidden = refused
    this.unsupportedTarget.hidden = !refused
  }

  #rows(unit, state, shown) {
    if (this.hasFirmwareRowTarget) this.#firmwareRow(state, shown)
    if (this.hasDiagnosticsRowTarget) this.diagnosticsRowTarget.hidden = !shown || !unit.can("diagnostics")
    if (this.hasTerminalRowTarget) this.terminalRowTarget.hidden = !shown
    if (this.hasBrowsersRowTarget) {
      const browsers = shown && unit.can("browsers") && state.trust === "trusted" ? state.browsers : null
      this.browsersRowTarget.hidden = !browsers
      this.browsersCountTarget.textContent = browsers ? browsers.length : ""
    }
  }

  #facts(unit, state) {
    const facts = unit ? factsOf(unit, this.betas) : [say("words.not_met")]
    const airborne = state?.status?.flight === "airborne" ? say("words.flight.airborne") : null
    this.factsTarget.replaceChildren(...facts.flatMap((fact, index) => {
      const item = Object.assign(document.createElement("span"), { textContent: fact })
      if (fact === airborne) item.className = "is-airborne"
      return index === 0 ? [item] : [" · ", item]
    }))
  }

  #protocols(linked, state) {
    const line = linked ? protocolsLine(state.protocols) : null
    this.protocolsTarget.hidden = !line
    this.protocolsTarget.textContent = line ?? ""
  }

  #offline(unit, away) {
    this.offlineTarget.hidden = away
    const busy = unit?.busy ?? false
    const bluetooth = bluetoothReadiness().ready
    const usb = hasUsbLink()
    const oldUsb = unit?.usbKnownMissing ?? false
    const canUsb = usb && !oldUsb
    const usbFallback = Boolean(this.bleFailed || (unit?.transport !== "usb" && ["small_mtu", "unreachable", "link_lost", "timeout", "failed", "claimed", "not_back"].includes(unit?.state?.notice?.key)))
    if (this.hasOldUsbNoticeTarget) this.oldUsbNoticeTarget.hidden = bluetooth || !usb || !oldUsb
    if (this.hasUpdateOverUsbTarget) this.updateOverUsbTarget.hidden = bluetooth || !usb || !oldUsb
    this.connectTarget.hidden = !bluetooth && !canUsb
    this.connectTarget.disabled = busy
    this.connectTarget.textContent = busy ? say("words.connecting") : this.connectTarget.dataset.label
    if (this.hasConnectUsbTarget) {
      this.connectUsbTarget.hidden = !(bluetooth && canUsb && usbFallback)
      this.connectUsbTarget.disabled = busy
      this.connectUsbTarget.textContent = busy ? say("words.connecting") : this.connectUsbTarget.dataset.label
    }
    if (this.hasLastReadTarget) this.#lastRead(unit, away)
  }

  #lastRead(unit, away) {
    const rows = lastRead(unit?.record ?? {}, this.settingsTarget)
    this.lastReadTarget.hidden = away || rows.length === 0
    this.lastReadTarget.replaceChildren(...rows.map(([term, value]) => {
      const row = document.createElement("div")
      const dt = document.createElement("dt")
      const dd = document.createElement("dd")
      dt.textContent = term
      dd.textContent = value
      row.append(dt, dd)
      return row
    }))
  }

  #notes(unit, state) {
    const notes = []
    if (unit && !unit.linked && unit.attempt?.kind === "update" && !WORKING.has(state?.phase)) notes.push([say("words.update_unfinished")])
    if (unit?.needsActivation) notes.push([say("notices.not_activated"), "activate"])
    if (state?.status?.flight === "airborne") notes.push([say(state.trust === "trusted" ? "words.in_flight_lock_trusted" : "words.in_flight_lock")])
    if (state?.refusedOnDevice) notes.push([say("words.reconnect_needed")])
    if (state?.image?.settings) notes.push([say(`notices.settings_${state.image.settings}`)])
    const notice = state?.notice
    const canUsb = hasUsbLink() && !(unit?.usbKnownMissing ?? false)
    const shownNotice = notice?.key === "small_mtu" && canUsb ? { ...notice, key: "small_mtu_usb" } : notice
    if (inNotes(shownNotice) && !state.refusedOnDevice) notes.push([sayNotice(shownNotice, "notices"), unit.linked ? "reconnect" : null])
    if (this.failure) notes.push([sayNotice(this.failure, "notices")])
    const shown = notes.filter(([text]) => text)
    const drawn = JSON.stringify(shown)
    if (drawn === this.drawnNotes) return
    this.drawnNotes = drawn
    this.notesTarget.replaceChildren(...shown.map(note => this.#note(...note)))
  }

  #note(text, action) {
    const note = document.createElement("p")
    note.textContent = text
    if (action === "activate") {
      const link = document.createElement("a")
      link.className = "button-app button-app--small"
      link.href = this.activationValue
      link.textContent = say("words.activate_now")
      note.append(" ", link)
    }
    if (action === "reconnect") {
      const button = document.createElement("button")
      button.type = "button"
      button.className = "button-app button-app--small"
      button.textContent = say("words.reconnect")
      button.dataset.action = "unit#reconnect"
      note.append(" ", button)
    }
    return note
  }

  #banner(unit, linked, quiet) {
    const news = unit ? newsOf(unit) : null
    const motionSensor = linked && unit.state.motionSensorWithoutFirmware
    const shown = Boolean(news || motionSensor) && !quiet
    this.bannerTarget.hidden = !shown
    const partnerSlug = linked ? partnerSlugOf(unit, this.fleet.units) : null
    const partner = partnerSlug ? this.fleet.unit(partnerSlug) : null
    const partnerCurrent = Boolean(partner?.linked && partner.state?.upgrade === false && !partner.state?.motionSensorWithoutFirmware)
    const reachable = canReachPair([unit, partner], { bluetooth: bluetoothReadiness().ready, usb: hasUsbLink() })
    const showBoth = linked && Boolean(partnerSlug) && reachable && !partnerCurrent
    if (this.hasBannerBothTarget) this.bannerBothTarget.hidden = !showBoth
    this.bannerActionTarget.hidden = !linked || showBoth
    const running = runningName(unit?.state?.running ?? unit?.record.running, trackOf(unit?.state, this.betas) ?? unit?.record.track)
    if (shown) this.bannerTextTarget.textContent = motionSensor ? say("words.motion_sensor_banner", { running }) : say("words.update_banner", { version: news, running })
  }

  #firmwareRow(state, linked) {
    this.firmwareRowTarget.hidden = !linked
    if (!linked) return
    const version = running(state.running, trackOf(state, this.betas))
    const news = state.motionSensorWithoutFirmware ? say("words.motion_sensor_needs") : state.upgrade === true ? say("words.firmware_out", { version: imageName(state.file) }) :
      state.upgrade === false ? say("words.firmware_current") : null
    this.firmwareTarget.textContent = [version, news].filter(Boolean).join(" · ")
  }

  #glass(unit, asking) {
    if (!this.glass) return
    const remembers = ["set", "pair"].includes(unit?.state?.task) && unit.state.trust === "proven"
    if (!asking) return this.glass.hide()
    const { task, asked, settings } = unit.state
    if (unit.product === "skypost") return this.glass.show({ title: PROMPTS[task], prompt: task, product: productWord(unit), station: true, remembers })
    const { sounds, onBravo } = alarmOn(unit.state)
    this.glass.show({
      sounds, paired: onBravo,
      title: PROMPTS[task], prompt: task, product: productWord(unit), lamp: unit.product === "bravo", remembers,
      argument: task === "set" ? JSON.stringify(asked) : task === "capture" ? `${asked.profile}:${unit.state.capture?.evictsFlights ?? 0}` : task === "pair" ? tagText(asked.tag) : "",
      settings: task === "set" ? JSON.stringify({ command: "set", ...settingsFrame(settings ?? {}), ...listFrame(unit.state) }) : ""
    })
  }
}
