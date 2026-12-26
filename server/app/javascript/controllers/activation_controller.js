import { Controller } from "@hotwired/stimulus"
import { Turbo } from "@hotwired/turbo-rails"
import { Activator, httpServer } from "#skyblip/activation"
import { bluetoothReadiness, hasUsbLink } from "#skyblip/fleet"
import { joinFleet } from "#skyblip/legacy_station"
import { sharedJournal } from "#skyblip/journal"
import { browserSupport } from "#skyblip/readiness"
import { handOffStationDevice } from "#skyblip/skypost"
import { tagText } from "#skyblip/tango"
import { factsOf, shortName } from "controllers/briefing/facts"
import { say, sayNotice } from "controllers/briefing/words"

const WORKING = { asking: "words.asking_server", registering: "words.registering", unlocking: "words.registering" }
const BUSY = new Set(["asking", "confirming", "registering", "unlocking"])
const RECONNECT = new Set(["cancelled", "refused_on_device", "claimed", "small_mtu", "link_lost", "usb_link_lost"])

export default class extends Controller {
  static targets = ["name", "facts", "hint", "message", "find", "findUsb", "activate", "reconnect", "kept", "usePhone", "handoff", "handoffCode"]
  static values = { challenges: String, registrations: String, devices: String, handoff: String }
  static outlets = ["glass"]

