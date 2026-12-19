require "test_helper"

class StaticCacheControlTest < ActiveSupport::TestCase
  test "overrides long cache headers on sitemap and robots files only" do
    inner = ->(_env) { [ 200, { "cache-control" => "public, max-age=31556952" }, [ "ok" ] ] }
    middleware = StaticCacheControl.new(inner)

    %w[/robots.txt /sitemap.xml /sitemap.xml.gz].each do |path|
      _, headers, = middleware.call({ "PATH_INFO" => path })
      assert_equal "public, max-age=3600", headers["cache-control"], path
    end

    _, asset_headers, = middleware.call({ "PATH_INFO" => "/assets/application-12345678.css" })
    assert_equal "public, max-age=31556952", asset_headers["cache-control"]
  end

  test "leaves non-200 responses untouched" do
    inner = ->(_env) { [ 404, { "cache-control" => "no-cache" }, [ "missing" ] ] }
    middleware = StaticCacheControl.new(inner)

    _, headers, = middleware.call({ "PATH_INFO" => "/sitemap.xml" })
    assert_equal "no-cache", headers["cache-control"]
  end
end
