import { bluetoothReadiness, hasUsbLink } from "#skyblip/fleet"
import { browserSupport } from "#skyblip/readiness"

const OTHER_TAB_NOTICES = ["other_tab_busy", "other_tab_usb"]

export function unreachableNotice(unit, useUsb) {
  return unit.state?.notice ?? { key: useUsb ? "usb_unreachable" : "unreachable" }
}

export async function connectDevice(attempt, { via, bleFailed = false, mismatch, checkClaimed = true, quietUnlinked = false } = {}) {
  const useUsb = via === "usb" || (!bluetoothReadiness().ready && hasUsbLink())
  try {
    const unit = await attempt(useUsb)
    if (!unit) {
      const key = useUsb ? "not_listed_usb" : (browserSupport() === "phone" ? "not_listed_phone" : "not_listed")
      return { unit: null, useUsb, failure: { key }, bleFailed: !useUsb || bleFailed }
    }
    const wrong = mismatch?.(unit, useUsb)
    if (wrong !== undefined) return { unit, useUsb, failure: wrong, bleFailed }
    if (!unit.linked || (checkClaimed && unit.state?.notice?.key === "claimed")) {
      const viaUsb = unit.linked && unit.transport ? unit.transport === "usb" : useUsb
      const notice = unreachableNotice(unit, viaUsb)
      const failedOverBle = !viaUsb && !OTHER_TAB_NOTICES.includes(notice.key)
      return { unit, useUsb, failure: quietUnlinked ? null : notice, bleFailed: failedOverBle || bleFailed }
    }
    return { unit, useUsb, failure: null, bleFailed: false }
  } catch (error) {
    return { unit: null, useUsb, failure: { key: "failed", detail: error.message }, bleFailed: !useUsb || bleFailed }
  }
}
