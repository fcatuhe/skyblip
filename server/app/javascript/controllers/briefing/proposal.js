import { offers } from "controllers/briefing/fields"

const CHECKBOX_VALUES = ["true", "false"]

export function proposes(container) {
  return proposedNames(container).length > 0
}

export function propose(container) {
  const proposed = {}
  for (const [name, value] of new URLSearchParams(location.search)) {
    const controls = controlsNamed(container, name).filter(control => !control.disabled)
    const [control] = controls
    if (control?.type === "radio") {
      const radio = controls.find(each => each.value === value)
      if (radio) {
        radio.checked = true
        proposed[name] = value
      }
    } else if (control?.type === "checkbox" && controls.length === 1 && CHECKBOX_VALUES.includes(value)) {
      control.checked = value === "true"
      proposed[name] = value
    } else if (control && controls.length === 1 && value !== "" && offers(control, value)) {
      control.value = value
      proposed[name] = value
    }
  }
  return proposed
}

export function settle(container) {
  const names = proposedNames(container)
  if (names.length === 0) return
  const url = new URL(location.href)
  for (const name of names) url.searchParams.delete(name)
  history.replaceState(history.state, "", url)
}

function proposedNames(container) {
  return [...new URLSearchParams(location.search).keys()].filter(name => controlsNamed(container, name).length > 0)
}

function controlsNamed(container, name) {
  return [...container.querySelectorAll(`[name="${CSS.escape(name)}"]`)]
}
