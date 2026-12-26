module BriefingTestHelper
  SCREENS = { phone: [ 412, 915 ], laptop: [ 1280, 820 ] }.freeze
  NEW_SETTINGS = { aircraft_type: 1, units: "nautical", callsign: "", aircraft_address: 0, alarm: "loud", flarm_id: 0 }.freeze
  FAKE_FLEET_JS = Rails.root.join("test/system/fake_fleet.js").read.freeze
  FAKE_USB_JS = Rails.root.join("test/system/fake_usb.js").read.freeze

  private
    def in_range(*units, adapter: true)
      script = FAKE_FLEET_JS.dup
      units.each { |unit| script << "\nfakeFleet.add(#{unit.to_json});" }
      script << "\nfakeFleet.adapter = false;" unless adapter
      page.driver.browser.page.command("Page.addScriptToEvaluateOnNewDocument", source: script)
    end

    def in_chrome_on(platform, mobile: false)
      client_hints platform:, mobile:, brands: [ { brand: "Chromium", version: "142" }, { brand: "Google Chrome", version: "142" } ]
    end

    def in_firefox
      client_hints(nil)
      without_web_serial
    end

    def without_web_bluetooth
      page.driver.browser.page.command("Page.addScriptToEvaluateOnNewDocument", source: "delete Navigator.prototype.bluetooth; delete navigator.bluetooth;")
    end

    def without_web_serial
      page.driver.browser.page.command("Page.addScriptToEvaluateOnNewDocument", source: "delete Navigator.prototype.serial; delete navigator.serial;")
    end

    def client_hints(hints)
      script = "Object.defineProperty(navigator, 'userAgentData', { configurable: true, value: #{hints.to_json} });"
      page.driver.browser.page.command("Page.addScriptToEvaluateOnNewDocument", source: script)
    end

    def plugged_in(device)
      script = "#{FAKE_USB_JS}\nfakeUsb.plug(#{device.to_json});"
      page.driver.browser.page.command("Page.addScriptToEvaluateOnNewDocument", source: script)
    end

    def plugged_in_skyblip(*units, permitted: false)
      script = "#{FAKE_USB_JS}\n"
      units.each { |unit| script << "fakeUsb.plugSkyblip(#{unit.to_json}, { permitted: #{permitted.to_json} });\n" }
      page.driver.browser.page.command("Page.addScriptToEvaluateOnNewDocument", source: script)
    end

    def a_meshtastic_go(**options) = { product: "go", nodeNum: 0x9a3f2a, hwModel: 7, unit: a_new_go, **options }
    def a_meshtastic_bravo(**options) = { product: "bravo", nodeNum: 0xd55c1d, hwModel: 128, unit: a_new_bravo, **options }

    def a_new_go(**options) = { name: "activate 3F2A skyBlip", address: nil, vectors:, stored: NEW_SETTINGS, **options }
    def a_new_bravo(**options) = a_bravo(name: "skyBlip Bravo 5C1D", bluetoothTag: 0x5c1d, stored: NEW_SETTINGS, **options)
    def a_go(**options) = { name: "skyBlip Go 00012A", **options }
    def a_bravo(**options) = { name: "skyBlip Bravo 3F2A", product: "bravo", address: nil, running: "0.1.0+40", key: "212602F2", imu: nil, **options }

    def on_the_shelf
      replay_until_reset "github/firmware", "github/releases"
      yield
      assert_no_selector "html[aria-busy], turbo-frame#firmware_shelf:not([complete])", visible: :all
    end

    def with_installers(cassette = "github/installers")
      replay_until_reset cassette
      yield
      assert_no_selector "html[aria-busy], turbo-frame#installers:not([complete])", visible: :all
      assert_no_selector "turbo-frame#firmware_shelf:not([complete])", visible: :all
    end

    def replay_until_reset(*cassettes)
      (cassettes - VCR.cassettes.map(&:name)).each { |name| VCR.insert_cassette(name, allow_playback_repeats: true) }
    end

    def unit(name) = "fakeFleet.unit(#{name.to_json})"
    def release(name, *stages) = page.execute_script("#{unit(name)}.release(...#{stages.to_json})")

    def journaled(name)
      page.document.synchronize { Event.find_by(name:) || raise(Capybara::ExpectationNotMet, "no #{name} reached the server") }
    end

    def assert_glass(title)
      flunk "The prompt is drawn by the firmware: run make -C firmware browser first" unless Release.local_simulator
      assert_selector ".glass-prompt canvas.glass[aria-label^='#{title}. ']"
    end

    def connect_device
      visit "/briefing"
      click_button "Connect a device"
      assert_selector ".unit-row", text: /is out|up to date|needs its firmware/, wait: 15
    end

    def screen(name)
      return unless (directory = ENV["BRIEFING_SCREENS"])

      SCREENS.each do |size, (width, height)|
        page.current_window.resize_to(width, height)
        page.save_screenshot(File.join(directory, "#{name}-#{size}.png"), full: size == :laptop)
      end
      page.current_window.resize_to(*ApplicationSystemTestCase::SCREEN_SIZE)
    end
end
