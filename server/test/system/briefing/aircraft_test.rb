require "application_system_test_case"

class Briefing::AircraftTest < ApplicationSystemTestCase
  CLUB = [
    { aircraft_type: 1, callsign: "D-EFLY", aircraft_address: 0x3C6586, flarm_id: 0xDD1234 },
    { aircraft_type: 4, callsign: "F-CABC", aircraft_address: 0, flarm_id: 0 },
    { aircraft_type: 3, callsign: "", aircraft_address: 0x3A4B5C, flarm_id: 0 }
  ].freeze
  LIST_SETTINGS = { units: "nautical", alarm: "soft", power_switch: "button", plot: "all", mode_s: true }.freeze

  test "the Go's aircraft are listed in their order, the one in use marked, and Use switches with a press" do
    in_range a_club_go
    on_the_shelf do
      connect_device
      assert_equal [ "D-EFLY In use", "F-CABC", "ADS-B 3A4B5C" ], aircraft_names
      assert_selector ".aircraft-row.is-in-use", text: /D-EFLY\s*In use\s*Light aircraft · ADS-B 3C6586 · FLARM DD1234/i
      within(".aircraft-row.is-in-use") { assert_no_button "Use" }
      assert_button "Add an aircraft"
      screen "40-aircraft-list"

      within(".aircraft-row", text: "F-CABC") { click_button "Use" }
      assert_glass_words "USE AIRCRAFT. F-CABC."
      assert_selector ".glass-press", text: "Press the Go's button."
      assert_no_selector ".aircraft-row"
      assert_equal({ "use_aircraft" => 1, "aircraft_revision" => 1 }, page.evaluate_script("#{unit("00012A")}.staged"))
      screen "41-aircraft-use-asking"

      assert_selector ".glass-press", text: "Press the Go's button."
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".aircraft .unit-message.is-good", text: "The Go now uses F-CABC."
      assert_selector ".aircraft-row.is-in-use", text: "F-CABC"
      assert_equal [ "D-EFLY", "F-CABC In use", "ADS-B 3A4B5C" ], aircraft_names
      assert_no_selector ".unit-settings .unit-message"
      screen "42-aircraft-used"
    end
  end

  test "an aircraft that is not in use is edited inline, and the edit names its index and the list it read" do
    in_range a_club_go
    on_the_shelf do
      connect_device
      within(".aircraft-row", text: "F-CABC") { click_button "Edit" }
      within(".aircraft-row", text: "F-CABC") do
        assert_select "Aircraft type", selected: "Glider"
        assert_field "Callsign", with: "F-CABC"
        assert_button "Apply", disabled: true
        assert_button "Delete"
      end
      assert_no_button "Add an aircraft"
      fill_in "ADS-B address", with: "39a1b2"
      assert_selector ".aircraft-editor .field.is-edited", count: 1
      screen "43-aircraft-edit"

      within(".aircraft-editor") { click_button "Apply" }
      assert_glass_words "EDIT AIRCRAFT. F-CABC."
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".aircraft .unit-message.is-good", text: "Applied on the device."
      assert_selector ".aircraft-row", text: /F-CABC\s*Glider · ADS-B 39A1B2/
      assert_no_selector ".aircraft-editor"
      assert_equal({ "edit_aircraft" => 1, "aircraft_address" => 0x39A1B2, "aircraft_revision" => 1 }, page.evaluate_script("#{unit("00012A")}.staged"))
      assert_selector ".aircraft-row.is-in-use", text: "D-EFLY"
    end
  end

  test "Cancel drops an edit, and an address another aircraft holds is refused with words" do
    in_range a_club_go
    on_the_shelf do
      connect_device
      within(".aircraft-row", text: "F-CABC") { click_button "Edit" }
      fill_in "Callsign", with: "f-zzzz"
      click_button "Cancel"
      assert_no_selector ".aircraft-editor"
      assert_selector ".aircraft-row", text: "F-CABC"

      within(".aircraft-row", text: "F-CABC") { click_button "Edit" }
      assert_field "Callsign", with: "F-CABC"
      fill_in "ADS-B address", with: "3C6586"
      within(".aircraft-editor") { click_button "Apply" }
      assert_selector ".aircraft .unit-message", text: "Another stored aircraft already has this ADS-B address. Nothing changed."
      assert_field "ADS-B address", with: "3C6586"
    end
  end

  test "an aircraft added from Briefing joins the end of the list without being put in use, and an empty one cannot be saved" do
    in_range a_club_go
    on_the_shelf do
      connect_device
      click_button "Add an aircraft"
      within(".aircraft-editor") do
        assert_select "Aircraft type", selected: "Light aircraft"
        assert_field "Callsign", with: ""
        assert_button "Apply", disabled: true
        assert_no_button "Delete"
      end
      fill_in "Callsign", with: "d-kxyz"
      select "Glider", from: "Aircraft type"
      screen "44-aircraft-add"

      within(".aircraft-editor") { click_button "Apply" }
      assert_glass_words "NEW AIRCRAFT. D-KXYZ."
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".aircraft-row", count: 4
      assert_selector ".aircraft-row", text: "D-KXYZ"
      assert_equal [ "D-EFLY In use", "F-CABC", "ADS-B 3A4B5C", "D-KXYZ" ], aircraft_names
      assert_equal({ "add_aircraft" => true, "aircraft_type" => 4, "callsign" => "D-KXYZ", "aircraft_address" => 0, "flarm_id" => 0, "aircraft_revision" => 1 },
        page.evaluate_script("#{unit("00012A")}.staged"))
    end
  end

  test "deleting an aircraft asks on the Go, and the last one has no Delete" do
    in_range a_club_go(aircraft: CLUB.first(2))
    on_the_shelf do
      connect_device
      within(".aircraft-row", text: "F-CABC") { click_button "Edit" }
      assert_no_selector ".aircraft-delete-note"
      click_button "Delete"
      assert_glass_words "DELETE AIRCRAFT. F-CABC."
      assert_equal({ "delete_aircraft" => 1, "aircraft_revision" => 1 }, page.evaluate_script("#{unit("00012A")}.staged"))
      assert_selector ".glass-press", text: "Press the Go's button."
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".aircraft-row", count: 1
      assert_equal [ "D-EFLY In use" ], aircraft_names

      within(".aircraft-row") { click_button "Edit" }
      assert_no_button "Delete"
    end
  end

  test "deleting the aircraft in use says on the page and on the glass which aircraft goes into use" do
    in_range a_club_go
    on_the_shelf do
      connect_device
      within(".aircraft-row", text: "D-EFLY") { click_button "Edit" }
      assert_selector ".aircraft-delete-note", text: "Deleting D-EFLY puts F-CABC in use."
      screen "47-aircraft-delete-in-use"
      click_button "Delete"
      assert_glass_words "DELETE AIRCRAFT. D-EFLY, THEN F-CABC."
      screen "48-aircraft-delete-asking"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".aircraft-row", count: 2
      assert_equal [ "F-CABC In use", "ADS-B 3A4B5C" ], aircraft_names
    end
  end

  test "a switch made on the Go shows on the page without a reconnect" do
    in_range a_club_go
    on_the_shelf do
      connect_device
      assert_selector ".aircraft-row.is-in-use", text: "D-EFLY"
      page.execute_script("#{unit("00012A")}.useOnGo(2)")
      assert_selector ".aircraft-row.is-in-use", text: "ADS-B 3A4B5C"
      assert_equal 1, page.evaluate_script("fakeFleet.asked.length")
    end
  end

  test "a list changed on the Go after the page read it refuses the change, and the page reads the list again" do
    in_range a_club_go
    on_the_shelf do
      connect_device
      within(".aircraft-row", text: "F-CABC") { click_button "Edit" }
      page.execute_script("Object.assign(#{unit("00012A")}, { inUse: 2, revision: 7 })")
      fill_in "Callsign", with: "f-cabd"
      within(".aircraft-editor") { click_button "Apply" }
      assert_selector ".aircraft .unit-message", text: "The aircraft list changed on the Go. Check it, then try again."
      assert_no_selector ".aircraft-editor"
      assert_selector ".aircraft-row.is-in-use", text: "ADS-B 3A4B5C"
      assert_equal "F-CABC", page.evaluate_script("#{unit("00012A")}.aircraft[1].callsign")
    end
  end

  test "a link drop while an edit awaits confirmation closes the stale editor if the Go changed before reconnecting" do
    in_range a_club_go
    on_the_shelf do
      connect_device
      within(".aircraft-row", text: "F-CABC") { click_button "Edit" }
      fill_in "Callsign", with: "f-cabd"
      within(".aircraft-editor") { click_button "Apply" }
      assert_selector ".glass-press", text: "Press the Go's button."

      page.execute_script("#{unit("00012A")}.drop()")
      assert_button "Connect"
      page.execute_script("Object.assign(#{unit("00012A")}, { aircraft: #{unit("00012A")}.aircraft.slice(0, 1), inUse: 0, revision: 2 })")
      click_button "Connect"

      assert_selector ".aircraft .unit-message", text: "The aircraft list changed on the Go. Check it, then try again."
      assert_no_selector ".aircraft-editor"
      assert_equal [ "D-EFLY In use" ], aircraft_names
    end
  end

  test "a small_mtu refusal on an aircraft edit still lets a later switch on the Go close the stale editor" do
    in_range a_club_go(refuses: { attest: "in_flight" })
    on_the_shelf do
      connect_device
      within(".aircraft-row", text: "F-CABC") { click_button "Edit" }
      fill_in "Callsign", with: "f-cabd"
      page.execute_script("#{unit("00012A")}.refuses.set = 'small_mtu'")
      within(".aircraft-editor") { click_button "Apply" }
      assert_selector ".unit-notes", text: "smallest Bluetooth packet"
      within(".aircraft-editor") { assert_button "Apply", disabled: false }

      page.execute_script("#{unit("00012A")}.useOnGo(2)")
      assert_selector ".aircraft .unit-message", text: "The aircraft list changed on the Go. Check it, then try again."
      assert_no_selector ".aircraft-editor"
      assert_selector ".aircraft-row.is-in-use", text: "ADS-B 3A4B5C"
    end
  end

  test "what Bravo hears switches to the stored aircraft that has its address, or adds it when none has" do
    in_range a_club_go(heard: { own_transponder: 0x3A4B5C, own_transponder_callsign: "", own_transponder_category: 3 })
    on_the_shelf do
      connect_device
      assert_selector ".unit-heard-title", text: "Bravo hears Light helicopter · ADS-B 3A4B5C."
      assert_no_selector ".unit-heard-changes"
      click_button "Use ADS-B 3A4B5C"
      assert_glass_words "USE AIRCRAFT. ADS-B 3A4B5C."
      assert_equal({ "use_aircraft" => 2, "aircraft_revision" => 1 }, page.evaluate_script("#{unit("00012A")}.staged"))
      assert_selector ".glass-press", text: "Press the Go's button."
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".unit-heard-title", text: "Bravo hears Light helicopter · ADS-B 3A4B5C, as set."

      page.execute_script("Object.assign(#{unit("00012A")}, { heard: { own_transponder: 0x4B1234, own_transponder_callsign: 'HB-XYZ', own_transponder_category: 1 } }).status()")
      assert_selector ".unit-heard-title", text: "Bravo hears Light aircraft · HB-XYZ · ADS-B 4B1234."
      screen "45-aircraft-heard-add"
      click_button "Add it and use it"
      assert_selector ".aircraft .unit-message.is-good", text: "The Go now uses HB-XYZ."
      assert_equal({ "add_aircraft" => true, "aircraft_type" => 1, "callsign" => "HB-XYZ", "aircraft_address" => 0x4B1234, "use_aircraft" => 3, "aircraft_revision" => 2 },
        page.evaluate_script("#{unit("00012A")}.staged"))
      assert_selector ".aircraft-row.is-in-use", text: "HB-XYZ"
      assert_selector ".unit-heard-title", text: "Bravo hears Light aircraft · HB-XYZ · ADS-B 4B1234, as set."
    end
  end

  test "what Bravo hears fills the aircraft in use when it has no address and the same callsign" do
    in_range a_club_go(inUse: 1, heard: { own_transponder: 0x39A1B2, own_transponder_callsign: "F-CABC", own_transponder_category: 4 })
    on_the_shelf do
      connect_device
      assert_equal [ [ "ADS-B address", "none", "39A1B2" ] ], heard_rows
      click_button "Use this value"
      assert_equal({ "edit_aircraft" => 1, "aircraft_address" => 0x39A1B2, "aircraft_revision" => 1 }, page.evaluate_script("#{unit("00012A")}.staged"))
    end
  end

  test "the FLARM the Go hears aboard switches to the one aircraft that has it" do
    in_range a_club_go(inUse: 1, heard: { own_flarm: 0xDD1234 })
    on_the_shelf do
      connect_device
      assert_selector ".unit-heard-title", text: "Your Go hears FLARM DD1234 aboard."
      click_button "Use D-EFLY"
      assert_equal({ "use_aircraft" => 0, "aircraft_revision" => 1 }, page.evaluate_script("#{unit("00012A")}.staged"))
    end
  end

  test "a full list adds no other aircraft, and says so" do
    eight = CLUB + (1..5).map { |n| { aircraft_type: 1, callsign: "D-EAA#{n}", aircraft_address: 0, flarm_id: 0 } }
    in_range a_club_go(aircraft: eight, heard: { own_transponder: 0x4B1234, own_transponder_callsign: "HB-XYZ", own_transponder_category: 1 })
    on_the_shelf do
      connect_device
      assert_selector ".aircraft-row", count: 8
      assert_no_button "Add an aircraft"
      assert_text "The Go keeps 8 aircraft, its most. Delete one to add another."
      assert_selector ".unit-heard-title", text: "The Go already keeps 8 aircraft. Delete one to add this one."
      assert_no_button "Add it and use it"
    end
  end

  test "a Go without the list shows its one aircraft and says an update keeps several" do
    in_range a_go
    on_the_shelf do
      connect_device
      assert_equal [ "F-JXYZ" ], aircraft_names
      assert_no_selector ".aircraft-in-use:not([hidden])"
      assert_no_button "Use"
      assert_no_button "Add an aircraft"
      assert_text "A firmware update lets the Go keep several aircraft and switch between them."
      within(".aircraft-row") { click_button "Edit" }
      assert_no_button "Delete"
      fill_in "Callsign", with: "f-abcd"
      within(".aircraft-editor") { click_button "Apply" }
      assert_selector ".glass-press", text: "Press the Go's button."
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".aircraft-row", text: "F-ABCD"
      assert_equal [ "F-ABCD" ], aircraft_names
      assert_equal({ "callsign" => "F-ABCD" }, page.evaluate_script("#{unit("00012A")}.staged"))
    end
  end

  test "the settings show every stored Go setting, and save apart from the aircraft" do
    in_range a_club_go
    on_the_shelf do
      connect_device
      assert_select "Plot", selected: "All"
      assert_checked_field "Mode S"
      assert_no_select "Range"
      uncheck "Mode S"
      select "To scale", from: "Plot"
      click_button "Apply 2 changes"
      assert_selector ".glass-press", text: "Press the Go's button."
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".unit-settings .unit-message", text: "Applied on the device."
      assert_no_selector ".aircraft .unit-message"
      assert_equal({ "plot" => "to_scale", "mode_s" => false }, page.evaluate_script("#{unit("00012A")}.staged"))
      assert_equal 1, page.evaluate_script("#{unit("00012A")}.revision")
    end
  end

  test "the last read names the aircraft in use and how many are stored" do
    in_range a_club_go
    on_the_shelf do
      connect_device
      find(".unit-menu summary").click
      click_button "Disconnect"
      assert_selector ".unit-last", text: /Aircraft\s*D-EFLY · 3 stored/
      screen "46-aircraft-last-read"
    end
  end

  private
    def assert_glass_words(words)
      flunk "The prompt is drawn by the firmware: run make -C firmware browser first" unless Release.local_simulator
      assert_selector ".glass-prompt canvas.glass[aria-label^='#{words} ']"
    end

    def a_club_go(**options) = a_go(aircraft: CLUB.map(&:dup), stored: LIST_SETTINGS, **options)

    def aircraft_names
      page.evaluate_script(<<~JS)
        [...document.querySelectorAll(".aircraft-row")].map(row =>
          [row.querySelector("[data-field=name]").textContent, row.querySelector("[data-field=inUse]:not([hidden])")?.textContent].filter(Boolean).join(" "))
      JS
    end

    def heard_rows
      page.evaluate_script("[...document.querySelectorAll('.unit-heard-changes tbody tr')].map(row => [...row.cells].map(cell => cell.textContent))")
    end
end
