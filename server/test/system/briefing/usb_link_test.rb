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
      assert_link "Add a device"
      screen "01-home-usb-only"

      click_link "Add a device"
      assert_current_path "/briefing/setup"
      assert_no_text "Bluetooth is off or missing"
      assert_no_text "Turn on Web Bluetooth"

      click_button "It is plugged in"
      assert_text "Go 3F2A restarted as a USB drive named TECHOBOOT."
      click_button "Choose the drive"
      assert_text "skyBlip is copied to Go 3F2A. Choose where to finish the setup."
      assert_selector ".setup-choice", text: "Android phone"
      assert_selector ".setup-handoff img[src^='/briefing/setup/handoff?installed=go&tag=3f2a&build=']"
      assert_selector ".setup-choice", text: "iPhone, or no Android phone"
      assert_no_button "Connect to verify"
      screen "02-setup-connect-usb"

      click_button "Connect with a USB cable"
      assert_text "Name your aircraft. Other pilots see its callsign and type."
      assert_no_selector ".glass-prompt:not([hidden])"
      assert_equal 3, Unit.find_by!(device_id: vectors["device_id"]).serial

      select "Glider", from: "Aircraft type"
      fill_in "Callsign", with: "F-USB1"
      click_button "Apply"
      assert_text "Go 000003 is ready. Its settings stay on its page."
      assert_no_text "Use your Android phone at the airfield"

      click_link "Open Go 000003"
      assert_current_path "/briefing/devices/go-000003"
      assert_selector ".unit-facts", text: "Connected · USB"
      assert_selector ".aircraft-row", text: "F-USB1"
      screen "03-device-usb-connected"

      click_link "Diagnostics"
      click_link "Terminal"
      assert_current_path "/briefing/devices/go-000003/terminal"
      assert_button "Pause"
      assert_selector ".terminal-line.is-event", text: "link open: USB (Config, Log, and update frames appear as commands run)"
      page.execute_script("#{unit("Go 000003")}.status()")
      assert_selector ".terminal-line.is-config.is-in", text: 'config < {"command":"status","flight":"ground"'

      connected_event = journaled("device.connected")
      assert_equal "usb", connected_event.payload["transport"]
      assert_equal "activate-go-3f2a", connected_event.context["device"]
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

  test "a desktop with no Bluetooth activates a new Go over USB on /briefing/activate with no press" do
    in_chrome_on "Windows"
    in_range
    without_web_bluetooth
    plugged_in_skyblip a_new_go
    with_installers do
      visit "/briefing/activate"
      assert_no_text "This browser does not support Web Bluetooth."
      assert_selector ".setup-steps [aria-current=step]", text: "Connect"
      assert_text "Plug the new device into this computer, then choose it in the list."
      assert_no_button "Connect with a USB cable"
      screen "05-activate-usb"

      click_button "Connect"
      assert_text "Name your aircraft."
      assert_no_selector ".glass-prompt:not([hidden])"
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
        click_button "It is plugged in"
        assert_current_path "/briefing/devices/go-00012a"
        assert_selector ".unit-facts", text: "Connected · USB"
        assert_selector ".unit-row", text: /is out|up to date/, wait: 15
      end
    end
  end

  test "on a desktop with Bluetooth and Web Serial, USB appears only after a Bluetooth failure, and pre-USB devices on USB-only offer Setup" do
    in_chrome_on "macOS"
    in_range
    plugged_in_skyblip a_go
    on_the_shelf do
      visit "/briefing"
      assert_button "Connect a device"
      assert_no_button "Connect with a USB cable"

      page.execute_script("fakeFleet.units = []")
      click_button "Connect a device"
      assert_selector "button.button-app--quiet", text: "Connect with a USB cable"

      page.execute_script("fakeUsb.skyblips = []; fakeUsb.permitted = [];")
      click_button "Connect with a USB cable"
      assert_selector ".fleet-notice", text: "Nothing listed?"
      assert_selector "button.button-app--quiet", text: "Connect with a USB cable"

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
      assert_text "On Linux? Port and drive permissions"
      page.execute_script("fakeUsb.plugged = null; fakeUsb.skyblips = []; fakeUsb.permitted = [];")
      click_button "It is plugged in"
      assert_button "Install it by hand instead"
      click_button "Install it by hand instead"
      assert_text "Follow the steps for your model to start its installer, then choose the USB drive named TECHOBOOT or X1:"
      assert_no_text "SoftRF"
      assert_text "Go: press RESET twice, quickly."
      assert_button "Choose the drive"
    end
  end

  test "a Bravo or an activated Go picked on /briefing/activate opens its own page instead of pretending it activated" do
    in_chrome_on "Windows"
    in_range
    without_web_bluetooth
    plugged_in_skyblip a_bravo, a_go
    on_the_shelf do
      with_installers do
        [ [ "Bravo 3F2A", "/briefing/devices/bravo-3f2a" ], [ "Go 00012A", "/briefing/devices/go-00012a" ] ].each do |name, path|
          visit "/briefing/activate"
          page.execute_script("fakeUsb.pick = #{name.to_json}")
          within("[data-panel=connect]") { click_button "Connect" }
          assert_current_path path
          assert_selector ".unit-facts", text: "Connected · USB"
        end
      end
    end
  end

  test "Setup never auto-opens a permitted USB port, even after a replug or reload, and offers Install again on an empty USB list" do
    in_chrome_on "macOS"
    in_range
    without_web_bluetooth
    plugged_in a_meshtastic_go(usbPermitted: true)
    with_installers("github/usb_installers") do
      visit "/briefing/setup"
      click_button "It is plugged in"
      click_button "Choose the drive"
      assert_text "skyBlip is copied to Go 3F2A. Choose where to finish the setup."
      page.execute_script("fakeUsb.plugSkyblip(fakeUsb.skyblips[0])")
      sleep 0.2
      assert_equal false, page.evaluate_script("fakeFleet.units.some(u => u.connected)")

      visit "/briefing/setup"
      assert_text "skyBlip is copied to Go 3F2A. Choose where to finish the setup."
      assert_button "Install another device"
      sleep 0.2
      assert_equal false, page.evaluate_script("fakeFleet.units.some(u => u.connected)")

      page.execute_script("fakeUsb.skyblips = []; fakeUsb.permitted = [];")
      click_button "Connect with a USB cable"
      assert_selector ".unit-message", text: "Nothing listed? Check the cable"
      assert_button "Install again"
    end
  end

  test "Setup shows the two choices after a Bluetooth failure on a laptop, keeps buttons separate at narrow widths, and offers the Android phone on Finish after a link failure" do
    in_chrome_on "macOS"
    in_range
    plugged_in a_meshtastic_go(flashDelayMs: 60_000)
    with_installers("github/usb_installers") do
      visit "/briefing/setup"
      click_button "It is plugged in"
      click_button "Choose the drive"
      assert_button "Connect to verify"
      assert_no_button "Connect with a USB cable"
      assert_no_selector ".setup-choices:not([hidden])"

      click_button "Connect to verify"
      assert_selector ".unit-message", text: "Not in the list?"
      assert_selector ".setup-choices:not([hidden])"
      within("[data-setup-target='androidCard']") { assert_text "Android phone" }
      within("[data-setup-target='usbCard']") { assert_button "Connect with a USB cable" }
      assert_button "Install again"

      [ [ 412, 900 ], [ 900, 800 ] ].each do |width, height|
        page.current_window.resize_to(width, height)
        issue = page.evaluate_script(<<~JS)
          (() => {
            const panel = document.querySelector('[data-panel="connect"]:not([hidden])');
            const fixed = [...panel.querySelectorAll('.app-actions, .setup-choice-actions')].filter(el => el.offsetParent && getComputedStyle(el).position === 'fixed');
            if (fixed.length > 1) return `multiple fixed bars: ${fixed.length}`;
            const inline = [...panel.querySelectorAll('button:not([hidden]), a:not([hidden])')].filter(el => el.offsetParent && getComputedStyle(el.parentElement).position !== 'fixed');
            const rects = inline.map(el => ({ text: el.textContent.trim(), r: el.getBoundingClientRect() }));
            for (let i = 0; i < rects.length; i++) {
              for (let j = i + 1; j < rects.length; j++) {
                const a = rects[i].r, b = rects[j].r;
                if (a.left < b.right && a.right > b.left && a.top < b.bottom && a.bottom > b.top) return `overlap: ${rects[i].text} / ${rects[j].text}`;
              }
            }
            window.scrollTo(0, document.documentElement.scrollHeight);
            if (fixed.length === 1) {
              const barTop = fixed[0].getBoundingClientRect().top;
              const trapped = inline.find(el => el.getBoundingClientRect().bottom > barTop);
              if (trapped) return `trapped behind fixed bar: ${trapped.textContent.trim()}`;
            }
            window.scrollTo(0, 0);
            return null;
          })()
        JS
        assert_nil issue, "layout issue at #{width}x#{height}: #{issue}"
      end
      page.current_window.resize_to(1400, 1400)
    end

    in_chrome_on "macOS"
    in_range a_new_go(running: "0.8.5+3800", usbLink: true)
    with_installers("github/usb_installers") do
      visit "/briefing/setup?installed=go&tag=3f2a&build=0.8.5%2B3800"
      click_button "Connect to verify"
      assert_text "Press the Go's button to activate it."
      page.execute_script("#{unit("3F2A skyBlip")}.drop(0x13)")
      assert_selector ".unit-message", text: "The connection dropped."
      assert_selector "button.button-app--quiet", text: "Continue on an Android phone"

      click_button "Continue on an Android phone"
      assert_selector "[data-setup-target='activationHandoff'] img[src^='/briefing/setup/handoff?installed=go&tag=3f2a']"
      assert_equal false, page.evaluate_script("fakeFleet.units.some(u => u.connected)")
    end
  end

  test "Setup Done disconnects both Tango units before showing the Android QR" do
    in_chrome_on "macOS"
    in_range
    plugged_in a_meshtastic_go(unit: a_new_go(pairDelayMs: 100))
    with_installers("github/usb_installers") do
      visit "/briefing/setup"
      click_button "It is plugged in"
      click_button "Choose the drive"
      click_button "Connect to verify"
      click_button "Done"
      click_link "Set up a Bravo"
      assert_current_path "/briefing/setup?for=go-000003"

      page.execute_script("fakeUsb.plug(#{a_meshtastic_bravo.to_json})")
      click_button "It is plugged in"
      click_button "Choose the drive"
      click_button "Connect to verify"
      assert_text "Nothing to type."
      click_button "Done"
      assert_text "Your Tango is ready: Go 000003 shows the ADS-B traffic Bravo 5C1D hears."
      assert_text "Use your Android phone at the airfield"
      assert_no_selector "[data-setup-target='phoneHandoff']:not([hidden])"

      click_button "Disconnect and show the code"
      assert_selector "[data-setup-target='phoneHandoff'] img[src='/briefing/devices/go-000003/handoff']"
      assert_text "This computer is disconnected. Scan this code, open the link in Chrome, tap Connect, then choose skyBlip Go 000003."
      assert_text "Your Tango is ready: Go 000003 shows the ADS-B traffic Bravo 5C1D hears."
      assert_equal false, page.evaluate_script("fakeFleet.units.some(u => u.connected)")
      assert_equal({ "product" => "go", "cause" => "settings" }, journaled("installer.handed_off").payload.slice("product", "cause"))
    end
  end
end
