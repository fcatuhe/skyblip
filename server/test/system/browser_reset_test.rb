require "application_system_test_case"

class BrowserResetTest < ApplicationSystemTestCase
  test "resetting the browser destroys the previous page before clearing storage, leaving no localStorage or Web Locks behind" do
    5.times do |attempt|
      visit "/briefing"
      page.execute_script(<<~JS)
        localStorage.setItem("skyblip.reset.probe", "attempt-#{attempt}")
        setInterval(() => localStorage.setItem("skyblip.reset.probe", "timer-#{attempt}"), 1)
        navigator.locks.request("skyblip.reset.lock", () => new Promise(() => {}))
      JS

      page.reset!
      page.driver.browser.page.evaluate_on_new_document(PAGE_PRELUDE)
      visit "/briefing"

      assert_nil page.evaluate_script("localStorage.getItem('skyblip.reset.probe')")
      held_locks = page.evaluate_async_script(<<~JS)
        const done = arguments[arguments.length - 1]
        navigator.locks.query().then(({ held }) => done(held.map(lock => lock.name)))
      JS
      assert_not_includes held_locks, "skyblip.reset.lock"
    end
  end
end
