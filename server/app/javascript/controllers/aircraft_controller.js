import { Controller } from "@hotwired/stimulus"
import { joinFleet } from "#skyblip/fleet"
import {
  AIRCRAFT_FIELDS, addChange, aircraftAsked, aircraftLabel, aircraftName, deleteChange, editChange, fleetOf, flarmOffer, full, heardAircraft, transponderOffer, useChange,
} from "#skyblip/aircraft"
import { readSetting, showSetting } from "#skyblip/settings"
import { optionOf } from "controllers/briefing/fields"
import { heardChanges, heardRow, heardText } from "controllers/briefing/heard"
import { inSection, prompting } from "controllers/briefing/notices"
import { propose, proposes, settle } from "controllers/briefing/proposal"
import { say, sayCount, sayNotice } from "controllers/briefing/words"

const SET_NOTICES = ["set_notices", "notices"]

export default class extends Controller {
  static targets = ["heard", "heardText", "heardChanges", "heardRows", "heardAction", "flarmHeard", "flarmHeardText", "flarmHeardAction",
                    "list", "row", "editor", "editorTitle", "fields", "save", "delete", "deleteNote", "add", "count", "single", "message"]
  static values = { slug: String }

  connect() {
    this.editor = this.editorTarget
    this.session = joinFleet(() => this.#render())
    this.fleet = this.session.fleet
    this.#render()
  }

  disconnect() {
    this.session.leave()
  }

  get unit() {
    return this.fleet.unit(this.slugValue)
  }

  use({ params: { index } }) {
    this.#send(useChange(fleetOf(this.unit.state), index))
  }

  edit({ params: { index } }) {
    const fleet = fleetOf(this.unit.state)
    this.#open({ index, revision: fleet.revision }, fleet.list[index])
  }

  add() {
    const fleet = fleetOf(this.unit.state)
    this.#open({ index: null, revision: fleet.revision }, this.#blank())
  }

  cancel() {
    const index = this.editing?.index
    this.#close()
    const back = index === null ? this.addTarget : this.listTarget.querySelector(`[data-field=edit][data-aircraft-index-param="${index}"]`)
    back?.focus()
  }

  change() {
    this.#render()
  }

  save(event) {
    event.preventDefault()
    const { editing } = this
    const fleet = { ...fleetOf(this.unit.state), revision: editing.revision }
    const values = this.#edited()
    settle(this.editor)
    const change = editing.index === null
      ? addChange(fleet, values)
      : editChange(fleet, editing.index, this.#changed(values))
    this.#send(change)
  }

  remove() {
    const { editing } = this
    this.#send(deleteChange({ ...fleetOf(this.unit.state), revision: editing.revision }, editing.index))
  }

  takeHeard({ params: { source } }) {
    const offer = source === "flarm" ? this.flarmOffer : this.transponderOffer
    if (offer) this.#send(offer.change)
  }

  #send(change) {
    this.changedUnder = false
    if (this.editing) this.editing.sent = true
    this.unit.updater.changeAircraft(change)
  }

  #open(editing, aircraft) {
    this.changedUnder = false
    this.editing = editing
    this.opened = aircraft
    const { elements } = this.editor
    for (const field of this.editor.querySelectorAll(".field")) {
      const input = field.querySelector("[name]")
      const held = input.name in aircraft
      field.hidden = !held
      input.disabled = !held
      field.classList.remove("is-edited")
    }
    for (const [key, value] of Object.entries(aircraft)) showSetting(elements[key], value)
    this.drawnList = null
    this.#render()
    this.editor.querySelector(".field:not([hidden]) [name]")?.focus()
  }

