require "minitest/autorun"
require "fileutils"
require "tmpdir"
require_relative "../../lib/comments"

class CommentsTest < Minitest::Test
  def test_a_cpp_note_and_a_trailing_one_are_found_and_a_todo_keeps_its_continuation
    source = <<~CPP
      // INFO: fc 01jan26 why
      constexpr int kA = 1;  // what
      // TODO: fc 01jan26 measure it, until the bench
      // runs
      /* aside */ int b = 2;
    CPP
    assert_equal [ [ 1, "// INFO: fc 01jan26 why" ], [ 2, "// what" ], [ 5, "/* aside */" ] ], lines("a.cpp", source)
  end

  def test_cpp_strings_characters_and_digit_separators_hide_no_comment
    source = <<~'CPP'
      const char* kUrl = "http://x.y/*z*/";
      const char* kRaw = R"(// not one
      /* nor this */)";
      constexpr char kSlash = '/';
      constexpr int kMany = 0xFF'FF'00;
      // clang-format off
    CPP
    assert_empty lines("a.h", source)
  end

  def test_a_ruby_comment_is_found_and_a_heredoc_line_and_a_directive_are_not
    source = <<~'RUBY'
      # frozen_string_literal: true
      TEXT = <<~MD
        # a heading
      MD
      x = 1 # why
      y = 2 # rubocop:disable Style/Foo
    RUBY
    assert_equal [ [ 5, "# why" ] ], lines("a.rb", source)
  end

  def test_a_python_comment_is_found_and_a_string_line_and_a_noqa_are_not
    source = <<~'PYTHON'
      #!/usr/bin/env python3
      import a  # noqa: E402
      TEXT = """
      # a heading
      """
      x = "it's # not"  # why
    PYTHON
    assert_equal [ [ 6, "# why" ] ], lines("a.py", source)
  end

  def test_a_js_comment_is_found_and_a_url_is_not
    source = "const url = 'https://skyblip.eu';\n  // why\nconst b = 1; /* what */\n"
    assert_equal [ [ 2, "// why" ], [ 3, "/* what */" ] ], lines("a.js", source)
  end

  def test_js_template_strings_and_regexes_hide_no_comment
    source = <<~'JS'
      const fixture = `
      // example
      ${items.map((item) => `/* ${item} */`).join("")}
      `;
      const quote = /['`"]/.test(text) ? 1 : 2 / 3;
      const half = total / 2; // why
    JS
    assert_equal [ [ 6, "// why" ] ], lines("a.mjs", source)
  end

  def test_an_erb_comment_is_found_and_strict_locals_are_not
    source = "<%# locals: (title:) %>\n<%# why %>\n<!-- what -->\n"
    assert_equal [ [ 2, "<%# why %>" ], [ 3, "<!-- what -->" ] ], lines("a.html.erb", source)
  end

  def test_a_hash_comment_in_config_is_found_and_a_parser_directive_is_not
    assert_equal [ [ 2, "# why" ] ], lines("Dockerfile", "# syntax=docker/dockerfile:1\n# why\nFROM ruby\n")
    assert_equal [ [ 1, "# why" ] ], lines("prj.conf", "# why\nCONFIG_A=y\n")
  end

  def test_vendored_code_and_prose_are_not_read
    Dir.mktmpdir do |root|
      { "vendor/a.cpp" => "// theirs\n", "README.md" => "# Title\n", "a.cpp" => "// ours\n" }.each do |path, text|
        FileUtils.mkdir_p(File.dirname(File.join(root, path)))
        File.write(File.join(root, path), text)
      end
      system("git", "-C", root, "init", "-q") && system("git", "-C", root, "add", ".")
      assert_equal [ "a.cpp" ], Comments.new(root).in([]).map(&:path)
    end
  end

  private
    def lines(path, source)
      Comments.new(".").of(path, source).map { [ it.line, it.text ] }
    end
end
