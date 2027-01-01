require "application_system_test_case"

class Briefing::SkypostDeviceTest < ApplicationSystemTestCase
  PASSPHRASE = "over-the-hangar"

  test "a station connected over Bluetooth opens its page in the same shell, with its settings and its state" do
    in_chrome_on "Linux"
    in_range a_station
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_current_path "/briefing/devices/post-000020"
      assert_selector "h1", text: "skyPost Deck 000020"
      assert_selector ".unit-facts", text: "Connected · Bluetooth"
      assert_no_selector ".unit-facts", text: "On the ground"
      assert_selector "[data-condition=relay][data-is=ok]", text: "The station is relaying traffic."
      assert_field "Station name", with: "LFBD-MAST"
      assert_field "Wi-Fi network (SSID)", with: "Clubhouse"
      assert_field "Antenna gain (dBd)", with: "2.15"
      assert_field "Cable loss (dB)", with: "1"
      assert_no_field "OGN server"
      find("summary", text: "Custom feed servers").click
      assert_field "OGN server", with: "aprs.glidernet.org"
      assert_link "Open Glider Network"
      assert_link "ODbL"
      assert_no_selector ".aircraft-row"
      assert_no_selector ".tango"
      assert_no_field "Callsign"
      select "Wide (100 km, test)", from: "Relay mode"
      assert_text "Wide is for testing. Go back to Normal once your test is over."
      select "Normal (30 km)", from: "Relay mode"
      find("summary", text: "Custom feed servers").click
      screen "20-deck-page"

      page.execute_script("fakeFleet.units[0].drop()")
      assert_selector ".unit-facts", text: "Not connected"
      assert_no_text "The station is relaying traffic."
      assert_no_selector ".station-condition"
      assert_button "Connect"
      assert_selector ".unit-last-read", text: "LFBD-MAST"
      screen "21-deck-offline"
    end
  end

  test "the old station address leads to the device page, where USB connects it" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in_skyblip a_station(usbLink: true)
    on_the_shelf do
      visit "/briefing/skypost/stations/post-000020"
      assert_current_path "/briefing/devices/post-000020"
      click_button "Connect"
      assert_selector ".unit-facts", text: "Connected · USB"
      assert_field "Station name", with: "LFBD-MAST"
    end
  end

  test "a refused Wi-Fi password and a missing satellite signal are both listed, each on its line" do
    in_chrome_on "Linux"
    in_range a_station(stationStatus: STATION_STRANDED)
    on_the_shelf do
      visit "/briefing/devices/post-000020"
      click_button "Connect"
      assert_selector "[data-condition=wifi][data-is=problem]", text: "The network refused the Wi-Fi password."
      assert_selector "[data-condition=pps][data-is=waiting]", text: "The station has no satellite time signal (PPS)."
      assert_selector "[data-condition=feed]", text: "The traffic feed waits for Wi-Fi."
      assert_selector "[data-condition=radio][data-is=ok]"
      screen "22-deck-stranded"

      click_button "Edit Wi-Fi"
      assert_equal "station-passphrase", page.evaluate_script("document.activeElement.id")
    end
  end

  test "firmware that does not report its state says so and points at the NETWORK page" do
    in_chrome_on "Linux"
    in_range a_station(capabilities: nil, stationStatus: nil)
    on_the_shelf do
      visit "/briefing/devices/post-000020"
      click_button "Connect"
      assert_selector "[data-condition=unknown]", text: "On the station, open the NETWORK page to see the signal and Last error."
      assert_no_selector "[data-condition=pps]"
    end
  end

  test "the Wi-Fi password is written once and is kept nowhere in the browser" do
    in_chrome_on "Linux"
    in_range a_station(pressAfterMs: 30)
    on_the_shelf do
      visit "/briefing/devices/post-000020"
      click_button "Connect"
      assert_text "Leave it empty to keep the password the station already has."
      fill_in "Wi-Fi password", with: PASSPHRASE
      click_button "Apply 1 change"
      assert_text "Saved on the station"
      assert_equal PASSPHRASE, page.evaluate_script("fakeFleet.units[0].passphrase")
      assert_no_field "Wi-Fi password"

      click_button "Replace"
      assert_field "Wi-Fi password", with: ""
      fill_in "Wi-Fi password", with: PASSPHRASE
      assert_operator passphrase_sightings, :empty?
      find(".unit-row", text: "Firmware").click
      assert_current_path "/briefing/devices/post-000020/firmware"
      page.go_back
      assert_current_path "/briefing/devices/post-000020"
      assert_selector ".unit-facts", text: "Connected · Bluetooth"
      assert_equal [], page.evaluate_script("[...document.querySelectorAll('input[type=password]')].map(field => field.value).filter(Boolean)")
      assert_operator passphrase_sightings, :empty?
      assert_equal 0, Event.where("payload LIKE ?", "%#{PASSPHRASE}%").count
    end
  end

  test "an open network clears the password the station holds, on purpose" do
    in_chrome_on "Linux"
    in_range a_station(pressAfterMs: 30, passphrase: PASSPHRASE)
    on_the_shelf do
      visit "/briefing/devices/post-000020"
      click_button "Connect"
      check "Open network (no password)"
      assert_field "Wi-Fi password", disabled: true
      click_button "Apply 1 change"
      assert_selector ".unit-message.is-good"
      assert_equal "", page.evaluate_script("fakeFleet.units[0].passphrase")
    end
  end

  test "a page the station's firmware does not offer is neither linked nor drawn" do
    in_chrome_on "Linux"
    in_range a_station
    on_the_shelf do
      visit "/briefing/devices/post-000020"
      click_button "Connect"
      assert_selector ".unit-row", text: "Firmware"
      assert_no_selector ".unit-row", text: "Diagnostics"

      visit "/briefing/devices/post-000020/diagnostics"
      click_button "Connect"
      assert_text "This device's firmware does not offer this page."
      assert_no_selector ".unit-gated"
    end
  end

  test "the Firmware page reads the track without offering to change it, and says what the trial needs before the update" do
    in_chrome_on "Linux"
    in_range a_station(running: "0.8.5+3950")
    with_station_update("dev-4000") do
      visit "/briefing/devices/post-000020/firmware"
      click_button "Connect"
      assert_text "Development. Updates itself over Wi-Fi."
      assert_no_link "Change"
      assert_no_text "Firmware will not take?"
      assert_text "After an update, the station has ten minutes to prove itself. It needs Wi-Fi, a traffic feed, a healthy radio and a clear view of the sky for satellite time (PPS). Otherwise it goes back to its previous firmware."
      assert_link "Update later", href: "/briefing/devices/post-000020"
      screen "23-deck-firmware"

      visit "/briefing/devices/post-000020/firmware/channel"
      assert_current_path "/briefing/devices/post-000020/firmware"
    end
  end

  test "a station and a Go offered the same release each see only their own release notes" do
    in_chrome_on "Linux"
    in_range a_go(running: "0.8.4+3552", key: "88A4BEF5", downgrade: false),
             a_station(running: "0.8.4+3552", key: "88A4BEF5", downgrade: false)
    go_image = signed_app(0, 8, 6, 4320)
    station_image = signed_app(0, 8, 6, 4320)
    go_asset = release_asset("skyblip-go-0.8.6.signed.bin", size: go_image.bytesize, sha256: Digest::SHA256.hexdigest(go_image))
    station_asset = release_asset("skypost-0.8.6.signed.bin", size: station_image.bytesize, sha256: Digest::SHA256.hexdigest(station_image))
    entries = [
      release_entry("v0.8.6", build: "0.8.6+4320", at: "2027-01-01T12:00:00Z", assets: [ go_asset, station_asset ],
                    body: "## What's new\n\n### skyBlip\n\n- Connect Go over USB cable.\n\n### skyPost\n\n- Compare station barometer against closest METAR QNH.\n"),
      release_entry("v0.8.5", build: "0.8.5+3795", at: "2026-12-23T12:00:00Z",
                    body: "## What's new\n\n- Three front light levels on Go.\n")
    ]
    stub_request(:get, Release::API_URL).to_return(status: 200, body: entries.to_json)
    stub_request(:get, "https://github.com/#{Release::REPOSITORY}/releases/download/v0.8.6/#{go_asset["name"]}").to_return(status: 200, body: go_image)
    stub_request(:get, "https://github.com/#{Release::REPOSITORY}/releases/download/v0.8.6/#{station_asset["name"]}").to_return(status: 200, body: station_image)

    visit "/briefing/devices/go-00012a/firmware"
    page.execute_script("fakeFleet.pick = 'skyBlip Go 00012A'")
    click_button "Connect"
    assert_button "Install v0.8.6"
    within(".firmware-changes") do
      assert_text "Connect Go over USB cable."
      assert_text "Three front light levels on Go."
      assert_no_text "Compare station barometer against closest METAR QNH."
    end

    visit "/briefing/devices/post-000020/firmware"
    page.execute_script("fakeFleet.pick = 'skyPost Deck 000020'")
    within(".unit-offline") { click_button "Connect" }
    assert_button "Install v0.8.6"
    within(".firmware-changes") do
      assert_text "Compare station barometer against closest METAR QNH."
      assert_no_text "Connect Go over USB cable."
      assert_no_text "Three front light levels on Go."
    end
  end

  test "a station that went back to its previous firmware names the proof it missed" do
    in_chrome_on "Linux"
    in_range a_station(image: "reverted", from: "0.8.5+3950", to: "0.9.0+4000",
      installReport: { check: "matched", swap: "test", request_error: 0, boots: 1, probation_boots: 1, proof: "gnss_heard", reset: "watchdog" })
    with_station_update("dev-4000") do
      visit "/briefing/devices/post-000020/firmware"
      click_button "Connect"
      assert_text "It got satellite time, but its Wi-Fi, traffic feed or radio was not ready in time."
    end
  end

  test "an update cut short says so on Home and on the page until a connection checks it" do
    in_chrome_on "Linux"
    in_range a_station
    remembering({ slug: "post-000020", name: "skyPost Deck 000020", product: "skypost", variant: "deck", running: "0.8.5+3950", seen: 1_785_628_800_000 },
      attempts: [ { slug: "post-000020", kind: "update", expectedVersion: "0.9.0+4000", stage: "writing", startedAt: 1_785_628_800_000 } ])
    with_station_update("dev-4000") do
      visit "/briefing"
      assert_selector ".fleet-unit", text: "Update not finished. Connect to check."

      visit "/briefing/devices/post-000020/firmware"
      assert_text "Update not finished. Connect to check."
      click_button "Connect"
      assert_text "The update to 0.9.0+4000 did not finish. The device runs 0.8.5+3950."
      assert_no_text "Update not finished. Connect to check."
      assert_button "Install 0.9.0+4000"
    end
  end

  test "picking a station when pairing a Bravo names the wrong device" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in_skyblip a_go(usbLink: true), a_station(usbLink: true)
    on_the_shelf do
      visit "/briefing"
      page.execute_script("fakeUsb.pick = 'skyBlip Go 00012A'")
      click_button "Connect a device"
      assert_current_path "/briefing/devices/go-00012a"
      assert_selector ".unit-facts", text: "Connected · USB"

      page.execute_script("fakeUsb.pick = 'skyPost Deck 000020'")
      click_button "Connect a Bravo"
      assert_selector "[data-tango-target='message']", text: "Connected skyPost Deck 000020 instead of Bravo. Connect Bravo again."
    end
  end

  test "plugging an unassigned station into another station's page blocks writes on that page" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in_skyblip a_new_station(usbLink: true)
    on_the_shelf do
      visit "/briefing/devices/post-00012a"
      click_button "Connect"
      assert_selector ".unit-notes", text: "Connected skyPost 0A44 instead of skyPost Deck 00012A."
      assert_selector ".unit-facts", text: "Not connected"
      assert_no_field "Station name"
    end
  end

  private
    def passphrase_sightings
      page.evaluate_script(<<~JS)
        (() => {
          const held = { page: document.documentElement.outerHTML, address: location.href,
            local: JSON.stringify(localStorage), session: JSON.stringify(sessionStorage) }
          return Object.keys(held).filter(key => held[key].includes(#{PASSPHRASE.to_json}))
        })()
      JS
    end

    def with_station_update(tag, build: "0.9.0+4000")
      image = signed_app(*build.split(/[.+]/).map(&:to_i))
      asset = release_asset("skypost-deck-#{tag}.signed.bin", size: image.bytesize, sha256: Digest::SHA256.hexdigest(image))
      stub_request(:get, Release::API_URL).to_return(status: 200, body: [ release_entry(tag, build:, assets: [ asset ]) ].to_json)
      stub_request(:get, "https://github.com/#{Release::REPOSITORY}/releases/download/#{tag}/#{asset["name"]}").to_return(status: 200, body: image)
      yield
      assert_no_selector "html[aria-busy], turbo-frame#firmware_shelf:not([complete])", visible: :all
    end
end
