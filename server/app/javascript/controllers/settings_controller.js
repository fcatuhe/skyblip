import { Controller } from "@hotwired/stimulus"
import { Turbo } from "@hotwired/turbo-rails"
import { joinFleet } from "#skyblip/fleet"
import { aircraftAsked } from "#skyblip/aircraft"
import { readSetting, showSetting } from "#skyblip/settings"
import { shownIn } from "controllers/briefing/fields"
import { planFor, shelfIn } from "controllers/briefing/shelf"
import { inSection, prompting } from "controllers/briefing/notices"
import { alarmOn } from "controllers/briefing/alarm"
import { say, sayCount, sayNotice } from "controllers/briefing/words"

const SET_NOTICES = ["set_notices", "notices"]

export default class extends Controller {
  static targets = ["form", "fields", "channelSection", "default", "setOnGo", "save", "reset", "message"]
  static values = { slug: String }

  connect() {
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

  edit() {
    this.#render()
  }

  save(event) {
    event.preventDefault()
    const edited = this.#edited()
    const changed = Object.keys(edited).some(key => edited[key] !== this.unit.state.settings[key])
    if (!changed && this.#activated()) return Turbo.visit(location.pathname, { action: "replace" })
    this.unit.updater.saveSettings(edited)
  }

  reset() {
    const { defaults } = this.unit.state
    const { elements } = this.formTarget
    for (const [key, value] of Object.entries(defaults)) {
      if (elements[key] && !elements[key].disabled) showSetting(elements[key], value)
    }
    this.#render()
  }

  #activated() {
    return new URLSearchParams(location.search).has("activated")
  }

  #render() {
    const state = this.unit?.state ?? null
    const settings = state?.settings
    const linked = this.unit?.linked ?? false
    this.formTarget.hidden = !linked || !settings || prompting(state)
    const ours = state?.asked && !aircraftAsked(state.asked)
    const notice = ours && inSection(state.notice, "set", state) ? sayNotice(state.notice, ...SET_NOTICES) : ""
    this.messageTarget.hidden = !notice
    this.messageTarget.textContent = notice
    this.messageTarget.classList.toggle("is-good", state?.notice?.key === "saved")
    if (!linked || !settings) return (this.drawn = null)
    const held = this.#held(settings)
    if (held !== this.drawn) this.#fill(settings, held)
    this.#channelSections()
    this.#setOnGo(state.goAlarm ?? null)
    const { sounds, onBravo } = alarmOn(state)
    for (const option of this.formTarget.querySelectorAll("option[data-sounds]")) {
      option.hidden = option.disabled = !sounds && !onBravo
      option.textContent = onBravo ? option.dataset.onBravo : option.dataset.label
    }
    const edited = this.#edited()
    const changed = Object.keys(edited).filter(key => edited[key] !== settings[key])
    const airborne = state.status?.flight === "airborne" && state.trust !== "trusted"
    const idle = state.phase === "ready" && !airborne && !state.refusedOnDevice
    this.fieldsTarget.disabled = !idle
    for (const field of this.formTarget.querySelectorAll(".field")) {
      field.classList.toggle("is-edited", changed.includes(field.querySelector("[name]")?.name))
    }
    const done = this.#activated() && changed.length === 0
    this.saveTarget.hidden = state.refusedOnDevice
    this.saveTarget.disabled = !done && (!idle || changed.length === 0)
    this.saveTarget.textContent = airborne ? say("words.locked") : done ? say("words.done_setting_up") : changed.length === 0 ? this.saveTarget.dataset.label : sayCount("words.save_count", changed.length)
    const { defaults } = state
    const differs = defaults ? Object.keys(defaults).filter(key => key in edited && defaults[key] !== edited[key]) : []
    this.resetTarget.hidden = differs.length === 0 || airborne || state.refusedOnDevice
    this.resetTarget.disabled = !idle
    this.resetTarget.textContent = say("words.reset_count", { count: differs.length })
    for (const note of this.defaultTargets) this.#default(note, edited, defaults)
  }

  #held(settings) {
    const names = [...this.formTarget.elements].map(field => field.name).filter(Boolean)
    return JSON.stringify(names.map(name => [name, settings[name]]))
  }

  #fill(settings, held) {
    this.shown = settings
    this.drawn = held
    const { elements } = this.formTarget
    for (const field of this.formTarget.querySelectorAll(".field")) {
      const input = field.querySelector("[name]")
      const held = Boolean(input) && input.name in settings
      field.hidden = !held
      if (input) input.disabled = !held
    }
    for (const [key, value] of Object.entries(settings)) {
      if (elements[key]) showSetting(elements[key], value)
    }
  }

  #channelSections() {
    const { channel } = planFor(this.unit, shelfIn(this.element.closest(".unit")), this.fleet.betas)
    for (const section of this.channelSectionTargets) {
      section.hidden = !section.dataset.channels.split(" ").includes(channel)
      for (const field of section.querySelectorAll(".field")) field.querySelector("[name]").disabled = section.hidden || field.hidden
    }
  }

  #setOnGo(goAlarm) {
    const field = this.formTarget.elements.alarm
    this.setOnGoTarget.hidden = goAlarm === null
    if (field && goAlarm === null) field.removeAttribute("aria-describedby")
    if (!field || goAlarm === null) return
    field.setAttribute("aria-describedby", this.setOnGoTarget.id)
    field.closest(".field").hidden = false
    field.disabled = true
    showSetting(field, goAlarm)
  }

  #edited() {
    const { elements } = this.formTarget
    return Object.fromEntries(Object.keys(this.shown ?? {}).filter(key => elements[key] && !elements[key].closest("[data-channels][hidden]"))
      .map(key => [key, readSetting(elements[key])]))
  }

  #default(note, edited, defaults) {
    const key = note.dataset.setting
    const differs = Boolean(defaults) && key in defaults && key in edited && defaults[key] !== edited[key]
    note.hidden = !differs
    note.textContent = differs ? say("words.default", { value: shownIn(this.formTarget, key, defaults[key]) }) : ""
  }
}
