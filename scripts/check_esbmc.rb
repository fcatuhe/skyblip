#!/usr/bin/env ruby
require "open3"

USAGE = "usage: scripts/check_esbmc.rb ESBMC"
ROOT = File.expand_path("..", __dir__)
ESBMC_DIR = File.join(ROOT, "firmware/test/esbmc")
HARNESSES = [
  "exponential_check.cpp",
  "lease_age_check.cpp"
]

esbmc = File.expand_path(ARGV.fetch(0) { abort USAGE })

def run_check(esbmc, source, canary:)
  cmd = [
    esbmc, source,
    "-I", File.join(ROOT, "firmware"),
    "--std=c++20",
    "--unwind", "8",
    "--overflow-check",
    "--timeout", "60"
  ]
  cmd << "-DCANARY_BUG" if canary
  output, status = Open3.capture2e(*cmd, chdir: ROOT)
  if canary
    unless !status.success? && output.include?("VERIFICATION FAILED")
      abort "FAIL: canary #{File.basename(source)} did not fail as expected\n#{output}"
    end
  elsif !status.success? || !output.include?("VERIFICATION SUCCESSFUL")
    abort "FAIL: #{File.basename(source)} did not verify\n#{output}"
  end
end

HARNESSES.each do |file|
  source = File.join(ESBMC_DIR, file)
  run_check(esbmc, source, canary: false)
  warn "esbmc #{file}: verified"
  run_check(esbmc, source, canary: true)
  warn "esbmc #{file} (canary): failed as expected"
end

warn "OK: every ESBMC harness verified and every canary twin failed."
