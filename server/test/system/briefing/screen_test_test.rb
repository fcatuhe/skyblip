require "application_system_test_case"

class Briefing::ScreenTestTest < ApplicationSystemTestCase
  SCREEN_CAPTURE = %w[
    0107b00400f15365ff1f0000921000000700010203010400
    1f07b00400f153650314280a68019c01e81c0000cc5b0000
    2003b00400f153650104020032ef00000000000000000000
    1103b00400f15365a00f0000090000000000000000000000
  ].join.freeze
  WAYS = %w[stock held split vcom lilygo].freeze

  test "a Go runs a screen test the pilot scores way by way, and the page sends it with the scores once it stops" do
    in_range a_go
    on_the_shelf do
      start_the_screen_test
      shown("electrical")
      assert_selector "[data-diagnostics-target=screenTestState]", text: "The device is reading the screen's settings."
      WAYS.zip(%w[Gone Grey Still\ black Grey Still\ black]).each_with_index do |(way, score), index|
        shown(way)
        assert_selector "[data-diagnostics-target=screenTestState]", text: "On the screen now: #{index + 1}/5 #{way.upcase}."
        within("fieldset.is-current", text: "#{index + 1}/5 #{way.upcase}") { choose score }
      end
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{SCREEN_CAPTURE.to_json})")

      assert_selector ".unit-message.is-good", text: /Sent. Give your support code \w{4}-\w{4} when you write to us./
      capture = Capture.sole
      assert_equal [ "go-00012a", "screen" ], [ capture.device, capture.profile ]
      assert_equal({ "stock" => "gone", "held" => "grey", "split" => "black", "vcom" => "grey", "lilygo" => "black" }, capture.scores)
    end
  end

  test "once the test stops the page lists the five ways, and sends when the last is scored" do
    in_range a_go
    on_the_shelf do
      start_the_screen_test
      shown("stock")
      within("fieldset.is-current", text: "1/5 STOCK") { choose "Grey" }
      shown("lilygo")
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{SCREEN_CAPTURE.to_json})")

      assert_selector "[data-diagnostics-target=screenTestState]", text: "The screen test is done."
      assert_no_text "The screen test runs."
      assert_selector "fieldset.unit-screen-way", count: 5
      assert_no_selector ".unit-message.is-good", text: "Sent."
      WAYS.drop(1).each_with_index do |way, index|
        within("fieldset.unit-screen-way", text: "#{index + 2}/5 #{way.upcase}") { choose "Still black" }
      end

      assert_selector ".unit-message.is-good", text: "Sent."
      assert_equal({ "stock" => "grey", "held" => "black", "split" => "black", "vcom" => "black", "lilygo" => "black" }, Capture.sole.scores)
    end
  end

  test "a Bravo offers no screen test" do
    in_range a_bravo
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      within("[data-diagnostics-target=capture]") { assert_no_select "Profile", with_options: [ "Screen test" ] }
    end
  end

  private
    def start_the_screen_test
      connect_device
      click_link "Diagnostics"
      within("[data-diagnostics-target=capture]") do
        assert_text "It records no position and no traffic"
        select "Screen test", from: "Profile"
        click_button "Arm"
      end
      page.execute_script("#{unit("00012A")}.press()")
      assert_text "The screen test runs. The screen flickers for about 3 minutes. Keep the device still."
    end

    def shown(step)
      page.execute_script("#{unit("00012A")}.showScreenTest(#{step.to_json})")
    end
end
