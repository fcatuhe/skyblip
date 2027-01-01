require "application_system_test_case"

class Briefing::DevicesTest < ApplicationSystemTestCase
  include ActiveJob::TestHelper

  CAPTURE = %w[
    15ffc80083886e6a5e4d3c12b80b0000edfeb004e5017a02
    1513000085886e6a3412dd00282300000000000000000000
    0d66000040f9a16a5e4d3c00c8050c00000000000104b903
    151300008d886e6a5e4d3c00ac0d00000000000000000000
    110000008e886e6a05000000000000000000000000000000
  ].join.freeze

  test "a first visit offers one thing, and a Go connected there opens on its settings" do
    in_range a_go
    on_the_shelf do
      visit "/briefing"
      assert_selector "h1", text: "Your skyBlip"
      assert_no_selector ".fleet-unit"
      screen "01-first-visit"

      click_button "Connect a device"
      assert_current_path "/briefing/devices/go-00012a"
      assert_selector ".unit-facts", text: "Connected · Bluetooth · 82 % · On the ground · 0.1.0+1000, development"
      assert_selector ".aircraft-row", text: /F-JXYZ\s*Light helicopter/
      assert_select "Alarm", selected: "Soft sound + visual"
      assert_selector ".fleet-unit.is-linked", text: "Go 00012A"
      assert_selector ".unit-banner", text: "0.1.0+1765 is out. Your device is running 0.1.0+1000."
      screen "02-device-connected"
    end
  end

  test "a unit on its cable says it charges, and a Bravo whose charge ended says it is charged" do
    in_range a_bravo(battery: nil, charging: true)
    on_the_shelf do
      connect_device
      assert_selector ".unit-facts", text: "Connected · Bluetooth · Charging"
      screen "05a-bravo-charging"
      page.execute_script("Object.assign(#{unit("3F2A")}, { charging: false, charged: true }).status()")
      assert_selector ".unit-facts", text: "Connected · Bluetooth · Charged"
      screen "05b-bravo-charged"
    end
  end

  test "a device this browser met waits on Home after a reload, with what it last read on its page, and connects from there" do
    in_range a_go
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_selector ".unit-banner", text: "0.1.0+1765 is out."

      visit "/briefing"
      assert_selector "h1", text: "Your devices"
      assert_selector ".fleet-unit", text: /Go 00012A\s*F-JXYZ · Not connected · last read [^\n]*\n0.1.0\+1765 is out/
      assert_selector ".fleet-set-up.button-app--quiet", text: "Add a device"
      screen "03-home-remembered"

      click_link "Go 00012A"
      assert_selector ".unit-last", text: /Aircraft\s*F-JXYZ/
      assert_selector ".unit-banner", text: "0.1.0+1765 is out. Your device is running 0.1.0+1000."
      assert_no_link "Update"
      screen "04-device-not-connected"

      within(".unit") { click_button "Connect" }
      assert_selector ".aircraft-row", text: "F-JXYZ"
      assert_equal [ [ { "name" => "skyBlip Go 00012A" }, { "name" => "skyBlip Go+ 00012A" } ] ], page.evaluate_script("fakeFleet.asked")
    end
  end

  test "a Go and a Bravo stay connected side by side, each on its own screen" do
    in_range a_go, a_bravo
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_selector ".aircraft-row", text: "F-JXYZ"

      page.execute_script("fakeFleet.pick = 'skyBlip Bravo 3F2A'")
      within(".fleet--rail") { click_button "Connect a device" }
      assert_current_path "/briefing/devices/bravo-3f2a"
      assert_selector ".fleet-unit.is-linked", count: 2
      assert_selector ".aircraft-row", text: "No ADS-B address"
      assert_no_button "Use"
      assert_select "Alarm", selected: "Soft sound + visual"
      screen "05-go-and-bravo"

      click_link "Go 00012A"
      assert_selector ".aircraft-row", text: "F-JXYZ"
      assert_selector ".fleet-unit.is-linked", count: 2
    end
  end

  test "a settings change is saved after a press on the glass, and the page shows what the device stored" do
    in_range a_go
    on_the_shelf do
      connect_device
      select "Loud sound + visual", from: "Alarm"
      select "Cable, with the master switch", from: "Power"
      assert_button "Apply 2 changes"
      screen "06-settings-edited"

      click_button "Apply 2 changes"
      assert_glass "SETTINGS"
      assert_selector ".glass-prompt canvas.glass[aria-label*='CANCELS IN 30 S.'], .glass-prompt canvas.glass[aria-label*='CANCELS IN 29 S.']"
      assert_selector ".glass-prompt canvas.glass[aria-label$='PUSH TO ACCEPT. TOUCH THE PAD TO CANCEL.']"
      assert_selector ".glass-press", text: "Press the Go's button."
      assert_selector ".glass-seconds", text: /\A(30|29)\z/
      assert_no_select "Alarm"
      assert_no_selector ".aircraft-row"
      screen "07-glass-asking"

      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".unit-message", text: "Applied on the device."
      assert_select "Alarm", selected: "Loud sound + visual"
      assert_select "Power", selected: "Cable, with the master switch"
      assert_equal({ "alarm" => "loud", "power_switch" => "cable" }, page.evaluate_script("#{unit("00012A")}.staged"))
      screen "08-settings-saved"
    end
  end

  test "back to defaults fills the settings with the firmware's values, never the aircraft, and Apply sends them" do
    in_range a_go
    on_the_shelf do
      connect_device
      click_button "Back to defaults (1)"
      assert_select "Alarm", selected: "Loud sound + visual"
      click_button "Apply 1 change"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".unit-message", text: "Applied on the device."
      assert_equal({ "alarm" => "loud" }, page.evaluate_script("#{unit("00012A")}.staged"))
      assert_selector ".aircraft-row", text: "F-JXYZ"
      assert_no_selector "[data-settings-target=reset]"
    end
  end

  test "a Go whose screen fades unpowered defaults to a constantly powered screen, and back to defaults picks it" do
    in_range a_go(stored: { aircraft_type: 3, units: "nautical", callsign: "F-JXYZ", aircraft_address: 0, alarm: "loud", flarm_id: 0, power_switch: "button", panel_drive: "standard" }, defaults: { panel_drive: "held" })
    on_the_shelf do
      connect_device
      assert_select "Screen", selected: "Standard"
      assert_text "Choose Constantly powered if the picture fades or blinks after each update."
      assert_selector ".field-default", text: "Default: Constantly powered"
      screen "11e-go-screen"

      click_button "Back to defaults (1)"
      assert_select "Screen", selected: "Constantly powered"
      assert_button "Apply 1 change"
    end
  end

  test "a press that refuses holds every question until a reconnect, which needs no chooser" do
    in_range a_go
    on_the_shelf do
      connect_device
      select "Loud sound + visual", from: "Alarm"
      click_button "Apply 1 change"
      assert_selector ".glass-prompt"
      page.execute_script("#{unit("00012A")}.refuse()")
      assert_selector ".unit-notes", text: "Refused on the device. Nothing changed. Reconnect before the device can ask again."
      assert_no_selector ".unit-message"
      assert_no_button "Apply 1 change"
      assert_no_selector ".unit-banner"
      screen "09-refused-on-device"

      within(".unit-settings") { click_button "Reconnect" }
      assert_no_selector ".unit-notes", text: "It asks nothing more"
      assert_button "Apply", disabled: true
      assert_equal 1, page.evaluate_script("fakeFleet.asked.length")
    end
  end

  test "a save a press allowed trusts this browser, which then saves with no prompt and lists the trusted browsers" do
    in_range a_go(browsers: [ { id: "0102030405060708", label: "Edge on Windows" } ])
    on_the_shelf do
      connect_device
      assert_no_selector "[data-unit-target=browsersRow]"
      select "Loud sound + visual", from: "Alarm"
      click_button "Apply 1 change"
      assert_selector ".glass-remembers", text: "Allowing it also adds this browser to the trusted list"
      screen "15-glass-trusts"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".unit-message", text: "Applied on the device."

      click_link "Trusted browsers"
      within("[data-browsers-target=section]") do
        assert_selector "li", count: 2
        assert_selector "li", text: "Edge on Windows"
        assert_selector "li", text: "· this browser"
      end
      screen "16-trusted-browsers"

      click_link "Back to skyBlip Go 00012A"
      select "Soft sound + visual", from: "Alarm"
      click_button "Apply 1 change"
      assert_selector ".unit-message", text: "Applied on the device."
      assert_no_selector ".glass-prompt"

      click_link "Trusted browsers"
      click_button "Forget the other browsers"
      within("[data-browsers-target=section]") { assert_selector "li", count: 1, text: "this browser" }
      assert_no_button "Forget the other browsers"
      assert_equal 1, page.evaluate_script("#{unit("00012A")}.browsers.length")
    end
  end

  test "a trusted browser changes settings in flight, and the notes say updates wait for the landing" do
    in_range a_go
    on_the_shelf do
      connect_device
      select "Loud sound + visual", from: "Alarm"
      click_button "Apply 1 change"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".unit-row", text: /Trusted browsers\s*1/

      page.execute_script("#{unit("00012A")}.takeOff()")
      assert_selector ".unit-notes", text: "This browser can still change the device's settings. Other actions are available again after landing."
      screen "17-trusted-airborne"
      select "Soft sound + visual", from: "Alarm"
      click_button "Apply 1 change"
      assert_selector ".unit-message", text: "Applied on the device."
      assert_equal "soft", page.evaluate_script("#{unit("00012A")}.stored.alarm")
    end
  end

  test "a device in flight holds every change until it lands" do
    in_range a_go
    on_the_shelf do
      connect_device
      page.execute_script("#{unit("00012A")}.takeOff()")
      assert_selector ".unit-facts", text: "Airborne"
      assert_selector ".unit-notes", text: "Changes are available again after landing."
      assert_selector "fieldset[disabled]"
      assert_button "Locked in flight", disabled: true
      screen "10-airborne"

      page.execute_script("#{unit("00012A")}.land()")
      assert_no_selector "fieldset[disabled]"
    end
  end

  test "a Bravo in flight locks its capture too, and offers no stop" do
    in_range a_bravo
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      assert_select "Profile"
      page.execute_script("#{unit("3F2A")}.takeOff()")
      assert_selector ".unit-facts", text: "Airborne"
      within("[data-diagnostics-target=capture]") do
        assert_button "Locked in flight", disabled: true
        assert_no_button "Stop the capture"
      end

      page.execute_script("#{unit("3F2A")}.land()")
      within("[data-diagnostics-target=capture]") { assert_button "Arm", disabled: false }
    end
  end

  test "a Bravo asks with its lamp, since it has no glass, and is never said to need activation" do
    in_range a_bravo
    on_the_shelf do
      connect_device
      assert_current_path "/briefing/devices/bravo-3f2a"
      select "Loud sound + visual", from: "Alarm"
      click_button "Apply 1 change"
      assert_selector ".glass-lamp", text: /The LED above the button blinks green fast.\s+With no press, it refuses after thirty seconds./
      assert_selector ".glass-lamp svg[role=img][aria-label='A skyBlip Bravo, its round button marked press and the LED just above it marked.']", text: /Press\s+LED/
      assert_selector ".glass-lamp .lamp.lamp--green"
      assert_selector ".glass-press", text: "Press the Bravo's button."
      assert_no_selector ".glass"
      assert_no_text "Not activated"
      screen "11-bravo-lamp"
    end
  end

  test "a Bravo arms and stops a capture with a press on its lamp" do
    in_range a_bravo
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      select "Power run", from: "Profile"
      click_button "Arm"
      assert_selector ".glass-lamp", text: "The LED above the button blinks green fast."
      assert_selector ".glass-press", text: "Press the Bravo's button."
      assert_no_select "Profile"
      assert_equal "power_run", page.evaluate_script("#{unit("3F2A")}.capture")

      page.execute_script("#{unit("3F2A")}.press()")
      assert_selector ".unit-message.is-good", text: "Armed. The LED blinks twice every 3 s"
      assert_selector "[data-diagnostics-target=captureState]", text: "Recording a Power run capture for 1 min"
      assert_no_select "Profile"
      assert_no_button "Arm"

      click_button "Stop the capture"
      page.execute_script("#{unit("3F2A")}.press()")
      assert_selector ".unit-message.is-good", text: "Stopped. The LED is back to its single blink."
      assert_equal false, page.evaluate_script("#{unit("3F2A")}.capturing")
      assert_select "Profile"
      assert_no_button "Stop the capture"
    end
  end

  test "a Bravo offers a Mode S capture and says what it keeps, and a Go does not" do
    in_range a_bravo
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      within("[data-diagnostics-target=capture]") do
        assert_selector "[data-diagnostics-target=captureState]", text: "A Mode S capture keeps about 4 h."
        select "Mode S", from: "Profile"
        click_button "Arm"
      end
      assert_equal "mode_s", page.evaluate_script("#{unit("3F2A")}.capture")
    end
  end

  test "a Go says what a capture costs, asks for it on its glass, and says it records" do
    in_range a_go
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      assert_selector "h1", text: "Diagnostics"
      screen "18-diagnostics"
      within("[data-diagnostics-target=capture]") do
        assert_selector "[data-diagnostics-target=captureState]",
          text: "Nothing is recording. A full capture keeps 32 min, a power run or a flight run 120 h. Starting one erases 3 stored flights."
        assert_no_button "Stop the capture"
        select "Power run", from: "Profile"
        click_button "Arm"
      end
      assert_glass "CAPTURE"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector "[data-diagnostics-target=captureState]",
        text: /\ARecording a Power run capture for 1 min, started \d\d:\d\d\. 960 records at the last read\. The device keeps the last 120 h of it\.\z/
      assert_no_button "Arm"
      assert_button "Stop the capture"
      assert_no_button "Fetch and send"
      assert_no_button "Fetch and download"
    end
  end

  test "a capture that runs when the page connects says which, and offers only its stop" do
    in_range a_bravo(capturing: true, capture: "power_run")
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      within("[data-diagnostics-target=capture]") do
        assert_selector "[data-diagnostics-target=captureState]", text: "Recording a Power run capture for 1 min, started"
        assert_no_select "Profile"
        assert_no_button "Arm"
        assert_button "Stop the capture", disabled: false
      end
    end
  end

  test "a stopped capture is fetched off the device and sent to skyBlip, under the browser's support code" do
    in_range a_go(diagnostics: [ { session: 1_785_628_800, records: CAPTURE, closed: true } ])
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      assert_text "a full or Mode S capture 13 months and a power run or a flight run 25 months"
      click_button "Fetch and send"
      assert_selector ".unit-message.is-good", text: /Sent. Give your support code \w{4}-\w{4} when you write to us./
      capture = Capture.sole
      assert_equal [ "go-00012a", 1_785_628_800, 5, "full" ], [ capture.device, capture.session, capture.records, capture.profile ]
      assert_match(/\A[0-9A-HJKMNP-TV-Z]{8}\z/, capture.browser)
    end
  end

  test "a stopped capture is fetched off the device and downloaded as NDJSON without sending it to skyBlip" do
    in_range a_go(diagnostics: [ { session: 1_785_628_800, records: CAPTURE, closed: true } ])
    Dir.mktmpdir do |downloads|
      page.driver.browser.command("Browser.setDownloadBehavior", behavior: "allow", downloadPath: downloads)
      on_the_shelf do
        connect_device
        click_link "Diagnostics"
        click_button "Fetch and download"
        assert_selector ".unit-message.is-good", text: "Downloaded diagnostics-1785628800.ndjson."
        screen "18b-diagnostics-downloaded"
        file = Pathname(downloads).join("diagnostics-1785628800.ndjson")
        page.document.synchronize { raise Capybara::ExpectationNotMet, "no file downloaded" unless file.exist? && file.size > 0 }
        lines = file.read.lines.map { JSON.parse(it) }
        assert_equal 6, lines.size
        assert_equal "session", lines.first["type"]
        assert_equal 1_785_628_800, lines.first["session"]
        assert_equal 0, Capture.count
      end
    end
  end

  test "downloading when the device holds no capture says so beside the download button" do
    in_range a_go
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      click_button "Fetch and download"
      within("[data-diagnostics-target=captureSendSection]") do
        assert_selector ".unit-message", text: "The device holds no capture."
      end
      screen "18c-diagnostics-empty"
      assert_equal 0, Capture.count
    end
  end

  test "a report sends the device's dump to skyBlip, and says the support code" do
    in_range a_go
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      click_button "Send a report"
      assert_selector ".unit-message.is-good", text: /Sent. Give your support code \w{4}-\w{4} when you write to us./
      report = journaled("device.diagnosed")
      assert_equal 170, report.payload.dig("dump", "capture", "takes_sectors")
      assert_equal "go-00012a", report.device
    end
  end

  test "a Bravo connected once is recorded on skyBlip, with the firmware it runs and no serial" do
    in_range a_bravo(deviceId: "5b5b5b5b5b5b5b5b")
    perform_enqueued_jobs do
      on_the_shelf do
        visit "/briefing"
        page.execute_script("fakeFleet.pick = 'skyBlip Bravo 3F2A'")
        click_button "Connect a device"
        assert_current_path "/briefing/devices/bravo-3f2a"
        unit = page.document.synchronize { Unit.find_by(device_id: "5b5b5b5b5b5b5b5b") || raise(Capybara::ExpectationNotMet, "no unit was recorded") }
        assert_equal [ "bravo", "bravo-3f2a", nil ], [ unit.product, unit.slug, unit.serial ]
        assert_equal [ [ "0.1.0+40", "read" ] ], unit.firmwares.pluck(:version, :source)
        assert_selector ".unit-row", text: /is out|up to date/, wait: 15
      end
    end
  end

  test "a capture refused on Bravo's button arms nothing, and asks nothing more until a reconnect" do
    in_range a_bravo
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      click_button "Arm"
      assert_selector ".glass-lamp"
      page.execute_script("#{unit("3F2A")}.refuse()")
      assert_selector ".unit-notes", text: "Refused on the device. Nothing changed. Reconnect before the device can ask again."
      assert_no_button "Arm"
      assert_equal false, page.evaluate_script("Boolean(#{unit("3F2A")}.capturing)")
    end
  end

  test "the ADS-B address is typed in hex, and half an address is never sent" do
    in_range a_go
    on_the_shelf do
      connect_device
      within(".aircraft-row", text: "F-JXYZ") { click_button "Edit" }
      fill_in "ADS-B address", with: "3C65"
      within(".aircraft-editor") { click_button "Apply" }
      assert_selector "#aircraft-address:invalid"
      assert_nil page.evaluate_script("#{unit("00012A")}.staged ?? null")

      fill_in "ADS-B address", with: "3c6586"
      within(".aircraft-editor") { click_button "Apply" }
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".aircraft-row", text: /F-JXYZ\s*Light helicopter · ADS-B 3C6586/
      assert_no_selector ".aircraft-editor"
      assert_equal({ "aircraft_address" => 0x3C6586 }, page.evaluate_script("#{unit("00012A")}.staged"))
    end
  end

  test "a Bravo proposes the transponder it hears as its ADS-B address, and a press stores it" do
    in_range a_bravo(heard: { own_transponder: 0x3A4B5C, own_transponder_callsign: "F-JABC", own_transponder_category: 4 })
    on_the_shelf do
      connect_device
      assert_selector ".unit-heard-title", text: "Bravo hears Glider · F-JABC · ADS-B 3A4B5C."
      assert_equal [ [ "ADS-B address", "none", "3A4B5C" ] ], heard_rows
      screen "11a-bravo-hears"

      click_button "Use this value"
      assert_selector ".glass-press", text: "Press the Bravo's button."
      page.execute_script("#{unit("3F2A")}.press()")
      assert_selector ".unit-message", text: "Applied on the device."
      assert_equal({ "aircraft_address" => 0x3A4B5C }, page.evaluate_script("#{unit("3F2A")}.staged"))
      assert_selector ".aircraft-row", text: "ADS-B 3A4B5C"
      assert_selector ".unit-heard-title", text: "Bravo hears Glider · F-JABC · ADS-B 3A4B5C, as set."
      assert_no_selector ".unit-heard-changes"
      assert_no_button "Use this value"
    end
  end

  test "a Go without the list takes what its Bravo hears on the ground, as its AIRCRAFT menu does, and nothing in flight" do
    in_range a_go(heard: { own_transponder: 0x3A4B5C, own_transponder_callsign: "F-JABC", own_transponder_category: 4 })
    on_the_shelf do
      connect_device
      assert_selector ".unit-heard-title", text: "Bravo hears Glider · F-JABC · ADS-B 3A4B5C."
      assert_equal [ [ "Aircraft type", "Light helicopter", "Glider" ], [ "Callsign", "F-JXYZ", "F-JABC" ], [ "ADS-B address", "none", "3A4B5C" ] ], heard_rows

      page.execute_script("window.heardRow = document.querySelector('.unit-heard-changes tbody tr')")
      page.execute_script("Object.assign(#{unit("00012A")}, { battery: 83 }).status()")
      assert_selector ".unit-facts", text: "83 %"
      assert page.evaluate_script("window.heardRow.isConnected")
      screen "11c-go-hears"

      click_button "Use these values"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".aircraft-row", text: /F-JABC\s*Glider · ADS-B 3A4B5C/
      assert_equal({ "aircraft_type" => 4, "callsign" => "F-JABC", "aircraft_address" => 0x3A4B5C }, page.evaluate_script("#{unit("00012A")}.staged"))
      assert_selector ".unit-heard-title", text: "Bravo hears Glider · F-JABC · ADS-B 3A4B5C, as set."

      page.execute_script("#{unit("00012A")}.takeOff()")
      assert_selector ".unit-facts", text: "Airborne"
      assert_no_selector ".unit-heard"
    end
  end

  test "a Go without the list takes the FLARM it hears aboard as its FLARM ID, as its FLARM menu does, and nothing in flight" do
    in_range a_go(heard: { own_flarm: 0xDD1234 })
    on_the_shelf do
      connect_device
      assert_selector ".unit-heard-title", text: "Your Go hears FLARM DD1234 aboard."
      screen "11d-go-hears-flarm"

      click_button "Use this ID"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".unit-heard-title", text: "Your Go hears FLARM DD1234 aboard, as set."
      assert_selector ".aircraft-row", text: "FLARM DD1234"
      assert_no_button "Use this ID"
      assert_equal({ "flarm_id" => 0xDD1234 }, page.evaluate_script("#{unit("00012A")}.staged"))

      page.execute_script("#{unit("00012A")}.takeOff()")
      assert_selector ".unit-facts", text: "Airborne"
      assert_no_selector ".unit-heard-title", text: "FLARM"
    end
  end

  test "a Go with no buzzer and no haptic offers its alarm as off or visual only" do
    in_range a_go(sounds: false, stored: { aircraft_type: 3, units: "nautical", callsign: "F-JXYZ", aircraft_address: 0, alarm: "visual" })
    on_the_shelf do
      connect_device
      assert_select "Alarm", selected: "Visual only"
      offered = "[...document.querySelectorAll('#unit-alarm option')].filter(option => !option.disabled).map(option => option.value)"
      assert_equal %w[off visual], page.evaluate_script(offered)
      screen "11b-go-visual-only"
    end
  end

  test "a Bravo paired with a Go shows its alarm as set on its Go, and never sends it" do
    in_range a_bravo(goAlarm: "soft")
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_current_path "/briefing/devices/bravo-3f2a"
      assert_select "Alarm", selected: "Soft sound + visual", disabled: true
      assert_text "Your Go's ALARM row sets it for both units."
      assert_equal "unit-alarm-set-on-go", find_field("Alarm", disabled: true)["aria-describedby"]
      assert_equal "0.55", page.evaluate_script("getComputedStyle(document.getElementById('unit-alarm')).opacity")
      assert_equal "1", page.evaluate_script("getComputedStyle(document.getElementById('unit-alarm-set-on-go')).opacity")
      screen "11c-bravo-alarm-set-on-go"
      within(".aircraft-row") { click_button "Edit" }
      fill_in "ADS-B address", with: "3C6586"
      within(".aircraft-editor") { click_button "Apply" }
      assert_selector ".glass-press", text: "Press the Bravo's button."
      assert_equal({ "aircraft_address" => 0x3C6586 }, page.evaluate_script("#{unit("3F2A")}.staged"))
    end
  end

  test "a Bravo is switched to cable mode from its settings, with a press on its button" do
    in_range a_bravo
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_current_path "/briefing/devices/bravo-3f2a"
      assert_select "Power", selected: "Button"
      assert_text "With Cable, the device starts when USB power comes on"
      select "Cable, with the master switch", from: "Power"
      screen "11d-bravo-power-cable"
      click_button "Apply 1 change"
      assert_selector ".glass-press", text: "Press the Bravo's button."
      assert_equal({ "power_switch" => "cable" }, page.evaluate_script("#{unit("3F2A")}.staged"))
    end
  end

  test "a Go with no buzzer and no haptic paired with a Bravo offers Bravo soft and Bravo loud, and its glass says BRAVO" do
    in_range a_go(sounds: false, bravo: "live", stored: { aircraft_type: 3, units: "nautical", callsign: "F-JXYZ", aircraft_address: 0, alarm: "loud" })
    on_the_shelf do
      connect_device
      assert_select "Alarm", selected: "Bravo loud + visual", options: [ "Off", "Visual only", "Bravo soft + visual", "Bravo loud + visual" ]
      assert_no_field "Alarm", disabled: true
      screen "11d-go-bravo-steps"
      select "Bravo soft + visual", from: "Alarm"
      assert_text "Default: Bravo loud + visual"
      click_button "Apply 1 change"
      assert_glass "SETTINGS"
      assert_selector ".glass-prompt canvas.glass[aria-label*='ALARM BRAVO SOFT']"
      assert_equal({ "alarm" => "soft" }, page.evaluate_script("#{unit("00012A")}.staged"))
    end
  end

  test "a Go that holds no address yet is sent to its activation from its own page" do
    in_range a_go(address: nil)
    on_the_shelf do
      visit "/briefing/devices/go-00012a"
      within(".unit") { click_button "Connect" }
      within(".unit-notes") { click_link "Activate" }
      assert_current_path "/briefing/activate"
      assert_button "Activate"
    end
  end

  test "a phone that kept the smallest Bluetooth packet is told what to do" do
    in_range a_go(mtu: 23)
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_selector ".unit-notes", text: "is using the smallest Bluetooth packet"
    end
  end

  test "a new device that does not answer says so under Connect a device" do
    in_range a_go(answers: false)
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_selector ".fleet-notice", text: "The device did not answer. Check it is switched on, close by, and not connected elsewhere or paired in Bluetooth settings, then connect again."
      assert_current_path "/briefing"
    end
  end

  test "a device that does not answer says so in words, on the home page and on its own page" do
    in_range a_go, a_bravo
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_selector ".aircraft-row", text: "F-JXYZ"
      page.execute_script("fakeFleet.pick = 'skyBlip Bravo 3F2A'")
      within(".fleet--rail") { click_button "Connect a device" }
      assert_selector ".fleet-unit.is-linked", count: 2

      visit "/briefing"
      page.execute_script("fakeFleet.unit('Go 00012A').answers = false")
      find(".fleet-unit", text: "Go 00012A").click_button("Connect")
      assert_selector ".fleet-notice", text: "The device did not answer. Check it is switched on, close by, and not connected elsewhere or paired in Bluetooth settings, then connect again."
      assert_no_text "Something failed"
      screen "12b-home-unreachable"

      click_link "Go 00012A"
      within(".unit") { click_button "Connect" }
      assert_selector ".unit-notes", text: "The device did not answer."
      assert_no_text "Something failed"
      screen "12c-device-unreachable"
    end
  end

  test "a device whose services the browser cannot read says it did not answer, not that it is no skyBlip" do
    in_range a_go
    on_the_shelf do
      connect_device
      visit "/briefing"
      page.execute_script("fakeFleet.unit('Go 00012A').servicesRead = false")
      click_link "Go 00012A"
      within(".unit") { click_button "Connect" }
      assert_selector ".unit-notes", text: "The device did not answer."
      assert_no_text "No serial or config service"
      screen "12d-device-services-unread"
    end
  end

  test "a browser without Web Bluetooth says where to open the app, and offers nothing it cannot do" do
    in_firefox
    visit "/briefing"
    assert_selector ".fleet-unsupported h1", text: "Open this in Chrome or Edge"
    assert_no_text "Open this on Android or a computer"
    assert_no_button "Connect a device"
    assert_no_selector ".bluetooth-check"
    screen "12-no-bluetooth"
  end

  test "an iPhone, which has no Web Bluetooth, is sent to Android or a computer" do
    page.driver.browser.page.command("Page.addScriptToEvaluateOnNewDocument", source: <<~JS)
      Object.defineProperty(navigator, 'userAgentData', { value: undefined });
      Object.defineProperty(navigator, 'userAgent', { value: 'Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Mobile/15E148 Safari/604.1' });
    JS
    without_web_bluetooth
    visit "/briefing"
    assert_selector ".fleet-unsupported h1", text: "Open this on Android or a computer"
    assert_button "Copy the link"
    screen "12-no-bluetooth-iphone"
  end

  test "an iPad, whose Safari says it is a Mac, is sent to Android or a computer too" do
    page.driver.browser.page.command("Page.addScriptToEvaluateOnNewDocument", source: <<~JS)
      Object.defineProperty(navigator, 'userAgentData', { value: undefined });
      Object.defineProperty(navigator, 'userAgent', { value: 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Safari/605.1.15' });
      Object.defineProperty(navigator, 'maxTouchPoints', { value: 5 });
    JS
    without_web_bluetooth
    visit "/briefing"
    assert_selector ".fleet-unsupported h1", text: "Open this on Android or a computer"
  end

  test "forgetting a device asks first, then drops it from this browser" do
    in_range a_go
    on_the_shelf do
      connect_device
      find(".unit-menu summary").click
      click_button "Forget this device"
      within("dialog[open]") do
        assert_text "Forget skyBlip Go 00012A?"
        screen "14-forget"
        click_button "Keep"
      end
      assert_no_selector "dialog[open]"
      assert_selector ".aircraft-row", text: "F-JXYZ"

      find(".unit-menu summary").click
      click_button "Forget this device"
      within("dialog[open]") { click_button "Forget this device" }
      assert_current_path "/briefing"
      assert_selector "h1", text: "Your skyBlip"
      assert_no_selector ".fleet-unit"
    end
  end

  test "a connected device names the radio protocol versions it carries" do
    in_range a_go
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_selector ".unit-protocols", text: "Radio protocols: ADS-L 0.1.0, ALP-TAS 0.1.0"

      click_button "Disconnect"
      assert_selector ".unit-facts", text: "Not connected"
      assert_no_selector ".unit-protocols"
    end
  end

  test "the app speaks French once the pilot chooses it in the settings" do
    in_range a_go
    on_the_shelf do
      visit "/briefing"
      find("summary", text: "Menu").click
      click_link "Settings"
      screen "15-settings"
      within(".locale-switcher") do
        find("summary").click
        click_link "Français"
      end
      assert_selector "h1", text: "Paramètres"
      assert_current_path "/briefing/preferences"

      click_link "Retour à vos appareils"
      assert_selector "h1", text: "Votre skyBlip"
      click_button "Connecter un appareil"
      assert_current_path "/briefing/devices/go-00012a"
      assert_selector ".unit-facts", text: "Connecté · Bluetooth · 82 %"
      assert_selector ".unit-protocols", text: "Protocoles radio : ADS-L 0.1.0, ALP-TAS 0.1.0"
      assert_selector ".unit-banner", text: "0.1.0+1765 est sortie. Vous avez 0.1.0+1000."
      assert_selector ".aircraft-row", text: /F-JXYZ\s*Hélicoptère léger/
      assert_button "Modifier"
      screen "13-french"
    end
  end

  test "a save another app holds the device for is said once, in the notes that offer the reconnect" do
    in_range a_go(refuses: { set: "claimed" })
    on_the_shelf do
      connect_device
      within(".aircraft-row") { click_button "Edit" }
      fill_in "Callsign", with: "f-abcd"
      within(".aircraft-editor") { click_button "Apply" }
      within(".unit-notes") do
        assert_text "Another app controls this device's settings. Close that app then reconnect."
        assert_button "Reconnect"
      end
      assert_text "Another app controls this device's settings.", count: 1
    end
  end

  test "a forget another app holds the device for is said once, in the notes that offer the reconnect" do
    in_range a_go(browsers: [ { id: "0102030405060708", label: "Edge on Windows" } ])
    on_the_shelf do
      connect_device
      select "Loud sound + visual", from: "Alarm"
      click_button "Apply 1 change"
      page.execute_script("#{unit("00012A")}.press()")
      click_link "Trusted browsers"
      assert_selector "[data-browsers-target=section] li", count: 2

      page.execute_script("#{unit("00012A")}.refuses = { forget_browser: 'claimed' }")
      click_button "Forget the other browsers"
      within(".unit-notes") { assert_text "Another app controls this device's settings. Close that app then reconnect." }
      assert_text "Another app controls this device's settings.", count: 1
    end
  end

  test "a capture refused as the device takes off is said by the in-flight note alone" do
    in_range a_go
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      within("[data-diagnostics-target=capture]") { click_button "Arm" }
      assert_glass "CAPTURE"
      page.execute_script("#{unit("00012A")}.takeOff()")
      assert_selector ".unit-notes", text: "Changes are available again after landing."
      assert_no_text "The device is in flight."
    end
  end

  test "a capture the device cannot read back is said beside Fetch and send" do
    in_range a_go(diagnostics: [ { session: 1_785_628_800, records: CAPTURE, closed: true } ], logRefusal: "read_failed")
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      click_button "Fetch and send"
      within("[data-diagnostics-target=captureSendSection]") do
        assert_selector ".unit-message", text: "The capture could not be read off the device (read_failed). Try again."
      end
      within("[data-diagnostics-target=capture]") { assert_selector ".unit-message", count: 1 }
    end
  end

  private
    def heard_rows
      page.evaluate_script("[...document.querySelectorAll('.unit-heard-changes tbody tr')].map(row => [...row.cells].map(cell => cell.textContent))")
    end
end
