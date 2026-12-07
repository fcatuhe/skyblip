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

  test "shows a unit's keys with what an admin may do to each" do
    sign_in_as users(:francois)

    get admin_unit_path(units(:contested))

    assert_response :success
    assert_select "form[action=?]", admin_unit_key_promotion_path(unit_keys(:contested_pending))
    assert_select "form[action=?]", admin_unit_key_revocation_path(unit_keys(:contested_active))
    assert_select "tr", text: /#{unit_keys(:contested_pending).public_key}.*0\.3\.0\+1234.*development/m
  end

  test "links a unit to the visitors who activated it" do
    sign_in_as users(:francois)
    visit = Ahoy::Visit.create!(visit_token: "visit", visitor_token: "pilot-token", started_at: 1.hour.ago)
    Ahoy::Event.create!(name: "unit_activated", visit_id: visit.id, time: 1.hour.ago, properties: { "unit_id" => units(:bound).id })

    get admin_unit_path(units(:bound))

    assert_select "dd a[href=?]", admin_analytics_visitor_path("pilot-token"), text: "pilot-to"
  end

  test "shows each firmware stretch with its variant and where it came from" do
    sign_in_as users(:francois)
    units(:bound).record_firmware(version: "0.4.0+1400", release: false, variant: "standard", source: "read")

    get admin_unit_path(units(:bound))

    assert_select "dd", text: "skyBlip Go"
    assert_select "dd", text: "plus"
    assert_select "details.admin-help summary", text: "How to read these pages"
    assert_select "tr", text: /0\.4\.0\+1400.*development.*standard.*reported by a browser/m
    assert_select "tr", text: /v0\.3\.0.*release.*plus.*signed by the unit/m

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
    assert_select "th", text: "Public key", count: 0

    get admin_units_path(activated: "1")
    assert_select "a[href=?]", admin_unit_path(units(:bravo)), count: 0
    assert_select "a[href=?]", admin_unit_path(units(:bound)), text: "000001"
  end

  test "lists each unit's newest signed firmware, or the one it registered with until it signs one" do
    sign_in_as users(:francois)
    units(:bound).attest_firmware(version: "0.4.0+1400", release: false)

    get admin_units_path

    assert_select "tr", text: /000001.*0\.4\.0\+1400.*development/m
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

  test "makes the links that propose a channel, the aircraft, settings and a capture to the unit's pilot, and leaves blank fields out" do
    sign_in_as users(:francois)

    get admin_unit_path(units(:bound), proposal: { channel: "beta", callsign: "F-ABCD", aircraft_address: "", alarm: "loud", mode_s: "false", profile: "power_run" })

    assert_response :success
    assert_select "a[href=?]", "http://www.example.com/briefing/devices/go-000001?alarm=loud&callsign=F-ABCD&mode_s=false"
    assert_select "a[href=?]", "http://www.example.com/briefing/devices/go-000001/diagnostics?profile=power_run"
    assert_select "a[href=?]", "http://www.example.com/briefing/devices/go-000001/firmware/channel?channel=beta"
    assert_select "button[data-copy-to-clipboard-content-value=?]", "http://www.example.com/briefing/devices/go-000001/firmware/channel?channel=beta"
    assert_select "select[name=?] option[selected][value=beta]", "proposal[channel]"
  end

  test "offers no link until a field is chosen, and no form for a unit Briefing has no page for" do
    sign_in_as users(:francois)

    get admin_unit_path(units(:bound), proposal: { screen_test: "0" })
    assert_select "form[action=?][method=get]", admin_unit_path(units(:bound))
    assert_select ".admin-link", count: 0

    waiting = Unit.create!(device_id: "1111222233334444", product: "go", bluetooth_tag: 16170)
    get admin_unit_path(waiting, proposal: { channel: "beta" })
    assert_select "form[action=?][method=get]", admin_unit_path(waiting), count: 0
    assert_select ".admin-link", count: 0
  end
  test "makes the link that asks a Go for a screen test, and offers none to a Bravo" do
    sign_in_as users(:francois)

    get admin_unit_path(units(:bound), proposal: { screen_test: "1" })
    assert_select "a[href=?]", "http://www.example.com/briefing/devices/go-000001/screen_test"

    get admin_unit_path(units(:bravo))
    assert_select "form[action=?][method=get]", admin_unit_path(units(:bravo))
    assert_select "input[type=checkbox][name=?]", "proposal[screen_test]", count: 0
  end
end
