require "application_system_test_case"

class Briefing::SetupTest < ApplicationSystemTestCase
  test "a Go running Meshtastic is installed, activated with no press and named, because it trusts the browser that installed it" do
    in_range
    plugged_in a_meshtastic_go
    with_installers do
      visit "/briefing"
      assert_link "Add a device"
      screen "10-go-home-first-visit"

      click_link "Add a device"
      assert_current_path "/briefing/setup"
      assert_text "Plug the device into this computer with a USB cable, or switch it on nearby. Briefing reads which one it is."
      assert_selector ".setup-steps [aria-current=step]", text: "Install"
      screen "11-go-setup-start"

      click_button "It is plugged in"
      assert_text "Go 3F2A restarted as a USB drive named TECHOBOOT."
      assert_equal 1, page.evaluate_script("fakeUsb.restarts")
      screen "12-go-choose-drive"

      click_button "Choose the drive"
      assert_text "The USB step is done. Connect to Go 3F2A to verify the firmware."
      assert_text "Choose activate 3F2A skyBlip in the list."
      assert_selector ".setup-steps [aria-current=step]", text: "Connect"
      screen "13-go-installed-connect"

      click_button "Connect to verify"
      assert_text "Name your aircraft. Other pilots see its callsign and type."
      assert_selector ".setup-steps [aria-current=step]", text: "Set up"
      assert_no_selector ".glass-prompt:not([hidden])"
      assert_equal 3, Unit.find_by!(device_id: vectors["device_id"]).serial
      assert_button "Done"
      screen "14-go-aircraft"

      select "Glider", from: "Aircraft type"
      fill_in "Callsign", with: "F-CABC"
      click_button "Apply"
      assert_text "Go 000003 is ready. Its settings stay on its page."
      assert_link "Set up a Bravo", href: "/briefing/setup?for=go-000003"
      assert_link "New to the Go? Read its first steps.", href: "/go-first-steps"
      assert_no_link "New to Bravo? Read its first steps."
      assert_equal({ "aircraft_type" => 4, "callsign" => "F-CABC" }, page.evaluate_script("#{unit("Go 000003")}.stored").slice("aircraft_type", "callsign"))
      screen "15-go-ready"

      click_link "Open Go 000003"
      assert_current_path "/briefing/devices/go-000003"
      assert_selector ".aircraft-row", text: "F-CABC"
      assert_selector ".tango", text: "Have a Bravo?"
    end
  end

  test "a Bravo running Meshtastic is installed, and its transponder address waits for the aircraft" do
    in_range
    plugged_in a_meshtastic_bravo
    with_installers do
      visit "/briefing/setup"
      click_button "It is plugged in"
      assert_text "Bravo 5C1D restarted as a USB drive named X1."
      assert_no_select "Version"
      screen "20-bravo-choose-drive"

      click_button "Choose the drive"
      assert_text "Choose skyBlip Bravo 5C1D in the list."
      click_button "Connect to verify"
      assert_text "In the aircraft, switch the transponder to ALT and open Briefing: it offers the address Bravo hears"
      assert_no_field "Callsign"
      screen "21-bravo-aircraft"

      click_button "Done"
      assert_text "Bravo 5C1D is ready."
      assert_link "Set up a Go", href: "/briefing/setup?for=bravo-5c1d"
      assert_link "New to Bravo? Read its first steps.", href: "/bravo-first-steps"
      assert_no_link "New to the Go? Read its first steps."
      screen "22-bravo-ready"

      click_link "New to Bravo? Read its first steps."
      assert_current_path "/bravo-first-steps"
      assert_selector ".device-figure--bravo svg[role=img]", text: /Button\s+LED\s+USB-C/
      assert_selector "table .lamp--white"
      screen "23-bravo-first-steps"
    end
  end

  test "a Bravo can retry the drive picker and must report the new build before setup finishes" do
    in_range
    plugged_in a_meshtastic_bravo(closePicker: true, bootedBuild: "0.1.0+40", cutOnClose: true)
    with_installers do
      visit "/briefing/setup"
      click_button "It is plugged in"
      click_button "Choose the drive"
      assert_text "No drive was selected."
      assert_text "Bravo: unplug it, hold its button"
      screen "24-bravo-drive-retry"

      click_button "Choose the drive again"
      assert_text "The USB step is done."
      screen "25-bravo-written"
      click_button "Connect to verify"
      assert_text "Briefing could not confirm the new firmware."
      assert_no_button "Done"
      assert_equal 1, page.evaluate_script("fakeUsb.restarts")
      assert_nil Event.find_by(name: "installer.verified")
      screen "26-bravo-not-verified"

      page.execute_script("#{unit("skyBlip Bravo 5C1D")}.running = fakeUsb.build")
      click_button "Connect to verify"
      assert_text "In the aircraft, switch the transponder to ALT"
      click_button "Done"
      assert_text "Bravo 5C1D is ready."
      assert_equal page.evaluate_script("fakeUsb.build"), journaled("installer.verified").payload["build"]
      assert_equal false, journaled("installer.finished").payload["saved"]
    end
  end

  test "a Go missing from the list after its USB write is said not to have started, and installs again from the same step" do
    in_range
    plugged_in a_meshtastic_go(flashDelayMs: 60_000)
    with_installers do
      visit "/briefing/setup"
      click_button "It is plugged in"
      click_button "Choose the drive"
      assert_text "The USB step is done."
      assert_no_button "Install again"
      assert_no_button "Install another device"

      click_button "Connect to verify"
      assert_selector ".unit-message", text: "Not in the list? Wait a few seconds, then connect again. If it is still missing, its new firmware did not start. Install it again over USB."
      assert_button "Connect to verify"
      assert_equal({ "key" => "not_listed", "phase" => "connect" }, journaled("installer.noticed").payload.slice("key", "phase"))
      screen "27-go-not-listed"

      page.execute_script("fakeUsb.plugged.flashDelayMs = 0")
      click_button "Install again"
      assert_text "Go 3F2A restarted as a USB drive named TECHOBOOT."
      click_button "Choose the drive"
      click_button "Connect to verify"
      assert_text "Name your aircraft."
      assert_equal 2, page.evaluate_script("fakeUsb.flashed.length")
    end
  end

  test "a phone that opens the code and finds no unit in the list is sent back to USB, with no install of its own" do
    in_chrome_on "Android", mobile: true
    in_range
    with_installers do
      visit "/briefing/setup?installed=go&tag=3f2a"
      click_button "Connect"
      assert_selector ".unit-message", text: "Not in the list? Wait a few seconds, then connect again. If it is still missing, its new firmware did not start. Install it again over USB."
      assert_no_button "Install again"
      assert_no_selector ".setup-choices:not([hidden])"
      assert_button "Connect"
    end
  end

  test "a Bravo on the bootloader SoftRF installs is refused before the write, and sent to the flasher to upgrade it back" do
    in_range
    plugged_in a_meshtastic_bravo(softdevice: "S140 6.1.1")
    with_installers do
      visit "/briefing/setup"
      click_button "It is plugged in"
      click_button "Choose the drive"
      within ".unit-message" do
        assert_text "skyBlip cannot start on this bootloader, which was downgraded from the factory version (for example to install SoftRF)."
        assert_equal "_blank", find_link("nRF52 Flasher", href: "https://skysignals.app/mysoftrf/flasher.html")[:target]
        assert_text "choose Upgrade (Bootloader 2.6.0, SoftDevice 7.3.0) and untick Install SoftRF afterwards."
        assert_text "Then come back here and choose the X1 drive again"
      end
      assert_button "Choose the drive"
      assert_equal false, page.evaluate_script("fakeUsb.drive.files.has('SKYBLIP.UF2')")
      screen "28-bravo-other-softdevice"
    end
  end

  test "the channel page's cable link installs the newest development build, with the release still on the list" do
    in_range
    plugged_in a_meshtastic_bravo
    with_installers "github/development_installers" do
      visit "/briefing/setup?channel=development"
      click_button "It is plugged in"
      assert_select "Version", selected: "skyBlip dev 0.8.1+2763", with_options: [ "v0.8.1", "skyBlip dev 0.8.1+2786 (feat-bravo-receiver-health)" ]
      screen "27-bravo-choose-build"

      click_button "Choose the drive"
      assert_text "Choose skyBlip Bravo 5C1D in the list."
      assert_equal "0.8.1+2763", page.evaluate_script("fakeUsb.build")
      assert_equal "0.8.1+2763", journaled("installer.wrote").payload["version"]
    end
  end

  test "a Go set up first, then its Bravo, pair with no press, and the Go names the aircraft from its transponder later" do
    in_range
    plugged_in a_meshtastic_go(unit: a_new_go(holds: %w[pairing]))
    with_installers do
      install_and_connect
      click_button "Done"
      click_link "Set up a Bravo"
      assert_current_path "/briefing/setup?for=go-000003"

      page.execute_script("fakeUsb.plug(#{a_meshtastic_bravo.to_json})")
      install_and_connect
      assert_text "Pairing Go 000003 with Bravo 5C1D. Keep both close."
      screen "30-go-then-bravo-pairing"
      release "Go 000003", "pairing"

      assert_text "Nothing to type. In the aircraft, switch the transponder to ALT: the Go offers its address, callsign and type from what Bravo hears"
      assert_equal 0x5c1d, page.evaluate_script("#{unit("Go 000003")}.pairedTag")
      assert_equal 0x3f2a, page.evaluate_script("#{unit("Bravo 5C1D")}.pairedTag")
      screen "31-tango-aircraft"

      click_button "Done"
      assert_text "Your Tango is ready: Go 000003 shows the ADS-B traffic Bravo 5C1D hears."
      assert_no_link "Set up a Go"
      assert_link "New to the Go? Read its first steps."
      assert_link "New to Bravo? Read its first steps."
      screen "32-tango-ready"

      click_link "Open Go 000003"
      assert_selector ".tango", text: "Paired with Bravo 5C1D."

      visit "/go-first-steps"
      assert_selector ".device-figure--go svg[role=img]", text: /Pad\s+Button\s+RESET\s+LEDs\s+USB-C/
      screen "33-go-first-steps"
    end
  end

  test "a Bravo set up first, then its Go, pair once the Go is activated, and the aircraft can still be named at once" do
    in_range
    plugged_in a_meshtastic_bravo
    with_installers do
      install_and_connect
      click_button "Done"
      click_link "Set up a Go"
      assert_current_path "/briefing/setup?for=bravo-5c1d"

      page.execute_script("fakeUsb.plug(#{a_meshtastic_go.to_json})")
      install_and_connect
      assert_text "Nothing to type.", wait: 10
      click_button "Set them now"
      fill_in "Callsign", with: "F-CABC"
      fill_in "ADS-B address", with: "3c6586"
      screen "40-bravo-then-go-set-now"

      click_button "Apply"
      assert_text "Your Tango is ready: Go 000003 shows the ADS-B traffic Bravo 5C1D hears."
      assert_equal 0x3c6586, page.evaluate_script("#{unit("Go 000003")}.stored.aircraft_address")
    end
  end

  test "a unit that does not answer over USB gets the drive by hand, with its product's gesture" do
    in_range
    plugged_in a_meshtastic_go(mode: "silent")
    with_installers do
      visit "/briefing/setup"
      click_button "It is plugged in"
      assert_text "Briefing could not restart Go automatically. It may run firmware other than factory (such as SoftRF or MeshCore). Start its installer by hand, then choose the USB drive named TECHOBOOT:", wait: 6
      assert_text "Go: press RESET twice, quickly. It is the upper button on its left side."
      assert_selector ".setup-by-hand svg[role=img][aria-label^='A skyBlip Go seen from the front, an arrow on its left side pointing at RESET']", text: "RESET, twice"
      assert_no_text "Bravo: unplug it"
      assert_no_selector ".setup-by-hand .device-figure--bravo"
      assert_no_selector ".unit-message"
      screen "50-not-answering"

      page.execute_script("fakeUsb.plug(#{a_meshtastic_go(mode: "bootloader").to_json})")
      click_button "Choose the drive"
      assert_text "Choose activate … skyBlip in the list."
      click_button "Connect to verify"
      assert_text "Name your aircraft."
      assert_equal [ [ { "namePrefix" => "activate" }, { "namePrefix" => "skyBlip Go" } ] ], page.evaluate_script("fakeFleet.asked")
    end
  end

  test "a Go activated before and installed again from its bootloader is listed at Connect, and goes on to its aircraft" do
    in_range
    plugged_in a_meshtastic_go(mode: "bootloader", unit: a_go)
    with_installers do
      visit "/briefing/setup"
      click_button "It is plugged in"
      click_button "Choose the drive"
      click_button "Connect to verify"
      assert_text "Name your aircraft."
      assert_equal [ [ { "namePrefix" => "activate" }, { "namePrefix" => "skyBlip Go" } ] ], page.evaluate_script("fakeFleet.asked")
    end
  end

  test "a Bravo that does not answer over USB gets its button pictured, held while the cable goes in until the LED above it turns white" do
    in_range
    plugged_in a_meshtastic_bravo(mode: "silent")
    with_installers do
      visit "/briefing/setup"
      click_button "It is plugged in"
      assert_text "Bravo: unplug it, hold its button, plug it back in, and release once the LED above the button turns white.", wait: 6
      within ".setup-by-hand .device-figure--bravo" do
        assert_selector "svg[role=img][aria-label='A skyBlip Bravo, its round button marked hold, the LED just above it marked, and its USB-C port marked plug in.']", text: /Hold\s+LED\s+Plug in/
        assert_selector ".lamp.lamp--white.lamp--steady"
        assert_text "Release once the LED above the button turns white."
      end
      assert_no_text "Go: press RESET twice"
      screen "55-bravo-gesture"
    end
  end

  test "a unit on SoftRF or MeshCore on the shared Adafruit port gets both gestures and mentions non-factory firmware, and goes on as a Bravo from its drive" do
    in_range
    plugged_in a_meshtastic_bravo(mode: "meshcore")
    with_installers do
      visit "/briefing/setup"
      click_button "It is plugged in"
      assert_text "Briefing could not restart your device automatically. It may run firmware other than factory (such as SoftRF or MeshCore). Follow the steps for your model, then choose the USB drive named TECHOBOOT or X1:", wait: 6
      assert_text "Go: press RESET twice, quickly. It is the upper button on its left side."
      assert_text "Bravo: unplug it, hold its button, plug it back in, and release once the LED above the button turns white."
      assert_no_text "Your device runs SoftRF"
      screen "53-other-firmware-gesture"

      page.execute_script("fakeUsb.plug(#{a_meshtastic_bravo(mode: "bootloader").to_json})")
      click_button "Choose the drive"
      assert_text "Choose skyBlip Bravo … in the list."
      assert_equal "drive", journaled("installer.port_lost").payload["phase"]
    end
  end

  test "a Bravo on another mismatched SoftDevice than 6.1.1 gets other_softdevice, not downgraded_bootloader" do
    in_range
    plugged_in a_meshtastic_bravo(softdevice: "S140 7.2.0")
    with_installers do
      visit "/briefing/setup"
      click_button "It is plugged in"
      click_button "Choose the drive"
      within ".unit-message" do
        assert_text "skyBlip does not start on this bootloader, which is not the factory one."
        assert_text "S140 7.2.0"
        assert_no_text "SoftRF"
      end
      assert_equal false, page.evaluate_script("fakeUsb.drive.files.has('SKYBLIP.UF2')")
    end
  end

  test "installing by hand after closing the port picker or hitting a busy port shows both gestures without claiming SoftRF" do
    in_range
    plugged_in a_meshtastic_go(refusesOpen: true)
    with_installers do
      visit "/briefing/setup"
      click_button "It is plugged in"
      assert_selector ".unit-message", text: "Another program is using the device"
      assert_button "Install it by hand instead"
      click_button "Install it by hand instead"
      assert_text "Follow the steps for your model to start its installer, then choose the USB drive named TECHOBOOT or X1:"
      assert_text "Go: press RESET twice, quickly."
      assert_text "Bravo: unplug it, hold its button, plug it back in, and release once the LED above the button turns white."
      assert_no_text "SoftRF"
      assert_no_text "MeshCore"
      screen "58-install-by-hand"
    end
  end

  test "a Go or an X1 already in its bootloader goes straight to its drive, named for its product" do
    in_range
    plugged_in a_meshtastic_go(mode: "bootloader")
    with_installers do
      visit "/briefing/setup"
      click_button "It is plugged in"
      assert_text "Go shows a USB drive named TECHOBOOT. Choose that drive in the next window, then let Briefing save to it.", wait: 1
      assert_no_text "press RESET"
      screen "54-already-bootloader"

      visit "/briefing/setup"
      page.execute_script("fakeUsb.plug(#{a_meshtastic_bravo(mode: "bootloader").to_json})")
      click_button "It is plugged in"
      assert_text "Bravo shows a USB drive named X1. Choose that drive in the next window, then let Briefing save to it.", wait: 1
      assert_no_text "unplug it"
      screen "57-x1-already-bootloader"
      assert_equal 0, page.evaluate_script("fakeUsb.restarts")
    end
  end

  test "a closed port chooser says what to check, and offers Bluetooth for a unit already running skyBlip" do
    in_range a_go
    plugged_in a_meshtastic_go(mode: "skyblip")
    with_installers do
      visit "/briefing/setup"
      click_button "It is plugged in"
      assert_selector ".unit-message", text: "Nothing listed? Switch the device on and try another cable: many USB-C cables only charge. A unit already running older skyBlip firmware connects over Bluetooth."
      screen "51-port-closed"

      click_button "It is switched on nearby"
      assert_current_path "/briefing/devices/go-00012a"
      assert_selector ".fleet-unit", text: /is out|up to date|needs its firmware/, wait: 15
    end
  end

  test "a closed port chooser with nothing plugged in points to the hardware and prices" do
    in_chrome_on "Windows"
    in_range
    plugged_in nil
    with_installers do
      visit "/briefing/setup"
      assert_no_link "See the hardware and prices"
      click_button "It is plugged in"
      assert_selector ".unit-message", text: "Nothing listed?"
      within(".unit-message") { assert_text "No Go or Bravo yet? See the hardware and prices" }
      screen "51-port-closed-no-device"

      click_link "See the hardware and prices"
      assert_current_path "/buy"
    end
  end

  test "Chrome on Linux says what to set up once per computer, and where the drive is" do
    in_chrome_on "Linux"
    in_range
    plugged_in a_meshtastic_go
    with_installers do
      visit "/briefing/setup"
      assert_selector "details.setup-linux:not([open])"
      within ".setup-linux" do
        find("summary", text: "On Linux? Port and drive permissions").click
        assert_button text: /sudo usermod -aG dialout \$USER\s+Copy/
        assert_button text: /sudo usermod -aG uucp \$USER\s+Copy/
        assert_button text: /sudo snap connect chromium:removable-media\s+Copy/
        assert_no_text "Turn on Web Bluetooth"
      end
      screen "54-linux-start"

      click_button "It is plugged in"
      assert_text "Not in the window? Open the drive once in your file manager so Linux mounts it"
      click_button "Choose the drive"
      click_button "Connect to verify"
      assert_text "Name your aircraft."
    end
  end

  test "Chrome on Linux without Web Bluetooth is told to turn it on first, and where to connect after the restart" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in a_meshtastic_go
    with_installers do
      visit "/briefing/setup"
      within(".setup-linux") { assert_text "Turn on Web Bluetooth with the steps on this page first. Chrome restarts to apply it" }
      find(".bluetooth-check-summary").click
      assert_selector ".bluetooth-check [data-check=flag]", text: "To do"
      screen "55-linux-start-without-web-bluetooth"

      click_button "It is plugged in"
      click_button "Choose the drive"
      assert_text "This computer cannot connect to Go 3F2A. Finish the setup on an Android phone."
      assert_text "Or turn on Web Bluetooth with the steps on this page. Once Chrome has restarted, open Your devices and connect it from there."
      assert_no_button "Connect to verify"
    end
  end

  test "Chrome on Linux without an adapter installs, then connects as soon as the adapter is back" do
    in_chrome_on "Linux"
    in_range adapter: false
    plugged_in a_meshtastic_go
    with_installers do
      visit "/briefing/setup"
      within(".setup-linux") { assert_no_text "Turn on Web Bluetooth" }
      click_button "It is plugged in"
      click_button "Choose the drive"
      assert_text "Or turn on Bluetooth with the steps on this page, and Connect to verify appears here."
      assert_no_button "Connect to verify"
      screen "56-linux-installed-without-adapter"

      page.execute_script("fakeFleet.plugAdapter(true)")
      assert_text "Choose activate 3F2A skyBlip in the list."
      click_button "Connect to verify"
      assert_text "Name your aircraft."
    end
  end

  test "a port Linux will not open names the group to join" do
    in_chrome_on "Linux"
    in_range
    plugged_in a_meshtastic_go(refusesOpen: true)
    with_installers do
      visit "/briefing/setup"
      assert_selector "details.setup-linux:not([open])"
      click_button "It is plugged in"
      assert_selector ".unit-message", text: "or Linux does not let this browser open it. Close any program using it. If none is, run sudo usermod -aG dialout $USER in a terminal"
      assert_selector "details.setup-linux[open]"
      assert_button text: /sudo usermod -aG uucp \$USER\s+Copy/
      assert_button "It is plugged in"
      screen "53-port-linux"
    end
  end

  test "a port Windows will not open says another program holds it" do
    in_chrome_on "Windows"
    in_range
    plugged_in a_meshtastic_go(refusesOpen: true)
    with_installers do
      visit "/briefing/setup"
      click_button "It is plugged in"
      assert_selector ".unit-message", text: "Another program is using the device. Close it, then try again."
      assert_no_text "dialout"
      assert_no_selector ".setup-linux"
    end
  end

  test "a computer without Bluetooth installs over USB, then hands the unit to a phone through a code, and keeps it there when the pilot comes back" do
    in_chrome_on "Windows"
    in_range adapter: false
    plugged_in a_meshtastic_go
    with_installers do
      visit "/briefing/setup"
      assert_text "Bluetooth is off or missing on this computer. You can install from it, then finish on an Android phone with the code shown at the last step."
      screen "60-no-bluetooth-start"

      click_button "It is plugged in"
      click_button "Choose the drive"
      assert_text "This computer cannot connect to Go 3F2A. Finish the setup on an Android phone."
      assert_text "Choose activate 3F2A skyBlip in the list. A new Go asks for one press on its button."
      assert_selector ".setup-handoff img[src^='/briefing/setup/handoff?installed=go&tag=3f2a&build='][alt='Code that opens this setup on your phone']"
      assert_text "Or turn on Bluetooth with the steps on this page, and Connect to verify appears here."
      assert_no_button "Connect to verify"
      assert_no_button "Continue here"
      assert_equal({ "product" => "go", "cause" => "adapter" }, journaled("installer.handed_off").payload.slice("product", "cause"))
      screen "61-no-bluetooth-handoff"

      visit "/briefing/tools"
      visit "/briefing/setup"
      assert_selector ".setup-handoff img[src^='/briefing/setup/handoff?installed=go&tag=3f2a&build=']"
      assert_equal "tab", journaled("installer.resumed").payload["from"]
      click_button "Install another device"
      assert_text "Go 3F2A restarted as a USB drive named TECHOBOOT."
    end
  end

  test "a Go that can report its build but cannot send the registration offers a phone after a reconnect" do
    in_range a_new_go(mtu: 100)
    with_installers do
      visit "/briefing/setup?installed=go&tag=3f2a&build=0.1.0%2B1000"
      click_button "Connect to verify"
      assert_text "The Bluetooth link cannot carry the data needed to activate."
      assert_no_button "Continue on an Android phone"
      click_button "Try again"
      click_button "Continue on an Android phone"
      assert_selector "img[src='/briefing/setup/handoff?installed=go&tag=3f2a']"
      assert_equal false, page.evaluate_script("#{unit("3F2A skyBlip")}.connected")
      assert_equal "register", journaled("activation.noticed").payload["last_command"]
      screen "65-setup-activation-phone-handoff"
    end
  end

  test "a phone that opens the code connects the unit a computer installed, activates it with a press, and names the aircraft" do
    in_chrome_on "Android", mobile: true
    in_range a_new_go
    with_installers do
      visit "/briefing/setup?installed=go&tag=3f2a"
      assert_text "skyBlip is installed on Go 3F2A. Connect it from this phone to finish the setup."
      assert_text "Choose activate 3F2A skyBlip in the list."
      assert_selector ".setup-steps [aria-current=step]", text: "Connect"
      assert_no_button "Install another device"
      screen "62-phone-from-code"

      click_button "Connect"
      assert_text "Press the Go's button to activate it."
      page.execute_script("#{unit("3F2A skyBlip")}.press()")
      assert_text "Name your aircraft."
      assert_equal 3, Unit.find_by!(device_id: vectors["device_id"]).serial
      assert_equal [ [ { "name" => "activate 3F2A skyBlip" }, { "namePrefix" => "skyBlip Go" } ] ], page.evaluate_script("fakeFleet.asked")
      assert_equal({ "product" => "go", "from" => "code" }, journaled("installer.resumed").payload.slice("product", "from"))
    end
  end

  test "a Go whose link drops while its glass asks offers Try again, relinks, activates, renames and saves aircraft" do
    in_chrome_on "Android", mobile: true
    in_range a_new_go
    with_installers do
      visit "/briefing/setup?installed=go&tag=3f2a"
      click_button "Connect"
      assert_text "Press the Go's button to activate it."
      page.execute_script("#{unit("3F2A skyBlip")}.drop(0x13)")
      assert_text "The connection dropped. Bring the device closer and reconnect. Activate again."
      screen "69-setup-link-lost"

      click_button "Try again"
      assert_text "Press the Go's button to activate it."
      page.execute_script("#{unit("3F2A skyBlip")}.press()")
      assert_text "Name your aircraft."
      assert_equal 3, Unit.find_by!(device_id: vectors["device_id"]).serial

      fill_in "Callsign", with: "F-CABC"
      click_button "Apply"
      assert_text "Go 000003 is ready. Its settings stay on its page."
      assert_link "Open Go 000003", href: "/briefing/devices/go-000003"
      assert_equal "F-CABC", page.evaluate_script("#{unit("Go 000003")}.stored.callsign")
      assert_equal({ "reason" => "link_lost", "automatic" => false, "last_command" => "register" }, journaled("activation.retried").payload)
      assert_equal({ "reason" => "central_closed", "code" => 19 }, journaled("device.drop_reported").payload)
      assert_equal true, journaled("installer.finished").payload["saved"]
    end
  end

  test "a USB-installed Go whose link drops before the glass asks relinks on its own, keeps trust, renames and saves aircraft" do
    in_range
    plugged_in a_meshtastic_go(unit: a_new_go(dropOn: "register"))
    with_installers do
      visit "/briefing/setup"
      click_button "It is plugged in"
      click_button "Choose the drive"
      click_button "Connect to verify"
      assert_text "Name your aircraft.", wait: 6
      assert_no_selector ".glass-prompt:not([hidden])"
      assert_equal 3, Unit.find_by!(device_id: vectors["device_id"]).serial

      fill_in "Callsign", with: "F-AUTO"
      click_button "Apply"
      assert_text "Go 000003 is ready. Its settings stay on its page."
      assert_link "Open Go 000003", href: "/briefing/devices/go-000003"
      assert_equal "F-AUTO", page.evaluate_script("#{unit("Go 000003")}.stored.callsign")
      assert_equal({ "reason" => "link_lost", "automatic" => true, "last_command" => "register" }, journaled("activation.retried").payload)
      assert_equal({ "reason" => "timeout", "code" => 8 }, journaled("device.drop_reported").payload)
      assert_equal true, journaled("installer.finished").payload["saved"]
    end
  end

  test "a Go refused on its glass offers Reconnect, and asks again on the new link" do
    in_chrome_on "Android", mobile: true
    in_range a_new_go
    with_installers do
      visit "/briefing/setup?installed=go&tag=3f2a"
      click_button "Connect"
      assert_text "Press the Go's button to activate it."
      page.execute_script("#{unit("3F2A skyBlip")}.refuse()")
      assert_text "Refused on the Go. Reconnect, then activate again."
      screen "71-setup-refused-on-glass"
      assert_no_button "Try again"

      click_button "Reconnect"
      assert_text "Press the Go's button to activate it."
      page.execute_script("#{unit("3F2A skyBlip")}.press()")
      assert_text "Name your aircraft."
      assert_equal 3, Unit.find_by!(device_id: vectors["device_id"]).serial
      assert_equal 1, page.evaluate_script("fakeFleet.asked.length")
    end
  end

  test "a Go the server refused asks the server again on Try again, and activates with no second press, since the first one trusted the browser" do
    in_chrome_on "Android", mobile: true
    in_range a_new_go
    Activation::Cap.current.update!(new_units_per_day: 1)
    units(:bound).update!(activated_at: Time.current)
    with_installers do
      visit "/briefing/setup?installed=go&tag=3f2a"
      click_button "Connect"
      assert_text "Press the Go's button to activate it."
      page.execute_script("#{unit("3F2A skyBlip")}.press()")
      assert_text "skyblip.eu reached its daily limit for new device activations. Try again tomorrow."
      screen "70-setup-server-refused"

      Activation::Cap.current.update!(new_units_per_day: 2)
      click_button "Try again"
      assert_text "Name your aircraft."
      assert_equal 3, Unit.find_by!(device_id: vectors["device_id"]).serial
    end
  end

  test "a tablet whose browser has Web Serial connects a unit installed from a computer, and activates a new Go on the page" do
    in_chrome_on "Android"
    in_range a_new_go
    with_installers do
      visit "/briefing/setup"
      assert_text "Switch the device on, then connect it from here. A new device installs from a computer first."
      assert_no_button "It is plugged in"
      screen "63-phone"

      click_button "It is switched on nearby"
      assert_text "Press the Go's button to activate it."
      page.execute_script("#{unit("3F2A skyBlip")}.press()")
      assert_text "Name your aircraft."
      assert_current_path "/briefing/setup"
    end
  end

  test "an iPhone that opens the code is told where the setup goes on, with the link to copy" do
    page.driver.browser.page.command("Page.addScriptToEvaluateOnNewDocument", source: <<~JS)
      Object.defineProperty(navigator, 'userAgentData', { value: undefined });
      Object.defineProperty(navigator, 'userAgent', { value: 'Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Mobile/15E148 Safari/604.1' });
    JS
    without_web_bluetooth
    with_installers do
      visit "/briefing/setup?installed=go&tag=3f2a"
      assert_text "skyBlip is installed on Go 3F2A, but this browser cannot connect to it. Open this page in Chrome on an Android phone, or go back to the computer that installed it."
      assert_button "Copy the link"
      assert_no_link "Install it by hand instead"
      assert_no_selector ".setup-steps"
      screen "64-iphone-from-code"
    end
  end

  test "a computer without Web Serial or Web Bluetooth offers Copy the link alongside Install it by hand instead" do
    in_firefox
    without_web_bluetooth
    with_installers do
      visit "/briefing/setup"
      assert_text "Installing over USB needs Chrome or Edge on a computer."
      assert_button "Copy the link"
      assert_link "Install it by hand instead"
      assert_no_selector ".setup-steps"
      screen "66-unsupported-computer"
    end
  end

  test "a phone without Web Bluetooth offers Copy the link alongside Install it by hand instead" do
    page.driver.browser.page.command("Page.addScriptToEvaluateOnNewDocument", source: <<~JS)
      Object.defineProperty(navigator, 'userAgentData', { value: undefined });
      Object.defineProperty(navigator, 'userAgent', { value: 'Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Mobile/15E148 Safari/604.1' });
    JS
    without_web_bluetooth
    without_web_serial
    with_installers do
      visit "/briefing/setup"
      assert_text "This browser cannot connect to your devices over Bluetooth."
      assert_button "Copy the link"
      assert_link "Install it by hand instead"
      assert_no_selector ".setup-steps"
      screen "67-unsupported-phone"
    end
  end

  test "a Go that does not answer Connect to verify is said not to answer, not to run the wrong firmware" do
    in_range a_new_go(answers: false)
    with_installers do
      visit "/briefing/setup?installed=go&tag=3f2a&build=0.1.0%2B1000"
      click_button "Connect to verify"
      assert_selector ".unit-message", text: "The device did not answer. Check it is switched on, close by, and not connected elsewhere or paired in Bluetooth settings, then connect again."
      assert_no_text "Briefing could not confirm the new firmware."
      assert_no_text "Connection Error"
      assert_equal({ "key" => "unreachable", "phase" => "connect" }, journaled("installer.noticed").payload.slice("key", "phase"))
      assert_equal({ "key" => "unreachable", "stage" => "gatt" }, journaled("device.noticed").payload.slice("key", "stage"))
    end
  end

  test "Continue here disables Connect to verify while connecting so a second click cannot race" do
    in_range a_new_go(answers: false)
    with_installers do
      visit "/briefing/setup?installed=go&tag=3f2a&build=0.1.0%2B1000"
      click_button "Connect to verify"
      assert_selector "[data-setup-target='androidCard']:not([hidden])"
      assert_button "Continue here"
      assert_button "Connect to verify"

      page.execute_script(<<~JS)
        const go = #{unit("3F2A skyBlip")};
        go.answers = true;
        const original = go.device.gatt.connect;
        go.device.gatt.connect = () => new Promise(resolve => { window.releaseConnect = () => resolve(original()); });
      JS
      click_button "Continue here"
      assert_button "Connect to verify", disabled: true
      assert_equal 2, page.evaluate_script("fakeFleet.asked.length")

      page.execute_script("window.releaseConnect()")
      assert_text "Press the Go's button to activate it."
      assert_equal 2, page.evaluate_script("fakeFleet.asked.length")
    end
  end

  test "a phone that cannot reach the new Go it chose says so on the phone's step" do
    in_chrome_on "Android", mobile: true
    in_range a_new_go(answers: false)
    with_installers do
      visit "/briefing/setup"
      click_button "It is switched on nearby"
      assert_selector ".unit-message", text: "The device did not answer. Check it is switched on, close by, and not connected elsewhere or paired in Bluetooth settings, then connect again."
    end
  end

  test "a Bravo whose link drops while it asks to store its address says so on the aircraft step" do
    in_chrome_on "Android", mobile: true
    in_range a_new_bravo
    with_installers do
      visit "/briefing/setup?installed=bravo&tag=5c1d"
      click_button "Connect"
      find("summary", text: "Know its address already? Enter it now").click
      fill_in "ADS-B address", with: "3c6586"
      click_button "Apply"
      assert_selector ".glass-prompt", visible: true
      page.execute_script("#{unit("Bravo 5C1D")}.drop()")
      assert_selector ".unit-message", text: "The connection dropped before the device applied it. Nothing changed. Set the aircraft later, on the device's page."
      click_button "Done"
      assert_text "Bravo 5C1D is ready."
    end
  end

  test "picking an already-running skyBlip on the channel page's cable install moves to the drive step instead of bouncing back to the device page" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in_skyblip a_go
    with_installers("github/development_installers") do
      visit "/briefing/setup?channel=development"
      click_button "It is plugged in"
      assert_current_path "/briefing/setup?channel=development"
      assert_text "Start the installer of Go"
      assert_button "Choose the drive"
    end
  end

  test "picking a running skyPost on /briefing/setup?channel=development explains the fixed station channel without crashing or entering the UF2 drive flow" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in_skyblip({
      name: "skyPost Deck 000020",
      product: "skypost",
      variant: "deck",
      address: 0x000020,
      bluetoothTag: 0x0a44,
      running: "0.8.5+3950",
      imu: "none",
      usbLink: true,
      stored: { station_name: "LFBD-MAST", wifi_ssid: "Clubhouse", relay_mode: "normal", feed_source: "ogn" },
      refuses: { browser_challenge: "unknown_command", protocols: "unknown_command", diagnostics: "unknown_command" }
    })
    with_installers("github/development_installers") do
      visit "/briefing/setup?channel=development"
      click_button "It is plugged in"
      assert_current_path "/briefing/setup?channel=development"
      assert_selector ".unit-message", text: "This is a skyPost ground station. Its bootloader sets its update track, so you cannot change it here."
      assert_no_button "Choose the drive"
      assert_button "It is plugged in"
      screen "05-setup-skypost-fixed-channel"
    end
  end

  test "after not_listed on Connect to verify, Continue here widens the Bluetooth chooser to the NUS service and finds a Go with a stale cached name" do
    in_range
    plugged_in a_meshtastic_go(mode: "bootloader", unit: a_new_go(name: "Meshtastic_3f2a"))
    with_installers do
      visit "/briefing/setup"
      click_button "It is plugged in"
      click_button "Choose the drive"
      click_button "Connect to verify"
      assert_selector ".unit-message", text: "Not in the list? Wait a few seconds, then connect again."
      assert_equal [ [ { "namePrefix" => "activate" }, { "namePrefix" => "skyBlip Go" } ] ], page.evaluate_script("fakeFleet.asked")

      click_button "Continue here"
      assert_text "Name your aircraft."
      assert_equal [
        { "namePrefix" => "activate" },
        { "namePrefix" => "skyBlip Go" },
        { "services" => [ "6e400001-b5a3-f393-e0a9-e50e24dcca9e" ] }
      ], page.evaluate_script("fakeFleet.asked.at(-1)")
    end
  end

  private
    def install_and_connect
      visit "/briefing/setup" unless page.current_path == "/briefing/setup"
      click_button "It is plugged in"
      click_button "Choose the drive"
      click_button "Connect to verify"
    end
end
