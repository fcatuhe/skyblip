import { say } from "controllers/briefing/words"

const PLAYLISTS = {
  5: ["stock", "held", "split", "vcom", "lilygo"],
  6: ["stock", "held", "split", "lilygo", "lilygo_fast", "rested"],
  7: ["stock", "held", "split", "vcom", "lilygo", "reink", "reink5"],
}
export const SCREEN_WAYS = ["stock", "held", "split", "vcom", "lilygo", "reink", "reink5", "lilygo_fast", "rested"]
export const DEFAULT_DRIVES = 6
export const UNCOUNTED_DRIVES = 5
export const SCREEN_TEST_RECORDS_MAX = 500
const ASKED = ["first", "trend", "numbers", "white"]
const QUESTIONS = ["first", "trend", "score", "numbers", "white"]
const REFERENCE = "reference"
const GLASS_LABELS = { lilygo_fast: "LILYGO F", rested: "RESTED" }
const NEW_ONLY = new Set(["lilygo_fast", "rested"])
const LEGACY_ONLY = new Set(["vcom", "reink", "reink5"])

export function playlistFor(drives = UNCOUNTED_DRIVES) {
  return PLAYLISTS[drives ?? UNCOUNTED_DRIVES] ?? PLAYLISTS[DEFAULT_DRIVES]
}

export function wayOnGlass(way, drives = UNCOUNTED_DRIVES) {
  const list = playlistFor(drives)
  const index = list.indexOf(way)
  const label = GLASS_LABELS[way] ?? way.toUpperCase()
  return index >= 0 ? `${index + 1}/${list.length} ${label}` : label
}

export function furthest(reached, step, drives = UNCOUNTED_DRIVES) {
  const list = playlistFor(drives)
  return list.indexOf(step) > list.indexOf(reached) ? step : reached
}

export function waysShown(step, ended, reached, drives = UNCOUNTED_DRIVES) {
  const list = playlistFor(drives)
  const last = ended ? reached : step
  return list.slice(0, list.indexOf(last) + 1)
}

export function nextAction({ asking, ended, sent, step, starting, other, reached, answers, reference = false, drives = UNCOUNTED_DRIVES }) {
  if (asking) return { key: asking }
  if (ended && sent) return { key: "sent" }
  const list = playlistFor(drives)
  if (ended) {
    const missing = missingQuestions(answers, waysShown(step, ended, reached, drives), reference).length
    return { ...endedAction(reached, missing, list), drives, missing }
  }
  if (step === "electrical" || (!step && starting)) return { key: "wait" }
  if (other) return { key: "other" }
  if (!list.includes(step)) return { key: "start" }
  if (!answeredWay(answers, step, reference)) return { key: "watch", way: step, drives }
  const following = list[list.indexOf(step) + 1]
  return following ? { key: "press", way: step, following, drives } : { key: "press_end", way: step, drives }
}

function endedAction(reached, missing, list) {
  if (!reached) return { key: "stopped_before" }
  if (reached !== list.at(-1)) return { key: missing === 0 ? "stopped_send" : "stopped_answer", way: reached }
  return { key: missing === 0 ? "send" : "answer" }
}

export function screenRunOf(lines) {
  const run = lines.findLast(line => line.type === "screen_test")
  const variants = lines.filter(line => line.type === "panel_variant").map(line => line.variant)
  const reached = SCREEN_WAYS.includes(run?.step) ? run.step : null
  return { reached, drives: drivesOf(run, variants) }
}

function drivesOf(run, variants) {
  if (NEW_ONLY.has(run?.step) || variants.some(way => NEW_ONLY.has(way))) return 6
  if (run?.outcome === "finished" && run?.variants === 6) return 6
  if (run?.outcome === "finished" && run?.step === "lilygo" && !(variants.includes("lilygo") && !variants.includes("vcom"))) return 5
  if (LEGACY_ONLY.has(run?.step) || variants.some(way => LEGACY_ONLY.has(way))) return 7
  if (run?.outcome === "finished" && run?.variants === 7) return 7
  return DEFAULT_DRIVES
}

export function sayAction({ key, way, following, drives, missing }) {
  const values = { way: way && wayOnGlass(way, drives), following: following && wayOnGlass(following, drives) }
  if (missing > 0 && (key === "answer" || key === "stopped_answer")) {
    return say(`screen_test.next.${key}.${missing === 1 ? "one" : "other"}`, { ...values, count: missing }) ?? ""
  }
  return say(`screen_test.next.${key}`, values) ?? ""
}

export function sayUnderWay({ key, following, drives }) {
  if (key === "watch") return say("screen_test.under_way.watch")
  if (key === "press") return say("screen_test.next.press", { following: wayOnGlass(following, drives) })
  if (key === "press_end") return say("screen_test.next.press_end")
  return ""
}

export function answersIn(form, ways = SCREEN_WAYS) {
  const data = new FormData(form)
  const scores = {}
  const observations = {}
  for (const way of ways) {
    const score = data.get(`scores[${way}]`)
    if (score) scores[way] = score
    const seen = Object.fromEntries([...ASKED, REFERENCE, "note"].map(question => [question, data.get(`observations[${way}][${question}]`)]).filter(([, answer]) => answer))
    if (Object.keys(seen).length > 0) observations[way] = seen
  }
  return { scores, observations }
}

export function fillAnswers(form, { scores = {}, observations = {} }) {
  const fields = [
    ...Object.entries(scores).map(([way, score]) => [`scores[${way}]`, score]),
    ...Object.entries(observations).flatMap(([way, seen]) => Object.entries(seen).map(([question, answer]) => [`observations[${way}][${question}]`, answer])),
  ]
  for (const [name, answer] of fields) {
    const field = form.elements.namedItem(name)
    if (field) field.value = answer
  }
}

export function missingQuestions({ scores = {}, observations = {} }, ways, reference = false) {
  const questions = reference ? [...QUESTIONS, REFERENCE] : QUESTIONS
  const missing = []
  for (const way of ways) {
    for (const question of questions) {
      const answered = question === "score" ? Boolean(scores[way]) : Boolean(observations[way]?.[question])
      if (!answered) missing.push({ way, question })
    }
  }
  return missing
}

export function answeredAll(answers, ways, reference = false) {
  return missingQuestions(answers, ways, reference).length === 0
}

function answeredWay(answers, way, reference) {
  return missingQuestions(answers, [way], reference).length === 0
}
