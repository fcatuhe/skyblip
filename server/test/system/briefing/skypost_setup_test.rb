require "application_system_test_case"

class Briefing::SkypostSetupTest < ApplicationSystemTestCase
  CONSENT = "Install dev-4000? This station will follow development builds automatically. You cannot change the track in Briefing."

  test "a blank Deck is confirmed by its picture, installed with consent to development builds, activated and given its Wi-Fi in one Setup" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in a_blank_deck
    with_station_build("dev-4000") do
      visit "/briefing/setup"
      click_button "It is plugged in"
      assert_text "Is yours the LilyGO T-Beam Supreme in this picture?"
      assert_selector ".setup-steps [aria-current=step]", text: "Install"
      assert_equal 0, page.evaluate_script("fakeUsb.erased")
      screen "10-setup-deck-board"

      click_button "Yes, this is my board"
      assert_text CONSENT
      assert_button "Wait for a stable build"
      assert_equal 0, page.evaluate_script("fakeUsb.erased")
      screen "11-setup-deck-development"

      click_button "Install dev-4000"
      assert_text "skyBlip is copied to skyPost 0A44. Choose where to finish the setup.", wait: 15
      assert_equal 1, page.evaluate_script("fakeUsb.erased")
      assert_equal [ SkypostImage::FACTORY_BYTES ], page.evaluate_script("fakeUsb.flashed")

      click_button "Connect with a USB cable"
      assert_text "Name the station and give it the airfield's Wi-Fi."
      assert_equal "skypost", Unit.find_by!(device_id: STATION_ID).product
      assert_text "Use a 2.4 GHz network. The station cannot join a network that is 5 GHz only."
      assert_no_text "Leave it empty to keep the password the station already has."
      assert_no_field "Relay mode"
      assert_no_field "Feed source"
      screen "12-setup-deck-station"

      fill_in "Station name", with: "LFBD-MAST"
      fill_in "Wi-Fi network (SSID)", with: "Clubhouse"
      fill_in "Wi-Fi password", with: "over-the-hangar"
      page.execute_script("Object.assign(fakeFleet.units.at(-1), { pressAfterMs: 60, stationStatus: #{STATION_STRANDED.to_json} })")
      click_button "Apply"
      assert_text "saved its settings. It relays once every line below is OK."
      assert_selector ".setup-steps [aria-current=step]", text: "Done"
      assert_equal "over-the-hangar", page.evaluate_script("fakeFleet.units.at(-1).passphrase")
      assert_selector "[data-condition=network][data-is=ok]", text: "The station saved the Wi-Fi network Clubhouse."
      page.execute_script("fakeFleet.units.at(-1).reply({ command: 'station_status', ...#{STATION_STRANDED.to_json} })")
      assert_selector "[data-condition=wifi][data-is=problem]", text: "The network refused the Wi-Fi password."
      assert_selector "[data-condition=pps]", text: "The station has no satellite time signal (PPS)."
      assert_not_includes page.html, "over-the-hangar"
      screen "13-setup-deck-done"

      click_button "Edit Wi-Fi"
      assert_field "Wi-Fi network (SSID)", with: "Clubhouse"
      assert_field "Wi-Fi password", with: ""
    end
  end

  test "a stable build asks for a plain approval, with no word about development builds" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in a_blank_deck
    with_station_build("v0.9.0") do
      visit "/briefing/setup?product=skypost"
      click_button "It is plugged in"
      click_button "Yes, this is my board"
      assert_text "Install v0.9.0 on skyPost 0A44? This replaces the firmware on the board. The station keeps its identity."
      assert_no_button "Wait for a stable build"
    end
  end

  test "Wait for a stable build and a board that is not the one in the picture both leave the board as it was" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in a_blank_deck
    with_station_build("dev-4000") do
      visit "/briefing/setup"
      click_button "It is plugged in"
      click_button "No, or not sure"
      assert_selector ".unit-message", text: "Briefing stopped before erasing anything. skyPost runs only on a LilyGO T-Beam Supreme."

      click_button "It is plugged in"
      assert_text "Is yours the LilyGO T-Beam Supreme in this picture?"
      click_button "Yes, this is my board"
      click_button "Wait for a stable build"
      assert_selector ".unit-message", text: "Briefing installed nothing. It offers a stable build here once one is published."
      assert_equal 0, page.evaluate_script("fakeUsb.erased")
    end
  end

  test "a cable pulled during the write offers Install again on the same computer, and asks again before it writes" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in a_blank_deck(cutWhileWriting: true)
    with_station_build("dev-4000") do
      visit "/briefing/setup"
      click_button "It is plugged in"
      click_button "Yes, this is my board"
      click_button "Install dev-4000"
      assert_text "The install did not finish. Briefing writes nothing more until you approve it.", wait: 15
      assert_selector ".unit-message", text: /reconnect the USB cable\.\z/
      assert_button "Install again"
      assert_button "Identify again"
      assert_button "Use another computer"
      assert_equal 1, page.evaluate_script("fakeUsb.erased")
      screen "14-setup-deck-recover"

      click_button "Install again"
      assert_button "Install dev-4000"
      assert_equal 1, page.evaluate_script("fakeUsb.erased")

      click_button "Install dev-4000"
      assert_text "skyBlip is copied to skyPost 0A44.", wait: 15
      assert_equal 2, page.evaluate_script("fakeUsb.erased")
    end
  end

  test "a board whose Meshtastic names the Supreme is not asked for its picture" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in a_blank_deck(hwModel: 12)
    with_station_build("v0.9.0") do
      visit "/briefing/setup"
      click_button "It is plugged in"
      assert_button "Install v0.9.0"
      assert_no_button "Yes, this is my board"
      assert_equal 0, page.evaluate_script("fakeUsb.erased")
    end
  end

  test "a board that is not a T-Beam Supreme is refused before anything is written, with no Install again" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in a_blank_deck(hwModel: 43)
    with_station_build("dev-4000") do
      visit "/briefing/setup"
      click_button "It is plugged in"
      assert_text "Briefing stopped before it wrote anything. The device is as it was."
      assert_no_button "Install again"
      assert_button "Identify again"
      assert_equal 0, page.evaluate_script("fakeUsb.erased")
    end
  end

  test "a phone with a blank board is sent to a computer, never to a dead end" do
    in_chrome_on "Android", mobile: true
    in_range
    without_web_serial
    with_installers do
      visit "/briefing/setup"
      assert_no_button "It is plugged in"
      click_button "It is switched on nearby"
      assert_selector "details.setup-lost[open]"
      assert_text "It is off"
      assert_text "Another app is using it"
      assert_text "It installs from a computer with a USB cable, in Chrome or Edge."
      assert_button "Copy the link"
      assert_no_selector ".unit-message"
      screen "15-setup-empty-list"
    end
  end

  test "an empty Bluetooth list on a computer opens the three answers, and It is new points at the cable" do
    in_chrome_on "macOS"
    in_range
    plugged_in a_meshtastic_go
    with_installers do
      visit "/briefing/setup"
      click_button "It is switched on nearby"
      assert_selector "details.setup-lost[open]"
      assert_text "Plug it into this computer with a USB cable that carries data, then choose It is plugged in."
      click_button "It is plugged in"
      assert_text "Go 3F2A restarted as a USB drive named TECHOBOOT."
    end
  end

  test "the code for a phone names the station, and Continue here takes the setup back" do
    in_chrome_on "Windows"
    in_range adapter: false
    plugged_in a_blank_deck
    with_station_build("v0.9.0") do
      visit "/briefing/setup"
      click_button "It is plugged in"
      click_button "Yes, this is my board"
      click_button "Install v0.9.0"
      assert_selector ".setup-handoff img[src='/briefing/setup/handoff?installed=skypost&tag=0a44&build=0.9.0%2B4000']", wait: 15
      assert_text "Choose activate 0A44 skyPost in the list. A new station asks for one press on BOOT."

      click_button "Continue here"
      assert_text "Name the station and give it the airfield's Wi-Fi."
      assert_no_selector ".setup-handoff img[src]", visible: :all
      assert_equal "skypost", Unit.find_by!(device_id: STATION_ID).product
    end
  end

  test "a station whose link drops before it saves is never said to have saved" do
    in_chrome_on "Android", mobile: true
    in_range a_new_station(pressAfterMs: 30)
    without_web_serial
    with_installers do
      visit "/briefing/setup?installed=skypost&tag=0a44"
      click_button "Connect"
      fill_in "Wi-Fi network (SSID)", with: "Clubhouse"
      page.execute_script("fakeFleet.units[0].pressAfterMs = null")
      click_button "Apply"
      assert_selector ".glass-prompt", text: "Press BOOT on the station."
      page.execute_script("fakeFleet.units[0].drop()")
      assert_selector ".unit-message", text: "The connection dropped before the station applied it. Nothing changed."
      click_button "Later"
      assert_text "is installed and activated. Its Wi-Fi can wait: set it here or on its page."
      assert_no_text "saved its settings"
      assert_equal false, journaled("installer.finished").payload["saved"]
    end
  end

  test "a station that keeps the Wi-Fi it already had is not said to have saved" do
    in_chrome_on "Android", mobile: true
    in_range a_new_station(pressAfterMs: 30, stored: STATION_STORED)
    without_web_serial
    with_installers do
      visit "/briefing/setup?installed=skypost&tag=0a44"
      click_button "Connect"
      assert_field "Wi-Fi network (SSID)", with: "Clubhouse"
      click_button "Done"
      assert_text "keeps the settings it had. It relays once every line below is OK."
    end
  end

  test "a phone that opened the station's code activates it with one press on BOOT" do
    in_chrome_on "Android", mobile: true
    in_range a_new_station
    without_web_serial
    with_installers do
      visit "/briefing/setup?installed=skypost&tag=0a44"
      click_button "Connect"
      assert_text "Press BOOT on the station to activate it."
      assert_selector ".glass-prompt", text: "Press BOOT on the station."
      screen "16-setup-deck-activate-phone"
      page.execute_script("fakeFleet.units[0].press()")
      assert_text "Name the station and give it the airfield's Wi-Fi."
      click_button "Done"
      assert_text "is installed and activated. Its Wi-Fi can wait: set it here or on its page."
    end
  end
end
