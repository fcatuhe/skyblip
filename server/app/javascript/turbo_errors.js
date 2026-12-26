const handledByTurbo = new WeakSet()

document.addEventListener("turbo:before-fetch-request", ({ detail }) => {
  const signal = detail.fetchOptions?.signal
  signal?.addEventListener("abort", () => ignoreTurbo(signal.reason), { once: true })
}, { capture: true })

document.addEventListener("turbo:before-fetch-response", ({ detail: { fetchResponse } }) => {
  if (!fetchResponse.isHTML) return
  const read = Object.getOwnPropertyDescriptor(Object.getPrototypeOf(fetchResponse), "responseHTML")?.get
  if (!read) return
  Object.defineProperty(fetchResponse, "responseHTML", {
    configurable: true,
    get() {
      return read.call(this).catch(error => {
        if (error?.name === "AbortError" || error instanceof TypeError) ignoreTurbo(error)
        throw error
      })
    },
  })
}, { capture: true })

document.addEventListener("turbo:fetch-request-error", ({ detail }) => ignoreTurbo(detail.error), { capture: true })

export function isTurboError(error) {
  return Boolean(error) && typeof error === "object" && handledByTurbo.has(error)
}

function ignoreTurbo(error) {
  if (error && typeof error === "object") handledByTurbo.add(error)
}
