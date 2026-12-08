require "application_system_test_case"

class JournalTest < ApplicationSystemTestCase
  test "an error from a script injected into the page or from another origin is left out, and the site's own is told" do
    visit "/"

    page.execute_script(<<~JS)
      dispatchEvent(new ErrorEvent("error", { message: "Can't find variable: __firefox__", filename: location.href, lineno: 1, colno: 12,
                                              error: new ReferenceError("Can't find variable: __firefox__") }))
      dispatchEvent(new ErrorEvent("error", { message: "Script error.", lineno: 0, colno: 0 }))
      dispatchEvent(new ErrorEvent("error", { message: "the gauge broke", filename: `${location.origin}/assets/application.js`, lineno: 3, colno: 7,
                                              error: new TypeError("the gauge broke") }))
    JS

    assert_equal "the gauge broke", journaled("browser.failed").payload["message"]
    assert_equal true, page.evaluate_async_script(JOURNAL_FLUSHED)
    assert_equal [ "the gauge broke" ], Event.where(name: "browser.failed").map { it.payload["message"] }
  end

  # Turbo handles a request the network drops, by a full load or by nothing for a prefetch, then rethrows it unhandled.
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
      dispatchEvent(new PromiseRejectionEvent("unhandledrejection", { promise: Promise.resolve(), reason: new TypeError("the gauge broke") }))
    JS

    assert_equal "Failed to fetch", dropped

    assert_equal "the gauge broke", journaled("browser.failed").payload["message"]
    assert_equal true, page.evaluate_async_script(JOURNAL_FLUSHED)
    assert_equal [ "the gauge broke" ], Event.where(name: "browser.failed").map { it.payload["message"] }
  end
end
