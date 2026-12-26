require "test_helper"

class Briefing::SetupsControllerTest < ActionDispatch::IntegrationTest
  test "the setup page asks for the installers on its own request, so it renders without GitHub" do
    get "/briefing/setup"

    assert_response :success
    assert_select "turbo-frame#installers[src='/briefing/installer']"
    assert_equal [ "It is plugged in", "It is switched on nearby" ], css_select("[data-panel=start] .app-actions button").map(&:text)
  end

  test "the channel page's cable link asks the installers for that channel, and only for a channel there is" do
    get "/briefing/setup", params: { channel: "development" }
    assert_select "turbo-frame#installers[src='/briefing/installer?channel=development']"

    get "/briefing/setup", params: { channel: "nightly" }
    assert_select "turbo-frame#installers[src='/briefing/installer']"
  end

  test "a partner named for the pairing is kept only when it is a device slug" do
    get "/briefing/setup", params: { for: "go-000003" }
    assert_select "[data-setup-partner-value='go-000003']"

    get "/briefing/setup", params: { for: "../admin" }
    assert_select "[data-setup-partner-value]", count: 0
  end

  test "a unit installed on another device opens the setup on its Connect step" do
    get "/briefing/setup", params: { installed: "go", tag: "3F2A", build: "0.8.1+2708" }
    assert_select "[data-setup-installed-value='go'][data-setup-tag-value='3f2a'][data-setup-build-value='0.8.1+2708']"

    get "/briefing/setup", params: { installed: "router", tag: "3F2A" }
    assert_select "[data-setup-installed-value]", count: 0
  end

  test "a product hint pictures the product, and an unknown one is dropped" do
    get "/briefing/setup", params: { product: "skypost" }
    assert_select "[data-setup-product-value=skypost] .setup-hint img"

    get "/briefing/setup", params: { product: "router" }
    assert_select "[data-setup-product-value], .setup-hint", count: 0
  end

  test "skyblip.eu/setup, the address a pilot types on the other device, opens the setup" do
    get "/setup"

    assert_redirected_to "/briefing/setup"
  end
end
