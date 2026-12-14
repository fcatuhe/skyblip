export function alarmOn(state) {
  const sounds = state?.sounds !== false
  return { sounds, onBravo: !sounds && Boolean(state?.status?.bravo) }
}
