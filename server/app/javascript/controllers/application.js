import { Application } from "@hotwired/stimulus"

const application = Application.start()

application.debug = false
window.Stimulus   = application

application.handleError = (error, message, detail) => {
  console.error(message, error, detail)
  dispatchEvent(new CustomEvent("stimulus:failed", { detail: { error, identifier: detail?.identifier } }))
}

export { application }
