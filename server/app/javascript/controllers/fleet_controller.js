import { Controller } from "@hotwired/stimulus"
import { Turbo } from "@hotwired/turbo-rails"
import { bluetoothReadiness, hasUsbLink, joinFleet } from "#skyblip/fleet"
import { canReachPair, connectPair, sharedPairUpdate } from "#skyblip/pair_update"
import { browserSupport, onAndroid } from "#skyblip/readiness"
import { tangoGroups } from "#skyblip/tango"
import { battery, newsOf, seen, shortName, transportOf } from "controllers/briefing/facts"
import { stayAwake } from "controllers/briefing/wake"
import { say, sayNotice } from "controllers/briefing/words"

const UPDATING = ["asking", "confirming", "uploading", "installing", "rebooting"]
const RECHECK_MS = globalThis.__skyblipTestTimings?.recheckMs ?? 5000

export default class extends Controller {
  static targets = ["group", "groupTitle", "list", "row", "unsupported", "first", "picker", "title", "connectNew", "connectNewUsb", "setUp", "notice"]
  static values = { variant: String, current: String, devices: String, activation: String }

  connect() {
    this.rechecks = new Map()
    this.session = joinFleet(() => this.#render())
    this.fleet = this.session.fleet
    this.fleet.setAutoUsb(this.currentValue !== "setup")
    this.#render()
    this.fleet.restore().catch(error => console.warn("The devices this browser granted could not be listed:", error.message))
    this.#openTheOnlyOne()
  }

  disconnect() {
    for (const timer of this.rechecks.values()) clearTimeout(timer)
    this.rechecks.clear()
    if (this.currentValue === "setup") this.fleet?.setAutoUsb(true)
    this.session.leave()
  }

  noteInput() {
    this.fleet.noteInput()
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
    const notice = unit.state?.notice
    if (!unit.linked || notice?.key === "claimed") {
      if (via === "ble" && !["other_tab_busy", "other_tab_usb"].includes(notice?.key)) this.bleFailed = true
      return this.#say(sayNotice(notice ?? { key: via === "usb" ? "usb_unreachable" : "unreachable" }, "notices"))
    }
    this.bleFailed = false
    if (unit.pending || unit.needsActivation) return Turbo.visit(this.activationValue)
    if (unit.remembered) Turbo.visit(this.#path(unit))
  }

  async #openTheOnlyOne() {
    const found = await this.fleet.homeDestination({ home: this.variantValue === "home" })
    if (!found || !this.element.isConnected) return
    Turbo.visit(found.page === "setup" ? this.activationValue : this.#path(found.unit), { action: "replace" })
  }

  #render() {
    const readiness = bluetoothReadiness()
    const bluetooth = readiness.ready
    const usb = hasUsbLink()
    const canLink = bluetooth || usb
    const units = this.fleet.units.filter(unit => unit.remembered || (unit.pending && (unit.linked || unit.attempt)))
    const known = units.length > 0
    stayAwake(units.some(unit => unit.state?.phase === "uploading"))
    this.#recheckSettling(this.fleet.units)
    this.#groups(units, bluetooth, usb)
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
    this.#notice()
    if (this.variantValue === "home") {
      this.unsupportedTarget.hidden = canLink || readiness.fixable
      this.unsupportedTarget.classList.toggle("is-phone", browserSupport() === "phone" && !onAndroid(navigator))
      this.firstTarget.hidden = !canLink || units.length > 0
      this.pickerTarget.hidden = units.length > 0
      this.titleTarget.hidden = units.length === 0
    }
  }

  #groups(units, bluetooth, usb) {
    const rows = { aircraft: [], ground: [] }
    const live = ({ unit, partners }) => [unit, ...partners].some(each => each.linked)
    const groups = tangoGroups(units)
    for (const group of [...groups.filter(live), ...groups.filter(group => !live(group))]) {
      rows[group.unit.product === "skypost" ? "ground" : "aircraft"].push(this.#row(group.unit, bluetooth, usb, group.partners))
    }
    const both = Object.values(rows).every(each => each.length > 0)
    for (const element of this.groupTargets) element.hidden = rows[element.dataset.group].length === 0
    for (const title of this.groupTitleTargets) title.hidden = !both
    const drawn = Object.values(rows).map(each => each.map(row => row.outerHTML).join("")).join("|")
    if (drawn === this.drawn) return
    this.drawn = drawn
    for (const list of this.listTargets) list.replaceChildren(...rows[list.dataset.group])
  }

  #row(unit, bluetooth, usb, partners = []) {
    const row = this.rowTarget.content.firstElementChild.cloneNode(true)
    const slot = name => row.querySelector(`[data-slot="${name}"]`)
    row.dataset.slug = unit.slug
    row.classList.toggle("is-linked", unit.linked)
    row.classList.toggle("is-busy", unit.busy)
    row.classList.toggle("has-news", this.#attention(unit))
    for (const photo of row.querySelectorAll("[data-product]")) {
      if (photo.dataset.product !== unit.product) photo.remove()
    }
    const link = slot("link")
    link.href = unit.pending ? this.activationValue : this.#path(unit)
    if (unit.slug === this.currentValue || (this.currentValue === "activate" && unit.pending)) link.setAttribute("aria-current", "page")
    slot("name").textContent = shortName(unit)
    slot("facts").textContent = this.#facts(unit)
    const updating = UPDATING.includes(unit.state?.phase)
    const pending = updating ? null : this.#pending(unit)
    slot("news").hidden = !pending
    slot("attention").hidden = !this.#attention(unit) || updating
    slot("news").textContent = pending ?? ""
    const canConnect = bluetooth || (usb && !unit.usbKnownMissing)
    const connect = slot("connect")
    connect.hidden = !canConnect || unit.linked || unit.pending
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
    if (unit.linked) return [say("words.connected"), transportOf(unit), battery(unit.state.status)].filter(Boolean).join(" · ")
    if (phase === "connecting" || phase === "rebooting") return say(phase === "connecting" ? "words.connecting" : "words.restarting")
    const facts = this.variantValue === "home" ? [callsign, say("words.not_connected"), seen(unit.record)] : [callsign ?? say("words.not_connected")]
    return facts.filter(Boolean).join(" · ")
  }

  #pending(unit) {
    if (!unit.linked && unit.attempt?.kind === "update") return say("words.update_unfinished")
    if (unit.pending || unit.needsActivation) return say("words.finish_setup")
    const news = newsOf(unit)
    return news ? say("words.firmware_out", { version: news }) : null
  }

  #attention(unit) {
    const state = unit.state
    return Boolean(this.#pending(unit) || state?.refusedOnDevice || state?.image?.settings || (unit.linked && state.motionSensorWithoutFirmware))
  }

  #path(unit) {
    return `${this.devicesValue}/${unit.slug}`
  }

  #say(text) {
    this.said = text
    this.#notice()
  }

  #notice() {
    const arrival = this.fleet.arrivals.at(-1)
    const text = this.said || (arrival ? sayNotice(arrival, "arrivals", "notices") : "")
    this.noticeTarget.hidden = !text
    this.noticeTarget.textContent = text
  }

  #recheckSettling(units) {
    const live = new Set()
    for (const unit of units) {
      if (!unit.linked || !unit.state?.settling) continue
      live.add(unit)
      if (this.rechecks.has(unit)) continue
      this.rechecks.set(unit, setTimeout(() => {
        this.rechecks.delete(unit)
        if (unit.linked && unit.state?.settling) unit.updater.refresh()
      }, RECHECK_MS))
    }
    for (const [unit, timer] of this.rechecks) {
      if (live.has(unit)) continue
      clearTimeout(timer)
      this.rechecks.delete(unit)
    }
  }
}
