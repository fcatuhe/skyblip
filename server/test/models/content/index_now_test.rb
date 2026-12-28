require "test_helper"
require "fileutils"
require "open3"
require "tmpdir"

class Content::IndexNowTest < ActiveSupport::TestCase
  test "public verification key file matches the configured IndexNow key" do
    index_now = Content::IndexNow.new

    assert index_now.key_file_current?
    assert_equal "https://skyblip.eu/#{index_now.key}.txt", index_now.key_location
    assert_equal index_now.key, index_now.key_file_path.read
  end

  test "generate_key_file writes the key and detects drift" do
    Dir.mktmpdir do |directory|
      index_now = Content::IndexNow.new(build_dir: directory)

      assert_not index_now.key_file_current?
      index_now.generate_key_file
      assert index_now.key_file_current?

      index_now.key_file_path.write("wrong")
      assert_not index_now.key_file_current?
    end
  end

  test "changed_urls detects added, updated and removed sitemap entries" do
    index_now = Content::IndexNow.new
    previous_xml = sitemap_xml(
      "https://skyblip.eu/" => "2026-12-01",
      "https://skyblip.eu/go" => "2026-12-01",
      "https://skyblip.eu/old" => "2026-11-01"
    )
    current_xml = sitemap_xml(
      "https://skyblip.eu/" => "2026-12-01",
      "https://skyblip.eu/go" => "2026-12-28",
      "https://skyblip.eu/ads-l" => "2026-12-28"
    )

    assert_equal(
      [ "https://skyblip.eu/ads-l", "https://skyblip.eu/go", "https://skyblip.eu/old" ],
      index_now.changed_urls(previous_xml:, current_xml:)
    )
    assert_equal [], index_now.changed_urls(previous_xml: current_xml, current_xml:)
    assert_equal(
      [ "https://skyblip.eu/", "https://skyblip.eu/ads-l", "https://skyblip.eu/go" ],
      index_now.changed_urls(previous_xml: nil, current_xml:)
    )
  end

  test "urls_for_deploy submits all URLs on initial rollout and only diffs afterwards" do
    Dir.mktmpdir do |repository|
      public_dir = File.join(repository, "server/public")
      FileUtils.mkdir_p(public_dir)
      git(repository, "init", "--quiet")

      index_now = Content::IndexNow.new(build_dir: public_dir)
      initial_sitemap = sitemap_xml(
        "https://skyblip.eu/" => "2026-12-01",
        "https://skyblip.eu/ads-l" => "2026-12-01"
      )
      File.write(File.join(public_dir, "sitemap.xml"), initial_sitemap)
      before_indexnow = commit(repository, "before indexnow")

      index_now.generate_key_file
      with_indexnow = commit(repository, "add indexnow")

      assert_equal(
        [ "https://skyblip.eu/", "https://skyblip.eu/ads-l" ],
        index_now.urls_for_deploy(previous_ref: before_indexnow, repository:)
      )
      assert_equal [], index_now.urls_for_deploy(previous_ref: with_indexnow, repository:)

      updated_sitemap = sitemap_xml(
        "https://skyblip.eu/" => "2026-12-01",
        "https://skyblip.eu/ads-l" => "2026-12-28"
      )
      File.write(File.join(public_dir, "sitemap.xml"), updated_sitemap)

      assert_equal(
        [ "https://skyblip.eu/ads-l" ],
        index_now.urls_for_deploy(previous_ref: with_indexnow, repository:)
      )
    end
  end

  test "submit posts same-host URLs to IndexNow and skips foreign or empty inputs" do
    index_now = Content::IndexNow.new

    assert_equal 0, index_now.submit([])
    assert_equal 0, index_now.submit([ "https://example.com/other", "not a url" ])

    submitted = vcr("indexnow/submit") do
      index_now.submit([
        "https://skyblip.eu/ads-l",
        "https://skyblip.eu/de/ads-l",
        "https://skyblip.eu/ads-l",
        "https://example.com/ignored"
      ])
    end

    assert_equal 2, submitted
  end

  test "submit raises SubmissionError when IndexNow rejects the request" do
    index_now = Content::IndexNow.new

    error = assert_raises(Content::IndexNow::SubmissionError) do
      vcr("indexnow/submit_rejected") do
        index_now.submit([ "https://skyblip.eu/ads-l" ])
      end
    end

    assert_includes error.message, "HTTP 422"
  end

  test "invalid configuration fails before writing or submitting" do
    index_now = Content::IndexNow.new(key: "short")

    assert_raises(ActiveModel::ValidationError) { index_now.generate_key_file }
    assert_raises(ActiveModel::ValidationError) { index_now.submit([ "https://skyblip.eu/" ]) }
  end

  private
    def sitemap_xml(entries)
      rows = entries.map { |loc, lastmod| "<url><loc>#{loc}</loc><lastmod>#{lastmod}</lastmod></url>" }.join
      %(<?xml version="1.0" encoding="UTF-8"?><urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">#{rows}</urlset>)
    end

    def commit(repository, message)
      git(repository, "add", ".")
      git(repository, "-c", "user.name=test", "-c", "user.email=test@example.com", "commit", "--quiet", "-m", message)
      git(repository, "rev-parse", "HEAD").strip
    end

    def git(repository, *args)
      output, status = Open3.capture2e("git", "-C", repository, *args)
      raise output unless status.success?

      output
    end
end
