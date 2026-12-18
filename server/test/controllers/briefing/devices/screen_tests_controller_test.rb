require "test_helper"

class Briefing::Devices::ScreenTestsControllerTest < ActionDispatch::IntegrationTest
  test "a Go's screen test has its own page under Diagnostics, with five questions, the reference square's held back, and a note for each of the nine ways" do
    get briefing_device_screen_test_path(device_slug: "go-00012a")

    assert_response :success
    assert_select "h1", text: "Screen test"
    assert_select "a.unit-back[href='/briefing/devices/go-00012a/diagnostics']"
    assert_select "fieldset.unit-screen-way", count: 9
    assert_select ".field-hint", text: /The screen flashes black and white for about 20 seconds\. This is expected\./
    assert_select "fieldset.unit-screen-way[data-way=reink] .field-hint", text: "Every refresh re-inks every pixel."
    assert_select "fieldset.unit-screen-way[data-way=reink5] .field-hint", text: "Every 5th refresh re-inks every pixel."
    assert_select "fieldset.unit-screen-way[data-way=lilygo_fast] .field-hint", text: "Faster LilyGO table, rails off after each refresh."
    assert_select "fieldset.unit-screen-way[data-way=rested] .field-hint",
      text: "Keeps rails up between refreshes, rests them for 5 seconds every 5th refresh, then re-inks."
    assert_select "fieldset.unit-screen-way[data-way=lilygo] .field-hint", count: 0
    assert_select "fieldset.unit-screen-way[data-way=vcom]" do
      assert_select "fieldset.unit-screen-question[data-question=first] input[type=radio][name='observations[vcom][first]']", count: 4
      assert_select "fieldset.unit-screen-question[data-question=trend] input[type=radio][name='observations[vcom][trend]']", count: 3
      assert_select "fieldset.unit-screen-question[data-question=score] input[type=radio][name='scores[vcom]']", count: 3
      assert_select "fieldset.unit-screen-question[data-question=numbers] input[type=radio][name='observations[vcom][numbers]']", count: 3
      assert_select "fieldset.unit-screen-question[data-question=white] input[type=radio][name='observations[vcom][white]']", count: 3
      assert_select "fieldset[hidden][disabled][data-question=reference][data-screen-test-target=reference] input[type=radio][name='observations[vcom][reference]']", count: 3
      assert_select "input[type=radio][name='observations[vcom][greyed]']", count: 0
      assert_select "textarea[name='observations[vcom][note]'][maxlength='500']"
    end
    assert_select "main script, main style, main [style], main [onclick]", count: 0

    get briefing_device_diagnostics_path(device_slug: "go-00012a")
    assert_select "a.unit-row[href='/briefing/devices/go-00012a/screen_test']"
    assert_select "form.unit-capture select[name=profile] option[value=screen]", count: 0
  end

  test "a Bravo has no screen test" do
    get briefing_device_diagnostics_path(device_slug: "bravo-3f2a")
    assert_select "a.unit-row[href$='/screen_test']", count: 0

    get "/briefing/devices/bravo-3f2a/screen_test"
    assert_response :not_found
  end
end
