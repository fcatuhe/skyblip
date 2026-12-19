require "test_helper"

class ApplicationHelperTest < ActionView::TestCase
  test "robots_content marks noindex pages as noindex, follow in production" do
    @page = Content::Page.find("et-voila", locale: :en)
    assert_equal "noindex, follow", robots_content(production: true)
    assert_equal "noindex, nofollow", robots_content(production: false)

    @page = Content::Page.find("ads-l", locale: :en)
    assert_equal "index, follow", robots_content(production: true)
  end
end
