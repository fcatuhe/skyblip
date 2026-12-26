import { Controller } from "@hotwired/stimulus"
import { Turbo } from "@hotwired/turbo-rails"
import { httpServer } from "#skyblip/activation"
import { hasWebBluetooth, requestDevice } from "#skyblip/ble"
import { hasUsbLink } from "#skyblip/readiness"
import {
  SkypostLink,
  handOffStationDevice,
  isSkypostName,
  offeredReleaseOf,
  sameOriginAssetPath,
  stationSlugOf,
  stationSlugOfName,
  takeHandedOffStationDevice,
  verifyReleaseBytes,
} from "#skyblip/skypost"
import { requestUsbHandle } from "#skyblip/usb_link"
import { say, sayNotice } from "controllers/briefing/words"

const preview = () => document.documentElement.hasAttribute("data-turbo-preview")

export default class extends Controller {
  static targets = [
    "connectBle", "connectUsb", "disconnect", "notice",
    "address", "activation", "linkState", "firmware",
    "fieldset", "saveButton", "activateButton", "updateLatestButton", "firmwareFile", "uploadButton",
    "stationName", "wifiSsid", "wifiPassword", "openWifi", "relayMode", "feedSource"
  ]
  static values = {
    slug: String,
    deviceId: String,
    challenges: String,
    registrations: String,
    stationsBase: String,
    installPath: String,
    manifest: String,
  }

  connect() {
    this.populated = false
    this.navigatedTo = null
    this.manifest = null
    this.manifestLoaded = false
    this.downloadingFirmware = false
    this.link = new SkypostLink({
      expectedSlug: this.hasSlugValue ? this.slugValue : null,
      expectedDeviceId: this.hasDeviceIdValue ? this.deviceIdValue : null,
      onChange: state => this.#render(state),
    })
    this.#render(this.link.state)
    if (preview()) return
    const handed = takeHandedOffStationDevice(this.hasSlugValue ? this.slugValue : null)
    if (handed) this.link.connect(handed)
  }

  disconnect() {
    this.link?.disconnect()
  }

  async connectBle() {
    this.localNotice = null
    try {
      const device = await requestDevice({ namePrefixes: ["skyPost", "activate"] })
      if (!this.hasSlugValue) {
        const namedSlug = stationSlugOfName(device.name)
        if (namedSlug && this.hasStationsBaseValue) {
          this.navigatedTo = namedSlug
          handOffStationDevice(device, { slug: namedSlug })
          Turbo.visit(`${this.stationsBaseValue}/${namedSlug}`)
          return
        }
        if (!namedSlug && this.hasInstallPathValue && isSkypostName(device.name)) {
          this.navigatedTo = this.installPathValue
          handOffStationDevice(device)
          Turbo.visit(this.installPathValue)
          return
        }
      }
      await this.link.connect(device)
    } catch (error) {
      if (error.name !== "NotFoundError") this.localNotice = { key: "failed", detail: error.message }
      this.#render(this.link.state)
    }
  }

  async connectUsb() {
    this.localNotice = null
    try {
      const handle = await requestUsbHandle()
      await this.link.connect(handle)
    } catch (error) {
      if (error.name !== "NotFoundError") this.localNotice = { key: "failed", detail: error.message }
      this.#render(this.link.state)
    }
  }

  unlink() {
    this.populated = false
    this.link.disconnect()
  }

  toggleOpenWifi() {
    if (!this.hasOpenWifiTarget || !this.hasWifiPasswordTarget) return
    const open = this.openWifiTarget.checked
    this.wifiPasswordTarget.disabled = open
    if (open) this.wifiPasswordTarget.value = ""
  }

  save(event) {
    event.preventDefault()
    const expected = this.link.target()
    if (!expected || !this.link.state.canSave) return
    this.localNotice = null
    const openWifi = this.hasOpenWifiTarget && this.openWifiTarget.checked
    const values = {
      station_name: this.stationNameTarget.value.trim(),
      wifi_ssid: this.wifiSsidTarget.value,
      wifi_passphrase: openWifi ? "" : this.wifiPasswordTarget.value,
      clear_wifi_passphrase: openWifi,
      relay_mode: this.relayModeTarget.value,
      feed_source: this.feedSourceTarget.value,
    }
    this.link.saveSettings(values, expected)
  }

  activate() {
    const expected = this.link.target()
    if (!expected || !this.link.state.canActivate) return
    this.localNotice = null
    const token = document.querySelector('meta[name="csrf-token"]')?.content
    const server = httpServer({ challenges: this.challengesValue, registrations: this.registrationsValue, token })
    this.link.activate(server, expected)
  }

  chooseFirmware() {
    if (!this.hasFirmwareFileTarget || !this.link.state.canInstall || this.downloadingFirmware) return
    this.firmwareFileTarget.value = ""
    this.firmwareFileTarget.click()
  }

