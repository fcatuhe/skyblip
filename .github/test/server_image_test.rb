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

  def test_the_runtime_stage_runs_as_non_root_with_app_code_and_gems_owned_by_root
    stage = runtime_stage
    copy_lines = stage.select { it.start_with?("COPY ") }
    refute_empty copy_lines
    copy_lines.each do |line|
      refute_match(/--chown=/, line, "runtime COPY must keep app code and gems owned by root: #{line}")
    end

    chown_line = stage.find { it.include?("chown ") }
    refute_nil chown_line, "runtime stage must chown writable directories to rails"
    assert_match(/chown -R rails:rails db log storage tmp\b/, chown_line)

    user_index = stage.index { it.match?(/\AUSER\s+1000:1000\z/) }
    chown_index = stage.index(chown_line)
    refute_nil user_index, "runtime stage must switch to non-root USER 1000:1000"
    assert_operator chown_index, :<, user_index, "runtime stage must chown writable directories before switching to USER 1000:1000"
  end

  private
    def base_images
      File.readlines(File.join(ROOT, "server/Dockerfile")).filter_map { it[/\AFROM\s+(\S+)/, 1] }.reject { it.match?(/\A[a-z]+\z/) }
    end

    def runtime_stage
      lines = File.read(File.join(ROOT, "server/Dockerfile")).gsub(/\\\r?\n\s*/, " ").lines(chomp: true)
      last_from = lines.rindex { it.start_with?("FROM ") }
      lines.drop(last_from + 1)
    end
end