  #close() {
    this.editing = null
    this.opened = null
    this.drawnList = null
    this.#render()
  }

  #blank() {
    const defaults = this.unit.state.defaults ?? {}
    const held = AIRCRAFT_FIELDS.filter(key => key in (this.unit.state.settings ?? {}))
    return Object.fromEntries(held.map(key => [key, defaults[key] ?? (key === "aircraft_type" ? 1 : "")]))
  }

  #edited() {
    const { elements } = this.editor
    return Object.fromEntries(Object.keys(this.opened ?? {}).map(key => [key, readSetting(elements[key])]))
  }

  #changed(values) {
    return Object.fromEntries(Object.entries(values).filter(([key, value]) => value !== this.opened[key]))
  }

  #render() {
    const unit = this.unit
    const state = unit?.state ?? null
    const fleet = unit?.linked ? fleetOf(state) : null
    this.element.hidden = !fleet || prompting(state)
    this.#message(state, fleet)
    if (!fleet) return
    this.#follow(state, fleet)
    this.#greet(fleet)
    const airborne = state.status?.flight === "airborne" && state.trust !== "trusted"
    const idle = state.phase === "ready" && !airborne && !state.refusedOnDevice
    this.#list(fleet, idle, unit.product)
    this.#editor(fleet, idle)
    this.#foot(fleet, idle, unit)
    this.#transponder(state, fleet, idle)
    this.#flarm(state, fleet, idle)
  }

  #greet(fleet) {
    if (this.greeted) return
    this.greeted = true
    const inUse = fleet.list[fleet.inUse]
    const unnamed = new URLSearchParams(location.search).has("activated") && !aircraftName(inUse)
    const proposed = proposes(this.editor)
    if (unnamed || proposed) this.#open({ index: fleet.inUse, revision: fleet.revision }, inUse)
    if (proposed) {
      propose(this.editor)
      this.#render()
    }
  }

  #follow(state, fleet) {
    const { editing } = this
    if (!editing) return
    if (editing.sent && state.phase === "ready" && state.notice?.during === "set") {
      editing.sent = false
      if (state.notice.key === "saved") return this.#close()
    }
    if (!editing.sent && fleet.revision !== editing.revision) {
      this.changedUnder = true
      this.#close()
    }
  }

  #message(state, fleet) {
    const ours = aircraftAsked(state?.asked) || this.changedUnder
    let text = ours && inSection(state?.notice, "set", state) ? sayNotice(state.notice, ...SET_NOTICES) : ""
    const saved = ours && state?.notice?.key === "saved"
    if (saved && fleet?.several && "use_aircraft" in state.asked) text = say("aircraft.now_using", { name: this.#name(fleet.list[fleet.inUse], "go") })
    if (this.changedUnder) text = say("aircraft.changed_on_device")
    this.messageTarget.hidden = !text
    this.messageTarget.textContent = text
    this.messageTarget.classList.toggle("is-good", saved)
  }

  #list(fleet, idle, product) {
    const drawn = JSON.stringify([fleet, this.editing?.index ?? null])
    if (drawn !== this.drawnList) {
      this.drawnList = drawn
      this.listTarget.replaceChildren(...fleet.list.map((aircraft, index) => this.#row(aircraft, index, fleet, product)))
    }
    for (const button of this.listTarget.querySelectorAll("[data-field=use]")) button.disabled = !idle
  }

  #row(aircraft, index, fleet, product) {
    const row = this.rowTarget.content.firstElementChild.cloneNode(true)
    const field = name => row.querySelector(`[data-field="${name}"]`)
    const inUse = fleet.several && index === fleet.inUse
    const editing = this.editing?.index === index
    const nameId = `aircraft-${index}-name`
    row.classList.toggle("is-in-use", inUse)
    row.classList.toggle("is-editing", editing)
    field("name").textContent = this.#name(aircraft, product)
    field("name").id = nameId
    field("inUse").hidden = !inUse
    field("facts").textContent = this.#facts(aircraft)
    field("facts").hidden = editing || !field("facts").textContent
    for (const button of [field("use"), field("edit")]) {
      button.dataset.aircraftIndexParam = index
      button.setAttribute("aria-describedby", nameId)
    }
    field("use").hidden = !fleet.several || inUse || editing
    field("edit").hidden = editing
    if (editing) row.append(this.editor)
    return row
  }

  #name(aircraft, product) {
    return product === "bravo" && !aircraftName(aircraft) ? say("aircraft.no_address") : aircraftLabel(aircraft)
  }

  #facts(aircraft) {
    const type = "aircraft_type" in aircraft ? optionOf(this.editor.elements.aircraft_type, aircraft.aircraft_type)?.text : null
    const name = aircraftName(aircraft)
    return [
      type,
      aircraft.callsign && aircraft.aircraft_address ? `ADS-B ${aircraft.aircraft_address}` : null,
      aircraft.flarm_id && name !== `FLARM ${aircraft.flarm_id}` ? `FLARM ${aircraft.flarm_id}` : null,
    ].filter(Boolean).join(" · ")
  }

  #editor(fleet, idle) {
    const { editing } = this
    this.editor.hidden = !editing
    if (!editing) {
      if (this.editor.parentElement !== this.element) this.listTarget.after(this.editor)
      return
    }
    if (editing.index === null && this.listTarget.nextElementSibling !== this.editor) this.listTarget.after(this.editor)
    const values = this.#edited()
    const changed = Object.keys(this.#changed(values))
    for (const field of this.editor.querySelectorAll(".field")) {
      field.classList.toggle("is-edited", changed.includes(field.querySelector("[name]").name))
    }
    const adding = editing.index === null
    const named = adding ? Object.values(values).some(value => value !== "" && typeof value === "string") : changed.length > 0
    this.editorTitleTarget.classList.toggle("visually-hidden", !adding)
    this.editorTitleTarget.textContent = adding ? say("aircraft.new") : say("aircraft.editing", { name: this.#name(this.opened, this.unit.product) })
    this.fieldsTarget.disabled = !idle
    this.saveTarget.disabled = !idle || !named
    this.deleteTarget.hidden = adding || !fleet.several || fleet.list.length < 2
    this.deleteTarget.disabled = !idle
    const next = !this.deleteTarget.hidden && editing.index === fleet.inUse && fleet.usedBefore !== null ? fleet.list[fleet.usedBefore] : null
    this.deleteNoteTarget.hidden = !next
    this.deleteNoteTarget.textContent = next ? say("aircraft.delete_in_use", { name: aircraftLabel(this.opened), next: aircraftLabel(next) }) : ""
  }

  #foot(fleet, idle, unit) {
    this.addTarget.hidden = !fleet.several || full(fleet) || Boolean(this.editing)
    this.addTarget.disabled = !idle
    this.countTarget.hidden = !fleet.several || !full(fleet)
    this.countTarget.textContent = say("aircraft.full", { count: fleet.list.length })
    const single = fleet.several ? null : unit.product === "bravo" ? (unit.pairedTag === null ? null : say("aircraft.set_by_go")) : say("aircraft.update_for_list")
    this.singleTarget.hidden = !single
    this.singleTarget.textContent = single ?? ""
  }

  #transponder(state, fleet, idle) {
    const heard = state.status?.ownTransponder
    const inUse = fleet.list[fleet.inUse]
    const offer = heard && "aircraft_address" in inUse ? this.#transponderOffer(fleet, heard, inUse) : null
    this.transponderOffer = offer
    this.heardTarget.hidden = !offer
    if (!offer) return
    const aircraft = heardText(this.editor, heard)
    this.heardTextTarget.textContent = [say(offer.verb === "same" ? "words.heard_same" : "words.heard", { aircraft }), offer.verb === "full" ? say("aircraft.full_heard") : null].filter(Boolean).join(" ")
    this.heardChangesTarget.hidden = offer.rows.length === 0
    const drawn = JSON.stringify(offer.rows)
    if (drawn !== this.drawnHeard) {
      this.drawnHeard = drawn
      this.heardRowsTarget.replaceChildren(...offer.rows.map(heardRow))
    }
    this.#action(this.heardActionTarget, offer, idle)
  }

  #transponderOffer(fleet, heard, inUse) {
    const offer = transponderOffer(fleet, heard)
    if (offer.verb === "use") return { ...offer, rows: [], label: say("aircraft.use_named", { name: this.#name(fleet.list[offer.index], "go") }), change: useChange(fleet, offer.index) }
    if (offer.verb === "add") return { ...offer, rows: [], label: say("aircraft.add_heard"), change: addChange(fleet, heardAircraft(heard), { use: true }) }
    if (offer.verb !== "set") return { ...offer, rows: [] }
    const { changed, rows } = heardChanges(this.editor, heard, inUse)
    if (Object.keys(changed).length === 0) return { verb: "same", rows: [] }
    return { ...offer, rows, label: sayCount("words.use_heard", rows.length), change: editChange(fleet, fleet.inUse, changed) }
  }

  #flarm(state, fleet, idle) {
    const heard = state.status?.ownFlarm
    const inUse = fleet.list[fleet.inUse]
    const offer = heard && "flarm_id" in inUse ? this.#flarmOffer(fleet, heard, state.status.ownTransponder?.aircraft_address ?? null) : null
    this.flarmOffer = offer
    this.flarmHeardTarget.hidden = !offer
    if (!offer) return
    this.flarmHeardTextTarget.textContent = [say(offer.verb === "same" ? "words.flarm_heard_same" : "words.flarm_heard", { id: heard }), offer.verb === "full" ? say("aircraft.full_heard") : null].filter(Boolean).join(" ")
    this.#action(this.flarmHeardActionTarget, offer, idle)
  }

  #flarmOffer(fleet, heard, transponderAddress) {
    const offer = flarmOffer(fleet, heard, transponderAddress)
    if (offer.verb === "use") return { ...offer, label: say("aircraft.use_named", { name: this.#name(fleet.list[offer.index], "go") }), change: useChange(fleet, offer.index) }
    if (offer.verb === "add") return { ...offer, label: say("aircraft.add_heard"), change: addChange(fleet, { flarm_id: heard }, { use: true }) }
    if (offer.verb === "set") return { ...offer, label: say("aircraft.use_flarm"), change: editChange(fleet, fleet.inUse, { flarm_id: heard }) }
    return offer
  }

  #action(button, offer, idle) {
    button.hidden = !offer.change
    button.disabled = !idle
    button.textContent = offer.label ?? ""
  }
}
