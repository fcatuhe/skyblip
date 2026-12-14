import { say } from "controllers/briefing/words"

export const SCREEN_WAYS = ["stock", "held", "split", "vcom", "lilygo", "reink", "reink5"]
export const UNCOUNTED_DRIVES = 5
export const SCREEN_TEST_RECORDS_MAX = 500
const ASKED = ["first", "trend", "numbers", "white"]
const REFERENCE = "reference"

export function wayOnGlass(way, drives = UNCOUNTED_DRIVES) {
  return `${SCREEN_WAYS.indexOf(way) + 1}/${drives} ${way.toUpperCase()}`
}

export function furthest(reached, step) {
  return SCREEN_WAYS.indexOf(step) > SCREEN_WAYS.indexOf(reached) ? step : reached
}

export function waysShown(step, ended, reached) {
  const last = ended ? reached : step
  return SCREEN_WAYS.slice(0, SCREEN_WAYS.indexOf(last) + 1)
}

export function nextAction({ asking, ended, sent, step, starting, other, reached, answers, reference = false, drives = UNCOUNTED_DRIVES }) {
  if (asking) return { key: asking }
  if (ended && sent) return { key: "sent" }
  if (ended) return { ...endedAction(reached, answeredAll(answers, waysShown(step, ended, reached), reference), drives), drives }
  if (step === "electrical" || (!step && starting)) return { key: "wait" }
  if (other) return { key: "other" }
  if (!SCREEN_WAYS.includes(step)) return { key: "start" }
  if (!answeredWay(answers, step, reference)) return { key: "watch", way: step, drives }
  const following = SCREEN_WAYS.slice(0, drives)[SCREEN_WAYS.indexOf(step) + 1]
  return following ? { key: "press", way: step, following, drives } : { key: "press_end", way: step, drives }
}

function endedAction(reached, answered, drives) {
  if (!reached) return { key: "stopped_before" }
  if (reached !== SCREEN_WAYS[drives - 1]) return { key: answered ? "stopped_send" : "stopped_answer", way: reached }
  return { key: answered ? "send" : "answer" }
}

export function screenRunOf(lines) {
  const run = lines.findLast(line => line.type === "screen_test")
  const reached = SCREEN_WAYS.includes(run?.step) ? run.step : null
  const finished = run?.outcome === "finished" && reached
  return { reached, drives: finished ? SCREEN_WAYS.indexOf(reached) + 1 : SCREEN_WAYS.length }
}

export function sayAction({ key, way, following, drives }) {
  const values = { way: way && wayOnGlass(way, drives), following: following && wayOnGlass(following, drives) }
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

export function answeredAll(answers, ways, reference = false) {
  return ways.every(way => answeredWay(answers, way, reference))
}

function answeredWay({ scores, observations }, way, reference) {
  const asked = reference ? [...ASKED, REFERENCE] : ASKED
  return Boolean(scores[way]) && asked.every(question => observations[way]?.[question])
}
