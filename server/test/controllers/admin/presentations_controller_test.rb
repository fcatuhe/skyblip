require "test_helper"

class Admin::PresentationsControllerTest < ActionDispatch::IntegrationTest
  test "forbids a user who is not an admin" do
    sign_in_as users(:amelie)

    get admin_presentations_path

    assert_response :forbidden
  end

  test "an admin creates, views, edits and deletes a presentation" do
    sign_in_as users(:francois)

    get admin_presentations_path
    assert_response :success
    assert_select "a", text: "SafeSky partnership"

    post admin_presentations_path, params: {
      presentation: {
        title: "Board update",
        body: %(<section class="slide"><h1>Q4</h1></section>),
        css: ".slide h1 { color: #CA3609; }"
      }
    }
    presentation = Presentation.find_by!(title: "Board update")
    assert_redirected_to admin_presentation_path(presentation)

    follow_redirect!
    assert_response :success
    assert_select "code", text: /\/presentations\/board-update\/#{presentation.token}/
    assert_select "iframe[src=?]", presentation_path(presentation.slug, presentation.token)

    patch admin_presentation_path(presentation), params: {
      presentation: {
        title: "Board update v2",
        body: %(<section class="slide"><h1>One</h1></section><section class="slide"><h1>Two</h1></section>)
      }
    }
    assert_redirected_to admin_presentation_path(presentation)
    assert_equal "Board update v2", presentation.reload.title
    assert_equal 2, presentation.slides_count

    delete admin_presentation_path(presentation)
    assert_redirected_to admin_presentations_path
    assert_not Presentation.exists?(presentation.id)
  end

  test "rejects a presentation with a blank title" do
    sign_in_as users(:francois)

    post admin_presentations_path, params: { presentation: { title: "   " } }

    assert_response :unprocessable_content
    assert_select "[role=alert]", text: /Title can't be blank/
  end
end
