pin "application"
pin "freshness"
pin "@hotwired/turbo-rails", to: "turbo.min.js"
pin "@hotwired/stimulus", to: "stimulus.min.js"
pin "@hotwired/stimulus-loading", to: "stimulus-loading.js"
pin_all_from "app/javascript/controllers", under: "controllers"
# Briefing pages import the whole skyblip graph eight modules deep, so they preload it at once. Content pages skip it.
pin_all_from "app/javascript/skyblip", under: "#skyblip", to: "skyblip", preload: "briefing"

pin "ahoy-module", preload: false
pin "ahoy", to: "ahoy.js", preload: false
