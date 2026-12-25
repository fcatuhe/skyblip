require "digest"
require "fileutils"
require "json"
require "open3"
require "rbconfig"
require "tmpdir"
require_relative "../../../lib/release_files"

module ReleaseTestHelper
  ROOT = File.expand_path("../../..", __dir__)

  Run = Struct.new(:success, :output, :calls) do
    def creates = calls.select { |call| call.first(2) == %w[release create] }
    def deletes = calls.select { |call| call.first(2) == %w[release delete] }
    def notes = calls.select { |call| call.first(2) == [ "api", "repos/fcatuhe/skyblip/releases/generate-notes" ] }
    alias_method :generated, :notes
  end

  FAKE_GH = <<~'RUBY'.freeze
    #!#{RbConfig.ruby} --disable-gems
    require "json"
    require "fileutils"
    state = ENV.fetch("FAKE_GH_STATE")
    tags = File.join(state, "tags")
    arguments = ARGV.map { |arg| File.file?(arg) ? File.basename(arg) : arg.dup.force_encoding(Encoding::UTF_8) }
    File.open(File.join(state, "calls"), "a") { |log| log.puts JSON.generate(arguments) }
    case ARGV.first(2)
    in [ "release", "view" ] then exit(File.readlines(tags, chomp: true).include?(ARGV[2]) ? 0 : 1)
    in [ "release", "list" ] then puts File.read(tags)
    in [ "pr", "list" ] then puts File.read(File.join(state, "branches"))
    in [ "api", "--paginate" ] then puts JSON.parse(ENV.fetch("FAKE_GH_FILES")).fetch(ARGV[2][%r{/pulls/(\d+)/files\z}, 1])
    in [ "api", _ ] then puts ENV.fetch("FAKE_GH_GENERATED"), ""
    in [ "release", "create" ]
      uploads = File.join(state, "uploads", ARGV[2])
      FileUtils.mkdir_p(uploads)
      FileUtils.cp(ARGV.select { |arg| File.file?(arg) }, uploads)
      File.open(tags, "a") { |list| list.puts ARGV[2] }
    in [ "release", "delete" ] then nil
    end
  RUBY

  private
    def seed_release_tree(images:, simulator:, source:, products:, licenses: %w[LICENSE NOTICE.md LICENSES/Apache-2.0.txt])
      products.each { |slug| write_product_image(images, slug, hub_image: slug == "skyblip-go") }
      ReleaseFiles::SIMULATOR_FILES.each { |file| File.write(File.join(simulator, file), file) }
      FileUtils.mkdir_p(File.join(source, "LICENSES"))
      licenses.each { |file| File.write(File.join(source, file), file) }
      %w[protocols/adsl/version.h protocols/adsb/version.h protocols/alptas/version.h
         products/common/prj.conf products/skyblip_go/PROTOCOLS products/skyblip_go/prj.conf
         products/skyblip_bravo/PROTOCOLS products/skyblip_bravo/prj.conf
         products/skypost/PROTOCOLS products/skypost/prj.conf].each do |file|
        FileUtils.mkdir_p(File.join(source, "firmware", File.dirname(file)))
        FileUtils.cp(File.join(ROOT, "firmware", file), File.join(source, "firmware", file))
      end
    end

    def write_product_image(images, slug, hub_image:)
      installer = slug == "skypost" ? ".factory.bin" : ".uf2"
      File.write(File.join(images, "#{slug}#{installer}"), "#{slug} #{installer}\n")
      File.write(File.join(images, "#{slug}.signed.bin"), "#{slug} base image\n")
      File.write(File.join(images, "#{slug}.full.signed.bin"), "#{slug} full image\n") if hub_image
      File.write(File.join(images, "#{slug}.signed.confirmed.bin"), "#{slug} confirmed image\n")
      File.write(File.join(images, "#{slug}.version"), "#{slug} 0.1.0+1010 abc1234 development\n")
    end

    def install_fake_gh(state, tags:, branches: [])
      File.write(File.join(state, "tags"), tags.map { |tag| "#{tag}\n" }.join)
      File.write(File.join(state, "branches"), branches.map { |branch| "#{branch}\n" }.join)
      File.write(File.join(state, "calls"), "")
      File.write(File.join(state, "gh"), FAKE_GH.sub('#{RbConfig.ruby}', RbConfig.ruby))
      File.chmod(0o755, File.join(state, "gh"))
    end

    def run_release_script(state, script, *args, env:)
      output, status = Open3.capture2e(env, RbConfig.ruby, "--disable-gems", File.join(ROOT, script), *args, unsetenv_others: true)
      Run.new(status.success?, output, File.readlines(File.join(state, "calls")).map { |line| JSON.parse(line) })
    end

    def assert_checksums(release)
      listed = File.read(File.join(release, "SHA256SUMS")).lines.to_h { |line| line.chomp.split("  ", 2).reverse }

      assert_equal Dir.children(release).sort - %w[SHA256SUMS], listed.keys
      listed.each { |file, digest| assert_equal Digest::SHA256.file(File.join(release, file)).hexdigest, digest, file }
    end
end
