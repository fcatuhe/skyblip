require "test_helper"

class ModulePreloadTest < ActionDispatch::IntegrationTest
  test "a briefing page preloads every skyblip module, so Stimulus connects without an import waterfall, and a content page none" do
    get "/briefing/setup"
    assert_equal Rails.root.glob("app/javascript/skyblip/*.js").size, skyblip_preloads.size
    assert_includes skyblip_preloads.join, "/skyblip/update-"

    get "/"
    assert_empty skyblip_preloads
  end

  private
    def skyblip_preloads = css_select("link[rel=modulepreload]").map { it["href"] }.grep(%r{/skyblip/})
end
