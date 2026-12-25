require "test_helper"

class Admin::Presentations::TranslationsControllerTest < ActionDispatch::IntegrationTest
  test "forbids a user who is not an admin" do
    sign_in_as users(:amelie)

    post admin_presentation_translations_path(presentations(:safesky)), params: {
      presentation_translation: { locale: "de", title: "Deutsch", body: "" }
    }

    assert_response :forbidden
  end

  test "an admin adds, edits and removes languages on a presentation, but cannot remove the last one" do
    sign_in_as users(:francois)
    presentation = presentations(:safesky)

    get new_admin_presentation_translation_path(presentation, locale: "de")
    assert_response :success

    assert_difference -> { Event.where(name: "presentation.updated").count }, 1 do
      post admin_presentation_translations_path(presentation), params: {
        presentation_translation: {
          locale: "de",
          title: "SafeSky Partnerschaft",
          body: %(<section class="slide"><h1>Hallo</h1></section>)
        }
      }
    end
    assert_redirected_to admin_presentation_path(presentation, locale: "de")
    assert_equal %w[en fr de], presentation.reload.locales

    assert_difference -> { Event.where(name: "presentation.updated").count }, 1 do
      patch admin_presentation_translation_path(presentation, "de"), params: {
        presentation_translation: {
          title: "SafeSky DE",
          body: %(<section class="slide"><h1>Eins</h1></section><section class="slide"><h1>Zwei</h1></section>)
        }
      }
    end
    assert_redirected_to admin_presentation_path(presentation, locale: "de")
    assert_equal 2, presentation.reload.translation_for(:de).slides_count

    assert_difference -> { Event.where(name: "presentation.updated").count }, 1 do
      delete admin_presentation_translation_path(presentation, "de")
    end
    assert_redirected_to admin_presentation_path(presentation)
    assert_equal %w[en fr], presentation.reload.locales

    delete admin_presentation_translation_path(presentation, "fr")
    assert_equal %w[en], presentation.reload.locales

    delete admin_presentation_translation_path(presentation, "en")
    assert_redirected_to admin_presentation_path(presentation, locale: "en")
    assert_equal %w[en], presentation.reload.locales
  end
end
