import { Controller } from "@hotwired/stimulus"
import { say } from "controllers/briefing/words"
import { EspFlashError, flashEsp32S3, requestEspPort, validateSkypostFactoryImage } from "#skyblip/esp_flasher"
import { joinFleet } from "#skyblip/legacy_station"
import { hasWebSerial } from "#skyblip/readiness"
import { isSkyblipPort } from "#skyblip/usb_link"

const RE_ENUMERATE_MS = () => globalThis.__skyblipTestTimings?.reEnumerateMs ?? 1500

function waitForReenumeration(ms) {
  if (!ms || ms <= 0) return Promise.resolve()
  const serial = globalThis.navigator?.serial
  return new Promise(resolve => {
    let settled = false
    const finish = () => {
      if (settled) return
      settled = true
      clearTimeout(timer)
      serial?.removeEventListener?.("connect", onConnect)
      resolve()
    }
    const onConnect = event => {
      const port = event.port ?? (event.target !== serial ? event.target : null)
      if (isSkyblipPort(port)) finish()
    }
    const timer = setTimeout(finish, ms)
    serial?.addEventListener?.("connect", onConnect)
  })
}

export default class extends Controller {
  static targets = ["control", "file", "progress", "status", "review", "reviewText"]
  static values = { url: String, sha256: String }

  connect() {
    this.session = joinFleet(() => {})
    this.fleet = this.session.fleet
    this.pendingLocal = null
    this.flashGuard = null
    this.disable(!hasWebSerial() || this.busy)
    if (!hasWebSerial()) this.show("no_serial")
  }

  disconnect() {
    this.flashGuard?.release?.()
    this.flashGuard = null
    this.session?.leave?.()
  }

  local() {
    if (this.busy) return
    this.fileTarget.value = ""
    this.fileTarget.click()
  }

  async selectLocal() {
    if (this.busy) return
    const file = this.fileTarget.files?.[0]
    this.fileTarget.value = ""
    if (!file) return
    this.#clearReview()
    this.show("loading")
    try {
      const bytes = new Uint8Array(await file.arrayBuffer())
      const meta = validateSkypostFactoryImage(bytes)
      this.pendingLocal = { name: file.name, bytes, meta }
      this.#showReview(this.pendingLocal)
    } catch (error) {
      this.show(error instanceof EspFlashError ? error.key : "invalid")
    }
  }

  confirmLocal() {
    if (!this.pendingLocal || this.busy) return
    const pending = this.pendingLocal
    this.#clearReview()
    return this.flash(pending.bytes)
  }

  cancelLocal() {
    if (this.busy) return
    this.#clearReview()
    this.statusTarget.textContent = ""
  }

  latest() {
    this.#clearReview()
    return this.flash()
  }

  async flash(localBytes = null) {
    if (this.busy) return
    this.busy = true
    this.disable(true)
    this.progressTarget.hidden = true
    this.progressTarget.value = 0
    this.show("connecting")
    let guard = null
    try {
      const port = await requestEspPort()
      this.show("loading")
      const image = localBytes ?? await this.download()
      validateSkypostFactoryImage(image)
      guard = await this.fleet.beginFlash()
      if (!guard.ok) throw new EspFlashError("other_tab_busy")
      this.flashGuard = guard
      await flashEsp32S3({
        port,
        image,
        onStage: stage => this.show(stage),
        onProgress: ({ percent }) => {
          this.progressTarget.hidden = false
          this.progressTarget.value = percent
        },
      })
      await waitForReenumeration(RE_ENUMERATE_MS())
      this.show("done")
    } catch (error) {
      this.progressTarget.hidden = true
      this.show(error instanceof EspFlashError ? error.key : "write_failed")
    } finally {
      guard?.release?.()
      this.flashGuard = null
      this.fileTarget.value = ""
      this.busy = false
      this.disable(!hasWebSerial())
    }
  }

  async download() {
    let response
    try {
      response = await fetch(this.urlValue)
    } catch (error) {
      throw new EspFlashError("download_failed", error)
    }
    if (!response.ok) throw new EspFlashError("download_failed")
    let image
    try {
      image = new Uint8Array(await response.arrayBuffer())
    } catch (error) {
      throw new EspFlashError("download_failed", error)
    }
    if (this.sha256Value) {
      const digest = new Uint8Array(await crypto.subtle.digest("SHA-256", image))
      const hex = Array.from(digest, byte => byte.toString(16).padStart(2, "0")).join("")
      if (hex !== this.sha256Value.toLowerCase()) throw new EspFlashError("checksum_mismatch")
    }
    return image
  }

  disable(disabled) {
    for (const control of this.controlTargets) control.disabled = Boolean(disabled)
  }

  show(key, values = {}) {
    this.statusTarget.textContent = say(`skypost.install.usb.${key}`, values)
  }

  #showReview({ name, meta }) {
    const text = say("skypost.install.usb.review", { file: name, version: meta.version })
    if (this.hasReviewTarget) {
      if (this.hasReviewTextTarget) this.reviewTextTarget.textContent = text
      this.reviewTarget.hidden = false
      this.statusTarget.textContent = ""
    } else {
      this.statusTarget.textContent = text
    }
  }

  #clearReview() {
    this.pendingLocal = null
    if (this.hasReviewTarget) this.reviewTarget.hidden = true
    if (this.hasReviewTextTarget) this.reviewTextTarget.textContent = ""
  }
}
