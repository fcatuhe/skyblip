import { Controller } from "@hotwired/stimulus"

const STAGE_WIDTH = 1920
const STAGE_HEIGHT = 1080
const SWIPE_THRESHOLD = 48

export default class extends Controller {
  static targets = [ "stage", "overlay", "counter", "prevButton", "nextButton", "fullscreenButton", "localeLink" ]

  connect() {
    this.slides = this.#collectSlides()
    this.index = this.#indexFromHash()
    this.touchStartX = null
    this.touchStartY = null
    this.fit()
    this.#render({ updateHash: false })
    this.syncFullscreen()
  }

  fit() {
    if (!this.hasStageTarget) return

    const scale = Math.min(window.innerWidth / STAGE_WIDTH, window.innerHeight / STAGE_HEIGHT)
    this.stageTarget.style.transform = `scale(${scale})`
  }

  prev(event) {
    event?.stopPropagation()
    this.#go(this.index - 1)
  }

  next(event) {
    event?.stopPropagation()
    this.#go(this.index + 1)
  }

  toggleFullscreen(event) {
    event?.stopPropagation()
    if (document.fullscreenElement) {
      document.exitFullscreen?.().catch(() => {})
    } else {
      this.element.requestFullscreen?.().catch(() => {})
    }
  }

  syncFullscreen() {
    const active = Boolean(document.fullscreenElement)
    this.element.dataset.fullscreen = active ? "true" : "false"
    if (this.hasFullscreenButtonTarget) {
      const label = active ? "Exit fullscreen" : "Enter fullscreen"
      this.fullscreenButtonTarget.setAttribute("aria-label", label)
      this.fullscreenButtonTarget.setAttribute("title", `${label} (F)`)
    }
    this.fit()
  }

  syncHash() {
    const target = this.#indexFromHash()
    if (target !== this.index) {
      this.index = target
      this.#render({ updateHash: false })
    }
  }

  handleKeydown(event) {
    if (event.metaKey || event.ctrlKey || event.altKey) return
    const target = event.target
    if (target && (target.isContentEditable || /^(INPUT|TEXTAREA|SELECT)$/.test(target.tagName))) return

    if (event.key === "ArrowRight" || event.key === "ArrowDown" || event.key === "PageDown" || event.key === " ") {
      event.preventDefault()
      this.#go(this.index + 1)
    } else if (event.key === "ArrowLeft" || event.key === "ArrowUp" || event.key === "PageUp" || event.key === "Backspace") {
      event.preventDefault()
      this.#go(this.index - 1)
    } else if (event.key === "Home") {
      event.preventDefault()
      this.#go(0)
    } else if (event.key === "End") {
      event.preventDefault()
      this.#go(this.slides.length - 1)
    } else if (event.key === "f" || event.key === "F") {
      event.preventDefault()
      this.toggleFullscreen()
    }
  }

  handleStageClick(event) {
    if (event.button !== 0) return
    if (event.target.closest(".deck-overlay, a, button, input, textarea, select, summary, [data-no-nav]")) return
    if (window.getSelection()?.toString().length > 0) return

    if (event.clientX < window.innerWidth * 0.25) {
      this.#go(this.index - 1)
    } else {
      this.#go(this.index + 1)
    }
  }

  handleTouchStart(event) {
    if (event.touches.length !== 1) return
    this.touchStartX = event.touches[0].clientX
    this.touchStartY = event.touches[0].clientY
  }

  handleTouchEnd(event) {
    if (this.touchStartX === null || event.changedTouches.length !== 1) return
    const dx = event.changedTouches[0].clientX - this.touchStartX
    const dy = event.changedTouches[0].clientY - this.touchStartY
    this.touchStartX = null
    this.touchStartY = null

    if (Math.abs(dx) < SWIPE_THRESHOLD || Math.abs(dx) < Math.abs(dy)) return
    if (dx < 0) {
      this.#go(this.index + 1)
    } else {
      this.#go(this.index - 1)
    }
  }

  #collectSlides() {
    if (!this.hasStageTarget) return []
    return Array.from(this.stageTarget.children).filter(
      el => el.tagName === "SECTION" || el.classList.contains("slide")
    )
  }

  #indexFromHash() {
    const match = window.location.hash.match(/^#(\d+)$/)
    if (!match || this.slides.length === 0) return 0
    return this.#clamp(parseInt(match[1], 10) - 1)
  }

  #clamp(value) {
    if (this.slides.length === 0) return 0
    return Math.max(0, Math.min(this.slides.length - 1, value))
  }

  #go(nextIndex) {
    const clamped = this.#clamp(nextIndex)
    if (clamped === this.index) return
    this.index = clamped
    this.#render({ updateHash: true })
  }

  #render({ updateHash }) {
    const total = this.slides.length
    this.slides.forEach((slide, i) => {
      if (i === this.index) {
        slide.setAttribute("data-active", "")
      } else {
        slide.removeAttribute("data-active")
      }
    })

    if (this.hasCounterTarget) {
      this.counterTarget.textContent = total > 0 ? `${this.index + 1} / ${total}` : "0 / 0"
    }
    if (this.hasPrevButtonTarget) {
      this.prevButtonTarget.disabled = this.index <= 0
    }
    if (this.hasNextButtonTarget) {
      this.nextButtonTarget.disabled = total === 0 || this.index >= total - 1
    }

    if (total > 0) {
      const hash = `#${this.index + 1}`
      this.localeLinkTargets.forEach(link => {
        const base = link.getAttribute("href").split("#")[0]
        link.setAttribute("href", this.index > 0 ? `${base}${hash}` : base)
      })
    }

    if (updateHash && total > 0) {
      try {
        window.history.replaceState(null, "", `#${this.index + 1}`)
      } catch {
      }
    }
  }
}
