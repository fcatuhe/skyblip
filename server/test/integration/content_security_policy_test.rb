require "test_helper"

class ContentSecurityPolicyTest < ActionDispatch::IntegrationTest
  test "a page runs only the scripts this site serves or its nonce names, and no plugin" do
    get "/"

    nonce = policy.fetch("script-src").grep(/\A'nonce-/).sole.delete_prefix("'nonce-").delete_suffix("'")
    assert_equal [ "'self'", "'wasm-unsafe-eval'", "'nonce-#{nonce}'" ], policy.fetch("script-src")
    assert_equal [ "'none'" ], policy.fetch("object-src")
    assert_equal [ "'self'" ], policy.fetch("base-uri")

    inline_scripts = css_select("script:not([src])").reject { |script| script["type"] == "application/ld+json" }
    assert_not_empty inline_scripts
    assert_equal [ nonce ], inline_scripts.map { |script| script["nonce"] }.uniq
  end

  test "a page loads styles, fonts and images from this site only, and frames on no other" do
    get "/briefing"

    assert_equal [ "'self'" ], policy.fetch("default-src")
    assert_equal [ "'self'", "data:" ], policy.fetch("img-src")
    assert_equal [ "'self'" ], policy.fetch("frame-ancestors")
    assert_not_includes policy.fetch("style-src"), "'unsafe-inline'"
  end

  test "the chart reaches the tile server and nothing else off this site" do
    get "/briefing/comparison"

    assert_equal [ "'self'", "https://data.geopf.fr" ], policy.fetch("connect-src")
  end

  private
    def policy
      response.headers.fetch("Content-Security-Policy").split(";").to_h do |directive|
        name, *sources = directive.split
        [ name, sources ]
      end
    end
end
