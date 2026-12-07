class Chip
  SIZES = {
    normal: { font_size: 22, weight: :bold, height: 30, padding: 14 },
    small: { font_size: 14.96, weight: :regular, height: 20, padding: 8 },
    diagram: { font_size: 13.5, weight: :bold, height: 20, padding: 7 }
  }.freeze
  CAP_HEIGHT = 0.734
  INTER_ADVANCES_PER_MILLE_EM = {
    bold: {
      " " => 237, "!" => 338, "\"" => 552, "#" => 649, "$" => 655, "%" => 1016, "&" => 672, "'" => 339, "(" => 377,
      ")" => 377, "*" => 559, "+" => 679, "," => 334, "-" => 468, "." => 334, "/" => 388, "0" => 674, "1" => 431,
      "2" => 630, "3" => 646, "4" => 676, "5" => 622, "6" => 649, "7" => 582, "8" => 651, "9" => 649, ":" => 334,
      ";" => 343, "<" => 679, "=" => 679, ">" => 679, "?" => 560, "@" => 1016, "A" => 747, "B" => 662, "C" => 740,
      "D" => 722, "E" => 607, "F" => 587, "G" => 750, "H" => 747, "I" => 281, "J" => 584, "K" => 719, "L" => 565,
      "M" => 932, "N" => 762, "O" => 771, "P" => 648, "Q" => 777, "R" => 657, "S" => 655, "T" => 667, "U" => 732,
      "V" => 747, "W" => 1038, "X" => 738, "Y" => 731, "Z" => 664, "[" => 377, "\\" => 388, "]" => 377, "^" => 487,
      "_" => 476, "`" => 365, "a" => 581, "b" => 630, "c" => 588, "d" => 630, "e" => 596, "f" => 398, "g" => 632,
      "h" => 623, "i" => 271, "j" => 271, "k" => 580, "l" => 271, "m" => 913, "n" => 623, "o" => 613, "p" => 630,
      "q" => 630, "r" => 407, "s" => 560, "t" => 366, "u" => 623, "v" => 600, "w" => 850, "x" => 580, "y" => 602,
      "z" => 573, "{" => 469, "|" => 372, "}" => 469, "~" => 679, "É" => 607, "à" => 581, "á" => 581, "ç" => 588,
      "è" => 596, "é" => 596, "í" => 271, "ó" => 613, "ô" => 613, "ö" => 613, "û" => 623
    }.freeze,
    regular: {
      " " => 281, "!" => 288, "\"" => 466, "#" => 633, "$" => 642, "%" => 982, "&" => 644, "'" => 300, "(" => 365,
      ")" => 365, "*" => 501, "+" => 662, "," => 288, "-" => 460, "." => 288, "/" => 360, "0" => 631, "1" => 407,
      "2" => 610, "3" => 618, "4" => 646, "5" => 593, "6" => 620, "7" => 566, "8" => 619, "9" => 620, ":" => 288,
      ";" => 302, "<" => 662, "=" => 662, ">" => 662, "?" => 511, "@" => 966, "A" => 690, "B" => 654, "C" => 730,
      "D" => 722, "E" => 601, "F" => 590, "G" => 746, "H" => 743, "I" => 269, "J" => 571, "K" => 672, "L" => 565,
      "M" => 903, "N" => 753, "O" => 765, "P" => 639, "Q" => 765, "R" => 644, "S" => 642, "T" => 646, "U" => 744,
      "V" => 690, "W" => 985, "X" => 682, "Y" => 679, "Z" => 629, "[" => 365, "\\" => 360, "]" => 365, "^" => 471,
      "_" => 456, "`" => 323, "a" => 562, "b" => 612, "c" => 571, "d" => 612, "e" => 583, "f" => 370, "g" => 613,
      "h" => 591, "i" => 242, "j" => 242, "k" => 549, "l" => 242, "m" => 876, "n" => 591, "o" => 600, "p" => 612,
      "q" => 612, "r" => 376, "s" => 528, "t" => 327, "u" => 591, "v" => 562, "w" => 818, "x" => 546, "y" => 562,
      "z" => 552, "{" => 426, "|" => 333, "}" => 426, "~" => 662, "É" => 601, "à" => 562, "á" => 562, "ç" => 571,
      "è" => 583, "é" => 583, "í" => 242, "ó" => 600, "ô" => 600, "ö" => 600, "û" => 591
    }.freeze
  }.freeze

  attr_reader :label

  def self.text_width(text, weight:, font_size:, letter_spacing: 0)
    advances = INTER_ADVANCES_PER_MILLE_EM.fetch(weight)
    text.each_char.sum { advances.fetch(it) + letter_spacing * 1000 } * font_size / 1000.0
  end

  def initialize(label:, size: :normal)
    @label = label
    @size = SIZES.fetch(size)
  end

  def width = (text_width + 2 * @size.fetch(:padding)).round(1)
  def height = @size.fetch(:height)
  def radius = height / 2.0

  def left(x, align) = aligned_left(x, align).round(1)
  def center(x, align) = (aligned_left(x, align) + width / 2.0).round(1)
  def baseline(top) = (top + height / 2.0 + CAP_HEIGHT * font_size / 2).round(1)

  private
    def aligned_left(x, align)
      case align
      when :start then x
      when :middle then x - width / 2.0
      when :end then x - width
      else raise ArgumentError, "unknown align #{align}"
      end
    end

    def font_size = @size.fetch(:font_size)

    def text_width = self.class.text_width(label, weight: @size.fetch(:weight), font_size:)
end
