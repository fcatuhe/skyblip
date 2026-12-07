import { Controller } from "@hotwired/stimulus"
import { holds } from "#skyblip/channel"
import { joinFleet } from "#skyblip/fleet"
import { runningName } from "controllers/briefing/facts"
import { propose, settle } from "controllers/briefing/proposal"
import { betasIn, planFor, shelfIn } from "controllers/briefing/shelf"
import { say } from "controllers/briefing/words"

const WORKING = new Set(["asking", "confirming", "uploading", "installing", "rebooting", "recovering"])

export default class extends Controller {
  static targets = ["panel", "runs", "track", "bootloader", "choice", "said", "kept", "firmware", "cable", "cableRelease", "production", "proposal"]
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
    settle(this.choiceTarget)
    this.unit?.chooseChannel(event.target.value)
  }

  take() {
    const channel = this.proposed
    settle(this.choiceTarget)
    this.unit?.chooseChannel(channel)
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
    const { channel: link } = propose(this.choiceTarget)
    this.proposed = link && link !== planned.channel ? link : null
    const proposed = this.proposed
    const said = proposed ? null : planned.say
    this.proposalTarget.hidden = !proposed
    if (proposed) this.proposalTarget.textContent = say("channel.switch", { channel: say(`channel.names.${proposed}`) })
    this.saidTarget.textContent = said ? say(`channel.says.${said}`, { offer: labelOf(planned.offer), target: labelOf(planned.target), channel: say(`channel.names.${planned.channel}`) }) : ""
    this.keptTarget.hidden = holds(state) || planned.from !== "browser" || Boolean(proposed)
    this.firmwareTarget.hidden = !["update", "hop"].includes(said)
    this.cableTarget.hidden = said !== "cable"
    this.cableReleaseTarget.hidden = said !== "wait"
    this.productionTarget.hidden = planned.bootloader !== "development"
  }
}

function labelOf(option) {
  return option?.textContent.trim() ?? ""
}
