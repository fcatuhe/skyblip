require "test_helper"

class Admin::UnitsControllerTest < ActionDispatch::IntegrationTest
  test "forbids a user who is not an admin" do
    sign_in_as users(:amelie)

    get admin_units_path

    assert_response :forbidden
  end

  test "lists the units by address and build, and the server key this server holds" do
    sign_in_as users(:francois)

    get admin_units_path

    assert_response :success
    assert_select "a[href=?]", admin_unit_path(units(:contested)), text: "000002"
    assert_select "tr", text: /000001.*v0\.3\.0.*release/m
    assert_select "dd", text: /890026b1, public key #{vectors["server_public_key"]}/
  end

  test "counts the units on each panel, with the VCOM bytes read, and names a unit's panel" do
    sign_in_as users(:francois)
    units(:bound).record_panel("002840201000400100000000000000000000000000")
    units(:contested).record_panel("000040201000400100000000000000000000000000")

    get admin_units_path
    assert_select "tr", text: /UNLISTED\s*000040201000400100000000000000000000000000\s*2\s*00, 28/

    get admin_unit_path(units(:bound))
    assert_select "dd", text: "UNLISTED, 000040201000400100000000000000000000000000"
    assert_select "dd", text: "28"
  end

  test "shows a unit's keys with what an admin may do to each" do
    sign_in_as users(:francois)

    get admin_unit_path(units(:contested))

    assert_response :success
    assert_select "form[action=?]", admin_unit_key_promotion_path(unit_keys(:contested_pending))
    assert_select "form[action=?]", admin_unit_key_revocation_path(unit_keys(:contested_active))
    assert_select "tr", text: /#{unit_keys(:contested_pending).public_key}.*0\.3\.0\+1234.*development/m
    assert_select "tr:has(th:contains(?)) .admin-status--warn", unit_keys(:contested_pending).public_key, text: "pending"
    assert_select "tr:has(th:contains(?)) .admin-status--ok", unit_keys(:contested_active).public_key, text: "active"
  end

  test "marks a key registered on another unit as shared" do
    sign_in_as users(:francois)
    Unit::Key.create!(unit: units(:contested), public_key: unit_keys(:bound_active).public_key, status: "pending", release: true, version: "0.3.0+1200", server_key_id: "890026b1")

    get admin_unit_path(units(:bound))

    assert_select "tr:has(th:contains(?)) .admin-status--alert", unit_keys(:bound_active).public_key, text: "shared"
  end

  test "links a unit to the visitors who activated it" do
    sign_in_as users(:francois)
    visit = Ahoy::Visit.create!(visit_token: "visit", visitor_token: "pilot-token", started_at: 1.hour.ago)
    Ahoy::Event.create!(name: "unit_activated", visit_id: visit.id, time: 1.hour.ago, properties: { "unit_id" => units(:bound).id })

    get admin_unit_path(units(:bound))

    assert_select "dd a[href=?]", admin_analytics_visitor_path("pilot-token"), text: "pilot-to"
  end

  test "shows each firmware stretch with the track and bootloader read, its variant and where it came from" do
    sign_in_as users(:francois)
    units(:bound).record_firmware(version: "0.4.0+1400", release: true, variant: "standard", source: "read",
      track: "release", bootloader: "development")

    get admin_unit_path(units(:bound))

    assert_select "dd", text: "skyBlip Go"
    assert_select "dd", text: "plus"
    assert_select "details.admin-help summary", text: "How to read these pages"
    assert_select "tr", text: /v0\.4\.0.*release.*development.*standard.*reported by a browser/m
    assert_select "tr", text: /v0\.3\.0.*release.*production.*plus.*signed by the unit/m
    assert_select "td .admin-status--ok", text: "signed by the unit"
    assert_select "td .admin-status--muted", text: "reported by a browser"

    get admin_unit_path(units(:contested))
    assert_select "p", text: /None yet/
  end

  test "lists the units of every product, and only the activated ones when asked" do
    sign_in_as users(:francois)

    get admin_units_path
    assert_select "a[href=?]", admin_unit_path(units(:bravo)), text: "bravo-3f2a"
    assert_select "tr", text: /bravo-3f2a.*skyBlip Bravo.*v0\.2\.0.*reported by a browser/m

    get admin_unit_path(units(:bravo))
    assert_select "dd", text: "none, the unit transmits on no address"
    assert_select "dd", text: "not read yet"

    units(:bravo).record_pairing(0x3f2a, source: "read", at: 1.hour.ago)
    get admin_unit_path(units(:bravo))
    assert_select "dd", text: "000001, read from the unit"
    assert_select "th", text: "Public key", count: 0

    get admin_units_path(activated: "1")
    assert_select "a[href=?]", admin_unit_path(units(:bravo)), count: 0
    assert_select "a[href=?]", admin_unit_path(units(:bound)), text: "000001"
  end

  test "lists each unit's newest signed firmware, or the one it registered with until it signs one" do
    sign_in_as users(:francois)
    units(:bound).attest_firmware(version: "0.4.0+1400", release: false)

    get admin_units_path

    assert_select "tr", text: /000001.*0\.4\.0\+1400.*not read/m
    assert_select "tr", text: /000002.*0\.3\.0\+1200/m
  end

  test "flags the units that share a key, on the list and beside the key" do
    sign_in_as users(:francois)
    clone = Unit.create!(device_id: vectors["device_id"], serial: 3)
    clone.keys.create!(public_key: unit_keys(:bound_active).public_key, status: :active)

    get admin_units_path
    assert_select "[role=alert]", text: /share a key/ do
      assert_select "a[href=?]", admin_unit_path(units(:bound)), text: "000001"
      assert_select "a[href=?]", admin_unit_path(clone), text: "000003"
      assert_select "a[href=?]", admin_unit_path(units(:contested)), count: 0
    end

    get admin_unit_path(units(:bound))
    assert_select "tr", text: /#{unit_keys(:bound_active).public_key}.*000003/m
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
