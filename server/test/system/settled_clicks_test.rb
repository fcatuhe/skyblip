require "application_system_test_case"

class SettledClicksTest < ApplicationSystemTestCase
  test "a click lands on its button after the page moves the button away under the mouse" do
    visit "/articles"
    page.execute_script(<<~JS)
      document.body.innerHTML = "<button>Install</button>"
      const button = document.querySelector("button")
      window.presses = []
      addEventListener("click", ({ target }) => presses.push(target.localName))
      button.addEventListener("mousemove", () => {
        const banner = document.createElement("div")
        banner.style.height = "200px"
        document.body.prepend(banner)
      }, { once: true })
    JS

    click_button "Install"
    assert_equal [ "button" ], page.evaluate_script("presses")
  end

  test "a click that opens a page returns once the page replaced its preview" do
    visit "/articles"
    click_link "Guides", match: :first
    click_link "Explained", match: :first
    page.execute_script(<<~JS)
      addEventListener("turbo:before-fetch-request", event => {
        event.preventDefault()
        setTimeout(() => event.detail.resume(), 500)
      })
    JS

    click_link "Guides", match: :first
    assert_equal false, page.evaluate_script("document.documentElement.matches('[aria-busy], [data-turbo-preview]')")
  end
end
