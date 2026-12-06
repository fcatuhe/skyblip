require "test_helper"

class ChipTest < ActiveSupport::TestCase
  test "width grows with the label and includes the padding" do
    short = Chip.new(label: "OGN")
    long = Chip.new(label: "ADS-B, Mode S")

    assert_operator long.width, :>, short.width
    assert_in_delta 2283 * 22 / 1000.0 + 28, short.width, 0.1
  end

  test "a normal chip measures its label at the figures' text size" do
    text_svg = Rails.root.join("app/assets/stylesheets/_global.css").read[/--text-svg:\s*(\d+)px/, 1]

    assert_equal text_svg.to_i, Chip::SIZES.dig(:normal, :font_size)
  end

  test "a diagram chip measures its label at the diagrams' text size on the widest screens" do
    stylesheets = Rails.root.join("app/assets/stylesheets")
    text_xs = stylesheets.join("_global.css").read[/--text-xs:\s*([\d.]+)rem/, 1].to_f
    widest_root = stylesheets.join("base.css").read.scan(/html \{ font-size: ([\d.]+)%; \}/).flatten.map(&:to_f).max

    assert_in_delta text_xs * 16 * widest_root / 100, Chip::SIZES.dig(:diagram, :font_size), 0.01
  end

  test "baseline puts the centre of the capitals on the middle of the pill" do
    chip = Chip.new(label: "FLARM")
    cap_centre = chip.baseline(40) - Chip::CAP_HEIGHT * 22 / 2

    assert_in_delta 40 + chip.height / 2.0, cap_centre, 0.1
  end

  test "aligns on the start, the middle or the end of x" do
    chip = Chip.new(label: "Mode S", size: :small)

    assert_equal 100, chip.left(100, :start)
    assert_in_delta 100, chip.center(100, :middle), 0.1
    assert_in_delta 100 - chip.width, chip.left(100, :end), 0.1
  end

  test "measures plain text with its letter spacing" do
    plain = Chip.text_width("OGN", weight: :bold, font_size: 22)

    assert_in_delta 2283 * 22 / 1000.0, plain, 0.1
    assert_in_delta plain + 3 * 0.02 * 22, Chip.text_width("OGN", weight: :bold, font_size: 22, letter_spacing: 0.02), 0.1
  end

  test "has a width for every glyph of the measured figure labels in every locale" do
    I18n.available_locales.each do |locale|
      %w[legacy air_to_air ground_to_air].each do |solution|
        assert_operator Chip.new(label: I18n.t("solutions.#{solution}", locale:)).width, :>, 28, locale
      end
      I18n.t("who_sees_you.free_flight", locale:).each do |line|
        assert_operator Chip.text_width(line, weight: :regular, font_size: 22), :>, 0, locale
      end
    end
  end

  test "fails on a glyph it has no width for" do
    assert_raises(KeyError) { Chip.new(label: "€").width }
  end
end
