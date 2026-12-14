require "strscan"
begin
  require "prism"
rescue LoadError
  require "ripper"
end

class Comments
  Found = Data.define(:path, :line, :text)

  NOTE = %r{\A(//|/\*|\#|<%\#)\s*(TODO|FIXME|OPTIMIZE):}
  ALLOWED = %r{
    \A\#!
    | clang-format\ (on|off) | NOLINT
    | \A\#\s*(frozen_string_literal:|rubocop:|noqa|syntax=|check=)
    | \A<%\#\s*locals:
  }x
  SKIPPED = %r{(\A|/)vendor/|\Adocs/|\Aserver/content|\Aserver/db/(\w+_)?schema\.rb\z|\.(md|json|svg|txt\.enc)\z}
  C_LIKE = /\.(c|h|cpp|hpp|dts|overlay|css)\z/
  JS = /\.(js|mjs|ts)\z/
  RUBY = /\.(rb|rake|ru)\z|(\A|\/)(Gemfile|Rakefile)\z/
  PYTHON = /\.py\z/
  MARKUP = /\.(erb|html)\z/
  HASH = %r{\.(ya?ml|sh|cmake|conf|dict)\z|(\A|/)(CMakeLists\.txt|clauses\.txt|requirements\.txt|Makefile|Kconfig[^/]*|\w+_defconfig|VERSION|Dockerfile|secrets|\.gitignore|\.gitattributes|\.clang-format|\.clang-tidy)\z}

  C_SCAN = %r{
    (//[^\n]*)
    | (/\*[\s\S]*?\*/)
    | (?<!\w)(?:u8|u|U|L)?R"([^()\\\s]*)\(
    | "(?:\\[\s\S]|[^"\\])*"
    | '(?:\\[\s\S]|[^'\\])*'
    | (?<![\w.])\d[\w.]*'[\w.']*
  }x

  JS_CODE_SCAN = %r{
    (//[^\n]*)
    | (/\*[\s\S]*?\*/)
    | "(?:\\[^\n]|[^"\\\n])*"
    | '(?:\\[^\n]|[^'\\\n])*'
    | ([/`{}])
  }x
  JS_TEMPLATE_SCAN = /\\[\s\S]|(`)|(\$\{)/
  JS_REGEX_BODY = %r{(?:\\[^\n]|\[(?:\\[^\n]|[^\]\\\n])*\]|[^/\\\n])*/}
  WHITESPACE_BYTES = [ 9, 10, 11, 12, 13, 32 ].freeze
  REGEX_PRECEDER_BYTES = "(,=:[!&|?{};+-*%<>~^".bytes.freeze

  PYTHON_SCAN = %r{
    (\#[^\n]*)
    | """(?:\\[\s\S]|(?!""")[\s\S])*"""
    | '''(?:\\[\s\S]|(?!''')[\s\S])*'''
    | "(?:\\[\s\S]|[^"\\])*"
    | '(?:\\[\s\S]|[^'\\])*'
  }x

  def initialize(root)
    @root = root
  end

  def in(paths)
    files(paths).flat_map do |path|
      full = File.join(@root, path)
      lang = language_by_path(path) || shebang_language(full)
      next [] unless lang

      source = File.read(full, encoding: "UTF-8")
      source.valid_encoding? ? of_language(path, source, lang) : []
    end
  end

  def of(path, source)
    lang = language(path, source)
    lang ? of_language(path, source, lang) : []
  end

  private
    def of_language(path, source, lang)
      note_until = nil
      found_for(lang, source).filter_map do |line, text, full_line|
        stripped = text.strip
        if stripped.match?(NOTE) || (full_line && note_until && line == note_until + 1)
          note_until = line if full_line
          nil
        elsif !stripped.match?(ALLOWED)
          Found.new(path, line, stripped)
        end
      end
    end

    def files(paths)
      listed = IO.popen([ "git", "-C", @root, "ls-files", "-z", "--", *paths ], &:read).split("\0")
      listed.reject do |path|
        next true if path.match?(SKIPPED)

        stat = begin
          File.lstat(File.join(@root, path))
        rescue Errno::ENOENT
          next true
        end
        stat.symlink? || !stat.file?
      end
    end

    def found(path, source)
      lang = language(path, source)
      lang ? found_for(lang, source) : []
    end

    def found_for(lang, source)
      case lang
      when :c_like then c_comments(source)
      when :ruby then ruby_comments(source)
      when :python then python_comments(source)
      when :js then js_comments(source)
      when :markup then markup_comments(source)
      when :hash then hash_comments(source)
      else []
      end
    end

    def language(path, source)
      language_by_path(path) || language_by_shebang(first_line(source))
    end

    def language_by_path(path)
      if path.match?(C_LIKE) then :c_like
      elsif path.match?(RUBY) then :ruby
      elsif path.match?(PYTHON) then :python
      elsif path.match?(JS) then :js
      elsif path.match?(MARKUP) then :markup
      elsif path.match?(HASH) then :hash
      end
    end

    def shebang_language(full_path)
      first = File.open(full_path, "rb") { |file| file.read(2) == "#!" ? "#!#{file.gets}" : nil }
      return unless first

      language_by_shebang(first)
    end

    def language_by_shebang(first)
      return unless first.start_with?("#!")

      if first.match?(/\A#!.*ruby/) then :ruby
      elsif first.match?(/\A#!.*python/) then :python
      elsif first.match?(/\A#!.*node/) then :js
      elsif first.match?(/\A#!.*sh\b/) then :hash
      end
    end

    def first_line(source)
      newline = source.byteindex("\n")
      newline ? source.byteslice(0, newline) : source
    end

    def markup_comments(source)
      return [] unless source.include?("<%#") || source.include?("<!--")

      source.each_line.with_index(1).filter_map { |text, line| [ line, text[/<%#.*|<!--.*/], false ] if text.match?(/<%#|<!--/) }
    end

    def hash_comments(source)
      return [] unless source.include?("#") && source.match?(/^\s*#/)

      source.each_line.with_index(1).filter_map do |text, line|
        [ line, text, true ] if text.match?(/\A\s*#/)
      end
    end

    def ruby_comments(source)
      return [] unless source.include?("#") || source.include?("=begin")

      if defined?(Prism)
        Prism.parse_comments(source).map do |comment|
          loc = comment.location
          if comment.is_a?(Prism::EmbDocComment)
            [ loc.start_line, loc.slice[/\A[^\n]*/], true ]
          else
            line_start = loc.start_offset - loc.start_column
            [ loc.start_line, loc.slice, source.byteslice(line_start, loc.start_column).strip.empty? ]
          end
        end
      else
        Ripper.lex(source).filter_map do |(line, column), type, token|
          if type == :on_comment
            [ line, token, source.lines[line - 1].byteslice(0, column).strip.empty? ]
          elsif type == :on_embdoc_beg
            [ line, token, true ]
          end
        end
      end
    end

    def c_comments(source)
      return [] unless source.include?("//") || source.include?("/*")

      spans = []
      scanner = StringScanner.new(source)
      while scanner.scan_until(C_SCAN)
        if (comment = scanner[1] || scanner[2])
          to = scanner.pos
          spans << [ to - comment.bytesize, to ]
        elsif (delimiter = scanner[3])
          scanner.skip_until(/\)#{Regexp.escape(delimiter)}"/)
        end
      end
      spans_to_comments(source, spans)
    end

    def js_comments(source)
      return [] unless source.include?("//") || source.include?("/*")

      spans = []
      contexts = [ :code ]
      braces = [ 0 ]
      scanner = StringScanner.new(source)
      until scanner.eos?
        if contexts.last == :template
          break unless scanner.scan_until(JS_TEMPLATE_SCAN)

          if scanner[1]
            contexts.pop
          elsif scanner[2]
            contexts.push(:code)
            braces.push(0)
          end
        else
          break unless scanner.scan_until(JS_CODE_SCAN)

          if (comment = scanner[1] || scanner[2])
            to = scanner.pos
            spans << [ to - comment.bytesize, to ]
          elsif (punct = scanner[3])
            case punct
            when "/"
              scanner.skip(JS_REGEX_BODY) if regex_may_start?(source, scanner.pos - 1)
            when "`"
              contexts.push(:template)
            when "{"
              braces[-1] += 1
            when "}"
              if braces.last.zero? && contexts.size > 1
                contexts.pop
                braces.pop
              else
                braces[-1] -= 1
              end
            end
          end
        end
      end
      spans_to_comments(source, spans)
    end

    def regex_may_start?(source, slash_pos)
      back = slash_pos - 1
      back -= 1 while back >= 0 && WHITESPACE_BYTES.include?(source.getbyte(back))
      return true if back.negative? || REGEX_PRECEDER_BYTES.include?(source.getbyte(back))

      line_start = (source.byterindex("\n", back) || -1) + 1
      source.byteslice(line_start..back).match?(/\b(return|typeof|case|in|of|delete|void|throw|new|yield|await)\z/)
    end

    def python_comments(source)
      return [] unless source.include?("#")

      spans = []
      scanner = StringScanner.new(source)
      while scanner.scan_until(PYTHON_SCAN)
        if (comment = scanner[1])
          to = scanner.pos
          spans << [ to - comment.bytesize, to ]
        end
      end
      spans_to_comments(source, spans)
    end

    def spans_to_comments(source, spans)
      line = 1
      cursor = 0
      spans.map do |from, to|
        line += source.byteslice(cursor, from - cursor).count("\n")
        cursor = from
        [ line, source.byteslice(from, to - from), line_alone?(source, from, to) ]
      end
    end

    def line_alone?(source, from, to)
      line_start = from.zero? ? 0 : (source.byterindex("\n", from - 1) || -1) + 1
      line_end = source.byteindex("\n", to) || source.bytesize
      source.byteslice(line_start, from - line_start).strip.empty? &&
        source.byteslice(to, line_end - to).strip.empty?
    end
end
