require "application_system_test_case"

class Briefing::ScreenTestTest < ApplicationSystemTestCase
  FINISHED = %w[
    0107b00400f15365ff1f0000921000000700010203010400
    1d3bb00400f153659cff023cefbed2040000e20e00000000
    1f07b00400f153650314280a68019c01e81c0000cc5b0000
    2003b00400f15365000a060032ef00000000000000000000
    1103b00400f15365a00f0000090000000000000000000000
  ].join.freeze
  FINISHED_SEVEN = %w[
    0107b00400f15365ff1f0000921000000700010203010400
    1d3bb00400f153659cff023cefbed2040000e20e00000000
    1f07b00400f153650314280a68019c01e81c0000cc5b0000
    2003b00400f153650008070032ef00000000000000000000
    1103b00400f15365a00f0000090000000000000000000000
  ].join.freeze
  FINISHED_FIVE = %w[
    0107b00400f15365ff1f0000921000000700010203010400
    1f07b00400f153650314280a68019c01e81c0000cc5b0000
    2003b00400f153650006050032ef00000000000000000000
    1103b00400f15365a00f0000090000000000000000000000
  ].join.freeze
  ALARM_AT_SPLIT = %w[
    0107b00400f15365ff1f0000921000000700010203010400
    1f07b00400f153650314280a68019c01e81c0000cc5b0000
    2003b00400f153650104020032ef00000000000000000000
    1103b00400f15365a00f0000090000000000000000000000
  ].join.freeze
  STOPPED_AT_ELECTRICAL = %w[
    0107b00400f15365ff1f0000921000000700010203010400
    2003b00400f153650501000032ef00000000000000000000
    1103b00400f15365a00f0000090000000000000000000000
  ].join.freeze
  STOPPED_AT_STOCK = %w[
    0107b00400f15365ff1f0000921000000700010203010400
    2003b00400f153650502000032ef00000000000000000000
    1103b00400f15365a00f0000090000000000000000000000
  ].join.freeze
  WAYS = %w[stock held split lilygo lilygo_fast rested].freeze
  GLASS = { "stock" => "1/6 STOCK", "held" => "2/6 HELD", "split" => "3/6 SPLIT", "lilygo" => "4/6 LILYGO",
            "lilygo_fast" => "5/6 LILYGO F", "rested" => "6/6 RESTED" }.freeze
  SEVEN = %w[stock held split vcom lilygo reink reink5].freeze
  FIVE = SEVEN.take(5).freeze

  test "a Go's screen test has its own page, where the pilot answers way by way, and the page sends it with the answers once the device ends it" do
    in_range a_go
    on_the_shelf do
      start_the_screen_test
      shown("electrical")
      assert_selector "[data-screen-test-target=state]", text: "The device is reading the screen's settings. The screen flashes black and white for about 20 seconds. This is expected."
      WAYS.each do |way|
        shown(way)
        assert_selector "[data-screen-test-target=state]", text: "On the screen now: #{GLASS.fetch(way)}. Watch it from the first refresh."
        answer(way, first: "Grey gradient (darker on one side)", trend: "Got darker", score: "Black",
          numbers: way == "lilygo_fast" ? "Missing" : "As black as the block", white: way == "lilygo" ? "Patterned (checkerboard, dots)" : "Clean white",
          reference: way == "held" ? "Lighter" : "As black")
      end
      within("fieldset.unit-screen-way[data-way=stock]") { fill_in "What else did you see? (optional)", with: "The numbers stayed grey." }
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{FINISHED.to_json})")

      assert_selector "fieldset.unit-screen-way", count: 6
      assert_selector "fieldset.unit-screen-way[data-way=lilygo_fast] legend", text: "5/6 LILYGO F"
      assert_selector "fieldset.unit-screen-way[data-way=lilygo_fast] .field-hint", text: "Faster LilyGO table, rails off after each refresh."
      assert_selector "fieldset.unit-screen-way[data-way=rested] legend", text: "6/6 RESTED"
      assert_selector "fieldset.unit-screen-way[data-way=rested] .field-hint",
        text: "Keeps rails up between refreshes, rests them for 5 seconds every 5th refresh, then re-inks."
      assert_no_text "VCOM"
      assert_no_text "REINK"

      assert_selector "[data-screen-test-target=state]", text: "The screen test is sent."
      assert_selector ".unit-message.is-good", text: /Sent. Give your support code \w{4}-\w{4} when you write to us./
      assert_button "Send the screen test", disabled: true
      capture = Capture.sole
      assert_equal [ "go-00012a", "screen" ], [ capture.device, capture.profile ]
      assert_equal WAYS.index_with("black"), capture.scores
      assert_equal({ "first" => "gradient", "trend" => "darker", "numbers" => "missing", "white" => "clean", "reference" => "same" },
        capture.observations["lilygo_fast"])
      assert_equal "lighter", capture.observations["held"]["reference"]
      assert_equal "patterned", capture.observations["lilygo"]["white"]
      assert_equal "The numbers stayed grey.", capture.observations["stock"]["note"]
      assert_equal({ "-10 C" => { "mode2" => 3810 } }, capture.refresh_times)
    end
  end

  test "the six ways stay on the page once the test stops, the test reaches skyBlip with the answers given so far, and the send of the rest waits for every answer" do
    in_range a_go
    on_the_shelf do
      start_the_screen_test
      shown("stock")
      answer("stock", first: "Faint", trend: "Got lighter", score: "Grey", numbers: "Greyer", white: "Grey", reference: "Darker")
      shown("rested")
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{FINISHED.to_json})")

      assert_selector "[data-screen-test-target=state]", text: "The screen test is done. 30 questions left to answer, then send it."
      assert_no_text "The screen test runs."
      assert_selector "fieldset.unit-screen-way", count: 6
      assert_selector ".unit-message:not(.is-good)", text: "The screen test is saved on skyBlip, but some questions are still unanswered."
      assert_no_selector ".unit-message.is-good"
      assert_equal({ "stock" => "grey" }, Capture.sole.scores)
      WAYS.drop(1).each { |way| answer(way, first: "Black", trend: "Stayed the same", score: "Black", numbers: "As black as the block", reference: "As black") }
      assert_selector "[data-screen-test-target=state]", text: "The screen test is done. 5 questions left to answer, then send it."
      assert_button "Send the screen test", disabled: true
      WAYS.drop(1).each { |way| answer(way, white: "Clean white") }
      click_button "Send the screen test"

      assert_selector ".unit-message.is-good", text: "Sent."
      assert_equal({ "first" => "faint", "trend" => "lighter", "numbers" => "greyer", "white" => "grey", "reference" => "darker" },
        Capture.sole.observations["stock"])
      assert_equal "grey", Capture.sole.scores["stock"]
    end
  end

  test "a missed question is highlighted as soon as the device moves on, keeps the saved banner non-green with a remaining count, and clears once answered" do
    in_range a_go
    on_the_shelf do
      start_the_screen_test
      shown("stock")
      answer("stock", first: "Black", trend: "Stayed the same", score: "Black", numbers: "As black as the block", reference: "As black")
      shown("held")

      assert_selector "fieldset.unit-screen-way[data-way=stock] fieldset.unit-screen-question[data-question=white].is-missing"
      assert_selector "fieldset.unit-screen-way[data-way=held] fieldset.unit-screen-question.is-missing", count: 0

      WAYS.drop(1).each do |way|
        shown(way)
        answer(way, first: "Black", trend: "Stayed the same", score: "Black", numbers: "As black as the block", white: "Clean white", reference: "As black")
      end
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{FINISHED.to_json})")

      assert_selector "[data-screen-test-target=state]", text: "The screen test is done. 1 question left to answer, then send it."
      assert_selector ".unit-message:not(.is-good)", text: "Finish the highlighted questions, then send your answers."
      assert_no_selector ".unit-message.is-good"
      assert_selector "fieldset.unit-screen-question.is-missing", count: 1
      assert_selector "fieldset.unit-screen-way[data-way=stock] fieldset.unit-screen-question[data-question=white].is-missing"
      assert_button "Send the screen test", disabled: true

      answer("stock", white: "Clean white")
      assert_no_selector "fieldset.unit-screen-question.is-missing"
      assert_selector "[data-screen-test-target=state]", text: "The screen test is done. Send it."
      click_button "Send the screen test"

      assert_selector ".unit-message.is-good", text: "Sent."
      assert_equal "clean", Capture.sole.observations["stock"]["white"]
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

  test "under the way on the screen, the page says when to answer, then to press the button for the next way, and on the last way that the press ends the test" do
    in_range a_go
    on_the_shelf do
      start_the_screen_test
      shown("stock")
      assert_selector under_way("stock"), text: "Answer once the screen shows 20 and PRESS."
      answer("stock", first: "Black", trend: "Stayed the same", score: "Black", numbers: "As black as the block", white: "Clean white", reference: "As black")

      pressing = "Once the screen shows PRESS, press the button on the device for the next way, 2/6 HELD."
      assert_selector under_way("stock"), text: pressing
      assert_selector "[data-screen-test-target=state]", text: pressing
      shown("held")
      assert_no_selector under_way("stock")
      assert_selector under_way("held"), text: "Answer once the screen shows 20 and PRESS."
      shown("rested")
      answer("rested", first: "Black", trend: "Stayed the same", score: "Black", numbers: "As black as the block", white: "Clean white", reference: "As black")
      assert_selector under_way("rested"), text: "Once the screen shows PRESS, press the button on the device to end the test. Then send it below."
    end
  end

  test "once the device ends the test, the page never offers the stop, and sends the test once the dump says the capture stopped" do
    in_range a_go
    on_the_shelf do
      start_the_screen_test
      page.execute_script("#{unit("00012A")}.staleDumps = 1")
      WAYS.each do |way|
        shown(way)
        answer(way, first: "Black", trend: "Stayed the same", score: "Black", numbers: "As black as the block", white: "Clean white", reference: "As black")
      end
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{FINISHED.to_json})")

      assert_no_button "Stop the screen test"
      assert_selector ".unit-message.is-good", text: "Sent."
      assert_button "Start the screen test"
      assert_equal WAYS.index_with("black"), Capture.sole.scores
    end
  end

  test "a test that ends while the link is down reaches skyBlip with its answers once the device is back" do
    in_range a_go
    on_the_shelf do
      start_the_screen_test
      WAYS.each do |way|
        shown(way)
        answer(way, first: "Even grey", trend: "Got lighter", score: "Grey", numbers: "Greyer", white: "Grey", reference: "Lighter")
      end
      page.execute_script("#{unit("00012A")}.drop()")
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{FINISHED.to_json})")
      click_button "Connect"

      assert_selector "[data-screen-test-target=state]", text: "The screen test is sent."
      assert_no_button "Stop the screen test"
      assert_equal WAYS.index_with("grey"), Capture.sole.scores
    end
  end

  test "a Go holding a screen test this page never watched sends it on connect, and asks the ways it showed, answers kept across a reload" do
    in_range a_go(diagnostics: [ { session: 1_785_628_800, records: ALARM_AT_SPLIT, closed: true } ])
    on_the_shelf do
      open_the_screen_test

      assert_selector "[data-screen-test-target=state]", text: "The screen test stopped at 3/6 SPLIT. 15 questions left to answer, then send it."
      assert_selector ".unit-message:not(.is-good)", text: "The screen test is saved on skyBlip, but some questions are still unanswered."
      assert_selector "fieldset.unit-screen-way", count: 3
      assert_equal [ "alarm", "split", nil ], Capture.sole.values_at(:screen_outcome, :screen_reached, :scores)
      assert_button "Start the screen test"
      answer("stock", first: "Black", trend: "Stayed the same", score: "Grey", numbers: "As black as the block", white: "Clean white")

      visit current_path
      click_button "Connect"
      assert_selector ".unit-message:not(.is-good)", text: "The screen test is saved on skyBlip, but some questions are still unanswered."
      within("fieldset.unit-screen-way[data-way=stock]") { assert_checked_field "Grey" }
      %w[held split].each { |way| answer(way, first: "Faint", trend: "Got lighter", score: "Gone", numbers: "Missing", white: "Grey") }
      click_button "Send the screen test"

      assert_selector ".unit-message.is-good", text: "Sent."
      assert_equal({ "stock" => "grey", "held" => "gone", "split" => "gone" }, Capture.sole.scores)
    end
  end

  test "a test that stops early asks only the ways the device showed, and sends once those are answered" do
    in_range a_go
    on_the_shelf do
      start_the_screen_test
      %w[stock held split].each { |way| shown(way) }
      %w[stock held].each { |way| answer(way, first: "Black", trend: "Stayed the same", score: "Black", numbers: "As black as the block", white: "Clean white", reference: "As black") }
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{ALARM_AT_SPLIT.to_json})")

      assert_selector "[data-screen-test-target=state]", text: "The screen test stopped at 3/6 SPLIT. 6 questions left to answer, then send it."
      assert_selector "fieldset.unit-screen-way", count: 3
      assert_button "Send the screen test", disabled: true
      answer("split", first: "Faint", trend: "Got lighter", score: "Gone", numbers: "Missing", white: "Grey", reference: "Darker")
      assert_selector "[data-screen-test-target=state]", text: "The screen test stopped at 3/6 SPLIT. Send it."
      click_button "Send the screen test"

      assert_selector ".unit-message.is-good", text: "Sent."
      capture = Capture.sole
      assert_equal [ "alarm", "split" ], capture.values_at(:screen_outcome, :screen_reached)
      assert_equal({ "stock" => "black", "held" => "black", "split" => "gone" }, capture.scores)
    end
  end

  test "a Go whose firmware draws no reference square is not asked about it, and its test reaches skyBlip without it" do
    in_range a_go(drawsReference: false)
    on_the_shelf do
      start_the_screen_test
      shown("stock")
      answer("stock", first: "Black", trend: "Stayed the same", score: "Black", numbers: "As black as the block", white: "Clean white")
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{STOPPED_AT_STOCK.to_json})")

      assert_selector "[data-screen-test-target=state]", text: "The screen test is sent."
      assert_no_text "The small square"
      assert_selector ".unit-message.is-good", text: "Sent."
      assert_equal({ "first" => "black", "trend" => "same", "numbers" => "same", "white" => "clean" }, Capture.sole.observations["stock"])
    end
  end

  test "a Go that runs five drives is asked about those five, counted to 5, and the press after LILYGO ends its test" do
    in_range a_go(screenDrives: nil)
    on_the_shelf do
      start_the_screen_test
      FIVE.each do |way|
        shown(way)
        answer(way, first: "Black", trend: "Stayed the same", score: "Black", numbers: "As black as the block", white: "Clean white", reference: "As black")
      end
      assert_selector "fieldset.unit-screen-way[data-way=lilygo] legend", text: "5/5 LILYGO"
      assert_selector under_way("lilygo"), text: "press the button on the device to end the test"
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{FINISHED_FIVE.to_json})")

      assert_selector "[data-screen-test-target=state]", text: "The screen test is sent."
      assert_selector "fieldset.unit-screen-way", count: 5
      assert_no_text "REINK"
      assert_no_text "RESTED"
      assert_selector ".unit-message.is-good", text: "Sent."
      assert_equal FIVE.index_with("black"), Capture.sole.scores
    end
  end

  test "a Go on legacy seven-drive firmware is asked about all seven including reink and reink5" do
    in_range a_go(screenDrives: 7)
    on_the_shelf do
      start_the_screen_test
      SEVEN.each do |way|
        shown(way)
        answer(way, first: "Black", trend: "Stayed the same", score: "Black", numbers: "As black as the block", white: "Clean white", reference: "As black")
      end
      assert_selector "fieldset.unit-screen-way[data-way=reink] legend", text: "6/7 REINK"
      assert_selector "fieldset.unit-screen-way[data-way=reink] .field-hint", text: "Every refresh re-inks every pixel."
      assert_selector "fieldset.unit-screen-way[data-way=reink5] legend", text: "7/7 REINK5"
      assert_selector "fieldset.unit-screen-way[data-way=reink5] .field-hint", text: "Every 5th refresh re-inks every pixel."
      assert_selector under_way("reink5"), text: "press the button on the device to end the test"
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{FINISHED_SEVEN.to_json})")

      assert_selector "[data-screen-test-target=state]", text: "The screen test is sent."
      assert_selector "fieldset.unit-screen-way", count: 7
      assert_no_text "RESTED"
      assert_selector ".unit-message.is-good", text: "Sent."
      assert_equal SEVEN.index_with("black"), Capture.sole.scores
    end
  end

  test "a test stopped before the first way asks nothing and reaches skyBlip at once" do
    in_range a_go
    on_the_shelf do
      start_the_screen_test
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{STOPPED_AT_ELECTRICAL.to_json})")

      assert_selector "[data-screen-test-target=state]", text: "The screen test is sent."
      assert_no_selector "fieldset.unit-screen-way"
      assert_selector ".unit-message.is-good", text: "Sent."
      assert_equal [ "stopped", "electrical", nil ], Capture.sole.values_at(:screen_outcome, :screen_reached, :scores)
    end
  end

  test "a unit whose dump lags, back right after the test starts, answers a Start with what runs and offers Stop" do
    in_range a_go(reportsStepLate: true)
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      click_link "Screen test"
      click_button "Start the screen test"
      page.execute_script("#{unit("00012A")}.press()")
      page.execute_script("#{unit("00012A")}.drop()")
      assert_button "Connect"
      page.execute_script("#{unit("00012A")}.staleDumps = 1")
      click_button "Connect"
      click_button "Start the screen test"

      assert_selector "[data-screen-test-target=message]", text: "A capture is already running. Stop it first."
      assert_selector "[data-screen-test-target=state]", text: "The device is reading the screen's settings."
      assert_button "Stop the screen test"
      assert_no_button "Start the screen test"
    end
  end

  test "a capture of another profile running offers to stop it before the screen test starts" do
    in_range a_go(capturing: true, capture: "power_run")
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      click_link "Screen test"

      assert_selector "[data-screen-test-target=state]", text: "A capture is running on the device. Stop it, then start the screen test."
      assert_button "Stop the capture"
      assert_no_button "Start the screen test"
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

  test "Start stays disabled while looking back at an older capture, and starting afterwards discards nothing of the new run" do
    in_range a_go(diagnostics: [ { session: 1_785_628_700, records: ALARM_AT_SPLIT, closed: true } ])
    on_the_shelf do
      connect_device
      click_link "Diagnostics"
      page.execute_script(<<~JS)
        const go = #{unit("00012A")}
        const realOnLog = go.onLog.bind(go)
        window.heldLog = []
        go.onLog = raw => {
          if (window.holdLog) {
            window.heldLog.push(() => realOnLog(raw))
            return Promise.resolve()
          }
          return realOnLog(raw)
        }
        window.holdLog = true
      JS
      click_link "Screen test"
      page.document.synchronize { page.evaluate_script("window.heldLog.length > 0") || raise(Capybara::ExpectationNotMet, "lookBack did not read the log") }

      assert_button "Start the screen test", disabled: true
      page.execute_script(<<~JS)
        window.holdLog = false
        window.heldLog.splice(0).forEach(run => run())
      JS
      assert_selector "[data-screen-test-target=state]", text: "The screen test stopped at 3/6 SPLIT."
      assert_button "Start the screen test", disabled: false

      click_button "Start the screen test"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector "[data-screen-test-target=state]", text: "The device is reading the screen's settings."
      WAYS.each do |way|
        shown(way)
        answer(way, first: "Black", trend: "Stayed the same", score: "Black", numbers: "As black as the block", white: "Clean white", reference: "As black")
      end
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{FINISHED.to_json})")

      assert_selector "[data-screen-test-target=state]", text: "The screen test is sent."
      assert_equal 2, Capture.count
      capture = Capture.order(:id).last
      assert_equal [ 1_785_628_800, "finished", "rested" ], capture.values_at(:session, :screen_outcome, :screen_reached)
      assert_equal WAYS.index_with("black"), capture.scores
    end
  end

  test "Send waits while the automatic save is still uploading, so a slow save never overwrites the final answers" do
    in_range a_go
    on_the_shelf do
      start_the_screen_test
      WAYS.first(5).each do |way|
        shown(way)
        answer(way, first: "Black", trend: "Stayed the same", score: "Black", numbers: "As black as the block", white: "Clean white", reference: "As black")
      end
      shown("rested")
      page.execute_script(<<~JS)
        const realFetch = window.fetch.bind(window)
        window.heldCaptures = []
        window.fetch = (input, init) => {
          const url = typeof input === "string" ? input : input.url
          if (url.includes("/captures") && window.holdCapture) {
            return new Promise((resolve, reject) => window.heldCaptures.push(() => realFetch(input, init).then(resolve, reject)))
          }
          return realFetch(input, init)
        }
        window.holdCapture = true
      JS
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{FINISHED.to_json})")
      page.document.synchronize { page.evaluate_script("window.heldCaptures.length > 0") || raise(Capybara::ExpectationNotMet, "auto-save did not start") }

      answer("rested", first: "Black", trend: "Stayed the same", score: "Black", numbers: "As black as the block", white: "Clean white", reference: "As black")
      assert_button "Send the screen test", disabled: true

      page.execute_script(<<~JS)
        window.holdCapture = false
        window.heldCaptures.splice(0).forEach(run => run())
      JS
      assert_button "Send the screen test", disabled: false
      click_button "Send the screen test"

      assert_selector ".unit-message.is-good", text: "Sent."
      assert_equal WAYS.index_with("black"), Capture.sole.scores
    end
  end

  test "a link drop during the post-test fetch still fetches and sends the screen test once reconnected" do
    in_range a_go
    on_the_shelf do
      start_the_screen_test
      WAYS.each do |way|
        shown(way)
        answer(way, first: "Black", trend: "Stayed the same", score: "Black", numbers: "As black as the block", white: "Clean white", reference: "As black")
      end
      page.execute_script(<<~JS)
        const go = #{unit("00012A")}
        const realOnLog = go.onLog.bind(go)
        window.heldLog = []
        go.onLog = raw => {
          if (window.holdLog) return new Promise(resolve => window.heldLog.push(() => resolve(realOnLog(raw))))
          return realOnLog(raw)
        }
        window.holdLog = true
      JS
      page.execute_script("#{unit("00012A")}.finishScreenTest(#{FINISHED.to_json})")
      page.document.synchronize { page.evaluate_script("window.heldLog.length > 0") || raise(Capybara::ExpectationNotMet, "fetch did not start") }

      page.execute_script("#{unit("00012A")}.drop()")
      assert_button "Connect"
      page.execute_script("window.holdLog = false")
      click_button "Connect"

      assert_selector "[data-screen-test-target=state]", text: "The screen test is sent."
      assert_equal WAYS.index_with("black"), Capture.sole.scores
    end
  end

  private
    def start_the_screen_test
      open_the_screen_test
      click_button "Start the screen test"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector "[data-screen-test-target=state]", text: "The device is reading the screen's settings."
    end

    def open_the_screen_test
      connect_device
      click_link "Diagnostics"
      click_link "Screen test"
      assert_text "It records no position and no traffic"
    end

    def answer(way, **answers)
      questions = { first: "At the first refreshes, the block", trend: "Over the 20 refreshes, the block", score: "At 20, the block",
                    numbers: "The numbers", white: "The white around the block",
                    reference: "The small square, never refreshed, compared with the block" }
      find("fieldset.unit-screen-way[data-way=#{way}]")
      pairs = answers.map { |question, choice| [ questions.fetch(question), choice ] }
      error = page.evaluate_script(<<~JS)
        (() => {
          const fieldset = document.querySelector(`fieldset.unit-screen-way[data-way="${#{way.to_json}}"]`)
          if (!fieldset || fieldset.hidden) return "way not shown"
          for (const [legendText, choiceText] of #{pairs.to_json}) {
            const question = [...fieldset.querySelectorAll("fieldset.unit-screen-question")].find(
              el => !el.hidden && !el.disabled && el.querySelector("legend")?.textContent.trim().includes(legendText)
            )
            if (!question) return `question "${legendText}" not found`
            const label = [...question.querySelectorAll("label")].find(el => el.textContent.trim() === choiceText)
            const input = label?.querySelector("input[type=radio]")
            if (!input || input.disabled) return `choice "${choiceText}" not found for "${legendText}"`
            input.click()
          }
          return null
        })()
      JS
      assert_nil error
    end

    def under_way(way)
      "[data-screen-test-target=underWay][data-way=#{way}]"
    end

    def shown(step)
      page.execute_script("#{unit("00012A")}.showScreenTest(#{step.to_json})")
    end
end
