require "test_helper"

class Briefing::Devices::DiagnosticsControllerTest < ActionDispatch::IntegrationTest
  test "the diagnostics page holds the capture, the report and the terminal, linked from its device page" do
    get briefing_device_diagnostics_path(device_slug: "bravo-3f2a")

    assert_response :success
    assert_select "h1", text: "Diagnostics"
    assert_select "a.unit-back[href='/briefing/devices/bravo-3f2a']"
    assert_select "form.unit-capture select[name=profile] option[value=mode_s]"
    assert_select "[data-diagnostics-target=report]"
    assert_select "a.unit-row[href='/briefing/devices/bravo-3f2a/terminal']"
    assert_select "main script, main style, main [style], main [onclick]", count: 0

    get briefing_device_path(slug: "bravo-3f2a")
    assert_select "a.unit-row[href='/briefing/devices/bravo-3f2a/diagnostics']"
    assert_select "form.unit-capture", count: 0
  end
end
