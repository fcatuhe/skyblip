require "digest"
require "fileutils"
require "minitest/autorun"
require "open3"
require "tmpdir"
require "yaml"

class ZephyrSdkPinTest < Minitest::Test
  ROOT = File.expand_path("../..", __dir__)
  PINS_FILE = File.join(ROOT, "firmware/zephyr-sdk.sha256")
  ARCHES = %w[aarch64 x86_64].freeze

  def test_zephyr_sdk_archives_are_pinned_for_both_linux_architectures
    assert File.exist?(PINS_FILE), "missing #{PINS_FILE}"
    lines = File.readlines(PINS_FILE, chomp: true).reject(&:empty?)
    refute_empty lines

    entries = lines.map do |line|
      assert_match(/\A\h{64}  \S+\z/, line)
      line.split("  ", 2)
    end
    names = entries.map(&:last)
    assert_equal names.uniq, names

    versions = names.filter_map { |name| name[/\Azephyr-sdk-(\d+\.\d+\.\d+)_linux-(?:aarch64|x86_64)_minimal\.tar\.xz\z/, 1] }.uniq
    assert_equal 1, versions.size, "expected one pinned SDK version across architectures, got #{versions.inspect}"
    version = versions.first

    expected = ARCHES.flat_map do |arch|
      [
        "zephyr-sdk-#{version}_linux-#{arch}_minimal.tar.xz",
        "toolchain_gnu_linux-#{arch}_arm-zephyr-eabi.tar.xz",
        "toolchain_gnu_linux-#{arch}_xtensa-espressif_esp32s3_zephyr-elf.tar.xz"
      ]
    end
    assert_equal expected.sort, names.sort
  end

  def test_zephyr_install_scripts_verify_against_the_committed_pins_not_a_remote_checksum_file
    setup_source = File.read(File.join(ROOT, "scripts/setup_zephyr_ci.sh"))
    refute_includes setup_source, "sha256.sum", "scripts/setup_zephyr_ci.sh still downloads sha256.sum from the network"
    assert_includes setup_source, "firmware/zephyr-sdk.sha256", "scripts/setup_zephyr_ci.sh must read firmware/zephyr-sdk.sha256"
    assert_includes setup_source, "sha256sum -c", "scripts/setup_zephyr_ci.sh must verify downloads with sha256sum -c"

    local_source = File.read(File.join(ROOT, "scripts/build_local.sh"))
    assert_includes local_source, "scripts/setup_zephyr_ci.sh", "scripts/build_local.sh must delegate SDK setup to scripts/setup_zephyr_ci.sh"
    refute_includes local_source, "curl", "scripts/build_local.sh must not download SDK archives itself"
    refute_includes local_source, "sha256.sum", "scripts/build_local.sh still references sha256.sum"
  end

  def test_firmware_workflow_keys_the_zephyr_sdk_cache_on_the_committed_pins
    workflow = YAML.load_file(File.join(ROOT, ".github/workflows/firmware.yml"))
    sdk_caches = workflow.fetch("jobs").values.flat_map { |job| job.fetch("steps", []) }
      .select { |step| step["name"] == "cache the Zephyr SDK" }

    refute_empty sdk_caches
    sdk_caches.each do |step|
      assert_includes step.dig("with", "key"), "firmware/zephyr-sdk.sha256"
    end
  end

  def test_setup_zephyr_ci_accepts_pinned_archives_and_refuses_tampered_or_unpinned_ones
    version = "9.8.7"

    in_stubbed_tree(version:) do |env, root, _server_dir, curl_log|
      output, status = Open3.capture2e(env, File.join(ROOT, "scripts/setup_zephyr_ci.sh"), "build", chdir: root)
      assert status.success?, output
      assert File.executable?(File.join(env["HOME"], ".cache/zephyr-sdk/zephyr-sdk-#{version}/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-gcc"))
      refute_includes File.read(curl_log), "sha256.sum"
    end

    in_stubbed_tree(version:, tamper: true) do |env, root, _server_dir, _curl_log|
      output, status = Open3.capture2e(env, File.join(ROOT, "scripts/setup_zephyr_ci.sh"), "build", chdir: root)
      refute status.success?, "tampered SDK archive should have been rejected"
      refute File.exist?(File.join(env["HOME"], ".cache/zephyr-sdk/zephyr-sdk-#{version}/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-gcc"))
      assert_match(/FAILED|did NOT match/, output)
    end

    in_stubbed_tree(version:, sdk_version_override: "9.9.9") do |env, root, _server_dir, curl_log|
      output, status = Open3.capture2e(env, File.join(ROOT, "scripts/setup_zephyr_ci.sh"), "build", chdir: root)
      refute status.success?, "unpinned SDK version should have been rejected"
      assert_includes output, "does not pin"
      refute File.exist?(curl_log), "curl must not run when the SDK version is not pinned"
    end
  end

  def test_setup_zephyr_ci_only_fetches_espressif_blobs_and_toolchain_for_esp32_products_and_retries_blobs
    version = "9.8.7"
    xtensa = "toolchain_gnu_linux-#{`uname -m`.strip}_xtensa-espressif_esp32s3_zephyr-elf.tar.xz"

    in_stubbed_tree(version:, espressif: true) do |env, root, _server_dir, curl_log|
      west_log = File.join(root, "west.log")
      fail_once = File.join(root, "fail-once")
      File.write(fail_once, "")
      write_executable(File.join(root, ".zephyr-venv/bin/west"), <<~SH)
        #!/bin/sh
        printf '%s\\n' "$*" >> "#{west_log}"
        if [ "$1" = "blobs" ] && [ -f "#{fail_once}" ]; then
          rm -f "#{fail_once}"
          exit 1
        fi
        exit 0
      SH

      output, status = Open3.capture2e(env.merge("SKYBLIP_BLOB_RETRY_DELAY" => "0"),
        File.join(ROOT, "scripts/setup_zephyr_ci.sh"), "build", "skyblip_go", chdir: root)
      assert status.success?, output
      refute File.exist?(west_log), "skyblip_go must not fetch hal_espressif blobs"
      refute_includes File.read(curl_log), xtensa

      output, status = Open3.capture2e(env.merge("SKYBLIP_BLOB_RETRY_DELAY" => "0"),
        File.join(ROOT, "scripts/setup_zephyr_ci.sh"), "build", "skypost", chdir: root)
      assert status.success?, output
      assert_equal [ "blobs fetch hal_espressif", "blobs fetch hal_espressif" ], File.readlines(west_log, chomp: true)
      assert_includes File.read(curl_log), xtensa
      assert File.executable?(File.join(env["HOME"], ".cache/zephyr-sdk/zephyr-sdk-#{version}/gnu/xtensa-espressif_esp32s3_zephyr-elf/bin/xtensa-espressif_esp32s3_zephyr-elf-gcc"))
    end
  end

  def test_setup_zephyr_ci_supports_local_overrides_multiple_products_and_update_flag
    version = "9.8.7"

    in_stubbed_tree(version:, espressif: true) do |env, root, _server_dir, _curl_log|
      local_venv = File.join(root, ".venv")
      local_sdk = File.join(env["HOME"], ".local/opt")
      FileUtils.cp_r(File.join(root, ".zephyr-venv"), local_venv)
      west_log = File.join(root, "west.log")
      write_executable(File.join(local_venv, "bin/west"), <<~SH)
        #!/bin/sh
        printf '%s\\n' "$*" >> "#{west_log}"
        exit 0
      SH

      local_env = env.merge(
        "SKYBLIP_VENV" => local_venv,
        "SKYBLIP_SDK_BASE" => local_sdk,
        "SKYBLIP_BLOB_RETRY_DELAY" => "0"
      )
      output, status = Open3.capture2e(local_env, File.join(ROOT, "scripts/setup_zephyr_ci.sh"), "build", "skyblip_go", "skypost", chdir: root)
      assert status.success?, output
      assert File.executable?(File.join(local_sdk, "zephyr-sdk-#{version}/gnu/xtensa-espressif_esp32s3_zephyr-elf/bin/xtensa-espressif_esp32s3_zephyr-elf-gcc"))
      assert_equal [ "blobs fetch hal_espressif" ], File.readlines(west_log, chomp: true)

      output, status = Open3.capture2e(local_env.merge("SKYBLIP_UPDATE" => "1"),
        File.join(ROOT, "scripts/setup_zephyr_ci.sh"), "build", "skyblip_go", "skypost", chdir: root)
      assert status.success?, output
      assert_equal [
        "blobs fetch hal_espressif",
        "update --narrow --fetch-opt=--depth=1",
        "blobs fetch hal_espressif"
      ], File.readlines(west_log, chomp: true)
    end
  end

  def test_setup_zephyr_ci_retries_an_interrupted_west_update
    version = "9.8.7"

    in_stubbed_tree(version:, espressif: true) do |env, root, _server_dir, _curl_log|
      west_log = File.join(root, "west.log")
      fail_once = File.join(root, "fail-update")
      File.write(fail_once, "")
      FileUtils.rm(File.join(root, "zephyr/SDK_VERSION"))
      write_executable(File.join(root, ".zephyr-venv/bin/west"), <<~SH)
        #!/bin/sh
        printf '%s\\n' "$*" >> "#{west_log}"
        if [ "$1" = "update" ] && [ -f "#{fail_once}" ]; then
          rm -f "#{fail_once}"
          printf '%s\\n' "#{version}" > "#{root}/zephyr/SDK_VERSION"
          exit 1
        fi
        exit 0
      SH

      output, status = Open3.capture2e(env, File.join(ROOT, "scripts/setup_zephyr_ci.sh"), "build", "skyblip_go", chdir: root)
      refute status.success?, "expected interrupted west update to fail: #{output}"
      assert File.exist?(File.join(root, ".west/skyblip-manifest.pending"))

      output, status = Open3.capture2e(env, File.join(ROOT, "scripts/setup_zephyr_ci.sh"), "build", "skyblip_go", chdir: root)
      assert status.success?, output
      refute File.exist?(File.join(root, ".west/skyblip-manifest.pending"))
      assert_equal [
        "update --narrow --fetch-opt=--depth=1",
        "update --narrow --fetch-opt=--depth=1"
      ], File.readlines(west_log, chomp: true)
    end
  end

  private
    def in_stubbed_tree(version: "9.8.7", espressif: false, tamper: false, sdk_version_override: nil)
      host = "linux-#{`uname -m`.strip}"
      minimal = "zephyr-sdk-#{version}_#{host}_minimal.tar.xz"
      toolchain = "toolchain_gnu_#{host}_arm-zephyr-eabi.tar.xz"
      xtensa = espressif ? "toolchain_gnu_#{host}_xtensa-espressif_esp32s3_zephyr-elf.tar.xz" : nil
      Dir.mktmpdir do |dir|
        root = File.join(dir, "repo")
        home = File.join(dir, "home")
        stub_bin = File.join(dir, "bin")
        server_dir = File.join(dir, "server")
        curl_log = File.join(dir, "curl.log")
        FileUtils.mkdir_p([
          File.join(root, ".west"),
          File.join(root, ".zephyr-venv/bin"),
          File.join(root, "zephyr/scripts"),
          File.join(root, "bootloader/mcuboot/scripts"),
          File.join(root, "firmware"),
          home, stub_bin, server_dir
        ])

        File.write(File.join(root, "zephyr/SDK_VERSION"), "#{sdk_version_override || version}\n")
        File.write(File.join(root, "zephyr/scripts/requirements-base.txt"), "")
        File.write(File.join(root, "bootloader/mcuboot/scripts/requirements.txt"), "")
        req_files = [
          File.join(root, "zephyr/scripts/requirements-base.txt"),
          File.join(root, "bootloader/mcuboot/scripts/requirements.txt")
        ]
        if espressif
          FileUtils.mkdir_p([
            File.join(root, "modules/hal/espressif/zephyr"),
            File.join(root, "firmware/products/skyblip_go"),
            File.join(root, "firmware/products/skypost")
          ])
          File.write(File.join(root, "firmware/west.yml"), "        - hal_espressif\n")
          File.write(File.join(root, "modules/hal/espressif/zephyr/requirements.txt"), "")
          File.write(File.join(root, "modules/hal/espressif/zephyr/module.yml"), "blobs: []\n")
          File.write(File.join(root, "firmware/products/skyblip_go/CMakeLists.txt"), "skyblip_product_board(t_echo_plus)\n")
          File.write(File.join(root, "firmware/products/skypost/CMakeLists.txt"), "skyblip_product_board(t_beam_supreme/esp32s3/procpu)\n")
          req_files << File.join(root, "modules/hal/espressif/zephyr/requirements.txt")
        end
        req_hash, = Open3.capture2("sh", "-c", 'sha256sum "$@" | sha256sum | cut -d" " -f1', "sh", *req_files)
        File.write(File.join(root, ".zephyr-venv/.skyblip-req-build.sha256"), req_hash)

        write_executable(File.join(root, ".zephyr-venv/bin/west"), "#!/bin/sh\nexit 0\n")
        write_executable(File.join(root, ".zephyr-venv/bin/python3"), "#!/bin/sh\nexit 0\n")
        write_executable(File.join(stub_bin, "cmake"), "#!/bin/sh\nexit 0\n")
        write_executable(File.join(stub_bin, "ccache"), "#!/bin/sh\nexit 0\n")
        write_executable(File.join(stub_bin, "curl"), <<~SH)
          #!/bin/sh
          set -eu
          out=""
          url=""
          while [ "$#" -gt 0 ]; do
            case "$1" in
              -o) out="$2"; shift 2 ;;
              -*) shift ;;
              *) url="$1"; shift ;;
            esac
          done
          printf '%s\\n' "$url" >> "#{curl_log}"
          name="${url##*/}"
          cp "#{server_dir}/$name" "$out"
        SH

        staging = File.join(dir, "staging")
        FileUtils.mkdir_p(File.join(staging, "minimal/zephyr-sdk-#{version}/cmake"))
        File.write(File.join(staging, "minimal/zephyr-sdk-#{version}/cmake/zephyr_sdk_export.cmake"), "")
        FileUtils.mkdir_p(File.join(staging, "toolchain/arm-zephyr-eabi/bin"))
        write_executable(File.join(staging, "toolchain/arm-zephyr-eabi/bin/arm-zephyr-eabi-gcc"), "#!/bin/sh\nexit 0\n")

        minimal_path = File.join(server_dir, minimal)
        toolchain_path = File.join(server_dir, toolchain)
        system("tar", "-cJf", minimal_path, "-C", File.join(staging, "minimal"), "zephyr-sdk-#{version}", exception: true)
        system("tar", "-cJf", toolchain_path, "-C", File.join(staging, "toolchain"), "arm-zephyr-eabi", exception: true)

        pins = [
          "#{Digest::SHA256.file(minimal_path).hexdigest}  #{minimal}",
          "#{Digest::SHA256.file(toolchain_path).hexdigest}  #{toolchain}"
        ]
        if xtensa
          FileUtils.mkdir_p(File.join(staging, "xtensa/xtensa-espressif_esp32s3_zephyr-elf/bin"))
          write_executable(File.join(staging, "xtensa/xtensa-espressif_esp32s3_zephyr-elf/bin/xtensa-espressif_esp32s3_zephyr-elf-gcc"), "#!/bin/sh\nexit 0\n")
          xtensa_path = File.join(server_dir, xtensa)
          system("tar", "-cJf", xtensa_path, "-C", File.join(staging, "xtensa"), "xtensa-espressif_esp32s3_zephyr-elf", exception: true)
          pins << "#{Digest::SHA256.file(xtensa_path).hexdigest}  #{xtensa}"
        end
        File.write(File.join(root, "firmware/zephyr-sdk.sha256"), pins.join("\n") + "\n")

        if tamper
          File.open(toolchain_path, "ab") { |f| f.write("X") }
        end

        env = {
          "HOME" => home,
          "PATH" => "#{stub_bin}:#{ENV.fetch("PATH")}",
          "GITHUB_PATH" => "",
          "GITHUB_ENV" => "",
          "CCACHE_DIR" => ""
        }
        yield env, root, server_dir, curl_log
      end
    end

    def write_executable(path, content)
      File.write(path, content)
      File.chmod(0o755, path)
    end
end
