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

  test "resolves language like briefing with translated slug, cookie persistence and hash preservation" do
    presentation = presentations(:safesky)

    speak "fr-FR"
    visit "#{presentation_path(slug: "safesky-partnership", key: presentation.token)}#2"
    assert_selector "html[lang=fr]"
    assert_selector ".deck-stage > section[data-active] h1", text: "Deux couches"
    assert_selector ".deck-overlay .deck-counter", text: "2 / 2"
    assert_equal "/presentations/partenariat-safesky", page.evaluate_script("window.location.pathname")
    assert_equal "#2", page.evaluate_script("window.location.hash")

    within(".deck-locale-switcher") do
      find("summary").click
      click_link "English"
    end
    assert_selector "html[lang=en]"
    assert_selector ".deck-stage > section[data-active] h1", text: "Two layers"
    assert_selector ".deck-overlay .deck-counter", text: "2 / 2"
    assert_equal "/presentations/safesky-partnership", page.evaluate_script("window.location.pathname")

    visit presentation_path(slug: "partenariat-safesky", key: presentation.token)
    assert_selector "html[lang=en]"
    assert_selector ".deck-stage > section[data-active] h1", text: "skyBlip and SafeSky"
    assert_equal "/presentations/safesky-partnership", page.evaluate_script("window.location.pathname")
  end

  test "tracks presentation views, slides, print and language switches in the presentations analytics section without leaking key" do
    presentation = presentations(:safesky)
    Ahoy.api_only = false

    visit presentation_path(slug: "safesky-partnership", key: presentation.token)
    assert_selector ".deck-overlay .deck-counter", text: "1 / 2"

    find("button[aria-label='Next slide']").click
    assert_selector ".deck-overlay .deck-counter", text: "2 / 2"

    page.execute_script("window.dispatchEvent(new Event('beforeprint'))")

    within(".deck-locale-switcher") do
      find("summary").click
      click_link "Français"
    end
    assert_selector "html[lang=fr]"

    page.document.synchronize do
      names = Ahoy::Event.order(:id).pluck(:name)
      raise Capybara::ExpectationNotMet, "events: #{names}" unless (%w[$view $slide $print $language] - names).empty?
      slides = Ahoy::Event.where(name: "$slide").order(:id).map { it.props.slice(:slide, :via, :from) }
      raise Capybara::ExpectationNotMet, "slides: #{slides}" unless slides.any? { it[:via] == "init" } && slides.any? { it[:via] == "button" && it[:from] == 1 }
    end

    Ahoy::Visit.find_each do |visit|
      assert_not_includes visit.landing_page.to_s, presentation.token
      Analytics::Visit.compute_now(visit)
    end
    Ahoy::Event.find_each do |event|
      assert_not_includes event.properties.to_json, presentation.token
    end

    assert_equal [ "presentations" ], Analytics::Visit.pluck(:entry_section).uniq
  ensure
    Ahoy.api_only = true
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

  test "navigating between the website and presentations does not leak stylesheets or CSP" do
    deck_b = Presentation.new(css: ".slide .deck-b-only { color: rgb(25, 195, 125); }")
    deck_b.translations.build(
      locale: "en",
      title: "Deck B",
      body: <<~HTML
        <section class="slide">
          <h1 class="deck-a-only deck-b-only">Deck B</h1>
        </section>
      HTML
    )
    deck_b.save!

    deck_a = Presentation.new(css: "body { outline: 4px solid rgb(202, 54, 9); } .slide .deck-a-only { color: rgb(202, 54, 9); }")
    deck_a.translations.build(
      locale: "en",
      title: "Deck A",
      body: <<~HTML
        <section class="slide">
          <h1 class="deck-a-only" style="letter-spacing: 3px">Deck A</h1>
          <a href="/articles/skypost-dual-mast">Read the article</a>
          <a href="#{presentation_path(slug: "deck-b", key: deck_b.token)}">Open Deck B</a>
        </section>
      HTML
    )
    deck_a.save!

    deck_a_path = presentation_path(slug: "deck-a", key: deck_a.token)

    visit deck_a_path
    assert_selector ".deck-stage > section[data-active] h1", text: "Deck A"
    assert_equal "hidden", page.evaluate_script("getComputedStyle(document.body).overflow")

    click_link "Read the article"
    assert_selector "main h1"
    assert_equal "/articles/skypost-dual-mast", page.evaluate_script("window.location.pathname")
    assert_equal 0, page.evaluate_script("document.head.querySelectorAll('link[href*=\"presentations/shell\"]').length")
    assert_equal 0, page.evaluate_script("document.head.querySelectorAll('style[data-turbo-track]').length")
    assert_not_equal "hidden", page.evaluate_script("getComputedStyle(document.body).overflow")
    assert_not_equal "rgb(18, 24, 34)", page.evaluate_script("getComputedStyle(document.body).backgroundColor")
    assert_not_equal "rgb(202, 54, 9)", page.evaluate_script("getComputedStyle(document.body).outlineColor")

    page.execute_script(<<~JS, deck_a_path)
      const link = document.createElement("a")
      link.href = arguments[0]
      link.textContent = "Open Deck A"
      document.querySelector("main").prepend(link)
    JS
    click_link "Open Deck A"

    assert_selector ".deck-stage > section[data-active] h1", text: "Deck A"
    assert_equal 0, page.evaluate_script("document.head.querySelectorAll('link[rel=\"stylesheet\"]:not([href*=\"presentations/shell\"])').length")
    assert_equal "hidden", page.evaluate_script("getComputedStyle(document.body).overflow")
    assert_equal "3px", page.evaluate_script("getComputedStyle(document.querySelector('.deck-stage h1')).letterSpacing")
    assert_equal "rgb(202, 54, 9)", page.evaluate_script("getComputedStyle(document.querySelector('.deck-a-only')).color")

    page.go_back
    assert_selector "main h1"
    assert_equal "/articles/skypost-dual-mast", page.evaluate_script("window.location.pathname")
    assert_equal 0, page.evaluate_script("document.head.querySelectorAll('link[href*=\"presentations/shell\"]').length")
    assert_equal 0, page.evaluate_script("document.head.querySelectorAll('style[data-turbo-track]').length")
    assert_not_equal "hidden", page.evaluate_script("getComputedStyle(document.body).overflow")
    assert_not_equal "rgb(18, 24, 34)", page.evaluate_script("getComputedStyle(document.body).backgroundColor")

    visit deck_a_path
    assert_selector ".deck-stage > section[data-active] h1", text: "Deck A"
    click_link "Open Deck B"

    assert_selector ".deck-stage > section[data-active] h1", text: "Deck B"
    assert_equal 2, page.evaluate_script("document.head.querySelectorAll('style[data-turbo-track=\"dynamic\"]').length")
    assert_not page.evaluate_script("document.head.textContent.includes('.deck-a-only')")
    assert_equal "rgb(25, 195, 125)", page.evaluate_script("getComputedStyle(document.querySelector('.deck-b-only')).color")
    assert_not_equal "rgb(202, 54, 9)", page.evaluate_script("getComputedStyle(document.body).outlineColor")
  end

  private
    def speak(language)
      page.driver.browser.page.command("Emulation.setUserAgentOverride", userAgent: page.driver.browser.default_user_agent, acceptLanguage: language)
    end
end
