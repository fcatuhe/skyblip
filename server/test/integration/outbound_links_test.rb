require "test_helper"

class OutboundLinksTest < ActionDispatch::IntegrationTest
  include PublishedPageAssertions

  test "every navigation apps page opens all outbound links in a new tab" do
    Content::Page.all.select { it.base_slug == "navigation-apps" }.each do |page|
      get page.url_path

      assert_response :success, page.url_path
      outbound = assert_outbound_links_open_in_new_tab(page.url_path)
      assert_operator outbound.size, :>=, 20, page.url_path
    end
  end

  test "changelogs open all outbound links in a new tab, with or without GitHub releases" do
    VCR.use_cassette("github/simulator", allow_playback_repeats: true) do
      Content::Changelog::SLUGS.each_key do |locale|
        path = Content::Changelog.path_for(locale)
        get path

        assert_response :success, path
        assert_not_empty assert_outbound_links_open_in_new_tab(path), path
      end
    end

    Rails.cache.clear
    VCR.use_cassette("github/unavailable") do
      get "/whats-new"

      assert_response :success
      assert_not_empty assert_outbound_links_open_in_new_tab("/whats-new")
    end
  end

  test "briefing views open all outbound links in a new tab" do
    get briefing_setup_path
    assert_response :success
    assert_not_empty assert_outbound_links_open_in_new_tab(briefing_setup_path)

    get briefing_device_path(slug: "post-00012a")
    assert_response :success
    assert_not_empty assert_outbound_links_open_in_new_tab("/briefing/devices/post-00012a")

    get briefing_device_firmware_path(device_slug: "go-00012a")
    assert_response :success
    assert_select "a[data-firmware-target=release][target=_blank]:not([rel~=noopener])", 1
    assert_outbound_links_open_in_new_tab("/briefing/devices/go-00012a/firmware")

    get briefing_ownship_path(type: "light_aircraft")
    assert_response :success
    assert_not_empty assert_outbound_links_open_in_new_tab(briefing_ownship_path)

    VCR.use_cassette("github/releases") do
      get briefing_firmwares_path
    end
    assert_response :success
    assert_not_empty assert_outbound_links_open_in_new_tab(briefing_firmwares_path)

    VCR.use_cassette("github/simulator") do
      with_config(simulator_build: nil) { get briefing_simulator_build_path }
    end
    assert_response :success
    assert_not_empty assert_outbound_links_open_in_new_tab(briefing_simulator_build_path)
  end

  test "no view template has a static outbound anchor without target blank" do
    Rails.root.glob("app/views/**/*.html.erb").each do |path|
      Nokogiri::HTML5.fragment(path.read).css("a[href]").each do |link|
        next unless Content.outbound_url?(link["href"])

        assert_equal "_blank", link["target"], "#{path.relative_path_from(Rails.root)}: #{link.to_html}"
        assert_not_includes link["rel"].to_s.split, "noopener", "#{path.relative_path_from(Rails.root)}: #{link.to_html}"
      end
    end
  end

  test "no view template, helper, or content page carries redundant rel noopener" do
    Rails.root.glob("{app/views,content/pages}/**/*.html.erb").concat(Rails.root.glob("app/helpers/**/*.rb")).each do |path|
      assert_no_match(/\bnoopener\b/, path.read, path.relative_path_from(Rails.root).to_s)
    end
  end
end
