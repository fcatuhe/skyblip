require "test_helper"

class Presentation::StyleTest < ActiveSupport::TestCase
  test "initializes the singleton with default skyBlip presentation CSS and preserves updates" do
    Presentation::Style.delete_all

    style = Presentation::Style.current

    assert_equal Presentation::Style::DEFAULT_CSS, style.css
    assert_includes style.css, "--blip: #FF4F1F;"

    style.update!(css: "")
    assert_equal "", Presentation::Style.current.css
  end
end
