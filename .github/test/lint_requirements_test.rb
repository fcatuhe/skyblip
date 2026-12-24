require "minitest/autorun"
require "yaml"

class LintRequirementsTest < Minitest::Test
  ROOT = File.expand_path("../..", __dir__)
  REQUIREMENTS = File.join(ROOT, ".github/lint/requirements.txt")
  WORKFLOW = File.join(ROOT, ".github/workflows/firmware.yml")
  SPEC = /\A[A-Za-z0-9][A-Za-z0-9._-]*==[A-Za-z0-9.+!-]+\z/
  HASH = /\A--hash=sha256:\h{64}\z/

  def test_lint_requirements_pins_every_package_with_sha256_hashes
    entries = requirement_entries

    assert_equal %w[clang-format clang-tidy], entries.map { |entry| entry.first.split("==", 2).first }.sort
    entries.each do |tokens|
      spec, *hashes = tokens
      assert_match SPEC, spec, "expected an exact == pin: #{spec}"
      refute_empty hashes, "#{spec} must pin SHA-256 hashes"
      hashes.each { |flag| assert_match HASH, flag, "#{spec} has invalid hash flag #{flag}" }
      assert_equal hashes.uniq, hashes, "#{spec} repeats a hash"
    end
  end

  def test_firmware_lint_installs_hashed_binary_wheels_only
    lint = YAML.load_file(WORKFLOW).fetch("jobs").fetch("lint")
    steps = lint.fetch("steps")

    install_steps = steps.select { |step| step["run"].to_s.include?(".github/lint/requirements.txt") }
    refute_empty install_steps
    install_steps.each do |step|
      run = step.fetch("run")
      assert_includes run, "--require-hashes"
      assert_match(/--only-binary[ =]:all:/, run)
    end

    cache_steps = steps.select { |step| step["uses"].to_s.start_with?("actions/cache@") && step.dig("with", "path") == "~/.cache/pip" }
    refute_empty cache_steps
    cache_steps.each do |step|
      assert_includes step.dig("with", "key"), ".github/lint/requirements.txt"
    end
  end

  private
    def requirement_entries
      text = File.read(REQUIREMENTS).gsub(/\\\r?\n/, " ")
      text.lines.map { |line| line.sub(/#.*/, "").strip }.reject(&:empty?).map(&:split)
    end
end
