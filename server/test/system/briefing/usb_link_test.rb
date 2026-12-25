require "application_system_test_case"

class Briefing::UsbLinkTest < ApplicationSystemTestCase
  test "a desktop with no Bluetooth installs USB-capable firmware over USB, verifies, activates with no press, names the aircraft, and taps frames in Terminal" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in a_meshtastic_go
    with_installers("github/usb_installers") do
      visit "/briefing"
      assert_no_selector ".fleet-unsupported"
      assert_selector ".bluetooth-check.is-collapsed details:not([open])"
      assert_button "Connect a device"
      assert_no_button "Connect with a USB cable"
      assert_link "Set up a device"
      screen "01-home-usb-only"

      click_link "Set up a device"
      assert_current_path "/briefing/setup"
      assert_no_text "Bluetooth is off or missing"
      assert_no_text "Turn on Web Bluetooth"

      click_button "Install"
      assert_text "Go 3F2A restarted as a USB drive named TECHOBOOT."
      click_button "Choose the drive"
      assert_text "The USB step is done."
      assert_no_selector ".setup-handoff"
      assert_button "Connect to verify"
      assert_no_button "Connect with a USB cable"
      screen "02-setup-connect-usb"

      click_button "Connect to verify"
      assert_text "Name your aircraft. Other pilots see its callsign and type."
      assert_no_selector ".glass-prompt:not([hidden])"
      assert_equal 3, Unit.find_by!(device_id: vectors["device_id"]).serial

      select "Glider", from: "Aircraft type"
      fill_in "Callsign", with: "F-USB1"
      click_button "Apply"
      assert_text "Go 000003 is ready. Its settings stay on its page."

      click_link "Open Go 000003"
      assert_current_path "/briefing/devices/go-000003"
      assert_selector ".unit-facts", text: "Connected · USB"
      assert_selector ".aircraft-row", text: "F-USB1"
      screen "03-device-usb-connected"

      click_link "Diagnostics"
      click_link "Terminal"
      assert_current_path "/briefing/devices/go-000003/terminal"
      assert_button "Pause"
      page.execute_script("#{unit("Go 000003")}.status()")
      assert_selector ".terminal-line.is-config.is-in", text: 'config < {"command":"status","flight":"ground"'

      connected_event = journaled("device.connected")
      assert_equal "usb", connected_event.payload["transport"]
      assert_equal "activate-3f2a", connected_event.context["device"]
    end
  end

  test "a desktop with no Bluetooth updates firmware over USB, auto-reconnects after reboot, and taps frames in Terminal" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in_skyblip a_go(uploadPauseMs: 300, rebootMs: 200, probationMs: 200)
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_current_path "/briefing/devices/go-00012a"
      assert_selector ".unit-facts", text: "Connected · USB"
      assert_selector ".unit-banner", text: "0.1.0+1765 is out."

      within(".unit-banner") { click_link "Update" }
      assert_current_path "/briefing/devices/go-00012a/firmware"
      click_button "Install 0.1.0+1765"
      assert_glass "FIRMWARE"

      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".firmware-status", text: "Sending 0.1.0+1765"
      assert_selector ".firmware-progress-text", text: "Keep this screen open and the cable plugged in."
      screen "04-firmware-usb-uploading"
      assert_selector ".firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 20

      click_link "Back to settings"
      assert_selector ".unit-facts", text: "Connected · USB"
      assert_selector ".unit-row", text: "0.1.0+1765, development · up to date"

      click_link "Diagnostics"
      click_link "Terminal"
      assert_current_path "/briefing/devices/go-00012a/terminal"
      assert_button "Pause"
      page.execute_script("#{unit("00012A")}.status()")
      assert_selector ".terminal-line.is-config.is-in", text: 'config < {"command":"status","flight":"ground"'

      connected_event = journaled("device.connected")
      assert_equal "usb", connected_event.payload["transport"]
      assert_equal "go-00012a", connected_event.context["device"]
    end
  end

  test "a desktop with no Bluetooth activates a new Go over USB on /briefing/activate" do
    in_chrome_on "Windows"
    in_range
    without_web_bluetooth
    plugged_in_skyblip a_new_go
    on_the_shelf do
      visit "/briefing/activate"
      assert_no_text "This browser does not support Web Bluetooth."
      assert_button "Find the new Go"
      assert_no_button "Connect with a USB cable"
      screen "05-activate-usb"

      click_button "Find the new Go"
      assert_selector ".unit-facts", text: "Connected · USB · 82 % · On the ground · 0.1.0+1000, development · Not activated"

      click_button "Activate"
      assert_glass "ACTIVATE"
      page.execute_script("#{unit("3F2A skyBlip")}.press()")
      assert_current_path "/briefing/devices/go-000003?activated=1"
      assert_selector ".unit-facts", text: "Connected · USB"
      assert_selector ".unit-row", text: "0.1.0+1765 is out"
      assert_equal 3, Unit.find_by!(device_id: vectors["device_id"]).serial
    end
  end

  test "a previously granted skyBlip auto-connects over USB on reload with zero clicks" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in_skyblip a_go, permitted: true
    on_the_shelf do
      visit "/briefing"
      assert_selector ".fleet-unit.is-linked", text: "Go 00012A"
      assert_selector ".fleet-unit-facts", text: "Connected · USB"
      click_link "Go 00012A"
      assert_current_path "/briefing/devices/go-00012a"
      assert_selector ".unit-facts", text: "Connected · USB"
      assert_selector ".aircraft-row", text: "F-JXYZ"
      assert_selector ".unit-row", text: "0.1.0+1765 is out"
    end
  end

  test "picking an already-running skyBlip during Setup connects straight to it over that USB port" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in_skyblip a_go
    on_the_shelf do
      with_installers("github/usb_installers") do
        visit "/briefing/setup"
        click_button "Install"
        assert_current_path "/briefing/devices/go-00012a"
        assert_selector ".unit-facts", text: "Connected · USB"
        assert_selector ".unit-row", text: /is out|up to date/, wait: 15
      end
    end
  end

  test "on a desktop with Bluetooth and Web Serial, Bluetooth is prime with a quiet USB link, and pre-USB devices on USB-only offer Setup" do
    in_chrome_on "macOS"
    in_range a_go
    plugged_in_skyblip a_go
    on_the_shelf do
      visit "/briefing"
      assert_button "Connect a device"
      assert_selector "button.button-app--text", text: "Connect with a USB cable"

      in_chrome_on "Linux"
      without_web_bluetooth
      visit "/briefing"
      page.execute_script(<<~JS)
        localStorage.setItem('skyblip.devices.v1', JSON.stringify([
          { slug: 'go-00012a', name: 'skyBlip Go 00012A', product: 'go', running: '0.8.5' },
          { slug: 'go-00012b', name: 'skyBlip Go 00012B', product: 'go', running: '0.8.5+3828', track: 'development', usbLink: false }
        ]));
      JS
      visit "/briefing/devices/go-00012a"
      assert_text "This firmware predates USB connections."
      assert_link "Update it over USB", href: "/briefing/setup"
      within(".unit-offline") { assert_no_button "Connect" }

      visit "/briefing/devices/go-00012b"
      assert_text "This firmware predates USB connections."
      assert_link "Update it over USB", href: "/briefing/setup"
      within(".unit-offline") { assert_no_button "Connect" }

      visit "/briefing"
      within(".fleet-unit[data-slug='go-00012a']") { assert_no_button "Connect" }
      within(".fleet-unit[data-slug='go-00012b']") { assert_no_button "Connect" }

      visit "/briefing/devices/go-00012a"
      click_link "Update it over USB"
      assert_current_path "/briefing/setup"
      assert_text "On Linux, before you start"
      page.execute_script("fakeUsb.plugged = null; fakeUsb.skyblips = []; fakeUsb.permitted = [];")
      click_button "Install"
      assert_button "Install it by hand instead"
      click_button "Install it by hand instead"
      assert_text "Go: press RESET twice, quickly."
      assert_button "Choose the drive"
    end
  end

  test "activation over USB rejects a Bravo and an already-activated Go instead of pretending they activated" do
    in_chrome_on "Windows"
    in_range
    without_web_bluetooth
    plugged_in_skyblip a_bravo
    visit "/briefing/activate"
    click_button "Find the new Go"
    assert_selector ".unit-message", text: "is a Bravo and does not need activation."
    assert_current_path "/briefing/activate"

    plugged_in_skyblip a_go
    visit "/briefing/activate"
    click_button "Find the new Go"
    assert_selector ".unit-message", text: "is already activated."
    assert_current_path "/briefing/activate"
  end
end
