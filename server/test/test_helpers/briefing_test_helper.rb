require_relative "release_entries"
require_relative "skypost_image"

module BriefingTestHelper
  include ReleaseEntries
  include SkypostImage

  SCREENS = { phone: [ 412, 915 ], laptop: [ 1280, 820 ] }.freeze
  NEW_SETTINGS = { aircraft_type: 1, units: "nautical", callsign: "", aircraft_address: 0, alarm: "loud", flarm_id: 0 }.freeze
  STATION_STORED = { station_name: "LFBD-MAST", wifi_ssid: "Clubhouse", relay_mode: "normal", feed_source: "ogn", ogn_host: "aprs.glidernet.org", ogn_port: 14580,
    adsbfi_host: "opendata.adsb.fi", adsbfi_port: 443, antenna_gain_centi_dbd: 215, cable_loss_centi_db: 100 }.freeze
  STATION_REFUSES = { browser_challenge: "unknown_command", protocols: "unknown_command", diagnostics: "unknown_command" }.freeze
  STATION_RELAYING = { relay: "relaying", wifi: "connected", wifi_join_error: "none", wifi_rssi_dbm: -61, feed_source: "ogn", ogn_connected: true, feed_error: "none",
    pps_locked: true, radio_healthy: true, airtime_left: true, list_fresh: true, aircraft_count: 4, update_checked_s_ago: 600 }.freeze
  STATION_STRANDED = { relay: "no_pps", wifi: "disconnected", wifi_join_error: "wrong_password", feed_source: "ogn", ogn_connected: false, feed_error: "no_network",
    pps_locked: false, radio_healthy: true, airtime_left: true, list_fresh: true, aircraft_count: 0 }.freeze
  STATION_ID = "000048ca435c0a44"
  FAKE_FLEET_JS = Rails.root.join("test/system/fake_fleet.js").read.freeze
  FAKE_USB_JS = Rails.root.join("test/system/fake_usb.js").read.freeze

  private
    def in_range(*units, adapter: true)
      script = FAKE_FLEET_JS.dup
      units.each { |unit| script << "\nfakeFleet.add(#{unit.to_json});" }
      script << "\nfakeFleet.adapter = false;" unless adapter
      page.driver.browser.page.command("Page.addScriptToEvaluateOnNewDocument", source: script)
    end

    def remembering(*devices, attempts: [])
      source = { "skyblip.devices.v1" => devices, "skyblip.attempts.v1" => attempts }.map do |key, records|
        "localStorage.getItem(#{key.to_json}) ?? localStorage.setItem(#{key.to_json}, #{records.to_json.to_json});"
      end
      page.driver.browser.page.command("Page.addScriptToEvaluateOnNewDocument", source: source.join("\n"))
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

    def a_station(**options)
      { name: "skyPost Deck 000020", product: "skypost", variant: "deck", address: 0x000020, bluetoothTag: 0x0a44, running: "0.8.5+3950", imu: "none",
        stored: STATION_STORED, refuses: STATION_REFUSES, capabilities: %w[station_status wifi_update], stationStatus: STATION_RELAYING, **options }
    end

    def a_new_station(**options)
      a_station(name: "activate 0A44 skyPost", address: nil, vectors: vectors.merge("device_id" => STATION_ID),
        stored: STATION_STORED.merge(station_name: "", wifi_ssid: ""), stationStatus: STATION_STRANDED.merge(wifi_join_error: "none"), **options)
    end

    def a_blank_deck(**options) = { product: "skypost", mode: "esp_rom", hwModel: nil, mac: STATION_ID.delete_prefix("0000"), unit: a_new_station, **options }

    def with_station_build(tag, build: "0.9.0+4000")
      image = factory_image(build)
      asset = release_asset("skypost-deck-#{tag.delete_prefix("v")}.factory.bin", size: image.bytesize, sha256: Digest::SHA256.hexdigest(image))
      stub_request(:get, Release::API_URL).to_return(status: 200, body: [ release_entry(tag, build:, assets: [ asset ]) ].to_json)
      stub_request(:get, "https://github.com/#{Release::REPOSITORY}/releases/download/#{tag}/#{asset["name"]}").to_return(status: 200, body: image)
      yield
      assert_no_selector "html[aria-busy], turbo-frame#installers:not([complete])", visible: :all
    end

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
        page.execute_script("window.scrollTo(0, 0)")
        page.save_screenshot(File.join(directory, "#{name}-#{size}.png"), full: size == :laptop)
      end
      page.current_window.resize_to(*ApplicationSystemTestCase::SCREEN_SIZE)
    end
end
