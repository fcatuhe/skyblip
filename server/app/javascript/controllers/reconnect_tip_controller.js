import { Controller } from "@hotwired/stimulus"
import { bluetoothReadiness } from "#skyblip/readiness"
import { ReconnectTip } from "#skyblip/reconnect_tip"

export default class extends Controller {
  static values = { dismissible: Boolean }

  connect() {
    const readiness = bluetoothReadiness()
    this.tip = new ReconnectTip({ readiness, storage: this.#storage() })
    this.leave = readiness.listen(() => this.#render())
    this.#render()
  }

  disconnect() {
    this.leave()
  }

  dismiss() {
    this.tip.dismiss()
    this.#render()
  }

  #render() {
    this.element.hidden = !this.tip.useful || (this.dismissibleValue && this.tip.dismissed)
  }

  #storage() {
    try {
      return window.localStorage
    } catch (error) {
      console.warn("This browser blocks site data, so it cannot remember a dismissed tip:", error.message)
      return null
    }
  }
}
