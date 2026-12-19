require "test_helper"

class Briefing::Setups::HandoffsControllerTest < ActionDispatch::IntegrationTest
  test "the code a computer shows opens the setup on a phone, on the unit it installed" do
    get "/briefing/setup/handoff", params: { installed: "go", tag: "3F2A" }

    assert_response :success
    assert_equal "image/svg+xml", response.media_type
    assert_equal Briefing::Handoff.new(product: "go").code("http://www.example.com/briefing/setup?installed=go&tag=3f2a"), response.body
  end

  test "a code is drawn only for a product" do
    get "/briefing/setup/handoff", params: { installed: "https://evil.example" }

    assert_response :not_found
  end

  test "a publicly cached handoff code sets no analytics cookies and records no visit" do
    was = Ahoy.api_only
    Ahoy::Event.delete_all
    Ahoy::Visit.delete_all
    Ahoy.api_only = false

    get "/briefing/setup/handoff", params: { installed: "go", tag: "3F2A" },
      headers: { "User-Agent" => "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15" }

    assert_response :success
    assert_includes response.headers["Cache-Control"], "public"
    assert_nil response.headers["Set-Cookie"]
    assert_equal 0, Ahoy::Visit.count
    assert_equal 0, Ahoy::Event.count
  ensure
    Ahoy.api_only = was
  end
end
