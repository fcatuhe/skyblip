import { Controller } from "@hotwired/stimulus"
import { Turbo } from "@hotwired/turbo-rails"
import { httpServer } from "#skyblip/activation"
import { hasWebBluetooth, requestDevice } from "#skyblip/ble"
import { hasUsbLink } from "#skyblip/readiness"
import { SkypostLink, stationSlugOf } from "#skyblip/skypost"
import { requestUsbHandle } from "#skyblip/usb_link"
import { say, sayNotice } from "controllers/briefing/words"

const BUSY = new Set(["connecting", "asking", "confirming", "registering", "unlocking", "uploading"])

export default class extends Controller {
  static targets = [
    "connectBle", "connectUsb", "disconnect", "notice",
    "address", "activation", "linkState", "firmware",
    "fieldset", "saveButton", "activateButton", "firmwareFile", "uploadButton",
    "stationName", "wifiSsid", "wifiPassword", "openWifi", "relayMode", "feedSource"
  ]
  static values = {
    slug: String,
    challenges: String,
    registrations: String,
    stationsBase: String,
  }

  connect() {
    this.populated = false
    this.link = new SkypostLink({ onChange: state => this.#render(state) })
    this.#render(this.link.state)
  }

  disconnect() {
    this.link?.disconnect()
  }

  async connectBle() {
    this.localNotice = null
    try {
      const device = await requestDevice({ namePrefixes: ["skyPost", "activate"] })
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
    if (!this.link.linked || this.#wrongStation(this.link.state)) return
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
    this.link.saveSettings(values)
  }

  activate() {
    if (!this.link.linked) return
    this.localNotice = null
    const token = document.querySelector('meta[name="csrf-token"]')?.content
    const server = httpServer({ challenges: this.challengesValue, registrations: this.registrationsValue, token })
    this.activatedHere = true
    this.link.activate(server)
  }

  chooseFirmware() {
    if (!this.hasFirmwareFileTarget) return
    this.firmwareFileTarget.value = ""
    this.firmwareFileTarget.click()
  }

  async firmwareSelected() {
    const file = this.firmwareFileTarget.files?.[0]
    if (!file || !this.link.linked) return
    this.localNotice = null
    const bytes = new Uint8Array(await file.arrayBuffer())
    await this.link.installFirmware(bytes, file.name)
  }

  #render(state) {
    const linked = this.link.linked
    const busy = BUSY.has(state.phase)
    const canBle = hasWebBluetooth()
    const canUsb = hasUsbLink()
    const wrongProduct = linked && state.identity && state.identity.product !== "skypost"
    const liveSlug = stationSlugOf(state.address)
    const wrongStation = this.#wrongStation(state)
    const blocked = wrongProduct || wrongStation

    if (this.activatedHere && liveSlug && this.hasStationsBaseValue && (!this.hasSlugValue || liveSlug !== this.slugValue)) {
      this.activatedHere = false
      Turbo.visit(`${this.stationsBaseValue}/${liveSlug}`)
      return
    }

    if (this.hasConnectBleTarget) {
      this.connectBleTarget.hidden = linked || !canBle
      this.connectBleTarget.disabled = busy
    }
    if (this.hasConnectUsbTarget) {
      this.connectUsbTarget.hidden = linked || !canUsb
      this.connectUsbTarget.disabled = busy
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
      if (this.hasWifiPasswordTarget) {
        this.wifiPasswordTarget.value = ""
        this.wifiPasswordTarget.disabled = false
      }
      if (this.hasOpenWifiTarget) this.openWifiTarget.checked = false
    }
    if (state.notice?.key === "saved") {
      if (this.hasWifiPasswordTarget) {
        this.wifiPasswordTarget.value = ""
        this.wifiPasswordTarget.disabled = false
      }
      if (this.hasOpenWifiTarget) this.openWifiTarget.checked = false
    }

    const ready = linked && !busy && !blocked && Boolean(state.settings)
    if (this.hasFieldsetTarget) this.fieldsetTarget.disabled = !ready
    if (this.hasSaveButtonTarget) this.saveButtonTarget.disabled = !ready
    if (this.hasActivateButtonTarget) {
      this.activateButtonTarget.hidden = !linked || blocked || Boolean(state.address)
      this.activateButtonTarget.disabled = busy
    }
    if (this.hasUploadButtonTarget) {
      this.uploadButtonTarget.hidden = !linked || blocked || !state.hasSmp
      this.uploadButtonTarget.disabled = busy
    }

    if (this.hasAddressTarget && state.address && !blocked) this.addressTarget.textContent = state.address
    if (this.hasActivationTarget && linked && !blocked) {
      this.activationTarget.textContent = state.address
        ? say("skypost.station.activated")
        : say("words.not_activated")
    }
    if (this.hasLinkStateTarget) this.#renderLinkState(state, linked, wrongProduct, wrongStation, liveSlug)
    if (this.hasFirmwareTarget && state.running && !blocked) this.firmwareTarget.textContent = state.running
    if (this.hasNoticeTarget) this.#renderNotice(state, wrongProduct, wrongStation, liveSlug)
  }

  #wrongStation(state) {
    if (!this.link.linked || !this.hasSlugValue) return false
    const liveSlug = stationSlugOf(state.address)
    return Boolean(liveSlug && liveSlug !== this.slugValue)
  }

  #fillForm(settings) {
    if (this.hasStationNameTarget && "station_name" in settings) this.stationNameTarget.value = settings.station_name
    if (this.hasWifiSsidTarget && "wifi_ssid" in settings) this.wifiSsidTarget.value = settings.wifi_ssid
    if (this.hasRelayModeTarget && "relay_mode" in settings) this.relayModeTarget.value = settings.relay_mode
    if (this.hasFeedSourceTarget && "feed_source" in settings) this.feedSourceTarget.value = settings.feed_source
  }

  #renderLinkState(state, linked, wrongProduct, wrongStation, liveSlug) {
    if (!linked) {
      this.linkStateTarget.textContent = say("skypost.station.connect_over_usb")
      return
    }
    if (wrongProduct) {
      this.linkStateTarget.textContent = say("skypost.station.wrong_product")
      return
    }
    if (wrongStation) {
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

  #renderNotice(state, wrongProduct, wrongStation, liveSlug) {
    let text = ""
    if (wrongProduct) {
      text = say("skypost.station.wrong_product")
    } else if (wrongStation) {
      text = say("skypost.station.wrong_station", { connected: liveSlug, expected: this.slugValue })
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
    this.noticeTarget.textContent = text
  }
}
