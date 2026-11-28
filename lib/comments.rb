require "ripper"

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

  def initialize(root)
    @root = root
  end

  def in(paths)
    files(paths).flat_map do |path|
      source = File.read(File.join(@root, path), encoding: "UTF-8")
      source.valid_encoding? ? of(path, source) : []
    end
  end

  def of(path, source)
    note_until = nil
    found(path, source).filter_map do |line, text, full_line|
      if text.strip.match?(NOTE) || (full_line && note_until && line == note_until + 1)
        note_until = line if full_line
        nil
      elsif !text.strip.match?(ALLOWED)
        Found.new(path, line, text.strip)
      end
    end
  end

  private
    def files(paths)
      listed = IO.popen([ "git", "-C", @root, "ls-files", "-z", "--", *paths ], &:read).split("\0")
      listed.reject { |path| path.match?(SKIPPED) || File.symlink?(File.join(@root, path)) || !File.file?(File.join(@root, path)) }
    end

    def found(path, source)
      case language(path, source)
      when :c_like then c_comments(source)
      when :ruby then ruby_comments(source)
      when :python then python_comments(source)
      when :js then js_comments(source)
      when :markup then source.each_line.with_index(1).filter_map { |text, line| [ line, text[/<%#.*|<!--.*/], false ] if text.match?(/<%#|<!--/) }
      when :hash then full_lines(source, /\A\s*#/)
      else []
      end
    end

    def language(path, source)
      first = source.lines.first.to_s
      if path.match?(C_LIKE) then :c_like
      elsif path.match?(RUBY) || first.match?(/\A#!.*ruby/) then :ruby
      elsif path.match?(PYTHON) || first.match?(/\A#!.*python/) then :python
      elsif path.match?(JS) || first.match?(/\A#!.*node/) then :js
      elsif path.match?(MARKUP) then :markup
      elsif path.match?(HASH) || first.match?(/\A#!.*sh\b/) then :hash
      end
    end

    def full_lines(source, pattern)
      source.each_line.with_index(1).filter_map do |text, line|
        [ line, text, true ] if text.match?(pattern)
      end
    end

    def ruby_comments(source)
      Ripper.lex(source).filter_map do |(line, column), type, token|
        if type == :on_comment
          [ line, token, source.lines[line - 1].byteslice(0, column).strip.empty? ]
        elsif type == :on_embdoc_beg
          [ line, token, true ]
        end
      end
    end

    def c_comments(source)
      spans = []
      at = 0
      number_from = nil
      while at < source.size
        char = source[at]
        following = source[at + 1]
        if char == "/" && following == "/"
          ending = source.index("\n", at) || source.size
          spans << [ at, ending ]
          at = ending
        elsif char == "/" && following == "*"
          ending = source.index("*/", at + 2) + 2
          spans << [ at, ending ]
          at = ending
        elsif char == '"' && at.positive? && source[at - 1] == "R"
          delimiter = source[(at + 1)...source.index("(", at)]
          at = source.index(")#{delimiter}\"", at) + delimiter.size + 2
        elsif char == "'" && number_from && source[number_from].match?(/\d/)
          at += 1
          next
        elsif char == '"' || char == "'"
          at = string_end(source, at, char)
        else
          number_from = char.match?(/[\w.]/) ? (number_from || at) : nil
          at += 1
          next
        end
        number_from = nil
      end
      spans.map { |from, to| [ source[0...from].count("\n") + 1, source[from...to], line_alone?(source, from, to) ] }
    end

    def js_comments(source)
      spans = []
      contexts = [ :code ]
      braces = [ 0 ]
      at = 0
      while at < source.size
        char = source[at]
        if contexts.last == :template
          if char == "\\"
            at += 2
          elsif char == "`"
            contexts.pop
            at += 1
          elsif source[at, 2] == "${"
            contexts.push(:code)
            braces.push(0)
            at += 2
          else
            at += 1
          end
        elsif source[at, 2] == "//"
          ending = source.index("\n", at) || source.size
          spans << [ at, ending ]
          at = ending
        elsif source[at, 2] == "/*"
          ending = source.index("*/", at + 2) + 2
          spans << [ at, ending ]
          at = ending
        elsif char == "'" || char == '"'
          at = line_string_end(source, at, char)
        elsif char == "/" && regex_may_start?(source, at)
          at = line_string_end(source, at, "/")
        elsif char == "`"
          contexts.push(:template)
          at += 1
        elsif char == "{"
          braces[-1] += 1
          at += 1
        elsif char == "}" && braces.last.zero? && contexts.size > 1
          contexts.pop
          braces.pop
          at += 1
        else
          braces[-1] -= 1 if char == "}"
          at += 1
        end
      end
      spans.map { |from, to| [ source[0...from].count("\n") + 1, source[from...to], line_alone?(source, from, to) ] }
    end

    def line_string_end(source, at, quote)
      at += 1
      in_class = false
      until at >= source.size || source[at] == "\n"
        char = source[at]
        if char == "\\"
          at += 2
          next
        end
        in_class = true if quote == "/" && char == "["
        in_class = false if quote == "/" && char == "]"
        return at + 1 if char == quote && !in_class
        at += 1
      end
      at
    end

    def regex_may_start?(source, at)
      back = at - 1
      back -= 1 while back >= 0 && source[back].match?(/\s/)
      back.negative? || source[back].match?(%r{[(,=:\[!&|?{};+\-*%<>~^]}) ||
        source[[ back - 6, 0 ].max..back].match?(/\b(return|typeof|case|in|of|delete|void|throw|new|yield|await)\z/)
    end

    def python_comments(source)
      spans = []
      at = 0
      while at < source.size
        char = source[at]
        if char == "#"
          ending = source.index("\n", at) || source.size
          spans << [ at, ending ]
          at = ending
        elsif char == '"' || char == "'"
          quote = source[at, 3] == char * 3 ? char * 3 : char
          at = source.index(quote, string_body(source, at + quote.size, quote)) + quote.size
        else
          at += 1
        end
      end
      spans.map { |from, to| [ source[0...from].count("\n") + 1, source[from...to], line_alone?(source, from, to) ] }
    end

    def string_end(source, at, quote)
      at += 1
      at += source[at] == "\\" ? 2 : 1 while source[at] != quote
      at + 1
    end

    def string_body(source, at, quote)
      at += source[at] == "\\" ? 2 : 1 until source[at, quote.size] == quote
      at
    end

    def line_alone?(source, from, to)
      line_start = source.rindex("\n", [ from - 1, 0 ].max).to_i
      line_start += 1 if source[line_start] == "\n"
      source[line_start...from].strip.empty? && source[to...(source.index("\n", to) || source.size)].strip.empty?
    end
end
