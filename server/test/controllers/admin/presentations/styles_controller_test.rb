require "test_helper"

class Admin::Presentations::StylesControllerTest < ActionDispatch::IntegrationTest
  test "forbids a user who is not an admin" do
    sign_in_as users(:amelie)

    patch admin_presentation_style_path, params: { presentation_style: { css: ".slide { color: blue; }" } }

    assert_response :forbidden
  end

  test "an admin edits the shared presentation CSS" do
    sign_in_as users(:francois)

    get edit_admin_presentation_style_path
    assert_response :success
    assert_select "textarea[name='presentation_style[css]']"

    patch admin_presentation_style_path, params: { presentation_style: { css: ".slide { background: #FFFFFF; }" } }
    assert_redirected_to admin_presentations_path
    assert_equal ".slide { background: #FFFFFF; }", Presentation::Style.current.css
  end
end
