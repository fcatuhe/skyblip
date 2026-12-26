import { Controller } from "@hotwired/stimulus"
import { joinFleet } from "#skyblip/legacy_station"
import { betasIn, shelfIn } from "controllers/briefing/shelf"

export class DeviceController extends Controller {
  static values = { slug: String }

  connect() {
    this.session = joinFleet(() => this.render())
    this.fleet = this.session.fleet
    this.render()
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

  get unit() {
    return this.fleet.unit(this.slugValue)
  }

  get betas() {
    const known = betasIn(shelfIn(this.element))
    if (known) this.fleet.knowBetas(known)
    return this.fleet.betas
  }
}