  async firmwareSelected() {
    const file = this.firmwareFileTarget.files?.[0]
    this.firmwareFileTarget.value = ""
    const expected = this.link.target()
    if (!file || !expected || !this.link.state.canInstall || this.downloadingFirmware) return
    this.localNotice = null
    const bytes = new Uint8Array(await file.arrayBuffer())
    if (!this.link.matchesTarget(expected) || !this.link.state.canInstall) return
    await this.link.installFirmware(bytes, expected)
  }

  async installLatest() {
    const state = this.link.state
    const expected = this.link.target()
    const offered = offeredReleaseOf(this.manifest, state.identity, state.running)
    if (!offered || !expected || !state.canInstall || this.downloadingFirmware) return
    const path = sameOriginAssetPath(offered.url)
    if (!path) {
      this.localNotice = { key: "download_failed" }
      this.#render(this.link.state)
      return
    }
    this.localNotice = null
    this.downloadingFirmware = true
    this.#render(this.link.state)
    let bytes
    try {
      const response = await fetch(path)
      if (!response.ok) throw new Error(`HTTP ${response.status}`)
      bytes = new Uint8Array(await response.arrayBuffer())
      if (!(await verifyReleaseBytes(bytes, offered.sha256))) throw new Error("SHA-256 mismatch")
    } catch {
      this.downloadingFirmware = false
      this.localNotice = { key: "download_failed" }
      this.#render(this.link.state)
      return
    }
    this.downloadingFirmware = false
    if (!this.link.matchesTarget(expected) || !this.link.state.canInstall) {
      this.#render(this.link.state)
      return
    }
    await this.link.installFirmware(bytes, expected)
  }

  #render(state) {
    const linked = this.link.linked
    const liveSlug = stationSlugOf(state.address)
    const blocked = state.wrongProduct || state.wrongStation

    const targetSlug = state.activatedSlug
      || (!this.hasSlugValue && linked && !blocked && state.phase === "ready" ? liveSlug : null)
    if (
      targetSlug &&
      targetSlug !== this.navigatedTo &&
      this.hasStationsBaseValue &&
      (!this.hasSlugValue || targetSlug !== this.slugValue)
    ) {
      this.#visitStation(`${this.stationsBaseValue}/${targetSlug}`, targetSlug)
      return
    }
    if (
      !this.hasSlugValue &&
      this.hasInstallPathValue &&
      linked &&
      !blocked &&
      state.phase === "ready" &&
      !liveSlug &&
      this.installPathValue !== this.navigatedTo
    ) {
      this.#visitStation(this.installPathValue, null)
      return
    }

    if (this.hasConnectBleTarget) {
      this.connectBleTarget.hidden = linked || !hasWebBluetooth()
      this.connectBleTarget.disabled = state.busy
    }
    if (this.hasConnectUsbTarget) {
      this.connectUsbTarget.hidden = linked || !hasUsbLink()
      this.connectUsbTarget.disabled = state.busy
    }
    if (this.hasDisconnectTarget) {
      this.disconnectTarget.hidden = !linked
      this.disconnectTarget.disabled = state.phase === "uploading"
    }

    if (linked && state.settings && !this.populated && !blocked) {
      this.#fillForm(state.settings)
      this.populated = true
    }
    if (!linked) {
      this.populated = false
      this.manifestLoaded = false
      this.#resetPasswordFields()
    }
    if (state.notice?.key === "saved") this.#resetPasswordFields()

    if (this.hasFieldsetTarget) this.fieldsetTarget.disabled = !state.canSave
    if (this.hasSaveButtonTarget) this.saveButtonTarget.disabled = !state.canSave
    if (this.hasActivateButtonTarget) {
      this.activateButtonTarget.hidden = !linked || blocked || Boolean(state.address)
      this.activateButtonTarget.disabled = !state.canActivate
    }
    if (linked && !blocked && state.hasSmp && this.hasManifestValue && !this.manifestLoaded) {
      this.#loadManifest()
    }
    const offered = linked && !blocked && state.hasSmp
      ? offeredReleaseOf(this.manifest, state.identity, state.running)
      : null
    if (this.hasUpdateLatestButtonTarget) {
      this.updateLatestButtonTarget.hidden = !offered
      this.updateLatestButtonTarget.disabled = !state.canInstall || this.downloadingFirmware
      if (offered) {
        this.updateLatestButtonTarget.textContent = say("skypost.station.update_to", { version: offered.version })
      }
    }
    if (this.hasUploadButtonTarget) {
      this.uploadButtonTarget.hidden = !linked || blocked || !state.hasSmp
      this.uploadButtonTarget.disabled = !state.canInstall || this.downloadingFirmware
      this.uploadButtonTarget.classList.toggle("button-app--quiet", Boolean(offered))
    }

