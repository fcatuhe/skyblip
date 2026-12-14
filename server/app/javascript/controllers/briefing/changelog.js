import { tracksOf } from "#skyblip/channel"
import { compareVersions, parseVersion } from "#skyblip/image"

export function changesSince(sections, { track, running, offered }) {
  const from = parseVersion(running)
  const to = parseVersion(offered)
  if (!from || !to) return []
  return sections.filter(section => {
    const version = parseVersion(section.dataset.build || section.dataset.version)
    return tracksOf(track).includes(section.dataset.track) && version && compareVersions(version, from) > 0 && compareVersions(version, to) <= 0
  })
}
