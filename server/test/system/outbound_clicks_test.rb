require "application_system_test_case"

class OutboundClicksTest < ApplicationSystemTestCase
  setup { Ahoy.api_only = false }
  teardown { Ahoy.api_only = true }

  test "a click and a middle click on an affiliate link are both recorded, with the product of their row" do
    visit "/buy"

    within "#where" do
      click_link "£50", href: "https://link.amazon/B01TUjcCX"
      middle_click find_link("£71", href: "https://link.amazon/B0g84Docp")
    end

    assert_clicked [ [ "https://link.amazon/B01TUjcCX", "go", "£50 Amazon" ], [ "https://link.amazon/B0g84Docp", "go-plus", "£71 Amazon" ] ]
  end

  test "a click on the product name of an offer row opens its store" do
    visit "/buy"

    name = find("#where th", text: "T-Echo Plus 868 MHz")
    name.scroll_to(name)
    x, y = name.evaluate_script("[this.getBoundingClientRect().x + 10, this.getBoundingClientRect().y + 10]")
    page.driver.browser.mouse.click(x:, y:)

    assert_clicked [ [ "https://link.amazon/B0g84Docp", "go-plus", "£71 Amazon" ] ]
  end

  private
    def middle_click(link)
      link.execute_script("this.dispatchEvent(new MouseEvent('auxclick', { button: 1, bubbles: true }))")
    end

    def assert_clicked(links)
      page.document.synchronize do
        clicked = Ahoy::Event.where(name: "$click").order(:id).map { it.props.values_at(:href, :section, :text) }
        raise Capybara::ExpectationNotMet, "clicked #{clicked}" unless clicked == links
      end
    end
end
