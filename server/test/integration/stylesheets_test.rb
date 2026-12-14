require "test_helper"

class StylesheetsTest < ActionDispatch::IntegrationTest
  include PublishedPageAssertions

  test "a public page links the site's stylesheets and only the areas it uses" do
    %w[index skyblip-go about].each do |base_slug|
      page = Content::Page.find_by(base_slug:, locale: :en)
      get page.url_path

      assert_published_page_stylesheets(page)
    end
  end

  test "the admin, the sign-in page and the briefing pages link their own areas" do
    get "/session/new"
    assert_equal %w[admin], linked_areas

    get "/briefing/simulator"
    assert_equal %w[simulator workbench briefing], linked_areas

    get "/briefing/console"
    assert_equal %w[workbench briefing], linked_areas

    get "/briefing/ownship"
    assert_equal %w[ownship briefing], linked_areas

    %w[/briefing /briefing/activate /briefing/tools /briefing/devices/go-00012a /briefing/devices/go-00012a/firmware].each do |path|
      get path
      assert_equal %w[briefing], linked_areas, path
    end

    sign_in_as users(:francois)
    get "/admin/users"
    assert_equal %w[admin], linked_areas
  end

  test "the frames the briefing pages load link their areas when opened on their own" do
    VCR.use_cassette("github/releases", allow_playback_repeats: true) do
      { "/briefing/firmwares" => %w[briefing],
        "/briefing/simulator_build" => %w[simulator briefing],
        "/briefing/simulator_build?mode=workbench" => %w[simulator workbench briefing] }.each do |path, areas|
        get path

        assert_response :success, path
        assert_equal areas, linked_areas, path
      end
    end
  end

  test "the layer order is declared before any stylesheet that uses a layer" do
    get "/briefing/simulator"

    assert_equal "_global.css", stylesheets.first
  end
end
