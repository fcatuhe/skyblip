require "digest"
require "test_helper"

class SecurityHeadersTest < ActionDispatch::IntegrationTest
  test "pages send a Permissions-Policy that disables unused features and keeps the APIs skyBlip uses" do
    %w[/ /briefing].each do |path|
      get path
      assert_response :success, path

      directives = parse_permissions_policy(response.headers["Permissions-Policy"])

      %w[
        accelerometer autoplay camera display-capture encrypted-media
        geolocation gyroscope hid idle-detection keyboard-map
        magnetometer microphone midi payment picture-in-picture usb web-share
      ].each do |feature|
        assert_equal "()", directives[feature], "#{path} should disable #{feature}"
      end

      assert_equal "(self)", directives["bluetooth"], path
      assert_equal "(self)", directives["fullscreen"], path
      assert_equal "(self)", directives["screen-wake-lock"], path
      assert_equal "(self)", directives["serial"], path
      assert_nil response.headers["Feature-Policy"], path
    end
  end

  test "error pages send baseline security headers and a CSP that only allows 404.html's script" do
    error_env = {
      "action_dispatch.show_detailed_exceptions" => false,
      "action_dispatch.show_exceptions" => :all
    }

    get "/nonexistent-security-header-check", env: error_env
    assert_response :not_found
    assert_baseline_headers

    csp = parse_csp(response.headers["Content-Security-Policy"])
    expected_hash = "'sha256-#{Digest::SHA256.base64digest(inline_404_script)}'"
    assert_equal [ "'none'" ], csp["default-src"]
    assert_equal [ expected_hash ], csp["script-src"]
    assert_equal [ "'unsafe-inline'" ], csp["style-src"]
    assert_equal [ "'self'", "data:" ], csp["img-src"]
    assert_equal [ "'self'" ], csp["frame-ancestors"]
    assert_equal [ "'none'" ], csp["base-uri"]
    assert_equal [ "'none'" ], csp["form-action"]

    get "/briefing.xml", env: error_env
    assert_response :not_acceptable
    assert_baseline_headers
    assert_predicate response.headers["Content-Security-Policy"], :present?
  end

  test "route redirects and static files send baseline security headers without clobbering controller policies" do
    get "/fr/"
    assert_response :moved_permanently
    assert_baseline_headers

    get "/robots.txt"
    assert_response :success
    assert_baseline_headers
    assert_nil response.headers["Content-Security-Policy"]

    get "/404.html"
    assert_response :success
    assert_baseline_headers
    assert_predicate response.headers["Content-Security-Policy"], :present?

    get "/presentations"
    assert_response :forbidden
    assert_equal "no-referrer", response.headers["Referrer-Policy"]
    assert_includes response.headers["Content-Security-Policy"], "frame-src 'none'"
    assert_predicate response.headers["Permissions-Policy"], :present?
  end

  private
    def assert_baseline_headers
      assert_equal "nosniff", response.headers["X-Content-Type-Options"]
      assert_equal "SAMEORIGIN", response.headers["X-Frame-Options"]
      assert_equal "strict-origin-when-cross-origin", response.headers["Referrer-Policy"]
      assert_predicate response.headers["Permissions-Policy"], :present?
    end

    def parse_permissions_policy(header)
      assert_predicate header, :present?, "expected Permissions-Policy header"
      header.split(",").to_h do |entry|
        name, value = entry.strip.split("=", 2)
        [ name, value ]
      end
    end

    def parse_csp(header)
      assert_predicate header, :present?, "expected Content-Security-Policy header"
      header.split(";").to_h do |directive|
        name, *sources = directive.split
        [ name, sources ]
      end
    end

    def inline_404_script
      Rails.root.join("public/404.html").read[/<script>(.*?)<\/script>/m, 1]
    end
end
