require "test_helper"

class Content::PilotGuideLinksTest < ActionDispatch::IntegrationTest
  test "comparison pages link to their localized PowerFLARM Flex and LilyGO T-Echo articles" do
    Content::Page.all.select { it.base_slug == "compare" }.each do |page|
      get page.url_path

      %w[articles/powerflarm-flex-or-adsl articles/lilygo-t-echo].each do |target_slug|
        target_path = Content::Page.find_by(base_slug: target_slug, locale: page.locale).url_path
        assert_select "main a[href=?]", target_path, { minimum: 1 }, "#{page.url_path} -> #{target_path}"
      end
    end
  end

  test "install pages link to their localized LilyGO T-Echo article and Bravo page" do
    Content::Page.all.select { it.base_slug == "install" }.each do |page|
      get page.url_path

      %w[articles/lilygo-t-echo skyblip-bravo].each do |target_slug|
        target_path = Content::Page.find_by(base_slug: target_slug, locale: page.locale).url_path
        assert_select "main a[href=?]", target_path, { minimum: 1 }, "#{page.url_path} -> #{target_path}"
      end
    end
  end

  test "Tango pages link to their localized SkyDemon receiver article" do
    Content::Page.all.select { it.base_slug == "skyblip-tango" }.each do |page|
      get page.url_path

      article_path = Content::Page.find_by(base_slug: "articles/skydemon-traffic-receiver", locale: page.locale).url_path
      assert_select "main a[href=?]", article_path, { minimum: 1 }, "#{page.url_path} -> #{article_path}"
    end
  end
end
