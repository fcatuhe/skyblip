import { hasFixedChannel, plan, trackOf } from "#skyblip/channel"
import { compareVersions, parseVersion } from "#skyblip/image"
import { productOf, trustedKeys } from "#skyblip/update"

const offered = new WeakMap()
const taking = new WeakMap()
const picks = new WeakMap()

export function shelfIn(element) {
  return element.querySelector("select[data-shelf]")
}

export function betasIn(shelf) {
  const betas = shelf?.dataset.betas
  return betas === undefined ? null : betas.split(" ").filter(Boolean)
}

export function trackOfImage(file, unit, betas) {
  return file?.track ?? trackOf(unit.state, betas)
}

export function planFor(unit, shelf, betas) {
  return plan({ state: unit.state, record: unit.record, options: shelf ? [...shelf.options] : [], betas })
}

export function fitting(shelf, unit) {
  const image = unit.state?.image
  const trusted = trustedKeys(image)
  if (!shelf || !trusted) return []
  return [...shelf.options].filter(option => option.value && trusted.includes(option.dataset.key) && option.dataset.product === productOf(unit.state) && !older(option, unit))
}

export function byCable(shelf, unit) {
  const trusted = trustedKeys(unit.state?.image)
  if (!shelf || !trusted || hasFixedChannel(unit.state)) return []
  return [...shelf.options].filter(option => option.value && option.dataset.track === "development" && !trusted.includes(option.dataset.key) && option.dataset.product === productOf(unit.state))
}

function older(option, { state }) {
  const offered = parseVersion(option.dataset.version)
  const running = parseVersion(state?.running)
  if (state?.image?.downgrade || !offered || !running) return false
  const floor = /^\d+\.\d+\.\d+[.+]\d+$/.test(option.dataset.version) ? running : { ...running, build: 0 }
  return compareVersions(offered, floor) < 0
}

export function offerNewest(unit, shelf, betas) {
  const { device, settings, notice, file, phase } = unit.state ?? {}
  if (!device) offered.delete(unit)
  const last = offered.get(unit)
  if (!device || !settings || (notice && !notice.during) || phase !== "ready" || taking.has(unit)) return null
  if (file && (picked(unit) || last?.device !== device)) return null
  const { target, offer } = planFor(unit, shelf, betas)
  const value = offer?.value ?? null
  if (!target || (last?.device === device && last.value === value)) return null
  offered.set(unit, { device, value })
  picks.set(unit, false)
  if (offer) return take(unit, offer)
  if (file) unit.updater.clearImage()
  return null
}

export function taken(unit) {
  return taking.get(unit) ?? null
}

export function pick(unit, option, read) {
  picks.set(unit, true)
  return take(unit, option, read)
}

export function picked(unit) {
  return picks.get(unit) ?? false
}

export async function take(unit, option, read = fetchImage) {
  const selection = new AbortController()
  taking.get(unit)?.controller.abort()
  const work = { controller: selection, option }
  taking.set(unit, work)
  unit.updater.clearImage()
  try {
    const bytes = await read(option.value, selection.signal)
    if (!selection.signal.aborted) await unit.updater.choose(bytes, option.value.split("/").pop(), { track: option.dataset?.track ?? null })
    return { ok: true }
  } catch (error) {
    return { ok: error.name === "AbortError" }
  } finally {
    if (taking.get(unit) === work) taking.delete(unit)
  }
}

async function fetchImage(url, signal) {
  const response = await fetch(url, { signal })
  if (!response.ok) throw new Error(`HTTP ${response.status}`)
  return new Uint8Array(await response.arrayBuffer())
}
