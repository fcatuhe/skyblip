import { Controller } from "@hotwired/stimulus"
import { Turbo } from "@hotwired/turbo-rails"
import { bluetoothReadiness, joinFleet } from "#skyblip/fleet"
import { connectPair, sharedPairUpdate } from "#skyblip/pair_update"
import { browserSupport, onAndroid } from "#skyblip/readiness"
import { tangoGroups } from "#skyblip/tango"
import { battery, newsOf, seen, shortName } from "controllers/briefing/facts"
import { stayAwake } from "controllers/briefing/wake"
import { say, sayNotice } from "controllers/briefing/words"

let started = false

export default class extends Controller {
  static targets = ["list", "row", "unsupported", "first", "title", "connectNew", "setUp", "notice"]
  static values = { variant: String, current: String, devices: String, activation: String }

  connect() {
    this.session = joinFleet(() => this.#render())
    this.fleet = this.session.fleet
    this.#render()
    this.fleet.restore().catch(error => console.warn("The devices this browser granted could not be listed:", error.message))
    this.#openTheOnlyOne()
  }

  disconnect() {
    this.session.leave()
  }

  async connectNew() {
    this.#say(null)
    this.connectNewTarget.disabled = true
    try {
      const unit = await this.fleet.connectNew()
      if (unit) this.#open(unit)
    } catch (error) {
      this.#say(sayNotice({ key: "failed", detail: error.message }, "notices"))
    } finally {
      this.connectNewTarget.disabled = false
    }
  }

  async link({ currentTarget }) {
    this.#say(null)
    const { slug } = currentTarget.closest("[data-slug]").dataset
    try {
      const unit = await this.fleet.connect(slug)
      if (this.variantValue === "home" && unit.linked) this.#open(unit)
      if (!unit.linked && unit.state?.notice && slug !== this.currentValue) this.#say(sayNotice(unit.state.notice, "notices"))
    } catch (error) {
      this.#say(sayNotice({ key: "failed", detail: error.message }, "notices"))
    }
  }

  updateBoth({ currentTarget }) {
    this.#say(null)
    const { go, partner } = currentTarget.dataset
    const slugs = [go, partner].filter(Boolean)
    sharedPairUpdate().arm(slugs)
    connectPair(this.fleet, slugs)
    Turbo.visit(`${this.devicesValue}/${go}/firmware`)
  }

  #open(unit) {
    if (["not_skyblip", "unreachable"].includes(unit.state?.notice?.key)) return this.#say(sayNotice(unit.state.notice, "notices"))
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
    const units = this.fleet.units.filter(unit => unit.remembered || (unit.slug.startsWith("activate-") && unit.linked))
    const known = this.fleet.remembered.length > 0
    stayAwake(units.some(unit => unit.state?.phase === "uploading"))
    const rows = tangoGroups(units).map(({ unit, partners }) => this.#row(unit, bluetooth, partners))
    const drawn = rows.map(row => row.outerHTML).join("")
    if (drawn !== this.drawn) {
      this.drawn = drawn
      this.listTarget.replaceChildren(...rows)
    }
    const settingUp = ["activate", "setup"].includes(this.currentValue)
    this.connectNewTarget.hidden = !bluetooth || settingUp
    this.connectNewTarget.classList.toggle("button-app--quiet", this.variantValue === "home")
    this.setUpTarget.hidden = !(bluetooth || browserSupport() === "usb") || settingUp || this.variantValue !== "home"
    this.setUpTarget.classList.toggle("button-app--quiet", known)
    if (this.variantValue === "home") {
      this.unsupportedTarget.hidden = bluetooth || readiness.fixable
      this.unsupportedTarget.classList.toggle("is-phone", browserSupport() === "phone" && !onAndroid(navigator))
      this.firstTarget.hidden = !bluetooth || units.length > 0
      this.titleTarget.hidden = units.length === 0
    }
  }

  #row(unit, bluetooth, partners = []) {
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
    const connect = slot("connect")
    connect.hidden = !bluetooth || unit.linked || unit.slug.startsWith("activate-")
    connect.disabled = unit.busy
    connect.setAttribute("aria-label", `${connect.textContent.trim()} ${unit.name}`)
    if (partners.length > 0) {
      row.classList.add("has-partners")
      slot("partners").replaceChildren(...partners.map(partner => this.#row(partner, bluetooth)))
      const pairActions = slot("pairActions")
      const partner = partners[0]
      const unitCurrent = unit.linked && unit.state?.upgrade === false && !unit.state?.motionSensorWithoutFirmware
      const partnerCurrent = partner.linked && partner.state?.upgrade === false && !partner.state?.motionSensorWithoutFirmware
      if (this.variantValue === "home" && bluetooth && !unitCurrent && !partnerCurrent) {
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
    if (unit.linked) return [say("words.connected"), battery(unit.state.status)].filter(Boolean).join(" · ")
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
