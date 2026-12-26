import { Controller } from "@hotwired/stimulus"
import { Turbo } from "@hotwired/turbo-rails"
import { bluetoothReadiness, hasUsbLink } from "#skyblip/fleet"
import { joinFleet } from "#skyblip/legacy_station"
import { canReachPair, connectPair, sharedPairUpdate } from "#skyblip/pair_update"
import { browserSupport, onAndroid } from "#skyblip/readiness"
import { handOffStationDevice } from "#skyblip/skypost"
import { tangoGroups } from "#skyblip/tango"
import { battery, newsOf, seen, shortName } from "controllers/briefing/facts"
import { stayAwake } from "controllers/briefing/wake"
import { say, sayNotice } from "controllers/briefing/words"

let started = false

export default class extends Controller {
  static targets = ["list", "row", "unsupported", "first", "title", "connectNew", "connectNewUsb", "setUp", "notice"]
  static values = { variant: String, current: String, devices: String, activation: String }

  connect() {
    this.session = joinFleet(() => this.#render())
    this.fleet = this.session.fleet
    this.fleet.setAutoUsb(this.currentValue !== "setup")
    this.#render()
    this.fleet.restore().catch(error => console.warn("The devices this browser granted could not be listed:", error.message))
    this.#openTheOnlyOne()
  }

  disconnect() {
    if (this.currentValue === "setup") this.fleet?.setAutoUsb(true)
    this.session.leave()
  }

  async connectNew({ params: { via } = {} } = {}) {
    this.#say(null)
    const useUsb = via === "usb" || (!bluetoothReadiness().ready && hasUsbLink())
    const button = via === "usb" ? this.connectNewUsbTarget : this.connectNewTarget
    button.disabled = true
    try {
      const unit = useUsb ? await this.fleet.connectNewUsb() : await this.fleet.connectNew()
      if (!unit) {
        if (!useUsb) this.bleFailed = true
        const key = useUsb ? "not_listed_usb" : (browserSupport() === "phone" ? "not_listed_phone" : "not_listed")
        this.#say(sayNotice({ key }, "notices"))
      } else {
        this.#open(unit, useUsb ? "usb" : "ble")
      }
    } catch (error) {
      if (!useUsb) this.bleFailed = true
      this.#say(sayNotice({ key: "failed", detail: error.message }, "notices"))
    } finally {
      button.disabled = false
    }
    this.#render()
  }

  async link({ currentTarget }) {
    this.#say(null)
    const { slug } = currentTarget.closest("[data-slug]").dataset
    const useUsb = !bluetoothReadiness().ready && hasUsbLink()
    try {
      const unit = await this.fleet.connect(slug)
      if (!unit) {
        if (!useUsb) this.bleFailed = true
        const key = useUsb ? "not_listed_usb" : (browserSupport() === "phone" ? "not_listed_phone" : "not_listed")
        this.#say(sayNotice({ key }, "notices"))
      } else if (unit.linked) {
        this.bleFailed = false
        if (this.variantValue === "home") this.#open(unit, unit.transport ?? (useUsb ? "usb" : "ble"))
      } else if (!unit.linked && slug !== this.currentValue) {
        const notice = unit.state?.notice ?? { key: useUsb ? "usb_unreachable" : "unreachable" }
        if (!useUsb && !["other_tab_busy", "other_tab_usb"].includes(notice.key)) this.bleFailed = true
        this.#say(sayNotice(notice, "notices"))
      }
    } catch (error) {
      if (!useUsb) this.bleFailed = true
      this.#say(sayNotice({ key: "failed", detail: error.message }, "notices"))
    }
    this.#render()
  }

  updateBoth({ currentTarget }) {
    this.#say(null)
    const { go, partner } = currentTarget.dataset
    const slugs = [go, partner].filter(Boolean)
    sharedPairUpdate().arm(slugs)
    connectPair(this.fleet, slugs)
    Turbo.visit(`${this.devicesValue}/${go}/firmware`)
  }

  #open(unit, via = "ble") {
    if (unit.skypostPath) {
      this.bleFailed = false
      handOffStationDevice(unit.handle, { slug: unit.skypostSlug })
      return Turbo.visit(unit.skypostPath)
    }
    const notice = unit.state?.notice
    if (!unit.linked || notice?.key === "claimed") {
      if (via === "ble" && !["other_tab_busy", "other_tab_usb"].includes(notice?.key)) this.bleFailed = true
      return this.#say(sayNotice(notice ?? { key: via === "usb" ? "usb_unreachable" : "unreachable" }, "notices"))
    }
    this.bleFailed = false
    if (unit.slug.startsWith("activate-") || unit.needsActivation) return Turbo.visit(this.activationValue)
    if (unit.remembered) Turbo.visit(this.#path(unit))
  }

  #openTheOnlyOne() {
    if (started) return
    started = true
    const [only, ...others] = this.fleet.remembered
    if (this.variantValue === "home" && only && others.length === 0) Turbo.visit(this.#path(only), { action: "replace" })
  }

  #render() {
    const readiness = bluetoothReadiness()
    const bluetooth = readiness.ready
    const usb = hasUsbLink()
    const canLink = bluetooth || usb
    const units = this.fleet.units.filter(unit => unit.product !== "skypost" && (unit.remembered || (unit.pending && unit.linked)))
    const known = this.fleet.remembered.length > 0
    stayAwake(units.some(unit => unit.state?.phase === "uploading"))
    const rows = tangoGroups(units).map(({ unit, partners }) => this.#row(unit, bluetooth, usb, partners))
    const drawn = rows.map(row => row.outerHTML).join("")
    if (drawn !== this.drawn) {
      this.drawn = drawn
      this.listTarget.replaceChildren(...rows)
    }
    const settingUp = ["activate", "setup"].includes(this.currentValue)
    const protectedWork = this.fleet.hasProtectedWork
    this.connectNewTarget.hidden = !canLink || settingUp
    this.connectNewTarget.disabled = !bluetooth && protectedWork
    this.connectNewTarget.classList.toggle("button-app--quiet", this.variantValue === "home")
    const showUsbLink = bluetooth && usb && !settingUp && Boolean(this.bleFailed)
    this.connectNewUsbTarget.hidden = !showUsbLink
    this.connectNewUsbTarget.disabled = protectedWork
    this.setUpTarget.hidden = !canLink || settingUp || this.variantValue !== "home"
    this.setUpTarget.classList.toggle("button-app--quiet", known)
    if (this.variantValue === "home") {
      this.unsupportedTarget.hidden = canLink || readiness.fixable
      this.unsupportedTarget.classList.toggle("is-phone", browserSupport() === "phone" && !onAndroid(navigator))
      this.firstTarget.hidden = !canLink || units.length > 0
      this.titleTarget.hidden = units.length === 0
    }
  }

  #row(unit, bluetooth, usb, partners = []) {
    const row = this.rowTarget.content.firstElementChild.cloneNode(true)
    const slot = name => row.querySelector(`[data-slot="${name}"]`)
    row.dataset.slug = unit.slug
    row.classList.toggle("is-linked", unit.linked)
    row.classList.toggle("is-busy", unit.busy)
    row.classList.toggle("has-news", this.#news(unit))
    const link = slot("link")
    link.href = unit.slug.startsWith("activate-") ? this.activationValue : this.#path(unit)
    if (unit.slug === this.currentValue || (this.currentValue === "activate" && unit.slug.startsWith("activate-"))) link.setAttribute("aria-current", "page")
    slot("name").textContent = shortName(unit)
    slot("facts").textContent = this.#facts(unit)
    const updating = ["asking", "confirming", "uploading", "installing", "rebooting"].includes(unit.state?.phase)
    const news = updating ? null : newsOf(unit)
    slot("news").hidden = !news
    slot("attention").hidden = !this.#news(unit) || updating
    slot("news").textContent = news ? say("words.firmware_out", { version: news }) : ""
    const canConnect = bluetooth || (usb && !unit.usbKnownMissing)
    const connect = slot("connect")
    connect.hidden = !canConnect || unit.linked || unit.slug.startsWith("activate-")
    connect.disabled = unit.busy
    connect.setAttribute("aria-label", `${connect.textContent.trim()} ${unit.name}`)
    if (partners.length > 0) {
      row.classList.add("has-partners")
      slot("partners").replaceChildren(...partners.map(partner => this.#row(partner, bluetooth, usb)))
      const pairActions = slot("pairActions")
      const partner = partners[0]
      const unitCurrent = unit.linked && unit.state?.upgrade === false && !unit.state?.motionSensorWithoutFirmware
      const partnerCurrent = partner.linked && partner.state?.upgrade === false && !partner.state?.motionSensorWithoutFirmware
      const canPairUpdate = canReachPair([unit, partner], { bluetooth, usb })
      if (this.variantValue === "home" && canPairUpdate && !unitCurrent && !partnerCurrent) {
        const updateBoth = slot("updateBoth")
        const hasUpdate = Boolean(newsOf(unit) || newsOf(partner))
        pairActions.hidden = false
        updateBoth.dataset.go = unit.slug
        updateBoth.dataset.partner = partner.slug
        updateBoth.classList.toggle("button-app--quiet", !hasUpdate)
      } else {
        pairActions.remove()
      }
    } else {
      slot("partners").remove()
      slot("pairActions").remove()
    }
    return row
  }

  #facts(unit) {
    const phase = unit.state?.phase
    const callsign = unit.record.settings?.callsign || null
    const progress = unit.state?.progress
    if (phase === "uploading" && progress) return say("words.sending_short", { percent: Math.floor(100 * progress.sent / progress.total) })
    if (unit.linked) return [say("words.connected"), unit.transport === "usb" ? say("words.usb") : null, battery(unit.state.status)].filter(Boolean).join(" · ")
    if (phase === "connecting" || phase === "rebooting") return say(phase === "connecting" ? "words.connecting" : "words.restarting")
    const facts = this.variantValue === "home" ? [callsign, say("words.not_connected"), seen(unit.record)] : [callsign ?? say("words.not_connected")]
    return facts.filter(Boolean).join(" · ")
  }

  #news(unit) {
    const state = unit.state
    if (unit.slug.startsWith("activate-")) return false
    return Boolean(newsOf(unit) || state?.refusedOnDevice || state?.image?.settings || (unit.linked && state.motionSensorWithoutFirmware) || unit.needsActivation)
  }

  #path(unit) {
    return `${this.devicesValue}/${unit.slug}`
  }

  #say(text) {
    this.noticeTarget.hidden = !text
    this.noticeTarget.textContent = text ?? ""
  }
}
