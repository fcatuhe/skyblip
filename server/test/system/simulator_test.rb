require "application_system_test_case"

class SimulatorTest < ApplicationSystemTestCase
  test "the public simulator relays extra traffic through Bravo only when paired" do
    assert Release.local_simulator, "Run make -C firmware browser first"

    visit "/try"
    using_wait_time(8) { assert_unchecked_field "With Bravo (skyBlip Tango)" }
    assert_equal [ "go", "unpaired", 0, 1 ], first_arrivals(1)

    check "With Bravo (skyBlip Tango)"
    assert_checked_field "With Bravo (skyBlip Tango)"
    assert_equal [ "paired", "live", 1, 2 ], first_arrivals(2)
    assert_text "Screen: Radar"

    uncheck "With Bravo (skyBlip Tango)"
    assert_unchecked_field "With Bravo (skyBlip Tango)"
    assert_equal [ "go", "unpaired", 0, 1 ], first_arrivals(1)
  end

  test "a browser with no WebAssembly keeps the device at rest, with no error" do
    assert Release.local_simulator, "Run make -C firmware browser first"
    page.driver.browser.page.evaluate_on_new_document "delete window.WebAssembly"

    visit "/try"
    page.document.synchronize(8) do
      raise Capybara::ExpectationNotMet, "the simulator has not connected" unless page.evaluate_script(<<~JS)
        Boolean(document.querySelector(".simulator") && Stimulus.getControllerForElementAndIdentifier(document.querySelector(".simulator"), "simulator"))
      JS
    end
    started = page.evaluate_async_script(<<~JS)
      const done = arguments[arguments.length - 1]
      Stimulus.getControllerForElementAndIdentifier(document.querySelector(".simulator"), "simulator").start()
        .then(() => done("started"), error => done(error.message))
    JS

    assert_equal "started", started
    assert_no_selector ".simulator--running"
    assert_selector ".simulator-placeholder"
  end

  test "a failed simulator module import keeps the device at rest, with no error" do
    assert Release.local_simulator, "Run make -C firmware browser first"
    Event.where(name: "browser.failed").delete_all
    page.driver.browser.page.evaluate_on_new_document "globalThis.__skyblipTestTimings = { bootDelayMs: 60000 }"

    visit "/try"
    wait_for_simulator_controller
    started = page.evaluate_async_script(<<~JS)
      const done = arguments[arguments.length - 1]
      const controller = Stimulus.getControllerForElementAndIdentifier(document.querySelector(".simulator"), "simulator")
      controller.srcValue = "/releases/local/missing-simulator.js"
      controller.start().then(() => done("started"), error => done(error?.message ?? String(error)))
    JS

    assert_equal "started", started
    assert_no_selector ".simulator--running"
    assert_selector ".simulator-placeholder"
    assert_equal true, page.evaluate_async_script(JOURNAL_FLUSHED)
    assert_empty Event.where(name: "browser.failed")
  end

  test "a failed simulator wasm fetch keeps the device at rest, with no error" do
    assert Release.local_simulator, "Run make -C firmware browser first"
    Event.where(name: "browser.failed").delete_all
    page.driver.browser.page.evaluate_on_new_document(<<~JS)
      globalThis.__skyblipTestTimings = { bootDelayMs: 60000 }
      const originalFetch = window.fetch.bind(window)
      window.fetch = (input, init) => {
        const url = typeof input === "string" ? input : input?.url
        if (String(url).includes(".wasm")) return Promise.reject(new TypeError("Failed to fetch"))
        return originalFetch(input, init)
      }
      const originalOpen = XMLHttpRequest.prototype.open
      const originalSend = XMLHttpRequest.prototype.send
      XMLHttpRequest.prototype.open = function(method, url, ...rest) {
        this.__blockedWasm = String(url).includes(".wasm")
        return originalOpen.call(this, method, url, ...rest)
      }
      XMLHttpRequest.prototype.send = function(...args) {
        if (this.__blockedWasm) throw new DOMException("Failed to fetch", "NetworkError")
        return originalSend.apply(this, args)
      }
    JS

    visit "/try"
    wait_for_simulator_controller
    started = page.evaluate_async_script(<<~JS)
      const done = arguments[arguments.length - 1]
      Stimulus.getControllerForElementAndIdentifier(document.querySelector(".simulator"), "simulator").start()
        .then(() => done("started"), error => done(error?.message ?? String(error)))
    JS

    assert_equal "started", started
    assert_no_selector ".simulator--running"
    assert_selector ".simulator-placeholder"
    assert_equal true, page.evaluate_async_script(JOURNAL_FLUSHED)
    assert_empty Event.where(name: "browser.failed")
  end

  test "the home simulator waits for the frame to scroll into view and can pair with Bravo" do
    assert Release.local_simulator, "Run make -C firmware browser first"

    page.current_window.resize_to(1000, 700)
    page.driver.browser.cookies.set(name: "locale", value: "fr", domain: page.server.host, path: "/")

    using_wait_time(8) do
      visit "/fr"
      frame = find("#simulator_build[loading=lazy]")
      assert_no_selector "#simulator_build .simulator", visible: :all, wait: 0
      assert_equal 0, page.evaluate_script("performance.getEntriesByName(document.querySelector('#simulator_build').src).length")

      scroll_to frame, align: :center
      assert_selector "#simulator_build[complete] .simulator--running"
      assert_unchecked_field "Avec Bravo (skyBlip Tango)"
      assert_equal [ "go", "unpaired", 0, 1 ], first_arrivals(1)

      check "Avec Bravo (skyBlip Tango)"
      assert_selector "#simulator_build .simulator--running"
      assert_equal [ "paired", "live", 1, 2 ], first_arrivals(2)
    end
  ensure
    page.current_window.resize_to(*ApplicationSystemTestCase::SCREEN_SIZE)
  end

  test "arrow keys fly the home simulator while the pointer is over it, and scroll the page otherwise" do
    assert Release.local_simulator, "Run make -C firmware browser first"

    using_wait_time(8) do
      visit "/"
      scroll_to find("#simulator_build[loading=lazy]"), align: :center
      device = find("#simulator_build[complete] .simulator--running .sb-case")
      scroll_to device, align: :center
      climb = find("#simulator_build [data-axis=climb]", visible: :all)
      initial_climb = climb.value

      point_away_from_simulator
      assert_arrow_down_scrolls
      assert_equal initial_climb, climb.value

      device.hover
      scroll = page.evaluate_script("window.scrollY")
      page.driver.browser.keyboard.type(:down)
      assert_operator climb.value.to_f, :>, initial_climb.to_f
      assert_equal scroll, page.evaluate_script("window.scrollY")

      point_away_from_simulator
      flown_climb = climb.value
      assert_arrow_down_scrolls
      assert_equal flown_climb, climb.value
    end
  end

  test "arrow keys fly the home simulator while its device has focus, wherever the pointer is" do
    assert Release.local_simulator, "Run make -C firmware browser first"

    using_wait_time(8) do
      visit "/"
      scroll_to find("#simulator_build[loading=lazy]"), align: :center
      device = find("#simulator_build[complete] .simulator--running .sb-case")
      scroll_to device, align: :center
      climb = find("#simulator_build [data-axis=climb]", visible: :all)
      initial_climb = climb.value

      device.send_keys(:down)
      assert_selector ".sb-case:focus-visible"
      assert_not_equal "none", page.evaluate_script("getComputedStyle(document.activeElement).outlineStyle")
      assert_operator climb.value.to_f, :>, initial_climb.to_f

      point_away_from_simulator
      flown_climb = climb.value
      page.driver.browser.keyboard.type(:down)
      assert_operator climb.value.to_f, :>, flown_climb.to_f
    end
  end

  test "arrow keys still fly after a press on the pad or the device button" do
    assert Release.local_simulator, "Run make -C firmware browser first"

    visit "/try"
    using_wait_time(8) { assert_selector ".simulator--running" }
    climb = find("[data-axis=climb]", visible: :all)

    find(".sb-pad").click
    point_away_from_simulator
    climb_before = climb.value.to_f
    page.driver.browser.keyboard.type(:down)
    assert_operator climb.value.to_f, :>, climb_before

    find(".sb-key--action").click
    point_away_from_simulator
    climb_before = climb.value.to_f
    page.driver.browser.keyboard.type(:down)
    assert_operator climb.value.to_f, :>, climb_before
  end

  test "a focused dial keeps its own arrow keys while the pointer is over the simulator" do
    assert Release.local_simulator, "Run make -C firmware browser first"

    visit "/try"
    using_wait_time(8) { assert_selector ".simulator--running" }
    speed = find("[data-axis=speed]", visible: :all)
    turn = find("[data-axis=turn]", visible: :all)
    initial_speed = speed.value
    initial_turn = turn.value

    find(".sb-case").hover
    page.execute_script("document.querySelector('[data-axis=speed]').focus()")
    page.driver.browser.keyboard.type(:right)

    assert_operator speed.value.to_f, :>, initial_speed.to_f
    assert_equal initial_turn, turn.value
  end

  test "the briefing device simulator fits inside a phone screen without horizontal overflow" do
    directory = Release.local_simulator
    assert directory, "Run make -C firmware browser first"

    with_memory_cache do
      VCR.use_cassette("github/simulator", allow_playback_repeats: true) do
        release = Release.simulator
        (Release::SIMULATOR_RUNTIME + [ Release::SIMULATOR_SCENARIOS ]).each do |file|
          Rails.cache.write("github/releases/#{release.tag}/#{file}", File.binread(File.join(directory, file)))
        end

        page.current_window.resize_to(390, 844)
        visit "/briefing/simulator"
        using_wait_time(8) { assert_selector "[data-dev-simulator-target=scenario]:not([disabled])" }

        metrics = page.evaluate_script(<<~JS)
          (() => {
            const vw = document.documentElement.clientWidth
            const boundsOf = selector => {
              const el = document.querySelector(selector)
              if (!el) return null
              const rect = el.getBoundingClientRect()
              return { left: Math.floor(rect.left), right: Math.ceil(rect.right) }
            }
            const panels = [...document.querySelectorAll(".dev-simulator .panel")].map(el => el.getBoundingClientRect())
            return {
              vw,
              scrollWidth: document.documentElement.scrollWidth,
              main: boundsOf("main.app-main"),
              section: boundsOf("section.dev-simulator"),
              device: boundsOf(".dev-simulator .device"),
              case: boundsOf(".dev-simulator .sb-case"),
              scenario: boundsOf("[data-dev-simulator-target=scenario]"),
              panels: {
                left: Math.min(...panels.map(rect => Math.floor(rect.left))),
                right: Math.max(...panels.map(rect => Math.ceil(rect.right)))
              }
            }
          })()
        JS

        assert_operator metrics["scrollWidth"], :<=, metrics["vw"], "Document overflowed phone width: #{metrics.inspect}"
        %w[main section device case scenario panels].each do |key|
          assert_operator metrics[key]["left"], :>=, 0, "#{key} overflowed left edge: #{metrics.inspect}"
          assert_operator metrics[key]["right"], :<=, metrics["vw"], "#{key} overflowed right edge: #{metrics.inspect}"
        end
      end
    end
  ensure
    page.current_window.resize_to(*ApplicationSystemTestCase::SCREEN_SIZE)
  end

  test "a touch device shows the flight sliders and hides the keyboard legend" do
    assert Release.local_simulator, "Run make -C firmware browser first"

    emulate_touch_phone
    visit "/try"
    using_wait_time(8) { assert_selector ".simulator--running" }

    assert_equal true, page.evaluate_script("matchMedia('(hover: none) and (pointer: coarse)').matches")
    assert_equal "none", page.evaluate_script("getComputedStyle(document.querySelector('.simulator-legend')).display")

    %w[speed altitude turn slip track climb].each do |axis|
      metrics = page.evaluate_script(<<~JS)
        (() => {
          const input = document.querySelector("[data-axis='#{axis}']")
          const style = getComputedStyle(input)
          const rect = input.getBoundingClientRect()
          return { opacity: style.opacity, pointerEvents: style.pointerEvents, height: rect.height, width: rect.width }
        })()
      JS
      assert_equal "1", metrics["opacity"], "Expected #{axis} slider to be visible on touch"
      assert_not_equal "none", metrics["pointerEvents"], "Expected #{axis} slider to accept touch"
      assert_operator metrics["height"], :>=, 24, "Expected #{axis} slider to be tall enough to touch"
      assert_operator metrics["width"], :>, 40, "Expected #{axis} slider to have usable width"
    end

    assert_operator page.evaluate_script("document.documentElement.scrollWidth"), :<=, 390

    page.execute_script(<<~JS)
      const turn = document.querySelector("[data-axis='turn']")
      turn.value = "30"
      turn.dispatchEvent(new Event("input", { bubbles: true }))
      const climb = document.querySelector("[data-axis='climb']")
      climb.value = "500"
      climb.dispatchEvent(new Event("input", { bubbles: true }))
    JS

    assert_equal "+3.0 °/s", find("[data-simulator-target=turnReadout]").text
    assert_equal "+500 fpm", find("[data-simulator-target=climbReadout]").text

    page.execute_script(<<~JS)
      const controller = Stimulus.getControllerForElementAndIdentifier(document.querySelector(".simulator"), "simulator")
      controller.sim.advance(controller.sim.elapsedMs() + 10000)
    JS
    page.document.synchronize(4) do
      track_readout = find("[data-simulator-target=trackReadout]").text.to_i
      track_value = find("[data-axis=track]").value.to_i
      raise Capybara::ExpectationNotMet, "Expected TRK slider (#{track_value}) to follow flown track (#{track_readout})" unless track_readout != 225 && track_value == track_readout
    end
  ensure
    clear_touch_emulation
  end

  private
    def emulate_touch_phone(width: 390, height: 844)
      page.driver.browser.page.command(
        "Emulation.setDeviceMetricsOverride",
        width:, height:, deviceScaleFactor: 2, mobile: true
      )
      page.driver.browser.page.command("Emulation.setTouchEmulationEnabled", enabled: true)
    end

    def clear_touch_emulation
      page.driver.browser.page.command("Emulation.clearDeviceMetricsOverride")
      page.driver.browser.page.command("Emulation.setTouchEmulationEnabled", enabled: false)
    end

    def wait_for_simulator_controller
      page.document.synchronize(8) do
        raise Capybara::ExpectationNotMet, "the simulator has not connected" unless page.evaluate_script(<<~JS)
          Boolean(document.querySelector(".simulator") && Stimulus.getControllerForElementAndIdentifier(document.querySelector(".simulator"), "simulator"))
        JS
      end
    end

    def point_away_from_simulator
      page.driver.browser.mouse.move(x: 5, y: 5)
      assert_no_selector ".simulator:hover"
    end

    def assert_arrow_down_scrolls
      scroll = page.evaluate_script("window.scrollY")
      page.driver.browser.keyboard.type(:down)
      page.document.synchronize do
        raise Capybara::ExpectationNotMet, "Arrow Down did not scroll the page" unless page.evaluate_script("window.scrollY") > scroll
      end
    end

    def first_arrivals(expected)
      page.document.synchronize do
        raise Capybara::ExpectationNotMet, "Simulator has not booted" unless page.evaluate_script(<<~JS)
          (() => {
            const sim = Stimulus.getControllerForElementAndIdentifier(document.querySelector(".simulator"), "simulator")?.sim
            if (!sim) return false
            sim.advance(3000)
            return true
          })()
        JS
      end

      page.document.synchronize do
        count = page.evaluate_script(<<~JS)
          Stimulus.getControllerForElementAndIdentifier(document.querySelector(".simulator"), "simulator").sim.aircraftCount()
        JS
        raise Capybara::ExpectationNotMet, "Expected #{expected} arrivals, got #{count}" unless count == expected
      end

      page.evaluate_async_script(<<~JS)
        const done = arguments[arguments.length - 1]
        const { sim, srcValue } = Stimulus.getControllerForElementAndIdentifier(document.querySelector(".simulator"), "simulator")
        import(srcValue).then(({ PRODUCT, BRAVO_STATE }) => {
          sim.advance(12000)
          done([PRODUCT[sim.product()], BRAVO_STATE[sim.bravoState()], sim.adsbAircraft(), sim.traffic()])
        }, error => done(error.message))
      JS
    end
end
