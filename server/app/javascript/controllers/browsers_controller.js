import { Controller } from "@hotwired/stimulus"
import { joinFleet } from "#skyblip/fleet"
import { browserRow } from "controllers/briefing/browsers"
import { inSection } from "controllers/briefing/notices"
import { sayNotice } from "controllers/briefing/words"

const BROWSER_NOTICES = ["browsers_notices", "notices"]

export default class extends Controller {
  static targets = ["section", "untrusted", "list", "message", "forgetOthers"]
  static values = { slug: String }

  connect() {
    this.session = joinFleet(() => this.#render())
    this.fleet = this.session.fleet
    this.#render()
  }

  disconnect() {
    this.session.leave()
  }

  get unit() {
    return this.fleet.unit(this.slugValue)
  }

  forget({ params: { id } }) {
    this.unit.updater.forgetBrowsers([id])
  }

  forgetOthers() {
    const others = (this.unit.state.browsers ?? []).filter(browser => !browser.self)
    this.unit.updater.forgetBrowsers(others.map(browser => browser.id))
  }

  #render() {
    const unit = this.unit
    const state = unit?.state ?? null
    const linked = unit?.linked ?? false
    const trusted = linked && state.trust === "trusted" && Boolean(state.browsers)
    this.sectionTarget.hidden = !linked
    this.untrustedTarget.hidden = !linked || trusted
    const notice = inSection(state?.notice, "browsers", state) ? sayNotice(state.notice, ...BROWSER_NOTICES) : ""
    this.messageTarget.hidden = !notice
    this.messageTarget.textContent = notice
    this.listTarget.hidden = !trusted
    this.forgetOthersTarget.hidden = !trusted || !state.browsers.some(browser => !browser.self)
    if (!trusted) return
    const idle = state.phase === "ready"
    const drawn = JSON.stringify([state.browsers, idle])
    if (drawn !== this.drawn) {
      this.drawn = drawn
      this.listTarget.replaceChildren(...state.browsers.map(browser => browserRow(browser, idle)))
    }
    this.forgetOthersTarget.disabled = !idle
  }
}
