require "test_helper"
require "open3"

class SmartQuotesTest < ActiveSupport::TestCase
  SCRIPT = Rails.root.join("bin/smart_quotes").to_s

  test "find passes when no smart quotes exist and ignores excluded directories" do
    Dir.mktmpdir do |dir|
      write_file(dir, "app/clean.rb", "puts 'hello'\n")
      write_file(dir, "vendor/ignored.rb", "puts \u201Chello\u201D\n")

      output, status = run_cli(dir, "find")

      assert status.success?, output
      assert_includes output, "no offenses"
    end
  end

  test "find reports line and column of each smart quote and exits nonzero" do
    Dir.mktmpdir do |dir|
      write_file(dir, "app/note.md", "ok\nabc\u2018x\u2019 \u201Cy\u201D 5\u203210\u2033\n")

      output, status = run_cli(dir)

      refute status.success?
      assert_match %r{app/note\.md.*:2:4:}, output
      assert_match %r{app/note\.md.*:2:6:}, output
      assert_match %r{app/note\.md.*:2:8:}, output
      assert_match %r{app/note\.md.*:2:10:}, output
      assert_match %r{app/note\.md.*:2:13:}, output
      assert_match %r{app/note\.md.*:2:16:}, output
    end
  end

  test "replace converts all smart quotes in place and skips excluded directories" do
    Dir.mktmpdir do |dir|
      write_file(dir, "app/note.rb", "s = \u2018a\u2019 + \u201Cb\u201D + \u2032c\u2033\n")
      write_file(dir, "tmp/ignored.rb", "\u2018keep\u2019\n")

      output, status = run_cli(dir, "replace")

      assert status.success?, output
      assert_equal "s = 'a' + \"b\" + 'c\"\n", File.read(File.join(dir, "app/note.rb"))
      assert_equal "\u2018keep\u2019\n", File.read(File.join(dir, "tmp/ignored.rb"))
      assert run_cli(dir, "find").last.success?
    end
  end

  test "unknown command prints usage and exits nonzero" do
    Dir.mktmpdir do |dir|
      output, status = run_cli(dir, "bogus")

      refute status.success?
      assert_includes output, "Usage: bin/smart_quotes [find|replace]"
    end
  end

  private
    def write_file(dir, relative, content)
      path = File.join(dir, relative)
      FileUtils.mkdir_p(File.dirname(path))
      File.write(path, content)
    end

    def run_cli(dir, *args)
      Open3.capture2e(RbConfig.ruby, SCRIPT, *args, chdir: dir)
    end
end
