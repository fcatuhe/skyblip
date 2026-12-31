require "fileutils"
require "minitest/autorun"
require "open3"
require "tmpdir"
require "yaml"

class SigningIsolationTest < Minitest::Test
  ROOT = File.expand_path("../..", __dir__)

  def test_release_image_sets_up_zephyr_before_provisioning_the_production_signing_key_and_removes_it_after
    steps = workflow("release").fetch("jobs").fetch("image").fetch("steps")

    setup_index = steps.index { |step| step["run"].to_s.include?("scripts/build_local.sh --setup-only") }
    provision_index = steps.index { |step| step.fetch("env", {}).values.any? { |value| value.to_s.include?("MCUBOOT_PRODUCTION_SIGNING_KEY") } }
    build_index = steps.index { |step| step["run"].to_s.include?("scripts/build_local.sh --skip-setup") }
    cleanup_index = steps.index { |step| step["if"] == "always()" && step["run"].to_s.include?("rm -f") && step["run"].to_s.include?("signing.pem") }
    upload_index = steps.index { |step| step["uses"].to_s.start_with?("actions/upload-artifact@") }

    refute_nil setup_index, "release.yml image must set up Zephyr with scripts/build_local.sh --setup-only"
    refute_nil provision_index, "release.yml image must provision MCUBOOT_PRODUCTION_SIGNING_KEY"
    refute_nil build_index, "release.yml image must build with scripts/build_local.sh --skip-setup"
    refute_nil cleanup_index, "release.yml image must remove $RUNNER_TEMP/signing.pem with if: always()"
    refute_nil upload_index, "release.yml image must upload built artifacts"

    assert_operator setup_index, :<, provision_index, "Zephyr setup must run before provisioning the production signing key"
    assert_operator provision_index, :<, build_index, "signing key must be provisioned before the build step"
    assert_operator build_index, :<, cleanup_index, "signing key must be removed after the build step"
    assert_operator cleanup_index, :<, upload_index, "signing key must be removed before uploading artifacts"
    refute_includes steps[setup_index].to_s, "secrets.", "Zephyr setup step must not receive any secret"
  end

  def test_firmware_product_image_hardens_checkout_product_env_and_signing_key_cleanup
    job = workflow("firmware").fetch("jobs").fetch("product-image")
    steps = job.fetch("steps")

    checkout = steps.find { |step| step["uses"].to_s.start_with?("actions/checkout@") }
    refute_nil checkout
    assert_equal false, checkout.dig("with", "persist-credentials"), "product-image checkout must set persist-credentials: false"

    assert_equal "${{ matrix.product }}", job.dig("env", "PRODUCT"), "product-image must pass matrix.product via env.PRODUCT"
    steps.each do |step|
      refute_includes step["run"].to_s, "${{ matrix.product }}", "product-image must not interpolate matrix.product directly into run:"
    end

    setup_index = steps.index { |step| step["run"].to_s.include?("scripts/setup_zephyr_ci.sh") }
    provision_index = steps.index { |step| step.fetch("env", {}).values.any? { |value| value.to_s.include?("MCUBOOT_DEVELOPMENT_SIGNING_KEY") } }
    build_index = steps.index { |step| step["run"].to_s.include?("scripts/build_image.sh") }
    cleanup_index = steps.index { |step| step["if"] == "always()" && step["run"].to_s.include?("rm -f") && step["run"].to_s.include?("signing.pem") }
    upload_index = steps.index { |step| step["uses"].to_s.start_with?("actions/upload-artifact@") }

    refute_nil setup_index
    refute_nil provision_index
    refute_nil build_index
    refute_nil cleanup_index, "product-image must remove $RUNNER_TEMP/signing.pem with if: always()"
    refute_nil upload_index

    assert_operator setup_index, :<, provision_index
    assert_operator provision_index, :<, build_index
    assert_operator build_index, :<, cleanup_index
    assert_operator cleanup_index, :<, upload_index
  end

  def test_build_local_setup_only_and_skip_setup_isolate_signing_key_from_setup
    in_stubbed_repo do |env, repo, workspace, setup_log, build_log|
      key_path = File.join(repo, "signing.pem")

      output, status = Open3.capture2e(
        env.merge("SKYBLIP_SIGNING_KEY" => key_path),
        File.join(repo, "scripts/build_local.sh"), "--setup-only", "skyblip_go",
        chdir: repo
      )
      assert status.success?, output
      assert_equal [ "setup:skyblip_go:key=" ], File.readlines(setup_log, chomp: true)
      refute File.exist?(key_path), "--setup-only must not generate a signing key"
      refute File.exist?(build_log), "--setup-only must not run build_image.sh"

      File.write(key_path, "stub-signing-key\n")
      output, status = Open3.capture2e(
        env.merge("SKYBLIP_SIGNING_KEY" => key_path),
        File.join(repo, "scripts/build_local.sh"), "--skip-setup", "skyblip_go",
        chdir: repo
      )
      assert status.success?, output
      assert_equal [ "setup:skyblip_go:key=" ], File.readlines(setup_log, chomp: true), "--skip-setup must not run setup_zephyr_ci.sh"
      assert_equal [ "build:skyblip_go:#{key_path}" ], File.readlines(build_log, chomp: true)
      assert File.exist?(File.join(repo, "builds/skyblip-go.uf2"))

      FileUtils.rm_rf(workspace)
      output, status = Open3.capture2e(
        env.merge("SKYBLIP_SIGNING_KEY" => key_path),
        File.join(repo, "scripts/build_local.sh"), "--skip-setup", "skyblip_go",
        chdir: repo
      )
      refute status.success?, "--skip-setup must fail when workspace is not set up"
      assert_includes output, "--setup-only"
    end
  end

  def test_build_local_strips_signing_key_env_from_setup_in_default_mode
    in_stubbed_repo do |env, repo, _workspace, setup_log, build_log|
      key_path = File.join(repo, "signing.pem")
      File.write(key_path, "stub-signing-key\n")

      output, status = Open3.capture2e(
        env.merge("SKYBLIP_SIGNING_KEY" => key_path),
        File.join(repo, "scripts/build_local.sh"), "skyblip_go",
        chdir: repo
      )
      assert status.success?, output
      assert_equal [ "setup:skyblip_go:key=" ], File.readlines(setup_log, chomp: true)
      assert_equal [ "build:skyblip_go:#{key_path}" ], File.readlines(build_log, chomp: true)
    end
  end

  private
    def workflow(name) = YAML.load_file(File.join(ROOT, ".github/workflows/#{name}.yml"))

    def in_stubbed_repo
      Dir.mktmpdir do |dir|
        repo = File.join(dir, "repo")
        workspace = File.join(dir, "west")
        home = File.join(dir, "home")
        stub_bin = File.join(dir, "bin")
        setup_log = File.join(dir, "setup.log")
        build_log = File.join(dir, "build.log")

        FileUtils.mkdir_p([ File.join(repo, "scripts"), home, stub_bin ])
        FileUtils.cp(File.join(ROOT, "scripts/build_local.sh"), File.join(repo, "scripts/build_local.sh"))

        write_executable(File.join(repo, "scripts/setup_zephyr_ci.sh"), <<~SH)
          #!/usr/bin/env bash
          set -euo pipefail
          shift
          printf 'setup:%s:key=%s\\n' "$*" "${SKYBLIP_SIGNING_KEY:-}" >> "#{setup_log}"
          mkdir -p "$SKYBLIP_VENV/bin"
          printf '#!/bin/sh\\nexit 0\\n' > "$SKYBLIP_VENV/bin/west"
          printf '#!/bin/sh\\nexit 0\\n' > "$SKYBLIP_VENV/bin/python3"
          chmod 755 "$SKYBLIP_VENV/bin/west" "$SKYBLIP_VENV/bin/python3"
        SH

        write_executable(File.join(repo, "scripts/build_image.sh"), <<~SH)
          #!/usr/bin/env bash
          set -euo pipefail
          product=$1
          key=$2
          slug=${product//_/-}
          printf 'build:%s:%s\\n' "$product" "$key" >> "#{build_log}"
          out="$SKYBLIP_TREE/firmware/build/out"
          mkdir -p "$out"
          printf 'uf2' > "$out/$slug.uf2"
          printf '%s 0.9.0+1 abc1234 production\\n' "$slug" > "$out/$slug.version"
        SH

        %w[cmake ninja dtc gperf].each do |tool|
          write_executable(File.join(stub_bin, tool), "#!/bin/sh\nexit 0\n")
        end

        system("git", "init", "-q", "-b", "main", repo, exception: true)
        system("git", "-C", repo, "add", ".", exception: true)
        system("git", "-C", repo, "-c", "user.name=test", "-c", "user.email=test@example.com", "commit", "-qm", "init", exception: true)

        env = {
          "HOME" => home,
          "PATH" => "#{stub_bin}:#{ENV.fetch("PATH")}",
          "SKYBLIP_REF" => "HEAD",
          "SKYBLIP_WORKSPACE" => workspace
        }
        yield env, repo, workspace, setup_log, build_log
      end
    end

    def write_executable(path, content)
      File.write(path, content)
      File.chmod(0o755, path)
    end
end
