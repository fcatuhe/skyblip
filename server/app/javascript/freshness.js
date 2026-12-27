const DIGEST = "X-Assets-Digest"

export function installFreshness({
  window: win = globalThis.window,
  document: doc = globalThis.document,
  location: loc = globalThis.location,
  fetch: fetchFn = globalThis.fetch,
  navigator: nav = globalThis.navigator,
} = {}) {
  const loaded = doc?.querySelector?.('meta[name="assets-digest"]')?.content

  function stale(digest) {
    return Boolean(loaded && digest) && digest !== loaded
  }

  function mayReload() {
    return doc.dispatchEvent(new CustomEvent("skyblip:before-reload", { cancelable: true }))
  }

  function isPageVisit(event) {
    return event.target === doc.documentElement
  }

  function isFrame(event) {
    return event.target?.localName === "turbo-frame"
  }

  function inForeground() {
    return doc.visibilityState === "visible" && doc.querySelector?.('meta[name="assets-refresh"]')?.content === "foreground"
  }

  const onFetchResponse = event => {
    const { fetchResponse } = event.detail
    if (!fetchResponse.isHTML || !stale(fetchResponse.header(DIGEST))) return
    if (isPageVisit(event) && mayReload()) {
      event.preventDefault()
      loc.assign(fetchResponse.location)
    } else if (isFrame(event) && mayReload()) {
      event.preventDefault()
      loc.reload()
    }
  }

  const onVisibilityChange = async () => {
    if (!inForeground() || !nav?.onLine) return
    const page = loc.href
    try {
      const response = await fetchFn(page, { method: "HEAD", cache: "no-store" })
      if (loc.href === page && inForeground() && stale(response.headers.get(DIGEST)) && mayReload()) loc.reload()
    } catch (error) {
      console.warn("The page could not ask whether its scripts are current:", error.message)
    }
  }

  win?.addEventListener?.("turbo:before-fetch-response", onFetchResponse)
  doc?.addEventListener?.("visibilitychange", onVisibilityChange)

  return () => {
    win?.removeEventListener?.("turbo:before-fetch-response", onFetchResponse)
    doc?.removeEventListener?.("visibilitychange", onVisibilityChange)
  }
}

if (typeof window !== "undefined" && typeof document !== "undefined") {
  installFreshness()
}
