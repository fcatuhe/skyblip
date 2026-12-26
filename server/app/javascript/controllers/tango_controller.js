import { bluetoothReadiness, hasUsbLink } from "#skyblip/fleet"
import { browserSupport } from "#skyblip/readiness"
import { PARTNER, PairingFailed, pairTango, sides, tagText, tangoView } from "#skyblip/tango"
import { DeviceController } from "controllers/briefing/device"
import { shortName } from "controllers/briefing/facts"
import { heldForLanding, inNotes, prompting, refusedHere } from "controllers/briefing/notices"
import { say, sayNotice } from "controllers/briefing/words"

const PRODUCT_WORDS = { go: "Go", bravo: "Bravo" }
const PAIR_NOTICES = ["pair_notices", "notices"]

export default class extends DeviceController {
  static targets = ["title", "text", "pressBravo", "pair", "connect", "setup", "connectNew", "connectUsb", "message"]
  static values = { setup: String }

  async pair() {
    if (this.pairing && !this.pairing.failure && this.pairing.step !== "paired") return
    const view = tangoView(this.unit, this.fleet.units)
    const partner = view?.partner?.linked ? view.partner : this.pairing?.partner
    if (!partner?.linked) return
    this.pairing = { step: "arming", partner }
    this.render()
    try {
      await pairTango({ fleet: this.fleet, ...sides(this.unit, partner), onStep: step => this.#step(step) })
    } catch (error) {
      if (!(error instanceof PairingFailed)) throw error
      this.pairing = { ...this.pairing, failure: { key: error.key, detail: error.detail, self: error.side === this.unit.product } }
    }
    this.render()
  }

  async connectPartner({ params: { via } = {} } = {}) {
    this.failure = null
    const view = tangoView(this.unit, this.fleet.units)
    if (!view?.partner) return
    const useUsb = via === "usb" || (!bluetoothReadiness().ready && hasUsbLink())
    try {
      const connected = await this.fleet.connect(view.partner.slug, via ? { via } : {})
      if (!connected) {
        if (!useUsb) this.bleFailed = true
        const key = useUsb ? "not_listed_usb" : (browserSupport() === "phone" ? "not_listed_phone" : "not_listed")
        this.failure = { key }
      } else if (connected !== view.partner) {
        this.failure = connected.linked || connected.skypostPath
          ? { key: "wrong_device", picked: shortName(connected), expected: shortName(view.partner) }
          : (connected.state?.notice ?? { key: useUsb ? "usb_unreachable" : "unreachable" })
      } else if (!connected.linked || connected.state?.notice?.key === "claimed") {
        const notice = connected.state?.notice ?? { key: useUsb ? "usb_unreachable" : "unreachable" }
        if (!useUsb && !["other_tab_busy", "other_tab_usb"].includes(notice.key)) this.bleFailed = true
        this.failure = notice
      } else {
        this.bleFailed = false
      }
    } catch (error) {
      if (!useUsb) this.bleFailed = true
      this.failure = { key: "failed", detail: error.message }
    }
    this.render()
  }

  async connectNew({ params: { via } = {} } = {}) {
    this.failure = null
    const product = PARTNER[this.unit.product]
    const useUsb = via === "usb" || (!bluetoothReadiness().ready && hasUsbLink())
    try {
      const connected = useUsb
        ? await this.fleet.connectNewUsb()
        : await this.fleet.connectNew({ namePrefixes: [product === "bravo" ? "skyBlip Bravo" : "skyBlip Go"] })
      if (!connected) {
        if (!useUsb) this.bleFailed = true
        const key = useUsb ? "not_listed_usb" : (browserSupport() === "phone" ? "not_listed_phone" : "not_listed")
        this.failure = { key }
      } else if (connected.skypostPath) {
        this.failure = { key: "wrong_device", picked: shortName(connected), expected: PRODUCT_WORDS[product] }
      } else if (!connected.linked || connected.state?.notice?.key === "claimed") {
        const notice = connected.state?.notice ?? { key: useUsb ? "usb_unreachable" : "unreachable" }
        if (!useUsb && !["other_tab_busy", "other_tab_usb"].includes(notice.key)) this.bleFailed = true
        this.failure = notice
      } else if (connected.product && connected.product !== product) {
        this.failure = { key: "wrong_device", picked: shortName(connected), expected: PRODUCT_WORDS[product] }
      } else {
        this.bleFailed = false
      }
    } catch (error) {
      if (!useUsb) this.bleFailed = true
      this.failure = { key: "failed", detail: error.message }
    }
    this.render()
  }

  connectUsb() {
    const view = tangoView(this.unit, this.fleet.units)
    if (view?.kind === "connect") return this.connectPartner({ params: { via: "usb" } })
    return this.connectNew({ params: { via: "usb" } })
  }

  #step(step) {
    if (this.pairing.step === step) return
    this.pairing = { ...this.pairing, step }
    this.render()
  }

  render() {
    const unit = this.unit
    const view = unit ? tangoView(unit, this.fleet.units) : null
    const pairing = this.pairing
    const askingElse = prompting(unit?.state) && unit.state.task !== "pair"
    if ((!view && !pairing) || askingElse) return (this.element.hidden = true)
    this.element.hidden = false
    const product = unit.product
    const other = PARTNER[product]
    this.titleTarget.textContent = say(`tango.title_${product}`)
    for (const target of [this.pairTarget, this.connectTarget, this.setupTarget, this.connectNewTarget, this.connectUsbTarget]) target.hidden = true
    this.pressBravoTarget.hidden = true
    if (pairing) this.#pairing(unit, pairing)
    else this.#offer(unit, view, other)
    const canUsbPartner = view?.kind !== "connect" || !view.partner.usbKnownMissing
    if (!pairing && (view?.kind === "connect" || view?.kind === "none") && this.bleFailed && bluetoothReadiness().ready && hasUsbLink() && canUsbPartner) {
      this.connectUsbTarget.hidden = false
    }
    const failure = pairing?.failure && !this.#saidInNotes(unit, pairing.failure) ? pairing.failure : null
    const notice = failure ? sayNotice(failure, ...PAIR_NOTICES) : this.failure ? sayNotice(this.failure, "notices") : ""
    this.messageTarget.hidden = !notice
    this.messageTarget.textContent = notice
  }

  #offer(unit, view, other) {
    const values = { unit: shortName(unit), kind: PRODUCT_WORDS[unit.product], partner: view.partner ? shortName(view.partner) : null, other: PRODUCT_WORDS[other] }
    if (view.kind === "paired") {
      this.textTarget.textContent = say("tango.paired", { partner: view.partner ? shortName(view.partner) : `${PRODUCT_WORDS[other]} ${tagText(view.pairedTag)}` })
      return
    }
    if (view.kind === "replace") {
      this.textTarget.textContent = say("tango.replace", { ...values, current: `${PRODUCT_WORDS[other]} ${tagText(view.pairedTag)}` })
      return this.#button(this.pairTarget, say("tango.pair_instead", values))
    }
    if (view.kind === "pair") {
      const leaves = view.replaces === null ? "" : ` ${say(`tango.leaves_${other}`, values)}`
      this.textTarget.textContent = say(`tango.offer_${unit.product}`, values) + leaves
      return this.#button(this.pairTarget, say("tango.pair", values))
    }
    if (view.kind === "connect") {
      this.textTarget.textContent = say("tango.away", values)
      if (bluetoothReadiness().ready || (hasUsbLink() && !view.partner.usbKnownMissing)) this.#button(this.connectTarget, say("tango.connect", values))
      return
    }
    this.textTarget.textContent = say(`tango.none_${unit.product}`)
    this.setupTarget.href = `${this.setupValue}?for=${unit.slug}`
    this.#button(this.setupTarget, say("tango.set_up", values))
    this.#button(this.connectNewTarget, say("tango.connect_running", values))
  }

  #pairing(unit, { step, partner, failure }) {
    const { go, bravo } = sides(unit, partner)
    const values = { go: shortName(go), bravo: shortName(bravo) }
    this.textTarget.textContent = say(failure ? "tango.not_paired" : `tango.steps.${step}`, values)
    this.pressBravoTarget.hidden = Boolean(failure) || step !== "press_bravo"
    if (failure && partner.linked && unit.linked && !unit.state.refusedOnDevice) this.#button(this.pairTarget, say("tango.try_again"))
  }

  #saidInNotes(unit, { key, self }) {
    const notice = { key, during: "pair" }
    return self && (key.startsWith("unlinked_") || refusedHere(notice, unit.state) || inNotes(notice) || heldForLanding(notice, unit.state))
  }

  #button(target, label) {
    target.hidden = false
    target.textContent = label
  }
}
