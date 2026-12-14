#!/usr/bin/env ruby
require "json"
require "open3"
require "tmpdir"

USAGE = "usage: scripts/check_tla_conform.rb EVERYSTATE"
ROOT = File.expand_path("..", __dir__)
TLA_DIR = File.join(ROOT, "firmware/test/tla")
CONFORM_DIR = File.join(TLA_DIR, "conform")

everystate = File.expand_path(ARGV.fetch(0) { abort USAGE })

def run_or_abort(*cmd, chdir: ROOT)
  output, status = Open3.capture2e(*cmd, chdir:)
  abort "FAIL: #{cmd.join(' ')}\n#{output}" unless status.success?
  output
end

def check_trace(everystate, trace_path, expect_exit:)
  output, status = Open3.capture2e(
    everystate, "conform",
    "-config", File.join(CONFORM_DIR, "AboardConform.cfg"),
    "-trace", trace_path,
    "Aboard.tla",
    chdir: TLA_DIR
  )
  unless status.exitstatus == expect_exit
    abort "FAIL: #{File.basename(trace_path)} exited #{status.exitstatus}, expected #{expect_exit}\n#{output}"
  end
  output
end

Dir.mktmpdir do |scratch|
  driver = File.join(scratch, "aboard_trace")
  run_or_abort(
    "c++", "-std=c++20", "-O2",
    "-I", File.join(ROOT, "firmware"),
    File.join(CONFORM_DIR, "aboard_trace.cpp"),
    "-o", driver
  )

  runs = [
    [ "scripted", [ "scripted" ] ],
    [ "random-1", [ "random", "1", "250" ] ],
    [ "random-2", [ "random", "42", "250" ] ],
    [ "random-3", [ "random", "1337", "250" ] ]
  ]

  runs.each do |name, args|
    trace_path = File.join(scratch, "#{name}.jsonl")
    trace = run_or_abort(driver, *args)
    File.write(trace_path, trace)
    check_trace(everystate, trace_path, expect_exit: 0)
    warn "conform #{name} (#{trace.lines.size} steps): ok"
  end

  broken_path = File.join(scratch, "broken.jsonl")
  lines = File.readlines(File.join(scratch, "scripted.jsonl"))
  mutated = JSON.parse(lines[3])
  mutated["state"]["held"] = true
  lines[3] = "#{JSON.generate(mutated)}\n"
  File.write(broken_path, lines.join)
  check_trace(everystate, broken_path, expect_exit: 20)
  warn "conform broken (negative control): rejected as expected (exit 20)"
end

warn "OK: C++ traffic::Aboard traces conform to Aboard.tla, and a mutated trace is rejected."
