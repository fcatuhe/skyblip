require "minitest/autorun"
require "yaml"

class ServerImageTest < Minitest::Test
  ROOT = File.expand_path("../..", __dir__)

  def test_every_base_image_of_production_is_named_by_its_digest
    refute_empty base_images
    base_images.each { |image| assert_match(/@sha256:\h{64}\z/, image) }
  end

  def test_the_ruby_base_image_runs_the_ruby_the_app_names
    ruby = File.read(File.join(ROOT, "server/.ruby-version")).strip.delete_prefix("ruby-")

    assert_equal [ "docker.io/library/ruby:#{ruby}-slim" ], base_images.map { it.split("@").first }
  end

  def test_dependabot_moves_the_base_image_digests
    updates = YAML.load_file(File.join(ROOT, ".github/dependabot.yml")).fetch("updates")

    assert updates.any? { it["package-ecosystem"] == "docker" && it["directory"] == "/server" }
  end

  private
    def base_images
      File.readlines(File.join(ROOT, "server/Dockerfile")).filter_map { it[/\AFROM\s+(\S+)/, 1] }.reject { it.match?(/\A[a-z]+\z/) }
    end
end
