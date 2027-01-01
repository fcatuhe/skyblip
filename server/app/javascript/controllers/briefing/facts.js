import { trackOf } from "#skyblip/channel"
import { compareVersions, parseVersion, versionName } from "#skyblip/image"
import { noTxMark } from "#skyblip/settings"
import { say } from "controllers/briefing/words"

const DATE = { day: "numeric", month: "short", year: "numeric" }
const CLOCK = { hour: "2-digit", minute: "2-digit" }
const DATE_LOCALES = { en: "en-GB", fr: "fr-FR", de: "de-DE", it: "it-IT", es: "es-ES", sv: "sv-SE", nl: "nl-NL", pl: "pl-PL" }

export function shortName(unit) {
  return unit.name.replace(/^skyBlip /, "").replace(/^activate (\w+) skyBlip$/, "Go $1").replace(/^activate (\w+) skyPost$/, "skyPost $1")
}

export const PRODUCT_WORDS = { go: "Go", bravo: "Bravo", skypost: "skyPost" }

export function productWord(unit) {
  return PRODUCT_WORDS[unit.product] ?? PRODUCT_WORDS.go
}

export function transportOf(unit) {
  if (!unit.linked) return null
  return say(unit.transport === "usb" ? "words.usb" : "words.bluetooth")
}

export function battery(status) {
  if (status?.charged) return say("words.charged")
  const percent = status?.batteryPercent
  if (percent === null || percent === undefined) return status?.charging ? say("words.on_charge") : null
  return say(status.charging ? "words.charging" : "words.battery", { percent })
}

export function flight(status) {
  return status?.flight ? say(`words.flight.${status.flight}`) : null
}

export function running(version, track) {
  if (!version) return null
  const name = runningName(version, track)
  return track === "development" || track === "beta" ? say("words.running", { version: name, track: say(`words.track.${track}`) }) : name
}

export function runningName(version, track) {
  return versionName(version, track === "release")
}

export function imageName(file) {
  return versionName(file.version, file.track === "release")
}

export function protocolsLine(protocols) {
  if (!protocols?.length) return null
  return say("words.protocols", { protocols: protocols.map(({ name, version }) => `${name} ${version}`).join(", ") })
}

export { trackOf }

export function seen(record) {
  if (!record.seen) return say("words.not_met")
  const lang = document.documentElement.lang
  return say("words.seen", { date: new Date(record.seen).toLocaleString(DATE_LOCALES[lang] ?? lang, { ...DATE, ...CLOCK }) })
}

export function startedText(at, now = Date.now()) {
  const lang = document.documentElement.lang
  const sameDay = new Date(at).toDateString() === new Date(now).toDateString()
  const format = sameDay ? CLOCK : { ...CLOCK, day: "numeric", month: "short" }
  return new Date(at).toLocaleString(DATE_LOCALES[lang] ?? lang, format)
}

export function newsOf(unit) {
  if (unit.linked) return unit.state.upgrade ? imageName(unit.state.file) : null
  const { newest, newestRelease, running: version } = unit.record
  const [a, b] = [parseVersion(newest), parseVersion(version)]
  return a && b && compareVersions(a, b) > 0 ? versionName(newest, newestRelease) : null
}

export function factsOf(unit, betas = []) {
  const phase = unit.state?.phase
  if (unit.linked) {
    const { status, running: version } = unit.state
    return [say("words.connected"), transportOf(unit), noTxMark(status), battery(status), unit.product === "skypost" ? null : flight(status), running(version, trackOf(unit.state, betas))].filter(Boolean)
  }
  if (phase === "rebooting") return [say("words.restarting")]
  if (phase === "connecting") return [say("words.connecting")]
  return [say("words.not_connected"), seen(unit.record)]
}

export function renderFacts(target, unit, state, betas, fallback) {
  const facts = unit ? factsOf(unit, betas) : [say(fallback)]
  const airborne = state?.status?.flight === "airborne" ? say("words.flight.airborne") : null
  target.replaceChildren(...facts.flatMap((fact, index) => {
    const item = Object.assign(document.createElement("span"), { textContent: fact })
    if (fact === airborne) item.className = "is-airborne"
    return index === 0 ? [item] : [" · ", item]
  }))
}
