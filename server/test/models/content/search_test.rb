require "test_helper"

class Content::SearchTest < ActiveSupport::TestCase
  test "a question finds its page by its rarer words, with the paragraph that answers" do
    result = Content::Search.new("How do I see the traffic in SkyDemon?", locale: :en).results.first

    assert_equal "/articles/skydemon-traffic-receiver", result.page.url_path
    assert_match(/SkyDemon/, result.excerpt)
    assert_operator result.excerpt.size, :<=, Content::Search::EXCERPT
  end

  test "of the paragraphs that match as well, the excerpt is the shortest, so a long table does not cut the word off" do
    result = Content::Search.new("SkyDemon Bluetooth", locale: :en).results.find { it.page.url_path == "/navigation-apps" }

    assert_match(/SkyDemon/, result.excerpt)
  end

  test "a one-word search gets the paragraph that explains the word, not the heading that names it" do
    result = Content::Search.new("ForeFlight", locale: :en).results.find { it.page.url_path == "/navigation-apps" }

    assert_match(/ForeFlight/, result.excerpt)
    assert_not result.excerpt.start_with?("#"), result.excerpt
  end

  test "a search reads one language, and finds a word with or without its accents" do
    assert_equal "/fr/ecrans", Content::Search.new("ecrans du Go", locale: :fr).results.first.page.url_path
    assert_equal "/fr/ecrans", Content::Search.new("Écrans du Go", locale: :fr).results.first.page.url_path
    assert Content::Search.new("batterie", locale: :fr).results.all? { it.page.locale == :fr }
  end

  test "a question with no word on any page finds nothing" do
    assert_empty Content::Search.new("zzyzx", locale: :en).results
    assert_empty Content::Search.new("?!", locale: :en).results
  end
end
