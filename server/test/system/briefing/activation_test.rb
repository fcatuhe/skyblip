require "application_system_test_case"

class Briefing::ActivationTest < ApplicationSystemTestCase
  test "the address on the glass leads to Setup at Connect, which activates the Go and goes on to its aircraft" do
    in_range a_new_go
    with_installers do
      visit "/activate"
      assert_current_path "/briefing/activate"
      assert_selector ".setup-steps [aria-current=step]", text: "Connect"
      assert_text "In the list, a new Go or skyPost is named activate and a code like 3F2A."
      assert_selector "summary", text: "What skyblip.eu keeps"
      screen "30-activate-find"

      click_button "Connect"
      assert_text "Press the Go's button to activate it."
      assert_glass "ACTIVATE"
      screen "32-activate-asking"

      page.execute_script("#{unit("3F2A skyBlip")}.press()")
      assert_text "Name your aircraft. Other pilots see its callsign and type."
      assert_selector ".fleet-unit.is-linked", text: "Go 000003"
      unit = Unit.find_by!(device_id: vectors["device_id"])
      assert_equal [ 3, "go", "standard", 0x3F2A ], [ unit.serial, unit.product, unit.variant, unit.bluetooth_tag ]
      screen "33-activated"

      click_button "Done"
      assert_link "Open Go 000003", href: "/briefing/devices/go-000003"
    end
  end

  test "a new unit connected from the home page keeps its link and waits for Activate" do
    in_range a_new_go
    with_installers do
      visit "/briefing"
      click_button "Connect a device"
      assert_current_path "/briefing/activate"
      assert_text "Go 3F2A is connected. Activate it to give it its address and turn its radio on."
      assert_equal 1, page.evaluate_script("fakeFleet.asked.length")
      screen "31-activate-ready"

      click_button "Activate"
      assert_glass "ACTIVATE"
      page.execute_script("#{unit("3F2A skyBlip")}.press()")
      assert_text "Name your aircraft."
    end
  end

  test "a refusal on the glass is said, and a reconnect asks again on the new link" do
    in_range a_new_go
    with_installers do
      visit "/briefing/activate"
      click_button "Connect"
      assert_glass "ACTIVATE"
      page.execute_script("#{unit("3F2A skyBlip")}.refuse()")
      assert_selector ".unit-message", text: "Refused on the Go. Reconnect, then activate again."
      assert_no_button "Activate"
      screen "34-activate-refused"

      click_button "Reconnect"
      assert_glass "ACTIVATE"
      assert_equal 1, page.evaluate_script("fakeFleet.asked.length")
    end
  end

  test "a computer that kept the smallest Bluetooth packet is told so before anything reaches skyblip.eu" do
    in_chrome_on "macOS"
    in_range a_new_go(mtu: 23)
    with_installers do
      visit "/briefing/activate"
      click_button "Connect"
      assert_selector ".unit-message", text: "Bluetooth link cannot carry"
      assert_no_button "Continue on an Android phone"
      click_button "Try again"
      click_button "Continue on an Android phone"
      assert_selector "img[src='/briefing/setup/handoff?installed=go&tag=3f2a']"
      assert_equal false, page.evaluate_script("#{unit("3F2A skyBlip")}.connected")
      screen "35-activate-phone-handoff"
      assert_nil Unit.find_by(device_id: vectors["device_id"])

      page.execute_script("#{unit("3F2A skyBlip")}.mtu = 247")
      click_button "Continue here"
      assert_glass "ACTIVATE"
      assert_no_selector "img[src^='/briefing/setup/handoff']"
    end
  end

  test "switching to USB after a Bluetooth activation failure on /briefing/activate starts activation over USB" do
    in_chrome_on "macOS"
    in_range a_new_go(mtu: 23, usbLink: true)
    plugged_in_skyblip a_new_go(usbLink: true)
    with_installers do
      visit "/briefing/activate"
      click_button "Connect"
      assert_selector ".unit-message", text: "Bluetooth link cannot carry"
      assert_button "Connect with a USB cable"

      click_button "Connect with a USB cable"
      assert_text "Name your aircraft. Other pilots see its callsign and type."
      assert_equal 3, Unit.find_by!(device_id: vectors["device_id"]).serial
    end
  end

  test "the old French activation address leads to Setup" do
    with_installers do
      visit "/fr/activer"
      assert_current_path "/briefing/activate"
      assert_selector "h1", text: "Add a device"
    end
  end

  test "a link that drops while the glass asks to activate is said" do
    in_range a_new_go
    with_installers do
      visit "/briefing/activate"
      click_button "Connect"
      assert_glass "ACTIVATE"
      page.execute_script("#{unit("3F2A skyBlip")}.drop()")
      assert_selector ".unit-message", text: "The connection dropped. Bring the device closer and reconnect. Activate again."
      assert_button "Try again"
    end
  end

  test "a new Go that does not answer leaves no ghost row in the rail and records why it failed" do
    in_range a_new_go(answers: false)
    with_installers do
      visit "/briefing/activate"
      click_button "Connect"
      assert_selector ".unit-message", text: "The device did not answer. Check it is switched on, close by, and not connected elsewhere or paired in Bluetooth settings, then connect again."
      assert_no_text "Connection Error"
      assert_no_selector ".fleet-unit", text: "Go 3F2A"
      assert_equal({ "filter" => "activation", "known" => true }, journaled("bluetooth.chooser_picked").payload.slice("filter", "known"))
      noticed = journaled("device.noticed").payload
      assert_equal({ "key" => "unreachable", "stage" => "gatt", "detail" => "Connection Error: Connection attempt failed." }, noticed.slice("key", "stage", "detail"))
      assert_kind_of Integer, noticed["connect_ms"]
    end
  end

  test "a new Go that does not answer Connect a device from home stays on home and says so" do
    in_range a_new_go(answers: false)
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_current_path "/briefing"
      assert_selector ".fleet-notice", text: "The device did not answer. Check it is switched on, close by, and not connected elsewhere or paired in Bluetooth settings, then connect again."
      assert_no_selector ".fleet-unit", text: "Go 3F2A"
    end
  end
end
