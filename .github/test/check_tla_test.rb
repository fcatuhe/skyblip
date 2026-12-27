require "minitest/autorun"
require "open3"
require "rbconfig"
require "tmpdir"

class CheckTlaTest < Minitest::Test
  parallelize_me!
  ROOT = File.expand_path("../..", __dir__)

  def test_each_parallel_tlc_run_gets_its_own_java_tmpdir_apart_from_metadir
    Dir.mktmpdir do |sandbox|
      bin = File.join(sandbox, "bin")
      records = File.join(sandbox, "records")
      scratch = File.join(sandbox, "scratch")
      [ bin, records, scratch ].each { Dir.mkdir(it) }

      install_fake_java(bin)
      server_tla = File.join(ROOT, "server/test/tla")
      env = { "PATH" => "#{bin}:#{ENV.fetch('PATH')}", "TMPDIR" => scratch, "RECORDS_DIR" => records }
      output, = Open3.capture2e(env, RbConfig.ruby, File.join(ROOT, "scripts/check_tla.rb"),
                                File.join(sandbox, "tla2tools.jar"), server_tla)

      expected_configs = Dir.glob("**/*.cfg", base: server_tla).sort
      recorded = expected_configs.to_h do |config|
        path = File.join(records, config)
        assert File.exist?(path), "expected TLC invocation for #{config}:\n#{output}"
        [ config, File.readlines(path, chomp: true) ]
      end

      assert_equal 215, recorded.size
      tmpdirs = recorded.values.map(&:first)
      recorded.each do |config, (tmpdir, metadir, tmp_exists, meta_exists, tla_library, spec, pwd)|
        refute_empty tmpdir, "expected -Djava.io.tmpdir for #{config}"
        assert_equal "true", tmp_exists, "expected java.io.tmpdir to exist during #{config}"
        assert_equal "true", meta_exists, "expected -metadir to exist during #{config}"
        refute_equal tmpdir, metadir, "expected java.io.tmpdir and -metadir to differ for #{config}"
        refute File.exist?(tmpdir), "expected java.io.tmpdir to be cleaned up after #{config}"
        refute File.exist?(metadir), "expected -metadir to be cleaned up after #{config}"
        assert_equal server_tla, tla_library, "expected -DTLA-Library for #{config}"
        assert_equal server_tla, pwd, "expected TLC chdir for #{config}"
        assert File.exist?(File.join(tla_library, spec)), "expected #{spec} in #{tla_library} for #{config}"
      end
      assert_equal recorded.size, tmpdirs.uniq.size, "expected each parallel TLC run to have its own java.io.tmpdir"
      assert_empty Dir.children(scratch)
    end
  end

  def test_native_checker_resolves_unified_configs_against_parent_spec_dir
    Dir.mktmpdir do |sandbox|
      records = File.join(sandbox, "records")
      Dir.mkdir(records)
      checker = install_fake_native(sandbox)
      server_tla = File.join(ROOT, "server/test/tla")
      unified_dir = File.join(server_tla, "unified")

      env = { "RECORDS_DIR" => records }
      output, = Open3.capture2e(env, RbConfig.ruby, File.join(ROOT, "scripts/check_tla.rb"), checker, unified_dir)

      expected_configs = Dir.children(unified_dir).grep(/\.cfg\z/).sort
      assert_equal 102, expected_configs.size
      expected_configs.each do |config|
        path = File.join(records, config)
        assert File.exist?(path), "expected native invocation for #{config}:\n#{output}"
        tla_library, config_arg, spec_arg = File.readlines(path, chomp: true)
        assert_equal server_tla, tla_library
        assert_equal File.join(unified_dir, config), config_arg
        assert_equal server_tla, File.dirname(spec_arg)
        assert File.exist?(spec_arg), "expected #{spec_arg} to exist for #{config}"
      end
    end
  end

  def test_firmware_discovery_skips_conform_configs
    Dir.mktmpdir do |sandbox|
      records = File.join(sandbox, "records")
      Dir.mkdir(records)
      checker = install_fake_native(sandbox)
      firmware_tla = File.join(ROOT, "firmware/test/tla")

      env = { "RECORDS_DIR" => records }
      output, = Open3.capture2e(env, RbConfig.ruby, File.join(ROOT, "scripts/check_tla.rb"), checker, firmware_tla)

      expected_configs = Dir.children(firmware_tla).grep(/\.cfg\z/).sort
      assert_equal expected_configs, Dir.children(records).sort, "expected top-level firmware configs only:\n#{output}"
      refute_includes Dir.children(records), "AboardConform.cfg"
    end
  end

  def test_unregistered_config_fails_exact_coverage_check
    Dir.mktmpdir do |sandbox|
      checker = install_fake_native(sandbox)
      configs_dir = File.join(sandbox, "tla")
      nested_dir = File.join(configs_dir, "unified")
      Dir.mkdir(configs_dir)
      Dir.mkdir(nested_dir)
      File.write(File.join(nested_dir, "Extra.cfg"), "SPECIFICATION Spec\n")

      output, status = Open3.capture2e(RbConfig.ruby, File.join(ROOT, "scripts/check_tla.rb"), checker, configs_dir)

      refute status.success?
      assert_includes output, "FAIL: no expected outcome for"
      assert_includes output, "unified/Extra.cfg"
    end
  end

  private
    def install_fake_java(bin)
      java = File.join(bin, "java")
      File.write(java, <<~'SH')
        #!/bin/sh
        tmpdir=""
        tla_library=""
        metadir=""
        config=""
        spec=""
        while [ "$#" -gt 0 ]; do
          case "$1" in
            -Djava.io.tmpdir=*) tmpdir="${1#-Djava.io.tmpdir=}" ;;
            -DTLA-Library=*) tla_library="${1#-DTLA-Library=}" ;;
            -metadir) shift; metadir="$1" ;;
            -config) shift; config="$1" ;;
            *) spec="$1" ;;
          esac
          shift
        done
        tmp_exists=false
        meta_exists=false
        [ -n "$tmpdir" ] && [ -d "$tmpdir" ] && tmp_exists=true
        [ -n "$metadir" ] && [ -d "$metadir" ] && meta_exists=true
        record="$RECORDS_DIR/$config"
        mkdir -p "$(dirname "$record")"
        printf '%s\n%s\n%s\n%s\n%s\n%s\n%s\n' "$tmpdir" "$metadir" "$tmp_exists" "$meta_exists" "$tla_library" "$spec" "$(pwd)" > "$record"
        printf 'Model checking completed. No error has been found.\n'
      SH
      File.chmod(0o755, java)
    end

    def install_fake_native(dir)
      checker = File.join(dir, "everystate")
      File.write(checker, <<~'SH')
        #!/bin/sh
        tla_library=""
        config=""
        spec=""
        while [ "$#" -gt 0 ]; do
          case "$1" in
            -DTLA-Library=*) tla_library="${1#-DTLA-Library=}" ;;
            -config) shift; config="$1" ;;
            -workers) shift ;;
            *) spec="$1" ;;
          esac
          shift
        done
        printf '%s\n%s\n%s\n' "$tla_library" "$config" "$spec" > "$RECORDS_DIR/$(basename "$config")"
        printf 'Model checking completed. No error has been found.\n'
      SH
      File.chmod(0o755, checker)
      checker
    end
end
