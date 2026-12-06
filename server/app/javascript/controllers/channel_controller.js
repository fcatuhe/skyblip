import { Controller } from "@hotwired/stimulus"
import { holds } from "#skyblip/channel"
import { joinFleet } from "#skyblip/fleet"
import { runningName } from "controllers/briefing/facts"
import { betasIn, planFor, shelfIn } from "controllers/briefing/shelf"
import { say } from "controllers/briefing/words"

const WORKING = new Set(["asking", "confirming", "uploading", "installing", "rebooting", "recovering"])

export default class extends Controller {
  static targets = ["panel", "runs", "track", "bootloader", "choice", "said", "kept", "firmware", "cable", "cableRelease", "production"]
  static values = { slug: String }

  connect() {
    this.session = joinFleet(() => this.#render())
    this.fleet = this.session.fleet
    this.framed = () => this.#render()
    this.element.addEventListener("turbo:frame-load", this.framed)
    this.#render()
  }

  disconnect() {
    this.element.removeEventListener("turbo:frame-load", this.framed)
    this.session.leave()
  }

  get unit() {
    return this.fleet.unit(this.slugValue)
  }

  get betas() {
    const known = betasIn(shelfIn(this.element))
    if (known) this.fleet.knowBetas(known)
    return this.fleet.betas
  }

  choose(event) {
    this.unit?.chooseChannel(event.target.value)
  }

  #render() {
    const unit = this.unit
    const state = unit?.state
    const shown = Boolean(unit?.linked && state.running && state.image)
    this.panelTarget.hidden = !shown
    if (!shown) return
    const betas = this.betas
    const planned = planFor(unit, shelfIn(this.element), betas)
    const working = WORKING.has(state.phase)
    this.runsTarget.textContent = say("channel.runs", { version: runningName(state.running, planned.track) ?? state.running })
    this.trackTarget.textContent = say(`channel.names.${planned.track}`)
    this.trackTarget.classList.toggle("is-off-release", planned.track !== "release")
    this.bootloaderTarget.textContent = say(`channel.bootloaders.${planned.bootloader}`)
    this.bootloaderTarget.classList.toggle("is-off-release", planned.bootloader === "development")
    for (const input of this.choiceTarget.querySelectorAll("input")) {
      input.checked = input.value === planned.channel
      input.disabled = working
    }
    this.saidTarget.textContent = planned.say ? say(`channel.says.${planned.say}`, { offer: labelOf(planned.offer), target: labelOf(planned.target), channel: say(`channel.names.${planned.channel}`) }) : ""
    this.keptTarget.hidden = holds(state) || planned.from !== "browser"
    this.firmwareTarget.hidden = !["update", "hop"].includes(planned.say)
    this.cableTarget.hidden = planned.say !== "cable"
    this.cableReleaseTarget.hidden = planned.say !== "wait"
    this.productionTarget.hidden = planned.bootloader !== "development"
  }
}

function labelOf(option) {
  return option?.textContent.trim() ?? ""
}
