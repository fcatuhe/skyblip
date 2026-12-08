require "test_helper"

class Admin::UnitsControllerTest < ActionDispatch::IntegrationTest
  test "forbids a user who is not an admin" do
    sign_in_as users(:amelie)

    get admin_units_path

    assert_response :forbidden
  end

  test "lists the units by name, product, keys and firmware, and closes on the activation settings" do
    sign_in_as users(:francois)

    get admin_units_path

    assert_response :success
    assert_equal [ "Unit", "Product", "Keys", "Firmware", "Activated", "Last seen" ], css_select(".admin-table thead").first.css("th").map { it.text.strip }
    assert_select "tr:has(a[href=?])", admin_unit_path(units(:bound)) do
      assert_select "th a", text: "go-000001"
      assert_select "td[data-label=Product]", text: "Go+"
      assert_select "td[data-label=Keys] .admin-status--ok", text: "active"
      assert_select "td[data-label=Firmware]", text: /v0\.3\.0\s*release\s*signed/
    end
    assert_select "tr:has(a[href=?]) td[data-label=Keys] .admin-status--warn", admin_unit_path(units(:contested)), text: "pending"
    assert_select "tr:has(a[href=?]) td[data-label=Activated]", admin_unit_path(units(:bravo)), text: "no"
    assert_select "#settings" do
      assert_select "dd", text: /\A\s*890026b1/
      assert_select "details.admin-key code", text: vectors["server_public_key"]
      assert_select "a[href=?]", edit_admin_activation_cap_path
    end
    assert_select "td", text: vectors["server_public_key"], count: 0
  end

  test "splits the units into all and activated, with their counts" do
    sign_in_as users(:francois)

    get admin_units_path
    assert_select ".admin-tabs a[aria-current=page]", text: "All (3)"
    assert_select ".admin-tabs a[href=?]", admin_units_path(activated: 1), text: "Activated (2)"

    get admin_units_path(activated: 1)
    assert_select ".admin-tabs a[aria-current=page]", text: "Activated (2)"
    assert_select "a[href=?]", admin_unit_path(units(:bravo)), count: 0
  end

  test "counts the units on each panel, with the VCOM bytes read, and names a unit's panel" do
    sign_in_as users(:francois)
    units(:bound).record_panel("002840201000400100000000000000000000000000")
    units(:contested).record_panel("000040201000400100000000000000000000000000")

    get admin_units_path
    assert_select "tr", text: /UNLISTED\s*000040201000400100000000000000000000000000\s*2\s*00, 28/

    get admin_unit_path(units(:bound))
    assert_select ".admin-summary dd", text: "UNLISTED 000040201000400100000000000000000000000000"
    assert_select ".admin-summary dd", text: "28"
  end

  test "heads a unit with its one name, its product and its states, and links its events" do
    sign_in_as users(:francois)

    get admin_unit_path(units(:bound))

    assert_select "h1", text: "go-000001"
    assert_select ".admin-crumb a[href=?]", admin_units_path
    assert_select ".admin-statuses li", text: "Go+"
    assert_select ".admin-statuses .admin-status--ok", text: "activated"
    assert_select ".admin-statuses li", text: "v0.3.0 signed"
    assert_select ".admin-header-actions a[href=?]", admin_events_path(device: "go-000001"), text: "Events"
    assert_select ".admin-summary div", text: /Address\s*000001\s*serial 1/
    assert_select ".admin-summary div", text: /Server key id\s*890026b1/

    get admin_unit_path(units(:bravo))
    assert_select "h1", text: "bravo-3f2a"
    assert_select ".admin-statuses li", text: "Bravo"
    assert_select ".admin-statuses .admin-status", text: /activated/, count: 0
    assert_select ".admin-summary div", text: /Address\s*none/
    assert_select ".admin-summary div", text: /Channel\s*not read/
  end

  # A browser may post a read that names a channel and no source.
  test "shows a channel recorded without its source" do
    sign_in_as users(:francois)
    units(:bound).update!(channel: "beta", channel_from: nil)

    get admin_unit_path(units(:bound))

    assert_response :success
    assert_select ".admin-summary div", text: /Channel\s*beta\z/
  end

  test "shows a unit's keys by their short form, with what an admin may do to each beside its status" do
    sign_in_as users(:francois)

    get admin_unit_path(units(:contested))

    assert_response :success
    assert_select "h2", text: "Keys 2"
    pending = unit_keys(:contested_pending).public_key
    assert_select "tr:has(summary[title=?])", pending do
      assert_select "summary", text: pending.first(8)
      assert_select "details code", text: pending
      assert_select "td[data-label=Status] .admin-status--warn", text: "pending"
      assert_select "td[data-label=Status] form[action=?]", admin_unit_key_promotion_path(unit_keys(:contested_pending))
      assert_select "td[data-label='Registered with']", text: /0\.3\.0\+1234\s*development/
    end
    assert_select "tr:has(summary[title=?]) td[data-label=Status]", unit_keys(:contested_active).public_key do
      assert_select ".admin-status--ok", text: "active"
      assert_select "form[action=?]", admin_unit_key_revocation_path(unit_keys(:contested_active))
    end
    assert_select "th", text: pending, count: 0
    assert_select "[role=status]", text: /A pending key waits/
  end

  test "warns at the top of a unit whose key is registered on another unit, and marks the key shared" do
    sign_in_as users(:francois)
    Unit::Key.create!(unit: units(:contested), public_key: unit_keys(:bound_active).public_key, status: "pending", release: true, version: "0.3.0+1200", server_key_id: "890026b1")

    get admin_unit_path(units(:bound))

    assert_select ".admin-alerts [role=alert]", text: "Its key a1a1a1a1 is also registered on go-000002." do
      assert_select "a[href=?]", admin_unit_path(units(:contested))
    end
    assert_select "tr:has(summary[title=?])", unit_keys(:bound_active).public_key do
      assert_select ".admin-status--alert", text: "shared"
      assert_select "td[data-label='Shared with'] a", text: "go-000002"
    end
  end

  test "links a unit to the visitors who activated it" do
    sign_in_as users(:francois)
    visit = Ahoy::Visit.create!(visit_token: "visit", visitor_token: "pilot-token", started_at: 1.hour.ago)
    Ahoy::Event.create!(name: "unit_activated", visit_id: visit.id, time: 1.hour.ago, properties: { "unit_id" => units(:bound).id })

    get admin_unit_path(units(:bound))

    assert_select "dd a[href=?]", admin_analytics_visitor_path("pilot-token"), text: "pilot-to"
  end

  test "shows each firmware stretch with the track and bootloader read, its variant and how far it is trusted" do
    sign_in_as users(:francois)
    units(:bound).record_firmware(version: "0.4.0+1400", release: true, variant: "standard", source: "read",
      track: "release", bootloader: "development")

    get admin_unit_path(units(:bound))

    assert_select "h2", text: "Firmware 2"
    assert_select "details.admin-help summary", text: "How to read these pages"
    assert_select "tr", text: /v0\.4\.0\s*release\s*development\s*standard\s*reported/
    assert_select "tr", text: /v0\.3\.0\s*release\s*production\s*plus\s*signed/
    assert_select "td[data-label=Trust] .admin-status--ok", text: "signed"
    assert_select "td[data-label=Trust] .admin-status--muted", text: "reported"

    get admin_unit_path(units(:contested))
    assert_select "p", text: /No firmware read yet/
  end

  test "lists the units of every product, and only the activated ones on their tab" do
    sign_in_as users(:francois)

    get admin_units_path
    assert_select "a[href=?]", admin_unit_path(units(:bravo)), text: "bravo-3f2a"
    assert_select "tr", text: /bravo-3f2a\s*Bravo.*v0\.2\.0\s*release\s*reported/m

    get admin_unit_path(units(:bravo))
    assert_select ".admin-summary div", text: /Paired with\s*not read/

    units(:bravo).record_pairing(0x3f2a, source: "read", at: 1.hour.ago)
    get admin_unit_path(units(:bravo))
    assert_select ".admin-summary dd", text: "go-000001 read from the unit"
    assert_select "th", text: "Key", count: 0

    get admin_units_path(activated: "1")
    assert_select "a[href=?]", admin_unit_path(units(:bravo)), count: 0
    assert_select "a[href=?]", admin_unit_path(units(:bound)), text: "go-000001"
  end

  test "lists each unit's newest signed firmware, or the one it registered with until it signs one" do
    sign_in_as users(:francois)
    units(:bound).attest_firmware(version: "0.4.0+1400", release: false)

    get admin_units_path

    assert_select "tr", text: /go-000001.*0\.4\.0\+1400\s*not read\s*signed/m
    assert_select "tr", text: /go-000002.*0\.3\.0\+1200\s*development\s*registered with/m
  end

  test "flags the units that share a key, on the list and beside the key" do
    sign_in_as users(:francois)
    clone = Unit.create!(device_id: vectors["device_id"], serial: 3)
    clone.keys.create!(public_key: unit_keys(:bound_active).public_key, status: :active)

    get admin_units_path
    assert_select "[role=alert]", text: /share a key/ do
      assert_select "a[href=?]", admin_unit_path(units(:bound)), text: "go-000001"
      assert_select "a[href=?]", admin_unit_path(clone)
      assert_select "a[href=?]", admin_unit_path(units(:contested)), count: 0
    end

    get admin_unit_path(units(:bound))
    assert_select "tr:has(summary[title=?]) td[data-label='Shared with'] a[href=?]", unit_keys(:bound_active).public_key, admin_unit_path(clone)
  end

  test "names ten units that share a key and counts the rest" do
    sign_in_as users(:francois)
    Array.new(11) { |index| Unit.create!(device_id: format("%016x", 0xd000 + index), serial: 10 + index) }.each do |unit|
      unit.keys.create!(public_key: unit_keys(:bound_active).public_key, status: :active)
    end

    get admin_units_path

    assert_select "[role=alert]", text: /12 units share a key.*and 2 more\./m do
      assert_select "a", count: 10
    end
  end

  test "flags nothing while every key is on one unit" do
    sign_in_as users(:francois)

    get admin_units_path

    assert_select "[role=alert]", text: /share a key/, count: 0
  end
end
