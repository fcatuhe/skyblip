require "test_helper"

class Briefing::ActivationsControllerTest < ActionDispatch::IntegrationTest
  test "activation opens Setup with the intent to activate, and what skyblip.eu keeps" do
    get briefing_activation_path

    assert_response :success
    assert_select "h1", text: "Add a device"
    assert_select "[data-controller=setup][data-setup-intent-value=activate][data-setup-challenges-value='/activation/challenges']"
    assert_select "summary", text: "What skyblip.eu keeps"
  end
end
