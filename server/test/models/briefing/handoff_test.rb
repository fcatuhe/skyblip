require "test_helper"

class Briefing::HandoffTest < ActiveSupport::TestCase
  test "a handoff names the product installed and the tag the unit will advertise" do
    %w[go bravo skypost].each do |product|
      handoff = Briefing::Handoff.from(installed: product, tag: "3F2A")

      assert_equal product, handoff.product
      assert_equal({ installed: product, tag: "3f2a" }, handoff.to_query)
    end
  end

  test "a tag that is no tag is dropped, and a product that is none is no handoff" do
    assert_equal({ installed: "bravo" }, Briefing::Handoff.from(installed: "bravo", tag: "<script>").to_query)
    assert_nil Briefing::Handoff.from(installed: "router")
    assert_nil Briefing::Handoff.from({})
  end

  test "a handoff carries the expected build, the step to resume and what the owner came to do" do
    %w[go skypost].each do |product|
      handoff = Briefing::Handoff.from(installed: product, tag: "3f2a", build: "0.9.0+4000", stage: "connect", intent: "activate")

      assert_equal({ installed: product, tag: "3f2a", build: "0.9.0+4000", stage: "connect", intent: "activate" }, handoff.to_query)
    end
  end

  test "an intent the product has no use for is dropped, and so are a build, a stage and an intent that are none" do
    assert_nil Briefing::Handoff.from(installed: "bravo", intent: "activate").intent
    assert_nil Briefing::Handoff.from(installed: "skypost", intent: "pair").intent
    assert_equal "pair", Briefing::Handoff.from(installed: "bravo", intent: "pair").intent
    assert_equal({ installed: "skypost" }, Briefing::Handoff.from(installed: "skypost", build: "latest", stage: "admin", intent: "erase").to_query)
  end

  test "secrets and hardware IDs never reach the code" do
    handoff = Briefing::Handoff.from(installed: "skypost", tag: "0a0b0c0d0e0f1011", device_id: "0a0b0c0d0e0f1011", wifi_passphrase: "hunter22", trusted: "true")

    assert_equal({ installed: "skypost" }, handoff.to_query)
  end
end
