import { conditionsOf } from "#skyblip/station_readiness"
import { say } from "controllers/briefing/words"

const READ_EVERY_MS = globalThis.__skyblipTestTimings?.stationReadEveryMs ?? 5000

export class StationReadiness {
  constructor(list) {
    this.list = list
  }

  render(unit) {
    const conditions = conditionsOf(unit)
    const drawn = JSON.stringify(conditions)
    this.#follow(unit, conditions.length > 0)
    if (drawn === this.drawn) return conditions
    this.drawn = drawn
    this.list.replaceChildren(...conditions.map(condition => this.#row(condition)))
    return conditions
  }

  stop() {
    clearInterval(this.timer)
    this.timer = null
    this.unit = null
  }

  #follow(unit, live) {
    if (!live) return this.stop()
    this.unit = unit
    this.timer ??= setInterval(() => this.unit?.linked && this.unit.updater.readStationStatus(), READ_EVERY_MS)
  }

  #row({ key, is, say: path, edit, ...values }) {
    const row = this.list.parentElement.querySelector("template[data-readiness-row]").content.firstElementChild.cloneNode(true)
    row.dataset.condition = key
    row.dataset.is = is
    row.querySelector("[data-slot=is]").textContent = say(`station_status.is.${is}`)
    row.querySelector("[data-slot=text]").textContent = say(`station_status.${path}`, values)
    if (!edit) row.querySelector("[data-slot=edit]").remove()
    return row
  }
}
