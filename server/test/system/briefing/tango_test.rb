require "application_system_test_case"

class Briefing::TangoTest < ApplicationSystemTestCase
  test "a Go and a Bravo connected side by side are offered the pairing, and units that do not trust this browser ask for their presses" do
    in_range a_go(bluetoothTag: 0x1b2c), a_bravo(name: "skyBlip Bravo 5C1D", bluetoothTag: 0x5c1d)
    on_the_shelf do
      connect_both
      assert_selector ".tango", text: "Bravo 5C1D is connected. Pair it with this Go, and the Go shows the ADS-B traffic it hears."
      screen "60-pair-offer"

      click_button "Pair with Bravo 5C1D"
      assert_selector ".tango", text: "Press the button on Go 00012A to confirm."
      assert_no_selector ".tango .device-figure"
      assert_glass "PAIR BRAVO"
      screen "61-pair-confirm-on-go"

      page.execute_script("#{unit("Go 00012A")}.press()")
      assert_selector ".tango", text: "Press the button on Bravo 5C1D when the LED above its button blinks blue."
      within ".tango .device-figure--bravo" do
        assert_selector "svg[role=img][aria-label='A skyBlip Bravo, its round button marked press and the LED just above it marked.']", text: /Press\s+LED/
        assert_selector ".lamp.lamp--blue"
        assert_text "The LED above the button blinks blue fast."
      end
      screen "62-pair-press-bravo"

      page.execute_script("#{unit("Bravo 5C1D")}.pressPairing()")
      assert_selector ".tango", text: "Paired. Go 00012A shows the ADS-B traffic Bravo 5C1D hears."
      assert_equal 0x5c1d, page.evaluate_script("#{unit("Go 00012A")}.pairedTag")
      assert_no_selector ".tango .device-figure"
      screen "63-paired-after-presses"
    end
  end

  test "a Bravo this browser met but not connected is offered to connect, then to pair" do
    in_range a_go(bluetoothTag: 0x1b2c), a_bravo(name: "skyBlip Bravo 5C1D", bluetoothTag: 0x5c1d)
    on_the_shelf do
      connect_both
      page.execute_script("#{unit("Bravo 5C1D")}.drop()")
      assert_selector ".tango", text: "Bravo 5C1D can pair with this Go. Switch it on, then connect it."
      screen "64-partner-away"

      click_button "Connect Bravo 5C1D"
      assert_button "Pair with Bravo 5C1D"
    end
  end

  test "a Go paired with another Bravo offers to pair with the one connected instead" do
    in_range a_go(bluetoothTag: 0x1b2c, pairedTag: 0x0a0b), a_bravo(name: "skyBlip Bravo 5C1D", bluetoothTag: 0x5c1d)
    on_the_shelf do
      connect_both
      assert_selector ".tango", text: "Paired with Bravo 0A0B. Pair with Bravo 5C1D instead?"
      assert_button "Pair with Bravo 5C1D instead"
      screen "65-pair-instead"
    end
  end

  test "a Bravo taken from another Go moves under the new Go in the list as soon as they pair" do
    in_range a_go(bluetoothTag: 0x1b2c), a_bravo(name: "skyBlip Bravo 5C1D", bluetoothTag: 0x5c1d, pairedTag: 0x0a0b),
      a_go(name: "skyBlip Go 00012B", bluetoothTag: 0x0a0b, pairedTag: 0x5c1d)
    on_the_shelf do
      connect_both
      page.execute_script("fakeFleet.pick = 'Go 00012B'")
      find(".fleet-connect-new").click
      assert_on_unit "Go 00012B"
      find(".fleet-unit-link", text: "Go 00012A").click
      assert_on_unit "Go 00012A"
      assert_selector ".fleet--rail .fleet-unit.has-partners", text: "Go 00012B"

      click_button "Pair with Bravo 5C1D"
      assert_selector ".tango", text: "Press the button on Go 00012A to confirm."
      page.execute_script("#{unit("Go 00012A")}.press()")
      assert_selector ".tango", text: "Press the button on Bravo 5C1D"
      page.execute_script("#{unit("Bravo 5C1D")}.pressPairing()")
      assert_selector ".tango", text: "Paired. Go 00012A shows the ADS-B traffic Bravo 5C1D hears."
      within ".fleet--rail" do
        assert_selector ".fleet-unit.has-partners", text: "Go 00012A" do
          assert_selector ".fleet-partners .fleet-unit-name", text: "Bravo 5C1D"
        end
        assert_no_selector ".fleet-unit.has-partners", text: "Go 00012B"
      end

      find(".fleet-unit-link", text: "Go 00012B").click
      assert_on_unit "Go 00012B"
      assert_button "Pair with Bravo 5C1D"
    end
  end

  test "a Go that does not find its Bravo says so, and offers to try again" do
    in_range a_go(bluetoothTag: 0x1b2c, pressAfterMs: 50), a_bravo(name: "skyBlip Bravo 5C1D", bluetoothTag: 0x5c1d)
    on_the_shelf do
      connect_both
      page.execute_script("#{unit("Bravo 5C1D")}.rebooting = true")
      click_button "Pair with Bravo 5C1D"
      assert_selector ".tango .unit-message", text: "The Go did not find the Bravo. Keep the Bravo on and within a few metres, then try again."
      assert_button "Try again"
      screen "66-pair-not-found"
    end
  end

  test "a Go with no Bravo known offers to set one up, or to connect one already running skyBlip" do
    in_range a_go(bluetoothTag: 0x1b2c), a_bravo(name: "skyBlip Bravo 5C1D", bluetoothTag: 0x5c1d)
    on_the_shelf do
      connect_device
      assert_selector ".tango", text: "Have a Bravo?"
      assert_link "Set up a Bravo", href: "/briefing/setup?for=go-00012a"
      screen "67-no-bravo-known"

      click_button "Connect a Bravo running skyBlip"
      assert_button "Pair with Bravo 5C1D"
      assert_equal [ { "namePrefix" => "skyBlip Bravo" } ], page.evaluate_script("fakeFleet.asked.at(-1)")
    end
  end

  test "the device list puts Go first, then Go+, then Bravo, and nests a paired Bravo under its Go" do
    in_range a_bravo(name: "skyBlip Bravo 5C1D", bluetoothTag: 0x5c1d, pairedTag: 0x1b2c), a_bravo,
      a_go(name: "skyBlip Go+ 00012B", variant: "plus", bluetoothTag: 0x1b2c, pairedTag: 0x5c1d), a_go(bluetoothTag: 0x0a0b)
    on_the_shelf do
      visit "/briefing"
      [ "Bravo 5C1D", "Bravo 3F2A", "Go+ 00012B", "Go 00012A" ].each do |name|
        page.execute_script("fakeFleet.pick = '#{name}'")
        find(".fleet-connect-new").click
        assert_on_unit name
      end

      within ".fleet--rail" do
        assert_selector ".fleet-list > .fleet-unit", count: 3
        [ "Go 00012A", "Go+ 00012B", "Bravo 3F2A" ].each.with_index(1) do |name, position|
          assert_selector ".fleet-list > .fleet-unit:nth-child(#{position}) > .fleet-unit-link .fleet-unit-name", exact_text: name
        end
        assert_selector ".fleet-unit.has-partners", text: "Go+ 00012B" do
          assert_selector ".fleet-partners[aria-label='Paired with this Go'] .fleet-unit-name", text: "Bravo 5C1D"
        end
      end
      screen "68-tango-in-the-list"
    end
  end

  test "a pairing refused on the Go's glass is said once, by the note that offers the reconnect" do
    in_range a_go(bluetoothTag: 0x1b2c), a_bravo(name: "skyBlip Bravo 5C1D", bluetoothTag: 0x5c1d)
    on_the_shelf do
      connect_both
      click_button "Pair with Bravo 5C1D"
      assert_glass "PAIR BRAVO"
      page.execute_script("#{unit("Go 00012A")}.refuse()")
      assert_selector ".unit-notes", text: "Refused on the device. Nothing changed. Reconnect before the device can ask again."
      assert_selector ".tango", text: "Not paired."
      assert_no_text "Refused on the Go."
      assert_no_button "Try again"
    end
  end

  test "a pairing another app holds the Go for is said once, in the notes" do
    in_range a_go(bluetoothTag: 0x1b2c, refuses: { pair: "claimed" }), a_bravo(name: "skyBlip Bravo 5C1D", bluetoothTag: 0x5c1d)
    on_the_shelf do
      connect_both
      click_button "Pair with Bravo 5C1D"
      within(".unit-notes") { assert_text "Another app controls this device's settings. Close that app then reconnect." }
      assert_selector ".tango", text: "Not paired."
      assert_text "Another app controls this device's settings.", count: 1
    end
  end

  test "a Go whose link drops while it asks to pair says the link dropped, once, and not that the Go lost the Bravo" do
    in_range a_go(bluetoothTag: 0x1b2c), a_bravo(name: "skyBlip Bravo 5C1D", bluetoothTag: 0x5c1d)
    on_the_shelf do
      connect_both
      click_button "Pair with Bravo 5C1D"
      assert_glass "PAIR BRAVO"
      page.execute_script("#{unit("Go 00012A")}.drop()")
      assert_selector ".unit-notes", text: "The connection dropped. Bring the device closer and reconnect."
      assert_selector ".tango", text: "Not paired."
      assert_no_text "The Go lost the Bravo"
      assert_text "The connection dropped.", count: 1
    end
  end

  private
    def connect_both
      connect_device
      page.execute_script("fakeFleet.pick = 'Bravo 5C1D'")
      find(".fleet-connect-new").click
      assert_on_unit "Bravo 5C1D"
      find(".fleet-unit-link", text: "Go 00012A").click
      assert_on_unit "Go 00012A"
    end

    def assert_on_unit(name)
      assert_selector ".fleet-unit-link[aria-current=page]", text: name
      assert_no_selector "html[aria-busy]", visible: :all
      assert_selector ".unit-row", text: /is out|up to date|needs its firmware/, wait: 15
    end
end
