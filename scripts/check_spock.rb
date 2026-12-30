#!/usr/bin/env ruby
require "fileutils"
require "json"
require "open3"
require "tmpdir"

USAGE = "usage: scripts/check_spock.rb [--seeds N] [--steps M] SPOCK_BIN FOLDER..."
ROOT = File.expand_path("..", __dir__)
FIRMWARE_DIR = File.join(ROOT, "firmware")

CXX_FLAGS = [
  "-std=c++20",
  "-O2",
  "-Wall",
  "-Wextra",
  "-Wshadow",
  "-Werror",
  "-fsanitize=address,undefined,float-cast-overflow",
  "-fno-sanitize-recover=all",
  "-fno-omit-frame-pointer"
].freeze

def run_or_abort(*cmd, chdir: ROOT)
  output, status = Open3.capture2e(*cmd, chdir:)
  abort "FAIL: #{cmd.join(' ')}\n#{output}" unless status.success?
  output
end

def discover_specs(folders)
  folders.flat_map do |folder|
    if File.directory?(folder)
      Dir.glob(File.join(folder, "**", "*.spock")).sort
    else
      []
    end
  end
end

def list_tests(spock, spec)
  output = run_or_abort(spock, "test", "--list", "--json", spec, chdir: File.dirname(spec))
  JSON.parse(output)
end

def build_cpp_driver(spec_dir, entry, build_dir)
  driver_cpp = File.join(spec_dir, "#{entry}.cpp")
  return nil unless File.exist?(driver_cpp)

  sources_file = File.join(spec_dir, "#{entry}.sources")
  extra_sources = if File.exist?(sources_file)
    File.readlines(sources_file, chomp: true).map(&:strip).reject(&:empty?).map do |rel|
      File.join(FIRMWARE_DIR, rel)
    end
  else
    []
  end

  out_bin = File.join(build_dir, entry)
  cxx = ENV.fetch("CXX", "c++")
  run_or_abort(cxx, *CXX_FLAGS, "-I", FIRMWARE_DIR, "-I", spec_dir, driver_cpp, *extra_sources, "-o", out_bin)
  out_bin
end

def verify_spec(spock, spec, build_dir, seeds:, steps:)
  rel = spec.delete_prefix("#{ROOT}/")
  run_or_abort(spock, "fmt", "--check", spec, chdir: ROOT)

  tests = list_tests(spock, spec)
  drive_tests = tests.select { |test| test["mode"] == "drive" }
  if drive_tests.empty?
    abort "FAIL: #{rel} must declare at least one `mode = drive` test against real code"
  end

  run_or_abort(spock, "check", spec, chdir: File.dirname(spec))

  entry_bins = []
  drive_tests.map { |test| test["entry"] }.uniq.each do |entry|
    built = build_cpp_driver(File.dirname(spec), entry, build_dir)
    entry_bins.push("--entry-bin", "#{entry}=#{built}") if built
  end

  test_cmd = [ spock, "test", spec, *entry_bins ]
  test_cmd.push("--seeds", seeds.to_s) if seeds
  test_cmd.push("--steps", steps.to_s) if steps
  run_or_abort(*test_cmd, chdir: File.dirname(spec))
  warn "spock #{rel}: ok (#{drive_tests.size} drive test#{drive_tests.size == 1 ? '' : 's'})"
end

seeds = nil
steps = nil
args = ARGV.dup
while args.first&.start_with?("--")
  flag = args.shift
  if flag == "--seeds"
    seeds = Integer(args.shift || abort(USAGE))
  elsif flag == "--steps"
    steps = Integer(args.shift || abort(USAGE))
  else
    abort USAGE
  end
end

spock = File.expand_path(args.fetch(0) { abort USAGE })
folders = args.drop(1).map { |folder| File.expand_path(folder) }
abort USAGE if folders.empty?

specs = discover_specs(folders)
if specs.empty?
  warn "OK: no .spock specs under #{folders.map { |f| f.delete_prefix("#{ROOT}/") }.join(', ')}."
  exit 0
end

Dir.mktmpdir("spock-drivers-") do |build_dir|
  specs.each do |spec|
    verify_spec(spock, spec, build_dir, seeds:, steps:)
  end
end

warn "OK: #{specs.size} Spock spec#{specs.size == 1 ? '' : 's'} formatted, checked, and driven against real code."
