require "application_system_test_case"

class Admin::PhoneTest < ApplicationSystemTestCase
  include AdminSystemTestHelper

  LABELS = ".admin-nav a, .admin-tabs a, .admin-pill, .admin-filters label, .admin-period label".freeze

  LABELS_ON_MORE_THAN_ONE_LINE = <<~JS.freeze
    [...document.querySelectorAll(#{LABELS.to_json})].filter(label => {
      const range = document.createRange()
      range.selectNodeContents(label)
      return new Set([...range.getClientRects()].filter(rect => rect.width > 0).map(rect => Math.round(rect.bottom))).size > 1
    }).map(label => label.textContent.trim())
  JS

  setup do
    sign_in_on_the_page
    page.current_window.resize_to(390, 800)
  end

  teardown { page.current_window.resize_to(*ApplicationSystemTestCase::SCREEN_SIZE) }

  test "on a phone every tab, pill and filter label stays on one line" do
    [ admin_errors_path, admin_insights_path, admin_analytics_path, admin_analytics_visitors_path, admin_events_path, admin_units_path, admin_presentations_path ].each do |path|
      visit path
      assert_selector ".admin-nav a", text: "Analytics"
      assert_empty page.evaluate_script(LABELS_ON_MORE_THAN_ONE_LINE), "Labels broken over lines on #{path}"
    end
  end
end