    const verified = linked && !blocked && state.phase !== "connecting" && state.phase !== "learning"
    if (this.hasAddressTarget && state.address && verified) this.addressTarget.textContent = state.address
    if (this.hasActivationTarget && verified) {
      this.activationTarget.textContent = state.address
        ? say("skypost.station.activated")
        : say("words.not_activated")
    }
    if (this.hasLinkStateTarget) this.#renderLinkState(state, linked, liveSlug)
    if (this.hasFirmwareTarget && state.running && verified) this.firmwareTarget.textContent = state.running
    if (this.hasNoticeTarget) this.#renderNotice(state, liveSlug)
  }

  async #visitStation(path, slug) {
    const key = slug ?? path
    if (this.navigatedTo === key) return
    this.navigatedTo = key
    const device = this.link.device
    await this.link.disconnect()
    if (device) handOffStationDevice(device, { slug })
    Turbo.visit(path)
  }

  #resetPasswordFields() {
    if (this.hasWifiPasswordTarget) {
      this.wifiPasswordTarget.value = ""
      this.wifiPasswordTarget.disabled = false
    }
    if (this.hasOpenWifiTarget) this.openWifiTarget.checked = false
  }

  #fillForm(settings) {
    if (this.hasStationNameTarget && "station_name" in settings) this.stationNameTarget.value = settings.station_name
    if (this.hasWifiSsidTarget && "wifi_ssid" in settings) this.wifiSsidTarget.value = settings.wifi_ssid
    if (this.hasRelayModeTarget && "relay_mode" in settings) this.relayModeTarget.value = settings.relay_mode
    if (this.hasFeedSourceTarget && "feed_source" in settings) this.feedSourceTarget.value = settings.feed_source
  }

  #renderLinkState(state, linked, liveSlug) {
    if (!linked) {
      this.linkStateTarget.textContent = say("skypost.station.connect_over_usb")
      return
    }
    if (state.wrongProduct) {
      this.linkStateTarget.textContent = say("skypost.station.wrong_product")
      return
    }
    if (state.unassignedStation) {
      this.linkStateTarget.textContent = say("skypost.station.unassigned_station", { expected: this.slugValue })
      return
    }
    if (state.wrongIdentity) {
      this.linkStateTarget.textContent = say("skypost.station.wrong_identity", { expected: this.slugValue })
      return
    }
    if (state.wrongStation) {
      this.linkStateTarget.textContent = say("skypost.station.wrong_station", { connected: liveSlug, expected: this.slugValue })
      return
    }
    const via = state.transport === "usb" ? say("words.usb") : say("skypost.station.bluetooth")
    const parts = [say("skypost.station.connected_via", { transport: via })]
    if (state.status?.batteryPercent !== null && state.status?.batteryPercent !== undefined) {
      parts.push(say(state.status.charging ? "words.charging" : "words.battery", { percent: state.status.batteryPercent }))
    }
    this.linkStateTarget.textContent = parts.join(" · ")
  }

  async #loadManifest() {
    this.manifestLoaded = true
    try {
      const response = await fetch(this.manifestValue, { headers: { Accept: "application/json" } })
      if (!response.ok) return
      this.manifest = await response.json()
      this.#render(this.link.state)
    } catch {}
  }

  #installPath() {
    if (this.hasInstallPathValue) return this.installPathValue
    if (this.hasStationsBaseValue) return this.stationsBaseValue.replace(/\/stations$/, "/install")
    return "/briefing/skypost/install"
  }

  #renderNotice(state, liveSlug) {
    let text = ""
    let offerSetup = false
    if (state.wrongProduct) {
      text = say("skypost.station.wrong_product")
    } else if (state.unassignedStation) {
      text = say("skypost.station.unassigned_station", { expected: this.slugValue })
      offerSetup = true
    } else if (state.wrongIdentity) {
      text = say("skypost.station.wrong_identity", { expected: this.slugValue })
    } else if (state.wrongStation) {
      text = say("skypost.station.wrong_station", { connected: liveSlug, expected: this.slugValue })
    } else if (this.downloadingFirmware) {
      text = say("skypost.install.usb.loading")
    } else if (state.phase === "confirming") {
      text = say("skypost.station.confirm_on_station")
    } else if (state.phase === "uploading" && state.progress) {
      const percent = Math.floor(100 * state.progress.sent / state.progress.total)
      text = say("words.sending_short", { percent })
    } else if (state.phase === "installing") {
      text = say("words.restarting")
    } else if (this.localNotice) {
      text = sayNotice(this.localNotice, "skypost.station.notices", "notices")
    } else if (state.notice) {
      const scopes = state.notice.during === "activate"
        ? ["skypost.station.notices", "activation_notices", "notices"]
        : state.notice.during === "set"
          ? ["skypost.station.notices", "set_notices", "notices"]
          : ["skypost.station.notices", "notices"]
      text = sayNotice(state.notice, ...scopes)
    }
    this.noticeTarget.hidden = !text
    if (offerSetup) {
      this.noticeTarget.textContent = `${text} `
      const button = document.createElement("button")
      button.type = "button"
      button.className = "button-app button-app--small"
      button.textContent = say("skypost.station.setup_unassigned")
      button.addEventListener("click", () => this.#visitStation(this.#installPath(), null))
      this.noticeTarget.append(button)
    } else {
      this.noticeTarget.textContent = text
    }
  }
}
