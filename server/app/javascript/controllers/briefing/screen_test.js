import { say } from "controllers/briefing/words"

export const SCREEN_WAYS = ["stock", "held", "split", "vcom", "lilygo"]
const SCORES = ["black", "grey", "gone"]

export function wayOnGlass(way) {
  return `${SCREEN_WAYS.indexOf(way) + 1}/${SCREEN_WAYS.length} ${way.toUpperCase()}`
}

export function waysShown(step) {
  return step === null ? SCREEN_WAYS : SCREEN_WAYS.slice(0, SCREEN_WAYS.indexOf(step) + 1)
}

export function screenStateText(step) {
  if (step === null) return say("capture.screen_done")
  if (step === "electrical") return say("capture.screen_electrical")
  return say("capture.screen_on_glass", { way: wayOnGlass(step) })
}

export function scoredAll(scores) {
  return SCREEN_WAYS.every(way => scores[way])
}

export function wayScores(way, scored, onGlass) {
  const fieldset = Object.assign(document.createElement("fieldset"), { className: "unit-screen-way" })
  fieldset.classList.toggle("is-current", onGlass)
  const legend = Object.assign(document.createElement("legend"), { textContent: wayOnGlass(way) })
  fieldset.append(legend, ...SCORES.map(score => {
    const input = Object.assign(document.createElement("input"), { type: "radio", name: `screen-${way}`, value: score, checked: scored === score })
    input.dataset.action = "diagnostics#scoreScreen"
    input.dataset.diagnosticsWayParam = way
    const label = document.createElement("label")
    label.append(input, " ", say(`capture.screen_scores.${score}`))
    return label
  }))
  return fieldset
}
