require "test_helper"

class Admin::PresentationsControllerTest < ActionDispatch::IntegrationTest
  test "forbids a user who is not an admin" do
    sign_in_as users(:amelie)

    get admin_presentations_path

    assert_response :forbidden
  end

  test "an admin creates, views, updates deck CSS and deletes a presentation" do
    sign_in_as users(:francois)

    get admin_presentations_path
    assert_response :success
    assert_select "a", text: "SafeSky partnership"

    post admin_presentations_path, params: {
      presentation: {
        css: ".slide h1 { color: #CA3609; }",
        translations_attributes: [
          { locale: "en", title: "Board update", body: %(<section class="slide"><h1>Q4</h1></section>) }
        ]
      }
    }
    presentation = Presentation::Translation.find_by!(title: "Board update").presentation
    assert_redirected_to admin_presentation_path(presentation, locale: "en")

    follow_redirect!
    assert_response :success
    assert_select "code", text: /\/presentations\/board-update\?key=#{presentation.token}/
    assert_select "iframe[src=?]", "/presentations/board-update?key=#{presentation.token}&preview=en"

    patch admin_presentation_path(presentation), params: {
      presentation: { css: ".slide h1 { color: #236FEA; }" }
    }
    assert_redirected_to admin_presentation_path(presentation)
    assert_equal ".slide h1 { color: #236FEA; }", presentation.reload.css

    delete admin_presentation_path(presentation)
    assert_redirected_to admin_presentations_path
    assert_not Presentation.exists?(presentation.id)
  end

  test "rejects a presentation with a blank title" do
    sign_in_as users(:francois)

    post admin_presentations_path, params: {
      presentation: { translations_attributes: [ { locale: "en", title: "   " } ] }
    }

    assert_response :unprocessable_content
    assert_select "[role=alert]", text: /title can't be blank/i
  end
end
