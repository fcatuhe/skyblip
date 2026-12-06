require "test_helper"

class Briefing::Devices::Firmwares::ChannelsControllerTest < ActionDispatch::IntegrationTest
  test "the channel page offers the three channels, the beta settings and the cable installs, without GitHub" do
    get briefing_device_firmware_channel_path(device_slug: "go-00012a")

    assert_response :success
    assert_select "h1", text: "Firmware channel"
    assert_select "a.unit-back[href='/briefing/devices/go-00012a/firmware']"
    assert_select "input[type=radio][name=channel]", count: 3
    assert_select "label[for=channel-beta]", text: "Beta"
    assert_select "select[name=panel_drive] option[value=held]", text: "Panel kept powered"
    assert_select "a[data-channel-target=cable][href='/briefing/setup?channel=development']"
    assert_select "a[data-channel-target=cableRelease][href='/briefing/setup']"
    assert_select "turbo-frame#firmware_shelf[src='/briefing/firmwares']"
    assert_select "main script, main style, main [style], main [onclick]", count: 0
  end

  test "the channel page speaks the pilot's language" do
    cookies[:locale] = "fr"
    get briefing_device_firmware_channel_path(device_slug: "bravo-3f2a")

    assert_select "h1", text: "Canal du firmware"
    assert_select "label[for=channel-development]", text: "Développement"
  end
end