  connect() {
    this.session = joinFleet(() => this.#render())
    this.fleet = this.session.fleet
    this.candidate = this.fleet.units.findLast(unit => (unit.pending || unit.needsActivation) && unit.product !== "skypost" && unit.linked) ?? null
    this.#render()
  }

  disconnect() {
    this.session.leave()
  }

  glassOutletConnected(glass) {
    this.glass = glass
  }

  glassOutletDisconnected() {
    this.glass = null
  }

  async find({ params: { via } = {} } = {}) {
    this.failure = null
    const useUsb = via === "usb" || (!bluetoothReadiness().ready && hasUsbLink())
    try {
      const unit = useUsb
        ? await this.fleet.connectNewUsb({ filter: "activation" })
        : await this.fleet.connectNew({ activation: true })
      if (!unit) {
        if (!useUsb) this.bleFailed = true
        const key = useUsb ? "not_listed_usb" : (browserSupport() === "phone" ? "not_listed_phone" : "not_listed")
        this.failure = { key }
      } else if (unit.skypostPath) {
        this.bleFailed = false
        handOffStationDevice(unit.handle, { slug: unit.skypostSlug })
        return Turbo.visit(unit.skypostPath)
      } else if (unit.linked && unit.product === "bravo") {
        this.failure = { key: "not_a_go", name: shortName(unit) }
      } else if (unit.linked && unit.state?.address) {
        this.failure = { key: "already_activated", name: shortName(unit) }
      } else {
        this.candidate = unit
        if (unit.linked) this.bleFailed = false
        else if (!useUsb && !["other_tab_busy", "other_tab_usb"].includes(unit.state?.notice?.key)) this.bleFailed = true
      }
    } catch (error) {
      if (!useUsb) this.bleFailed = true
      this.failure = { key: "failed", detail: error.message }
    }
    this.#render()
  }

  activate() {
    this.failure = null
    this.activatedByMe = this.candidate
    this.#activator.activate()
  }

  async reconnect() {
    this.failure = null
    this.handoffTarget.hidden = true
    const unit = this.candidate
    const notice = this.#activator.state.notice ?? unit.state?.notice
    if (notice?.key) {
      sharedJournal().record("activation.retried", {
        reason: notice.key, automatic: false, last_command: notice.lastCommand ?? null,
      }, { device: unit.slug })
    }
    if (this.#activator.state.notice?.key === "small_mtu" || unit.state?.notice?.key === "small_mtu") this.mtuRetry = unit
    await unit.reconnect()
  }

  usePhone() {
    const unit = this.candidate
    const query = new URLSearchParams({ installed: "go" })
    if (tagText(unit.tag)) query.set("tag", tagText(unit.tag).toLowerCase())
    this.handoffCodeTarget.src = `${this.handoffValue}?${query}`
    this.handoffTarget.hidden = false
    unit.disconnect()
    sharedJournal().record("installer.handed_off", { product: "go", cause: "small_mtu" }, { device: unit.slug })
    this.#render()
  }

  get #activator() {
    const token = document.querySelector('meta[name="csrf-token"]')?.content
    const server = httpServer({ challenges: this.challengesValue, registrations: this.registrationsValue, token, browser: sharedJournal().browser })
    return this.candidate.activator(({ device, onChange }) => new Activator({ server, device, onChange }))
  }

  #render() {
    const live = this.fleet.units.findLast(unit => (unit.pending || unit.needsActivation) && unit.product !== "skypost" && unit.linked) ?? null
    if (live && (!this.candidate || !this.candidate.linked)) {
      this.candidate = live
      this.failure = null
    }
    const unit = this.candidate
    if (unit?.state?.address && this.activatedByMe === unit) return this.#activated(unit)
    const linked = unit?.linked ?? false
    const activator = linked ? this.#activator : null
    const busy = BUSY.has(activator?.state.phase)
    if (this.busy && !busy && this.#dropped(activator)) this.failure = { key: unit?.transport === "usb" ? "usb_link_lost" : "link_lost" }
    this.busy = busy
    if (activator && activator.state.phase === "offline") activator.connect()
    const state = activator?.state
    this.factsTarget.textContent = unit && linked ? [...factsOf(unit), say("words.not_activated")].join(" · ") : ""
    this.nameTarget.textContent = unit && linked ? say("words.activate_unit", { name: shortName(unit) }) : this.nameTarget.dataset.title
    const usingPhone = !this.handoffTarget.hidden
    const bluetooth = bluetoothReadiness().ready
    const usb = hasUsbLink()
    const ready = state?.phase === "ready" && state.read && !state.address
    const notice = state?.notice ?? this.failure ?? unit?.state?.notice
    const smallMtu = notice?.key === "small_mtu"
    const usbFallback = Boolean(this.bleFailed || smallMtu || notice?.key === "unreachable" || notice?.key === "link_lost")
    this.hintTarget.hidden = linked || usingPhone
    this.findTarget.hidden = linked || usingPhone || (!bluetooth && !usb)
    this.findTarget.disabled = unit?.busy ?? false
    this.findUsbTarget.hidden = usingPhone || !usb || !bluetooth || (!linked && !usbFallback) || (linked && !smallMtu)
    this.findUsbTarget.disabled = unit?.busy ?? false
    this.activateTarget.hidden = !ready || RECONNECT.has(notice?.key)
    this.keptTarget.hidden = !ready
    this.reconnectTarget.hidden = !usingPhone && !(linked && RECONNECT.has(notice?.key))
    this.usePhoneTarget.hidden = !(linked && smallMtu && this.mtuRetry === unit) || usingPhone
    const shownNotice = smallMtu && usb ? { ...notice, key: "small_mtu_usb" } : notice
    this.#message(state, shownNotice)
    this.#glass(unit, state)
  }

  #dropped(activator) {
    const key = activator?.state.notice?.key
    return !key || key === "link_lost" || key === "usb_link_lost"
  }

  #activated(unit) {
    if (this.leaving) return
    this.leaving = true
    Turbo.visit(`${this.devicesValue}/${unit.slug}?activated=1`, { action: "replace" })
  }

  #message(state, notice) {
    const readiness = bluetoothReadiness()
    const canReach = readiness.ready || hasUsbLink()
    const text = !canReach ? (readiness.fixable ? "" : say("activation_notices.no_bluetooth"))
      : WORKING[state?.phase] ? say(WORKING[state.phase])
      : notice && notice.key !== "activated" ? sayNotice(notice, "activation_notices", "notices")
      : ""
    this.messageTarget.hidden = !text
    this.messageTarget.textContent = text
  }

  #glass(unit, state) {
    if (!this.glass) return
    if (state?.phase === "confirming") this.glass.show({ title: "ACTIVATE", prompt: "register", product: "Go" })
    else this.glass.hide()
  }
}
