require "test_helper"

class ContentTest < ActiveSupport::TestCase
  test "outbound_url? is true for external web addresses and false for site, relative, and non-web links" do
    assert Content.outbound_url?("https://www.skydemon.aero/")
    assert Content.outbound_url?("http://forums.skydemon.aero/Topic1.aspx")
    assert Content.outbound_url?("//example.com/path")

    refute Content.outbound_url?("https://skyblip.eu")
    refute Content.outbound_url?("https://skyblip.eu/activate")
    refute Content.outbound_url?("https://www.skyblip.eu/guides")
    refute Content.outbound_url?("/navigation-apps")
    refute Content.outbound_url?("#sources")
    refute Content.outbound_url?("mailto:contact@skyblip.eu")
    refute Content.outbound_url?(nil)
    refute Content.outbound_url?("https://bad url")
  end
end
