import { tracksOf } from "#skyblip/channel"
import { compareVersions, parseVersion } from "#skyblip/image"

export function noteGroup(product) {
  return product === "skypost" ? "skypost" : "skyblip"
}

export function changesSince(sections, { track, running, offered, product }) {
  const from = parseVersion(running)
  const to = parseVersion(offered)
  if (!from || !to) return []
  const group = product ? noteGroup(product) : null
  return sections.filter(section => {
    const version = parseVersion(section.dataset.build || section.dataset.version)
    const fitsGroup = !group || !section.dataset.group || section.dataset.group === group
    return fitsGroup && tracksOf(track).includes(section.dataset.track) && version && compareVersions(version, from) > 0 && compareVersions(version, to) <= 0
  })
}
