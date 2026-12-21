require "application_system_test_case"

class Briefing::ActivationTest < ApplicationSystemTestCase
  test "the address on the glass leads to activation, and an activated unit opens on its settings" do
    in_range a_new_go
    on_the_shelf do
      visit "/activate"
      assert_current_path "/briefing/activate"
      assert_text "Its screen shows NOT ACTIVATED and a code like 3F2A."
      screen "30-activate-find"

      click_button "Find the new Go"
      assert_selector ".unit-facts", text: "Connected · 82 % · On the ground · 0.1.0+1000, development · Not activated"
      assert_selector "summary", text: "What skyblip.eu keeps"
      screen "31-activate-ready"

      click_button "Activate"
      assert_glass "ACTIVATE"
      screen "32-activate-asking"

      page.execute_script("#{unit("3F2A skyBlip")}.press()")
      assert_current_path "/briefing/devices/go-000003?activated=1"
      assert_selector ".unit-notes .is-good", text: "Activated: skyBlip Go 000003. Its radio is on. Add your callsign and aircraft type."
      assert_no_selector ".unit-banner"
      assert_selector ".fleet-unit.is-linked", text: "Go 000003"
      assert_field "Callsign"
      unit = Unit.find_by!(device_id: vectors["device_id"])
      assert_equal [ 3, "go", "standard", 0x3F2A ], [ unit.serial, unit.product, unit.variant, unit.bluetooth_tag ]
      screen "33-activated"

      click_button "Done"
      assert_current_path "/briefing/devices/go-000003"
      assert_no_selector ".unit-notes .is-good"
      assert_selector ".unit-row", text: "0.1.0+1765 is out"
    end
  end

  test "a new unit connected from the home page is taken to its activation" do
    in_range a_new_go
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_current_path "/briefing/activate"
      assert_button "Activate"
    end
  end

  test "a refusal on the glass is said, and a reconnect brings Activate back" do
    in_range a_new_go
    on_the_shelf do
      visit "/briefing/activate"
      click_button "Find the new Go"
      click_button "Activate"
      assert_glass "ACTIVATE"
      page.execute_script("#{unit("3F2A skyBlip")}.refuse()")
      assert_selector ".unit-message", text: "Refused on the Go. Reconnect, then activate again."
      assert_no_button "Activate"
      screen "34-activate-refused"

      click_button "Reconnect"
      assert_button "Activate"
      assert_equal 1, page.evaluate_script("fakeFleet.asked.length")
    end
  end

  test "a phone that kept the smallest Bluetooth packet is told so before anything reaches skyblip.eu" do
    in_range a_new_go(mtu: 23)
    on_the_shelf do
      visit "/briefing/activate"
      click_button "Find the new Go"
      assert_selector ".unit-message", text: "Bluetooth link cannot carry"
      assert_no_button "Continue on an Android phone"
      click_button "Reconnect"
      click_button "Continue on an Android phone"
      assert_selector "img[src='/briefing/setup/handoff?installed=go&tag=3f2a']"
      assert_equal false, page.evaluate_script("#{unit("3F2A skyBlip")}.connected")
      screen "35-activate-phone-handoff"
      assert_nil Unit.find_by(device_id: vectors["device_id"])
    end
  end

  test "the old French activation address leads to the activation" do
    visit "/fr/activer"
    assert_current_path "/briefing/activate"
    assert_selector "h1", text: "Activate a new Go"
  end

  test "a link that drops while the glass asks to activate is said" do
    in_range a_new_go
    on_the_shelf do
      visit "/briefing/activate"
      click_button "Find the new Go"
      click_button "Activate"
      assert_glass "ACTIVATE"
      page.execute_script("#{unit("3F2A skyBlip")}.drop()")
      assert_selector ".unit-message", text: "The connection dropped. Bring the device closer and reconnect. Activate again."
      assert_button "Find the new Go"
    end
  end

  test "a new Go that does not answer leaves no ghost row in the rail and records why it failed" do
    in_range a_new_go(answers: false)
    on_the_shelf do
      visit "/briefing/activate"
      click_button "Find the new Go"
      assert_selector ".unit-message", text: "The device did not answer. Check it is switched on, close by, and not connected elsewhere or paired in Bluetooth settings, then connect again."
      assert_no_text "Connection Error"
      assert_no_selector ".fleet-unit", text: "Go 3F2A"
      assert_equal "", find(".unit-facts", visible: :all).text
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
