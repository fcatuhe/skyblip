import { isUsbHandle, tap } from "#skyblip/transport"
import { lineOf } from "#skyblip/terminal"
import { DeviceController } from "controllers/briefing/device"

const KEPT_LINES = 2000
const ARROWS = { in: "<", out: ">" }

export default class extends DeviceController {
  static targets = ["panel", "tape", "pause"]
  static values = { opened: String, closed: String, failed: String, resume: String, usbNote: String }

  connect() {
    this.paused = false
    this.clear()
    super.connect()
  }

  disconnect() {
    this.untap?.()
    super.disconnect()
  }

  pause() {
    this.paused = !this.paused
    if (!this.paused) this.#show(...this.held.splice(0))
    this.#pauseLabel()
  }

  clear() {
    this.tapeTarget.replaceChildren()
    this.held = []
    this.#pauseLabel()
  }

  render() {
    const device = this.unit?.handle ?? null
    const linked = Boolean(this.unit?.linked)
    if (device !== this.device) {
      this.untap?.()
      this.device = device
      this.usbNoted = false
      this.untap = device ? tap(device, entry => this.#print(lineOf(entry))) : null
    }
    if (!linked) this.usbNoted = false
    else if (device && isUsbHandle(device) && this.usbNoteValue && !this.usbNoted) {
      this.usbNoted = true
      this.#print({ event: "open", text: this.usbNoteValue })
    }
    this.panelTarget.hidden = !device
  }

  #print(line) {
    if (line.endpoint && !this.#shown(line.endpoint)) return
    const row = document.createElement("span")
    row.className = line.event ? "terminal-line is-event" : `terminal-line is-${line.endpoint} is-${line.direction}`
    if (line.bad) row.classList.add("is-bad")
    const at = Object.assign(document.createElement("span"), { className: "terminal-at", textContent: this.#now() })
    row.append(at, ` ${this.#text(line)}\n`)
    if (this.paused) {
      this.held.push(row)
      if (this.held.length > KEPT_LINES) this.held.shift()
      this.#pauseLabel()
    } else {
      this.#show(row)
    }
  }

  #shown(endpoint) {
    return this.element.querySelector(`.terminal-endpoints input[value="${endpoint}"]`).checked
  }

  #show(...rows) {
    this.tapeTarget.append(...rows)
    while (this.tapeTarget.childElementCount > KEPT_LINES) this.tapeTarget.firstElementChild.remove()
    this.tapeTarget.scrollTop = this.tapeTarget.scrollHeight
  }

  #pauseLabel() {
    const button = this.pauseTarget
    button.setAttribute("aria-pressed", String(Boolean(this.paused)))
    button.textContent = this.paused ? this.resumeValue.replace("%{count}", this.held.length) : button.dataset.label
  }

  #text({ event, endpoint, direction, text }) {
    const words = { open: this.openedValue, close: this.closedValue, failed: this.failedValue }
    if (event) return `-- ${[words[event], text].filter(Boolean).join(": ")}`
    return `${endpoint.padEnd(6)} ${ARROWS[direction]} ${text}`
  }

  #now() {
    const now = new Date()
    return `${now.toTimeString().slice(0, 8)}.${String(now.getMilliseconds()).padStart(3, "0")}`
  }
}
