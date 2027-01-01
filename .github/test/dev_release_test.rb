require "minitest/autorun"
require_relative "../../lib/dev_release"
require_relative "support/release_test_helper"

class DevReleaseTest < Minitest::Test
  include ReleaseTestHelper
  parallelize_me!
  NOTES_START = "skyBlip 0.1.0+1010 from main, built from deadbeef and signed with the development key.".freeze
  GO_NOTES = <<~NOTES.chomp
    ## skyBlip Go

    Radio protocols: ADS-L 0.8.1, ALP-TAS 0.8.3.

    - `.signed.bin` installs over Bluetooth or USB on a unit whose bootloader trusts that key ([firmware/keys](https://github.com/fcatuhe/skyblip/tree/main/firmware/keys)), older builds included.
    - `.full.signed.bin` is the same image with the sensor hub's firmware, for a unit the update page asks it for.
    - `.uf2` installs on any unit by drag-and-drop, and moves it to the development key.
  NOTES
  BRAVO_NOTES = <<~NOTES.chomp
    ## skyBlip Bravo

    Radio protocols: ADS-B 0.8.6.

    - `.signed.bin` installs over Bluetooth or USB on a unit whose bootloader trusts that key ([firmware/keys](https://github.com/fcatuhe/skyblip/tree/main/firmware/keys)), older builds included.
    - `.uf2` installs on any unit by drag-and-drop, and moves it to the development key.
  NOTES
  GENERATED = <<~NOTES.chomp
    ## What's Changed
    * feat(alarm): warble the advisory by @fcatuhe in https://github.com/fcatuhe/skyblip/pull/1
    * content: scope the pledge by @fcatuhe in https://github.com/fcatuhe/skyblip/pull/2
    * infra: build the image with mkuf2 by @dependabot[bot] in https://github.com/fcatuhe/skyblip/pull/3

    ## New Contributors
    * @someone made their first contribution in https://github.com/fcatuhe/skyblip/pull/2

    **Full Changelog**: https://github.com/fcatuhe/skyblip/compare/dev-1005...dev-1010
  NOTES
  PULL_REQUEST_FILES = { "1" => %w[server/app/models/unit.rb firmware/core/alarm.cpp], "2" => %w[server/content/pages/pledge.html.erb],
                         "3" => %w[scripts/mkuf2.py] }.freeze
  CHANGES = <<~NOTES.chomp
    ## What's Changed
    * feat(alarm): warble the advisory by @fcatuhe in https://github.com/fcatuhe/skyblip/pull/1
    * infra: build the image with mkuf2 by @dependabot[bot] in https://github.com/fcatuhe/skyblip/pull/3

    **Full Changelog**: https://github.com/fcatuhe/skyblip/compare/dev-1005...dev-1010
  NOTES
  SHARED_FILES = %w[NOTICE.md SHA256SUMS skyblip-simulator-embed.js skyblip-simulator-scenarios.json skyblip-simulator.js skyblip-simulator.wasm].freeze
  GO_FILES = %w[skyblip-go-%s.full.signed.bin skyblip-go-%s.signed.bin skyblip-go-%s.uf2].freeze
  BRAVO_FILES = %w[skyblip-bravo-%s.signed.bin skyblip-bravo-%s.uf2].freeze

  def test_main_publishes_every_product_in_one_release_and_prunes_the_fourth_newest
    Dir.mktmpdir do |root|
      run = publish(root, ref: "main", products: %w[skyblip-go skyblip-bravo], tags: %w[dev-998 dev-1002 dev-1005 v0.1.0])

      assert run.success, run.output
      files = (SHARED_FILES + (GO_FILES + BRAVO_FILES).map { |file| file % "dev-1010" }).sort
      assert_equal [ [ "release", "create", "dev-1010", *files, "--target", "deadbeef", "--prerelease", "--latest=false",
                       "--title", "skyBlip dev 0.1.0+1010", "--notes", "#{NOTES_START}\n\n#{CHANGES}\n\n#{BRAVO_NOTES}\n\n#{GO_NOTES}" ] ],
                   run.creates
      assert_equal [ "api", "repos/fcatuhe/skyblip/releases/generate-notes", "-f", "tag_name=dev-1010", "-f", "target_commitish=deadbeef",
                     "-f", "previous_tag_name=dev-1005", "--jq", ".body" ], run.notes.first
      assert_equal [ %w[release delete dev-998 --cleanup-tag --yes] ], run.deletes
      assert_checksums File.join(root, "gh/uploads/dev-1010")
    end
  end

  def test_a_main_build_with_no_firmware_pull_request_lists_none
    Dir.mktmpdir do |root|
      run = publish(root, ref: "main", products: %w[skyblip-go], tags: %w[dev-1005], generated: <<~NOTES)
        ## What's Changed
        * content: scope the pledge by @fcatuhe in https://github.com/fcatuhe/skyblip/pull/2

        **Full Changelog**: https://github.com/fcatuhe/skyblip/compare/dev-1005...dev-1010
      NOTES

      assert run.success, run.output
      create = run.creates.first
      assert_equal "#{NOTES_START}\n\n**Full Changelog**: https://github.com/fcatuhe/skyblip/compare/dev-1005...dev-1010\n\n#{GO_NOTES}",
                   create[create.index("--notes") + 1]
    end
  end

  def test_a_skypost_is_noted_by_its_name_with_its_factory_image
    Dir.mktmpdir do |root|
      run = publish(root, ref: "main", products: %w[skypost], tags: [])

      assert run.success, run.output
      create = run.creates.first
      uploaded = create[3...create.index("--target")]
      assert_includes uploaded, "skypost-deck-dev-1010.factory.bin"
      assert_includes uploaded, "skypost-deck-dev-1010.signed.bin"
      notes = create[create.index("--notes") + 1]
      assert_includes notes, "## skyPost\n\nRadio protocols: ADS-L 0.8.1."
      assert_includes notes, "- `.signed.bin` installs over Bluetooth or USB"
      assert_includes notes, "- `.factory.bin` holds the bootloader and the image for a first install over USB"
      refute_includes notes, ".uf2"
    end
  end

  def test_a_run_of_one_product_publishes_that_product_alone
    Dir.mktmpdir do |root|
      run = publish(root, ref: "main", products: %w[skyblip-go], tags: [])

      assert run.success, run.output
      create = run.creates.first
      assert_equal (SHARED_FILES + GO_FILES.map { |file| file % "dev-1010" }).sort, create[3...create.index("--target")]
      assert_equal "#{NOTES_START}\n\n#{GO_NOTES}", create[create.index("--notes") + 1]
    end
  end

  def test_a_branch_keeps_its_newest_build_while_its_pull_request_is_open
    Dir.mktmpdir do |root|
      run = publish(root, ref: "feat/x", products: %w[skyblip-go], tags: %w[dev-1005 dev-1001-feat-x dev-1003-feat-x dev-1000-closed],
                          branches: %w[feat/x other])

      assert run.success, run.output
      create = run.creates.first
      assert_equal [ "dev-1010-feat-x", "skyBlip dev 0.1.0+1010 (feat/x)" ], [ create[2], create[create.index("--title") + 1] ]
      assert_empty run.notes
      assert_equal %w[dev-1000-closed dev-1001-feat-x dev-1003-feat-x], run.deletes.map { |call| call[2] }.sort
    end
  end

  def test_a_rerun_publishes_nothing_and_keeps_the_build_it_published
    Dir.mktmpdir do |root|
      run = publish(root, ref: "feat-x", products: %w[skyblip-go], tags: %w[dev-1009-feat-x dev-1010-feat-x dev-1011-feat-x], branches: %w[feat-x])

      assert run.success, run.output
      assert_empty run.creates
      assert_equal [ %w[release delete dev-1009-feat-x --cleanup-tag --yes] ], run.deletes
    end
  end

  def test_a_branch_label_keeps_letters_digits_and_dots_byte_for_byte
    assert_equal "fix-caf---v1.2", DevRelease.branch_label("fix/café v1.2")
  end

  def test_the_pre_releases_of_one_product_are_left_alone
    Dir.mktmpdir do |root|
      run = publish(root, ref: "main", products: %w[skyblip-go skyblip-bravo], tags: %w[dev-1002 dev-1005 bravo-dev-998 bravo-dev-1001 bravo-dev-1005])

      assert run.success, run.output
      assert_includes run.notes.first, "previous_tag_name=dev-1005"
      assert_empty run.deletes
    end
  end

  def test_a_product_without_usb_link_notes_bluetooth_only
    Dir.mktmpdir do |root|
      run = publish(root, ref: "main", products: %w[skyblip-go], tags: []) do |_images, source|
        File.write(File.join(source, "firmware/products/skyblip_go/prj.conf"), "CONFIG_USB_DEVICE_STACK_NEXT=n\n")
      end

      assert run.success, run.output
      create = run.creates.first
      assert_includes create[create.index("--notes") + 1], "installs over Bluetooth only"
    end
  end

  def test_a_product_with_no_protocols_file_publishes_nothing
    Dir.mktmpdir do |root|
      run = publish(root, ref: "main", products: %w[skyblip-go skyblip-tango], tags: [])

      refute run.success
      assert_empty run.creates
      assert_includes run.output, "No PROTOCOLS file for skyblip_tango"
    end
  end

  def test_a_protocol_with_no_name_publishes_nothing
    Dir.mktmpdir do |root|
      run = publish(root, ref: "main", products: %w[skyblip-go], tags: []) do |_images, source|
        File.write(File.join(source, "firmware/products/skyblip_go/PROTOCOLS"), "adsl\nflarm\n")
      end

      refute run.success
      assert_empty run.creates
      assert_includes run.output, "Unknown radio protocol flarm in"
    end
  end

  def test_a_protocol_version_that_is_not_a_triple_fails_the_run
    Dir.mktmpdir do |root|
      run = publish(root, ref: "main", products: %w[skyblip-go], tags: []) do |_images, source|
        File.write(File.join(source, "firmware/protocols/adsl/version.h"), "inline constexpr char kVersion[] = \"1.0\";\n")
      end

      refute run.success
      assert_empty run.creates
      assert_includes run.output, "Invalid ADS-L version in protocols/adsl/version.h"
    end
  end

  def test_a_protocol_header_without_one_version_fails_the_run
    Dir.mktmpdir do |root|
      run = publish(root, ref: "main", products: %w[skyblip-go], tags: []) do |_images, source|
        File.write(File.join(source, "firmware/protocols/alptas/version.h"), "inline constexpr char kSpecification[] = \"ALP-TAS\";\n")
      end

      refute run.success
      assert_empty run.creates
      assert_includes run.output, "No single kVersion in protocols/alptas/version.h"
    end
  end

  private
    def publish(root, ref:, products:, tags:, branches: [], generated: GENERATED)
      images, simulator, source, state = %w[image simulator source gh].map { |name| File.join(root, name).tap { |dir| FileUtils.mkdir_p(dir) } }
      seed_release_tree(images:, simulator:, source:, products:,
                        licenses: %w[LICENSE NOTICE.md LICENSES/Apache-2.0.txt LICENSES/TinyCrypt.txt])
      yield images, source if block_given?
      install_fake_gh(state, tags:, branches:)

      env = { "PATH" => "#{state}:#{ENV.fetch("PATH")}", "HOME" => ENV.fetch("HOME"), "FAKE_GH_STATE" => state, "GITHUB_REF_NAME" => ref, "GITHUB_SHA" => "deadbeef", "GH_REPO" => "fcatuhe/skyblip",
              "FAKE_GH_GENERATED" => generated, "FAKE_GH_FILES" => JSON.generate(PULL_REQUEST_FILES) }
      run_release_script(state, "scripts/dev_release.rb", images, simulator, source, env:)
    end
end
