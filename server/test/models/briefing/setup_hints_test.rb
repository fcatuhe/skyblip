require "test_helper"

class Briefing::SetupHintsTest < ActiveSupport::TestCase
  test "a known product, partner, channel and intent are kept, and anything else is dropped" do
    hints = hints(product: "bravo", for: "go-000003", channel: "development", intent: "pair")
    assert_equal [ "bravo", "go-000003", "development", "pair" ], [ hints.product.code, hints.partner, hints.channel, hints.intent ]

    hints = hints(product: "router", for: "../admin", channel: "nightly", intent: "erase")
    assert_equal [ nil, nil, nil, nil ], [ hints.product, hints.partner, hints.channel, hints.intent ]
    assert_nil hints(product: "bravo", for: "go-#{"a" * 9}").partner
  end

  test "a station cannot pair, so its hint drops that intent" do
    assert_nil hints(product: "skypost", intent: "pair").intent
    assert_equal "activate", hints(product: "skypost", intent: "activate").intent
    assert_nil hints(product: "skypost", for: "post-00012a").partner
  end

  test "an installed unit names its product, and one that contradicts the hint is dropped" do
    assert_equal "skypost", hints(installed: "skypost", tag: "0A44").product.code
    assert_nil hints(product: "skypost", installed: "go", tag: "3f2a").handoff
  end

  test "the station installer's address becomes a skyPost hint with only what was validated" do
    assert_equal "/briefing/setup?product=skypost", Briefing::SetupHints.station_path({})
    assert_equal "/briefing/setup?intent=activate&product=skypost", Briefing::SetupHints.station_path("intent" => "activate", "next" => "https://example.com", "product" => "go")
    assert_equal "/briefing/setup?build=0.8.5%2B3952&installed=skypost&product=skypost&tag=0a44",
      Briefing::SetupHints.station_path("installed" => "skypost", "tag" => "0A44", "build" => "0.8.5+3952")
  end

  private
    def hints(**params) = Briefing::SetupHints.from_params(params)
end
