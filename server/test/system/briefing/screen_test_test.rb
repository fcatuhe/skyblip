require "application_system_test_case"

class Briefing::ScreenTestTest < ApplicationSystemTestCase
  SCREEN_CAPTURE = %w[
    0107b00400f15365ff1f0000921000000700010203010400
    1f07b00400f153650314280a68019c01e81c0000cc5b0000
    2003b00400f153650104020032ef00000000000000000000
    1103b00400f15365a00f0000090000000000000000000000
  ].join.freeze
  WAYS = %w[stock held split vcom lilygo].freeze

  test "a Go's screen test has its own page, where the pilot answers way by way and sends it once it stops" do
    in_range a_go
    on_the_shelf do
      start_the_screen_test
      shown("electrical")
      assert_selector "[data-screen-test-target=state]", text: "The device is reading the screen's settings."
      WAYS.each_with_index do |way, index|
        shown(way)
        assert_selector "[data-screen-test-target=state]", text: "On the screen now: #{index + 1}/5 #{way.upcase}. Watch the first refreshes."
        answer(way, first: "Grey", score: "Still black", greyed: "Yes", numbers: way == "vcom" ? "Greyer" : "As black as the block")
      end
      within("fieldset.unit-screen-way[data-way=stock]") { fill_in "What else did you see? (optional)", with: "The numbers stayed grey." }
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{SCREEN_CAPTURE.to_json})")

      assert_selector "[data-screen-test-target=state]", text: "The screen test is done. Answer for each way, then send it."
      assert_selector "fieldset.unit-screen-way", count: 5
      click_button "Send the screen test"

      assert_selector ".unit-message.is-good", text: /Sent. Give your support code \w{4}-\w{4} when you write to us./
      capture = Capture.sole
      assert_equal [ "go-00012a", "screen" ], [ capture.device, capture.profile ]
      assert_equal WAYS.index_with("black"), capture.scores
      assert_equal({ "first" => "grey", "greyed" => "yes", "numbers" => "greyer" }, capture.observations["vcom"])
      assert_equal "The numbers stayed grey.", capture.observations["stock"]["note"]
    end
  end

  test "the five ways stay on the page once the test stops, and the send waits for every answer" do
    in_range a_go
    on_the_shelf do
      start_the_screen_test
      shown("stock")
      answer("stock", first: "Faint", score: "Grey", greyed: "No", numbers: "Greyer")
      shown("lilygo")
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{SCREEN_CAPTURE.to_json})")

      assert_selector "[data-screen-test-target=state]", text: "The screen test is done."
      assert_no_text "The screen test runs."
      assert_selector "fieldset.unit-screen-way", count: 5
      WAYS.drop(1).each { |way| answer(way, first: "Black", score: "Still black", greyed: "No") }
      assert_button "Send the screen test", disabled: true
      WAYS.drop(1).each { |way| answer(way, numbers: "As black as the block") }
      click_button "Send the screen test"

      assert_selector ".unit-message.is-good", text: "Sent."
      assert_equal({ "first" => "faint", "greyed" => "no", "numbers" => "greyer" }, Capture.sole.observations["stock"])
      assert_equal "grey", Capture.sole.scores["stock"]
    end
  end

  test "the page stays in place while the glass asks for the press, so it does not jump back to the top" do
    in_range a_go
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      click_link "Screen test"
      click_button "Start the screen test"

      assert_selector ".glass-prompt"
      assert_selector "[data-screen-test-target=panel]", visible: true
      assert_button "Start the screen test", disabled: true
      page.execute_script("#{unit("00012A")}.press()")
      assert_button "Stop the screen test"
    end
  end

  test "a Bravo offers no screen test" do
    in_range a_bravo
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      within("[data-diagnostics-target=capture]") { assert_no_select "Profile", with_options: [ "Screen test" ] }
      assert_no_link "Screen test"
    end
  end

  private
    def start_the_screen_test
      connect_device
      click_link "Diagnostics"
      click_link "Screen test"
      assert_text "It records no position and no traffic"
      click_button "Start the screen test"
      page.execute_script("#{unit("00012A")}.press()")
      assert_text "The screen test runs. Keep the device still."
    end

    def answer(way, **answers)
      questions = { first: "At the first refreshes", score: "At 20", greyed: "Did pixels turn grey over the refreshes?", numbers: "The numbers" }
      within("fieldset.unit-screen-way[data-way=#{way}]") do
        answers.each do |question, choice|
          within("fieldset.unit-screen-question", text: questions.fetch(question)) { choose choice }
        end
      end
    end

    def shown(step)
      page.execute_script("#{unit("00012A")}.showScreenTest(#{step.to_json})")
    end
end
