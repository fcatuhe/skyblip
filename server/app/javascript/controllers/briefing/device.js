import { Controller } from "@hotwired/stimulus"
import { joinFleet } from "#skyblip/fleet"
import { betasIn, shelfIn } from "controllers/briefing/shelf"

export class DeviceController extends Controller {
  static values = { slug: String }

  connect() {
    this.framed = () => this.frameLoaded()
    this.element.addEventListener("turbo:frame-load", this.framed)
    this.session = joinFleet(() => this.render())
    this.fleet = this.session.fleet
    this.render()
  }

  disconnect() {
    this.element.removeEventListener("turbo:frame-load", this.framed)
    this.session.leave()
  }

  frameLoaded() {
    this.render()
  }

  glassOutletConnected(glass) {
    this.glass = glass
  }

  glassOutletDisconnected() {
    this.glass = null
  }

  get unit() {
    return this.fleet.unit(this.slugValue)
  }

  get betas() {
    const known = betasIn(shelfIn(this.element))
    if (known) this.fleet.knowBetas(known)
    return this.fleet.betas
  }
}
