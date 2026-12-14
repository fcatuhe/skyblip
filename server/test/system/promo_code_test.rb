require "application_system_test_case"

class PromoCodeTest < ApplicationSystemTestCase
  test "the Seeed promo code copies to the clipboard in one click" do
    page.driver.browser.command("Browser.grantPermissions", permissions: %w[clipboardReadWrite clipboardSanitizedWrite])
    visit "/buy"

    within "#where" do
      assert_no_selector ".promo-code--copied"
      click_button "5GO3A5DD", match: :first
      assert_selector ".promo-code--copied", text: "copied", count: 1
    end
  end
end
