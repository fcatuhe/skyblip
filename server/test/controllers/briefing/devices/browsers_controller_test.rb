require "test_helper"

class Briefing::Devices::BrowsersControllerTest < ActionDispatch::IntegrationTest
  test "the trusted browsers have their own page, linked from the device page" do
    get briefing_device_browsers_path(device_slug: "go-00012a")

    assert_response :success
    assert_select "h1", text: "Trusted browsers"
    assert_select "a.unit-back[href='/briefing/devices/go-00012a']"
    assert_select "ul.unit-browser-list"
    assert_select "main script, main style, main [style], main [onclick]", count: 0

    get briefing_device_path(slug: "go-00012a")
    assert_select "a.unit-row[href='/briefing/devices/go-00012a/browsers']"
  end
end
