require "minitest/autorun"
require "open3"
require "rbconfig"
require "tmpdir"

class CheckSpockTest < Minitest::Test
  parallelize_me!
  ROOT = File.expand_path("../..", __dir__)

  def test_rejects_a_spec_without_a_mode_drive_test
    Dir.mktmpdir do |sandbox|
      spock = install_fake_spock(sandbox, list_json: "[]")
      spec_dir = File.join(sandbox, "specs")
      Dir.mkdir(spec_dir)
      File.write(File.join(spec_dir, "paper_only.spock"), "model m {}\n")

      output, status = Open3.capture2e(RbConfig.ruby, File.join(ROOT, "scripts/check_spock.rb"), spock, spec_dir)

      refute status.success?
      assert_includes output, "must declare at least one `mode = drive` test"
    end
  end

  def test_succeeds_cleanly_when_folder_has_no_specs
    Dir.mktmpdir do |sandbox|
      spock = install_fake_spock(sandbox, list_json: "[]")
      empty_dir = File.join(sandbox, "empty")
      Dir.mkdir(empty_dir)

      output, status = Open3.capture2e(RbConfig.ruby, File.join(ROOT, "scripts/check_spock.rb"), spock, empty_dir)

      assert status.success?, output
      assert_includes output, "no .spock specs"
    end
  end

  def test_builds_cpp_driver_and_forwards_entry_bin_and_sweep_flags
    Dir.mktmpdir do |sandbox|
      log = File.join(sandbox, "invocations.log")
      list_json = '[{"name":"drive_demo","mode":"drive","runtime":"exec","entry":"demo_driver"}]'
      spock = install_fake_spock(sandbox, list_json:, log:)
      spec_dir = File.join(sandbox, "specs")
      Dir.mkdir(spec_dir)
      File.write(File.join(spec_dir, "demo.spock"), "model m {}\n")
      File.write(File.join(spec_dir, "demo_driver.cpp"), "int main() { return 0; }\n")

      output, status = Open3.capture2e(
        RbConfig.ruby, File.join(ROOT, "scripts/check_spock.rb"),
        "--seeds", "12", "--steps", "20", spock, spec_dir
      )

      assert status.success?, output
      lines = File.readlines(log, chomp: true)
      assert_includes lines, "fmt --check #{File.join(spec_dir, 'demo.spock')}"
      assert_includes lines, "check #{File.join(spec_dir, 'demo.spock')}"
      test_line = lines.find { |line| line.start_with?("test ") && !line.include?("--list") }
      refute_nil test_line, lines.inspect
      assert_includes test_line, "--entry-bin demo_driver="
      assert_includes test_line, "--seeds 12 --steps 20"
    end
  end

  private
    def install_fake_spock(dir, list_json:, log: nil)
      path = File.join(dir, "spock")
      log_cmd = log ? "printf '%s\\n' \"$*\" >> '#{log}'" : ":"
      File.write(path, <<~SH)
        #!/bin/sh
        #{log_cmd}
        if [ "$1" = "test" ] && [ "$2" = "--list" ]; then
          printf '%s\\n' '#{list_json}'
          exit 0
        fi
        exit 0
      SH
      File.chmod(0o755, path)
      path
    end
end
