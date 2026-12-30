require "application_system_test_case"

class JournalTest < ApplicationSystemTestCase
  test "an error from a script injected into the page or from another origin is left out, and the site's own is told" do
    visit "/"

    page.execute_script(<<~JS)
      dispatchEvent(new ErrorEvent("error", { message: "Can't find variable: __firefox__", filename: location.href, lineno: 1, colno: 12,
                                              error: new ReferenceError("Can't find variable: __firefox__") }))
      dispatchEvent(new ErrorEvent("error", { message: "Script error.", lineno: 0, colno: 0 }))
      const iab = new Error("Error invoking postMessage: Java object is gone")
      iab.stack = "Error: Error invoking postMessage: Java object is gone\\n    at sendDataToNative (iabjs://navigation_performance_logger_android:1:11722)"
      dispatchEvent(new ErrorEvent("error", { message: iab.message, filename: "iabjs://navigation_performance_logger_android", lineno: 1, colno: 11722, error: iab }))
      dispatchEvent(new ErrorEvent("error", { message: iab.message, lineno: 1, colno: 11722, error: iab }))
      const ext = new Error("extension failed")
      ext.stack = "Error: extension failed\\n    at run (chrome-extension://abcdef/content.js:4:9)"
      dispatchEvent(new PromiseRejectionEvent("unhandledrejection", { promise: Promise.resolve(), reason: ext }))
      const anonRejection = new TypeError("Failed to fetch")
      anonRejection.stack = "TypeError: Failed to fetch\\n    at j_ (<anonymous>:96:181106)\\n    at <anonymous>:96:182624"
      dispatchEvent(new PromiseRejectionEvent("unhandledrejection", { promise: Promise.resolve(), reason: anonRejection }))
      const anonError = new Error("injected error")
      anonError.stack = "Error: injected error\\n    at <anonymous>:1:12"
      dispatchEvent(new ErrorEvent("error", { message: anonError.message, filename: "<anonymous>", lineno: 1, colno: 12, error: anonError }))
      const firefoxInjected = new ReferenceError("MtPopUpList is not defined")
      firefoxInjected.stack = `intervalId<@${location.origin}/briefing/setup line 19 > injectedScript:1:49`
      dispatchEvent(new ErrorEvent("error", { message: firefoxInjected.message, filename: `${location.origin}/briefing/setup`, lineno: 1, colno: 49, error: firefoxInjected }))
      dispatchEvent(new PromiseRejectionEvent("unhandledrejection", { promise: Promise.resolve(), reason: firefoxInjected }))
      const firefoxMixed = new ReferenceError("mixed firefox site error")
      firefoxMixed.stack = `intervalId<@${location.origin}/briefing/setup line 19 > injectedScript:1:49\\nload@${location.origin}/assets/application.js:8:3`
      dispatchEvent(new ErrorEvent("error", { message: firefoxMixed.message, filename: `${location.origin}/assets/application.js`, lineno: 8, colno: 3, error: firefoxMixed }))
      const mixed = new TypeError("mixed site error")
      mixed.stack = `TypeError: mixed site error\\n    at <anonymous>:1:5\\n    at load (${location.origin}/assets/application.js:8:3)`
      dispatchEvent(new PromiseRejectionEvent("unhandledrejection", { promise: Promise.resolve(), reason: mixed }))
      const restricted = new Error('Permission denied to access property "nodeType"')
      restricted.stack = "elementFromNode@/assets/stimulus.min-4b1e420e.js:4:7250\\nprocessAddedNodes@/assets/stimulus.min-4b1e420e.js:4:6936"
      dispatchEvent(new ErrorEvent("error", { message: `Error: ${restricted.message}`, filename: `${location.origin}/assets/stimulus.min-4b1e420e.js`, lineno: 4, colno: 7250, error: restricted }))
      dispatchEvent(new ErrorEvent("error", { message: "the gauge broke", filename: `${location.origin}/assets/application.js`, lineno: 3, colno: 7,
                                              error: new TypeError("the gauge broke") }))
    JS

    assert_equal "mixed firefox site error", journaled("browser.failed").payload["message"]
    assert_equal true, page.evaluate_async_script(JOURNAL_FLUSHED)
    assert_equal [ "mixed firefox site error", "mixed site error", "the gauge broke" ], Event.where(name: "browser.failed").order(:id).map { it.payload["message"] }
  end

  test "a Turbo request the network dropped is left out, and the site's own rejection is told" do
    visit "/"

    dropped = page.evaluate_async_script(<<~JS)
      const done = arguments[arguments.length - 1]
      const fetch = window.fetch
      window.fetch = () => {
        window.fetch = fetch
        return Promise.reject(new TypeError("Failed to fetch"))
      }
      document.addEventListener("turbo:fetch-request-error", ({ detail }) => done(detail.error.message), { once: true })
      const frame = document.createElement("turbo-frame")
      frame.id = "dropped"
      frame.src = "/fr"
      document.body.append(frame)
    JS
    page.execute_script(<<~JS)
      const own = new TypeError("the gauge broke")
      own.stack = `TypeError: the gauge broke\\n    at read (${location.origin}/assets/application.js:3:7)`
      dispatchEvent(new PromiseRejectionEvent("unhandledrejection", { promise: Promise.resolve(), reason: own }))
    JS

    assert_equal "Failed to fetch", dropped

    assert_equal "the gauge broke", journaled("browser.failed").payload["message"]
    assert_equal true, page.evaluate_async_script(JOURNAL_FLUSHED)
    assert_equal [ "the gauge broke" ], Event.where(name: "browser.failed").map { it.payload["message"] }
  end

  test "an eager Turbo frame whose fetch fails before the journal controller connects is left out" do
    page.driver.browser.page.evaluate_on_new_document(<<~JS)
      window.__earlyTurboError = null
      window.__earlyHadJournal = null
      document.addEventListener("turbo:fetch-request-error", ({ detail }) => {
        window.__earlyTurboError = detail.error
        window.__earlyHadJournal = Boolean(window.Stimulus?.getControllerForElementAndIdentifier(document.body, "journal"))
      })
      const originalFetch = window.fetch.bind(window)
      window.fetch = (input, init) => {
        const url = typeof input === "string" ? input : input?.url
        if (url?.includes("/briefing/simulator_build")) {
          const failure = new TypeError("Failed to fetch")
          failure.stack = `TypeError: Failed to fetch\\n    at W (${location.origin}/assets/turbo.min.js:5:7238)\\n    at z.perform (${location.origin}/assets/turbo.min.js:5:9017)`
          return Promise.reject(failure)
        }
        return originalFetch(input, init)
      }
    JS

    visit "/try"

    assert_equal false, page.evaluate_script("window.__earlyHadJournal")
    assert_equal "Failed to fetch", page.evaluate_script("window.__earlyTurboError?.message")

    page.execute_script(<<~JS)
      dispatchEvent(new PromiseRejectionEvent("unhandledrejection", { promise: Promise.resolve(), reason: window.__earlyTurboError }))
      const own = new TypeError("the gauge broke")
      own.stack = `TypeError: the gauge broke\\n    at read (${location.origin}/assets/application.js:3:7)`
      dispatchEvent(new PromiseRejectionEvent("unhandledrejection", { promise: Promise.resolve(), reason: own }))
    JS

    assert_equal "the gauge broke", journaled("browser.failed").payload["message"]
    assert_equal true, page.evaluate_async_script(JOURNAL_FLUSHED)
    assert_equal [ "the gauge broke" ], Event.where(name: "browser.failed").map { it.payload["message"] }
  end

  test "a Turbo response aborted or dropped while reading its HTML body is left out, and the site's own rejection is told" do
    visit "/"

    seen = page.evaluate_async_script(<<~JS)
      const done = arguments[arguments.length - 1]
      const originalFetch = window.fetch
      const rejections = []
      const record = ({ reason }) => {
        if (reason?.name === "AbortError" || reason?.message === "Failed to fetch") rejections.push(`${reason.name}:${reason.message}`)
        if (rejections.length === 2) {
          removeEventListener("unhandledrejection", record)
          done(rejections)
        }
      }
      addEventListener("unhandledrejection", record)

      const htmlResponse = (url, body) => {
        const response = new Response(body, { status: 200, headers: { "Content-Type": "text/html" } })
        Object.defineProperty(response, "url", { value: new URL(url, location.href).href })
        return response
      }

      window.fetch = (url, options) => {
        if (String(url).endsWith("/fr")) {
          const response = htmlResponse(url, "")
          response.clone = () => ({
            text: () => new Promise((_, reject) => options.signal.addEventListener("abort", () => reject(options.signal.reason), { once: true }))
          })
          return Promise.resolve(response)
        }
        if (String(url).endsWith("/de")) {
          window.fetch = originalFetch
          const body = new ReadableStream({
            start(controller) {
              setTimeout(() => controller.error(new TypeError("Failed to fetch")), 10)
            }
          })
          return Promise.resolve(htmlResponse(url, body))
        }
        return originalFetch(url, options)
      }
      const frame1 = document.createElement("turbo-frame")
      frame1.id = "cancelled"
      frame1.src = "/fr"
      document.addEventListener("turbo:before-fetch-response", () => {
        setTimeout(() => {
          frame1.remove()
          const frame2 = document.createElement("turbo-frame")
          frame2.id = "mid-body-drop"
          frame2.src = "/de"
          document.body.append(frame2)
        }, 10)
      }, { once: true })
      document.body.append(frame1)
    JS
    page.execute_script(<<~JS)
      const own = new TypeError("the gauge broke")
      own.stack = `TypeError: the gauge broke\\n    at read (${location.origin}/assets/application.js:3:7)`
      dispatchEvent(new PromiseRejectionEvent("unhandledrejection", { promise: Promise.resolve(), reason: own }))
    JS

    assert_equal [ "AbortError:signal is aborted without reason", "TypeError:Failed to fetch" ], seen

    assert_equal "the gauge broke", journaled("browser.failed").payload["message"]
    assert_equal true, page.evaluate_async_script(JOURNAL_FLUSHED)
    assert_equal [ "the gauge broke" ], Event.where(name: "browser.failed").map { it.payload["message"] }
  end

  test "a frameless network rejection while leaving the page is left out, while framed or post-pageshow rejections are told" do
    visit "/"

    page.execute_script(<<~JS)
      dispatchEvent(new PageTransitionEvent("pagehide"))
      const cutOff = new TypeError("Failed to fetch")
      cutOff.stack = "TypeError: Failed to fetch"
      dispatchEvent(new PromiseRejectionEvent("unhandledrejection", { promise: Promise.resolve(), reason: cutOff }))
      const bugOnLeave = new TypeError("leave bug")
      bugOnLeave.stack = `TypeError: leave bug\\n    at leave (${location.origin}/assets/application.js:9:2)`
      dispatchEvent(new PromiseRejectionEvent("unhandledrejection", { promise: Promise.resolve(), reason: bugOnLeave }))
      dispatchEvent(new PageTransitionEvent("pageshow"))
      const own = new TypeError("the gauge broke")
      own.stack = "TypeError: the gauge broke"
      dispatchEvent(new PromiseRejectionEvent("unhandledrejection", { promise: Promise.resolve(), reason: own }))
    JS

    assert_equal "leave bug", journaled("browser.failed").payload["message"]
    assert_equal true, page.evaluate_async_script(JOURNAL_FLUSHED)
    assert_equal [ "leave bug", "the gauge broke" ], Event.where(name: "browser.failed").order(:id).map { it.payload["message"] }
  end
end
