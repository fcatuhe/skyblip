require "application_system_test_case"

class PresentationsTest < ApplicationSystemTestCase
  include AdminSystemTestHelper

  test "navigating slides with arrows, overlay controls, click zones and URL hash" do
    presentation = Presentation.new
    presentation.translations.build(
      locale: "en",
      title: "Flight deck",
      body: <<~HTML
        <section class="slide title">
          <p class="kicker">Intro</p>
          <h1 class="h-big" style="color: rgb(202, 54, 9)">Slide One</h1>
          <a href="#stay" data-no-nav>Interactive link</a>
        </section>
        <section class="slide">
          <h1 class="h-slide">Slide Two</h1>
          <svg viewBox="0 0 120 40" width="120" height="40">
            <rect x="0" y="0" width="120" height="40" fill="#FF4F1F" />
          </svg>
        </section>
        <section class="slide closing">
          <h1 class="h-big">Slide Three</h1>
        </section>
      HTML
    )
    presentation.save!

    visit presentation_path(slug: "flight-deck", key: presentation.token)

    assert_selector ".deck-overlay .deck-counter", text: "1 / 3"
    assert_selector ".deck-stage > section[data-active] h1", text: "Slide One"
    assert_no_selector ".deck-stage .deck-counter"
    assert_equal "rgb(202, 54, 9)", page.evaluate_script("getComputedStyle(document.querySelector('.deck-stage h1')).color")
    assert_selector "button[aria-label='Previous slide'][disabled]"

    find("button[aria-label='Next slide']").click
    assert_selector ".deck-overlay .deck-counter", text: "2 / 3"
    assert_selector ".deck-stage > section[data-active] h1", text: "Slide Two"
    assert_equal "#2", page.evaluate_script("window.location.hash")

    page.driver.browser.keyboard.type(:right)
    assert_selector ".deck-overlay .deck-counter", text: "3 / 3"
    assert_selector ".deck-stage > section[data-active] h1", text: "Slide Three"
    assert_selector "button[aria-label='Next slide'][disabled]"

    page.driver.browser.keyboard.type(:left)
    assert_selector ".deck-overlay .deck-counter", text: "2 / 3"

    page.driver.browser.mouse.click(x: 900, y: 400)
    assert_selector ".deck-overlay .deck-counter", text: "3 / 3"

    page.driver.browser.mouse.click(x: 80, y: 400)
    assert_selector ".deck-overlay .deck-counter", text: "2 / 3"

    visit "#{presentation_path(slug: "flight-deck", key: presentation.token)}#3"
    assert_selector ".deck-overlay .deck-counter", text: "3 / 3"
    assert_selector ".deck-stage > section[data-active] h1", text: "Slide Three"
  end

  test "follows website locale rules: browser language, overlay switcher cookie and hash preservation" do
    presentation = presentations(:safesky)

    speak "fr-FR"
    visit "#{presentation_path(slug: "safesky-partnership", key: presentation.token)}#2"
    assert_selector "html[lang=fr]"
    assert_selector ".deck-stage > section[data-active] h1", text: "Deux couches"
    assert_selector ".deck-overlay .deck-counter", text: "2 / 2"

    within(".deck-locale-switcher") do
      find("summary").click
      click_link "English"
    end
    assert_selector "html[lang=en]"
    assert_selector ".deck-stage > section[data-active] h1", text: "Two layers"
    assert_selector ".deck-overlay .deck-counter", text: "2 / 2"

    visit presentation_path(slug: "partenariat-safesky", locale: :fr, key: presentation.token)
    assert_selector "html[lang=en]"
    assert_selector ".deck-stage > section[data-active] h1", text: "skyBlip and SafeSky"
  end

  test "admin creates a presentation, adds a language and updates shared CSS" do
    sign_in_on_the_page

    visit admin_presentations_path
    click_on "Shared CSS"
    fill_in "CSS", with: "#{Presentation::Style::DEFAULT_CSS}\n.slide .deck-marker { color: rgb(25, 195, 125); }"
    click_on "Save"
    assert_text "Shared CSS updated."

    click_on "New presentation"
    fill_in "Title", with: "Launch brief"
    fill_in "Slides HTML", with: %(<section class="slide"><h1 class="deck-marker">Ready</h1></section>)
    click_on "Create Presentation"

    assert_text "Presentation created."
    find(".admin-add-locale summary").click
    within(".admin-add-locale") { click_link "Français" }
    fill_in "Title", with: "Note de lancement"
    fill_in "Slides HTML", with: %(<section class="slide"><h1 class="deck-marker">Pret</h1></section>)
    click_on "Add language"

    assert_text "Language added."
    assert_selector "h1", text: "Note de lancement"

    presentation = Presentation::Translation.find_by!(title: "Launch brief").presentation
    visit presentation_path(slug: "launch-brief", key: presentation.token)
    assert_selector ".deck-stage > section[data-active] h1", text: "Ready"
    assert_equal "rgb(25, 195, 125)", page.evaluate_script("getComputedStyle(document.querySelector('.deck-marker')).color")
  end

  private
    def speak(language)
      page.driver.browser.page.command("Emulation.setUserAgentOverride", userAgent: page.driver.browser.default_user_agent, acceptLanguage: language)
    end
end
