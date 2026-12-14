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
      env = { "PATH" => "#{bin}:#{ENV.fetch('PATH')}", "TMPDIR" => scratch, "RECORDS_DIR" => records }
      output, = Open3.capture2e(env, RbConfig.ruby, File.join(ROOT, "scripts/check_tla.rb"),
                                File.join(sandbox, "tla2tools.jar"), File.join(ROOT, "server/test/tla"))

      expected_configs = Dir.children(File.join(ROOT, "server/test/tla")).grep(/\.cfg\z/).sort
      recorded = expected_configs.to_h do |config|
        path = File.join(records, config)
        assert File.exist?(path), "expected TLC invocation for #{config}:\n#{output}"
        [ config, File.readlines(path, chomp: true) ]
      end

      assert_operator recorded.size, :>, 1
      tmpdirs = recorded.values.map(&:first)
      recorded.each do |config, (tmpdir, metadir, tmp_exists, meta_exists)|
        refute_empty tmpdir, "expected -Djava.io.tmpdir for #{config}"
        assert_equal "true", tmp_exists, "expected java.io.tmpdir to exist during #{config}"
        assert_equal "true", meta_exists, "expected -metadir to exist during #{config}"
        refute_equal tmpdir, metadir, "expected java.io.tmpdir and -metadir to differ for #{config}"
        refute File.exist?(tmpdir), "expected java.io.tmpdir to be cleaned up after #{config}"
        refute File.exist?(metadir), "expected -metadir to be cleaned up after #{config}"
      end
      assert_equal recorded.size, tmpdirs.uniq.size, "expected each parallel TLC run to have its own java.io.tmpdir"
      assert_empty Dir.children(scratch)
    end
  end

  private
    def install_fake_java(bin)
      java = File.join(bin, "java")
      File.write(java, <<~'SH')
        #!/bin/sh
        tmpdir=""
        metadir=""
        config=""
        while [ "$#" -gt 0 ]; do
          case "$1" in
            -Djava.io.tmpdir=*) tmpdir="${1#-Djava.io.tmpdir=}" ;;
            -metadir) shift; metadir="$1" ;;
            -config) shift; config="$1" ;;
          esac
          shift
        done
        tmp_exists=false
        meta_exists=false
        [ -n "$tmpdir" ] && [ -d "$tmpdir" ] && tmp_exists=true
        [ -n "$metadir" ] && [ -d "$metadir" ] && meta_exists=true
        printf '%s\n%s\n%s\n%s\n' "$tmpdir" "$metadir" "$tmp_exists" "$meta_exists" > "$RECORDS_DIR/$config"
        printf 'Model checking completed. No error has been found.\n'
      SH
      File.chmod(0o755, java)
    end
end
