require "application_system_test_case"

class OutboundClicksTest < ApplicationSystemTestCase
  setup { Ahoy.api_only = false }
  teardown { Ahoy.api_only = true }

  test "a click and a middle click on an affiliate link are both recorded, with the product of their row" do
    visit "/buy"

    within "#where" do
      click_link "€68", href: "https://link.amazon/B0bD44XPr"
      middle_click find_link("€100", href: "https://link.amazon/B0cBLPptv")
    end

    assert_clicked [ [ "https://link.amazon/B0bD44XPr", "go", "€68 Amazon" ], [ "https://link.amazon/B0cBLPptv", "go-plus", "€100 Amazon" ] ]
  end

  test "a click on the product name of an offer row opens its store" do
    visit "/buy"

    name = find("#where th", text: "T\u2011Echo Plus 868 MHz")
    name.scroll_to(name)
    x, y = name.evaluate_script("[this.getBoundingClientRect().x + 10, this.getBoundingClientRect().y + 10]")
    page.driver.browser.mouse.click(x:, y:)

    assert_clicked [ [ "https://link.amazon/B0cBLPptv", "go-plus", "€100 Amazon" ] ]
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
