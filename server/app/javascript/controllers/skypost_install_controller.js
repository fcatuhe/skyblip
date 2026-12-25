import { Controller } from "@hotwired/stimulus"
import { say } from "controllers/briefing/words"
import { hasWebSerial } from "#skyblip/readiness"
import { flashEsp32S3, requestEspPort } from "#skyblip/esp_flasher"

export default class extends Controller {
  static targets = ["control", "file", "progress", "status"]
  static values = { url: String, sha256: String }

  connect() {
    this.disable(!hasWebSerial() || this.busy)
    if (!hasWebSerial()) this.show("no_serial")
  }

  local() {
    const file = this.fileTarget.files[0]
    if (file) return this.flash(file)
    this.fileTarget.click()
  }

  latest() {
    return this.flash()
  }

  async flash(file) {
    if (this.busy) return
    this.busy = true
    this.disable(true)
    this.progressTarget.hidden = true
    this.progressTarget.value = 0
    this.show("connecting")
    try {
      const port = await requestEspPort()
      this.show("loading")
      const image = file ? await file.arrayBuffer() : await this.download()
      const header = new DataView(image)
      if (image.byteLength < 24 || header.getUint8(0) !== 0xe9 || header.getUint16(12, true) !== 9) {
        return this.show("invalid")
      }
      await flashEsp32S3({
        port, image,
        onStage: stage => this.show(stage),
        onProgress: ({ percent }) => {
          this.progressTarget.hidden = false
          this.progressTarget.value = percent
        }
      })
      this.show("done")
    } catch (error) {
      this.progressTarget.hidden = true
      this.show(error.key || "invalid")
    } finally {
      this.busy = false
      this.disable(!hasWebSerial())
    }
  }

  async download() {
    const response = await fetch(this.urlValue)
    if (!response.ok) throw new Error(response.statusText)
    const image = await response.arrayBuffer()
    if (this.sha256Value) {
      const digest = new Uint8Array(await crypto.subtle.digest("SHA-256", image))
      const hex = Array.from(digest, byte => byte.toString(16).padStart(2, "0")).join("")
      if (hex !== this.sha256Value) throw new Error("SHA-256")
    }
    return image
  }

  disable(disabled) {
    for (const control of this.controlTargets) control.disabled = Boolean(disabled)
  }

  show(key) {
    this.statusTarget.textContent = say(`skypost.install.usb.${key}`)
  }
}
