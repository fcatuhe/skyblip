import { say } from "controllers/briefing/words"

export const LINK_NOTICES = new Set(["link_lost", "usb_link_lost", "upload_lost", "usb_upload_lost", "unreachable", "usb_unreachable", "usb_unreachable_linux", "other_tab_busy", "other_tab_usb", "not_listed", "not_listed_usb", "not_listed_phone", "wrong_device", "not_back", "timeout", "claimed", "small_mtu", "small_mtu_usb", "no_bluetooth", "not_skyblip", "failed", "no_params"])
export const REFUSALS = new Set(["cancelled", "refused_on_device"])

export const PROMPTS = { set: "SETTINGS", capture: "CAPTURE", pair: "PAIR BRAVO" }

const SCOPES = { set: "set_notices", capture: "capture_notices", fetch: "capture_notices", pair: "pair_notices", browsers: "browsers_notices" }

export function inSection(notice, task, state) {
  return notice?.during === task && !refusedHere(notice, state) && !heldForLanding(notice, state) && !inNotes(notice)
}

export function inNotes(notice) {
  return Boolean(notice) && LINK_NOTICES.has(notice.key) && !(notice.during && say(`${SCOPES[notice.during]}.${notice.key}`))
}

export function refusedHere(notice, state) {
  return Boolean(state?.refusedOnDevice) && REFUSALS.has(notice?.key)
}

export function heldForLanding(notice, state) {
  return notice?.key === "in_flight" && state?.status?.flight === "airborne"
}

export function prompting(state) {
  return ["asking", "confirming"].includes(state?.phase) && Boolean(PROMPTS[state.task])
}
