require "test_helper"

class Content::LlmsFullControllerTest < ActionDispatch::IntegrationTest
  test "rate limits llms-full.txt to 30 requests a minute across locales with Retry-After" do
    15.times do
      get "/llms-full.txt"
      assert_response :success
      get "/fr/llms-full.txt"
      assert_response :success
    end

    get "/de/llms-full.txt"

    assert_response :too_many_requests
    assert_equal "60", response.headers["Retry-After"]
  end

  test "rate limits rotating IPv6 addresses within one /56 network together" do
    30.times do |index|
      get "/llms-full.txt", env: { "REMOTE_ADDR" => "2001:db8:4:#{index.to_s(16)}::1" }
      assert_response :success
    end

    get "/llms-full.txt", env: { "REMOTE_ADDR" => "2001:db8:4:ff::9" }

    assert_response :too_many_requests
    assert_equal "60", response.headers["Retry-After"]

    get "/llms-full.txt", env: { "REMOTE_ADDR" => "2001:db8:4:100::1" }
    assert_response :success
  end

  test "serves llms-full.txt with a public max-age and no cookies" do
    get "/llms-full.txt"

    assert_response :success
    assert_includes response.headers["Cache-Control"], "public"
    assert_includes response.headers["Cache-Control"], "max-age=3600"
    assert_nil response.headers["Set-Cookie"]
  end
end
