import { say } from "controllers/briefing/words"

export const SCREEN_WAYS = ["stock", "held", "split", "vcom", "lilygo"]
const ASKED = ["first", "greyed", "numbers"]

export function wayOnGlass(way) {
  return `${SCREEN_WAYS.indexOf(way) + 1}/${SCREEN_WAYS.length} ${way.toUpperCase()}`
}

export function waysShown(step, done) {
  if (done) return SCREEN_WAYS
  if (!SCREEN_WAYS.includes(step)) return []
  return SCREEN_WAYS.slice(0, SCREEN_WAYS.indexOf(step) + 1)
}

export function screenStateText(step, done) {
  if (step === "electrical") return say("screen_test.electrical")
  if (SCREEN_WAYS.includes(step)) return say("screen_test.on_glass", { way: wayOnGlass(step) })
  return done ? say("screen_test.done") : ""
}

export function answersIn(form) {
  const data = new FormData(form)
  const scores = {}
  const observations = {}
  for (const way of SCREEN_WAYS) {
    const score = data.get(`scores[${way}]`)
    if (score) scores[way] = score
    const seen = Object.fromEntries([...ASKED, "note"].map(question => [question, data.get(`observations[${way}][${question}]`)]).filter(([, answer]) => answer))
    if (Object.keys(seen).length > 0) observations[way] = seen
  }
  return { scores, observations }
}

export function answeredAll({ scores, observations }) {
  return SCREEN_WAYS.every(way => scores[way] && ASKED.every(question => observations[way]?.[question]))
}
