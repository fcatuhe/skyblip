import { Controller } from "@hotwired/stimulus"
import { browserFactsOf, sharedJournal } from "#skyblip/journal"

const CONTROLS = "a[href], button, summary, input[type=submit], [role=button], [role=tab]"
const ORIGIN = new RegExp(`${location.origin.replace(/[.*+?^${}()|[\]\\]/g, "\\$&")}`, "g")
const FOREIGN_FRAME = /(?:^|[@(\s])[a-z][a-z0-9+.-]*:\/\/\S+?:\d+:\d+\)?$/i
const ANONYMOUS_FRAME = /(?:^|[@(\s])<anonymous>:\d+:\d+\)?$/i
const STIMULUS_FILE = /\/stimulus(?:\.min)?(?:-[0-9a-f]+)?\.js\b/i
const RESTRICTED_NODE = 'Permission denied to access property "nodeType"'
const FRAMES = 5

let listening = false
let opened = false
let leaving = false
let visit = "load"
let visitedAt = null
let told = new Set()
const handledByTurbo = new WeakSet()

export default class extends Controller {
  static values = { chatter: Boolean }

  connect() {
    this.journal = sharedJournal()
    listen(this.journal)
    told = new Set()
    if (this.chatterValue) this.#viewed()
    this.journal.flush()
  }

  clicked({ target }) {
    const control = target.closest?.(CONTROLS)
    if (this.chatterValue && control) this.journal.record("browser.clicked", { control: controlOf(control) })
  }

  #viewed() {
    if (!opened) {
      opened = true
      this.journal.record("browser.opened", {
        bluetooth: "bluetooth" in navigator, serial: "serial" in navigator, standalone: matchMedia("(display-mode: standalone)").matches || navigator.standalone === true,
        online: navigator.onLine, storage: storageWorks(), ...browserFactsOf(navigator),
      })
    }
    const loadMs = Math.round(performance.now() - (visitedAt ?? 0))
    this.journal.record("browser.viewed", { navigation: visit, load_ms: loadMs })
  }
}

function listen(journal) {
  if (listening) return
  listening = true
  document.addEventListener("turbo:visit", ({ detail }) => {
    visit = detail.action === "restore" ? "restore" : "visit"
    visitedAt = performance.now()
  })
  addEventListener("pagehide", () => (leaving = true))
  addEventListener("pageshow", () => (leaving = false))
  addEventListener("error", event => {
    if (!injected(event)) failed(journal, "error", event.error, event)
  })
  document.addEventListener("turbo:before-fetch-request", ({ detail }) => {
    const signal = detail.fetchOptions?.signal
    signal?.addEventListener("abort", () => ignoreTurbo(signal.reason), { once: true })
  })
  document.addEventListener("turbo:before-fetch-response", ({ detail: { fetchResponse } }) => {
    if (!fetchResponse.isHTML) return
    const read = Object.getOwnPropertyDescriptor(Object.getPrototypeOf(fetchResponse), "responseHTML")?.get
    if (!read) return
    Object.defineProperty(fetchResponse, "responseHTML", {
      configurable: true,
      get() {
        return read.call(this).catch(error => {
          if (error?.name === "AbortError" || error instanceof TypeError) ignoreTurbo(error)
          throw error
        })
      },
    })
  })
  document.addEventListener("turbo:fetch-request-error", ({ detail }) => ignoreTurbo(detail.error))
  addEventListener("unhandledrejection", event => {
    if (!ignoredRejection(event.reason)) failed(journal, "rejection", event.reason)
  })
  addEventListener("stimulus:failed", ({ detail }) => failed(journal, "stimulus", detail.error, { controller: detail.identifier }))
  addEventListener("online", () => journal.flush())
  document.addEventListener("visibilitychange", () => {
    if (document.visibilityState === "hidden") journal.flush()
  })
}

function ignoreTurbo(error) {
  if (error && typeof error === "object") handledByTurbo.add(error)
}

function ignoredRejection(reason) {
  if (handledByTurbo.has(reason)) return true
  const frames = framesOf(reason)
  if (anonymousFrames(frames)) return true
  return leaving && reason instanceof TypeError && !frames?.length
}

function failed(journal, kind, error, { filename, lineno, colno, message, controller } = {}) {
  const facts = {
    kind, error: error?.name ?? "Error", message: error?.message ?? message ?? String(error ?? ""),
    file: filename?.replace(ORIGIN, ""), line: lineno, column: colno, controller, frames: framesOf(error),
  }
  const once = [kind, facts.error, facts.message, facts.file].join("|")
  if (told.has(once)) return
  told.add(once)
  journal.record("browser.failed", facts)
  journal.flush()
}

function injected({ message, filename, lineno, error }) {
  const inPage = filename?.split("#")[0] === location.href.split("#")[0] && lineno <= 1
  if (inPage || (message === "Script error." && !filename) || filename === "<anonymous>" || otherOrigin(filename)) return true
  const frames = framesOf(error)
  if (foreignFrames(frames) || (!filename && anonymousFrames(frames))) return true
  const text = error?.message ?? message
  return text === RESTRICTED_NODE && STIMULUS_FILE.test(filename?.replace(ORIGIN, "") || frames?.[0] || "")
}

function otherOrigin(url) {
  if (!url) return false
  try {
    return new URL(url, location.href).origin !== location.origin
  } catch {
    return true
  }
}

function foreignFrames(frames) {
  return Boolean(frames?.length) && frames.every(frame => FOREIGN_FRAME.test(frame))
}

function anonymousFrames(frames) {
  return Boolean(frames?.length) && frames.every(frame => FOREIGN_FRAME.test(frame) || ANONYMOUS_FRAME.test(frame))
}

function framesOf(error) {
  if (typeof error?.stack !== "string") return undefined
  return error.stack.split("\n").map(line => line.trim()).filter(line => /:\d+:\d+\)?$/.test(line)).slice(0, FRAMES).map(line => line.replace(ORIGIN, ""))
}

function controlOf(element) {
  const tag = element.tagName.toLowerCase()
  const name = element.dataset.action?.split(/\s+/)[0] ?? element.id
  if (name) return `${tag} ${name}`.slice(0, 100)
  if (tag === "a") return `a ${new URL(element.href, location.href).pathname}`.slice(0, 100)
  if (element.form?.action) return `${tag} ${new URL(element.form.action, location.href).pathname}`.slice(0, 100)
  return tag
}

function storageWorks() {
  try {
    localStorage.setItem("skyblip.storage.check", "1")
    localStorage.removeItem("skyblip.storage.check")
    return true
  } catch (error) {
    console.warn("This browser keeps no site data:", error.message)
    return false
  }
}
