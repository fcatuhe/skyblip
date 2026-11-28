const HOUR_S = 3600

export function span(seconds) {
  return seconds >= 2 * HOUR_S ? `${Math.round(seconds / HOUR_S)} h` : `${Math.round(seconds / 60)} min`
}
