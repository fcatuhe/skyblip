require "test_helper"
require "open3"

class NonBreakingTermsTest < ActiveSupport::TestCase
  SCRIPT = Rails.root.join("bin/non_breaking_terms").to_s

  test "find passes when HTML body text uses non-breaking hyphens and ignores frontmatter, ERB, attributes, code, SVG, and excluded directories" do
    Dir.mktmpdir do |dir|
      write_file(dir, "content/pages/page.html.erb", <<~ERB)
        ---
        title: "ADS-L, ADS-B, USB-C, T-Echo, U-space, Wi-Fi"
        ---
        <%# ADS-L in ERB comment %>
        <!-- ADS-B in HTML comment -->
        <%= link_to_page "ads-l", label: "ADS-L and T-Echo" %>
        <img alt="ADS-L radar over Wi-Fi" src="/x.png">
        <p>ADS&#8209;L, ADS&#8209;B, USB&#8209;C, T&#8209;Echo, U&#8209;space, and Wi&#8209;Fi.</p>
        <code>ADS-L</code>
        <pre>ADS-B</pre>
        <svg><text>T-Echo</text></svg>
      ERB
      write_file(dir, "vendor/ignored.html.erb", "<p>ADS-L</p>\n")

      output, status = run_cli(dir, "find")

      assert status.success?, output
      assert_includes output, "no offenses"
    end
  end

  test "find reports line and column of each breaking hyphenated term and exits nonzero" do
    Dir.mktmpdir do |dir|
      write_file(dir, "content/pages/terms.html.erb", <<~ERB)
        <p>ADS-L, ADS-B, USB-C, T-Echo, U-space and Wi-Fi.</p>
      ERB

      output, status = run_cli(dir)

      refute status.success?
      assert_match %r{content/pages/terms\.html\.erb:1:4: "ADS-L"}, output
      assert_match %r{content/pages/terms\.html\.erb:1:11: "ADS-B"}, output
      assert_match %r{content/pages/terms\.html\.erb:1:18: "USB-C"}, output
      assert_match %r{content/pages/terms\.html\.erb:1:25: "T-Echo"}, output
      assert_match %r{content/pages/terms\.html\.erb:1:33: "U-space"}, output
      assert_match %r{content/pages/terms\.html\.erb:1:45: "Wi-Fi"}, output
    end
  end

  test "replace converts hyphenated terms in HTML body text only and skips excluded directories" do
    Dir.mktmpdir do |dir|
      write_file(dir, "content/pages/guide.html.erb", <<~ERB)
        ---
        title: "ADS-L on T-Echo"
        ---
        <%= link_to_page "ads-l", label: "ADS-L" %>
        <p>ADS-L-capable ADS-B, USB-C, T-Echo, U-space, Wi-Fi.</p>
        <code>ADS-L</code>
      ERB
      write_file(dir, "tmp/ignored.html.erb", "<p>ADS-L</p>\n")

      output, status = run_cli(dir, "replace")

      assert status.success?, output
      assert_equal <<~ERB, File.read(File.join(dir, "content/pages/guide.html.erb"), encoding: "UTF-8")
        ---
        title: "ADS-L on T-Echo"
        ---
        <%= link_to_page "ads-l", label: "ADS-L" %>
        <p>ADS&#8209;L-capable ADS&#8209;B, USB&#8209;C, T&#8209;Echo, U&#8209;space, Wi&#8209;Fi.</p>
        <code>ADS-L</code>
      ERB
      assert_equal "<p>ADS-L</p>\n", File.read(File.join(dir, "tmp/ignored.html.erb"), encoding: "UTF-8")
      assert run_cli(dir, "find").last.success?
    end
  end

  test "unknown command prints usage and exits nonzero" do
    Dir.mktmpdir do |dir|
      output, status = run_cli(dir, "bogus")

      refute status.success?
      assert_includes output, "Usage: bin/non_breaking_terms [find|replace]"
    end
  end

  test "views and pages in the server repository have no breaking term offenses" do
    output, status = run_cli(Rails.root.to_s, "find")

    assert status.success?, output
    assert_includes output, "no offenses"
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
