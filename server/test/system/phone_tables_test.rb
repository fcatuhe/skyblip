require "application_system_test_case"

class PhoneTablesTest < ApplicationSystemTestCase
  setup { page.current_window.resize_to(390, 844) }
  teardown { page.current_window.resize_to(*SCREEN_SIZE) }

  test "every table fits a phone screen without scrolling sideways" do
    pages = Content::Page.all.select { it.locale == :en && it.content.match?(/<table|shared\/blips/) }
    assert_operator pages.size, :>=, 30

    too_wide = pages.select do |content|
      visit content.url_path
      assert_selector "main table", visible: :all, minimum: 1
      page.evaluate_script("[...document.querySelectorAll('main table')].some(table => table.scrollWidth > table.parentElement.clientWidth + 1)")
    end

    assert_equal [], too_wide.map(&:url_path)
  end

  test "a wide table names the column of every value on a phone" do
    visit "/compare"

    label = page.evaluate_script("getComputedStyle(document.querySelector('.systems-table td'), '::before').content")
    assert_equal %("Makes you visible on"), label
  end
end
