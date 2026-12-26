#!/usr/bin/env ruby
require "json"
require "open3"
require "tmpdir"

USAGE = "usage: scripts/check_tla_conform.rb [--sweep N] EVERYSTATE"
ROOT = File.expand_path("..", __dir__)
TLA_DIR = File.join(ROOT, "firmware/test/tla")
CONFORM_DIR = File.join(TLA_DIR, "conform")

args = ARGV.dup
sweep = if args[0] == "--sweep"
  args.shift
  Integer(args.shift || abort(USAGE))
end
everystate = File.expand_path(args.fetch(0) { abort USAGE })

def run_or_abort(*cmd, chdir: ROOT)
  output, status = Open3.capture2e(*cmd, chdir:)
  abort "FAIL: #{cmd.join(' ')}\n#{output}" unless status.success?
  output
end

def check_trace(everystate, cfg, spec, trace_path, expect_exit:)
  output, status = Open3.capture2e(
    everystate, "conform",
    "-config", File.join(CONFORM_DIR, cfg),
    "-trace", trace_path,
    spec,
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
    "c++", "-std=c++20", "-O2", "-Wall", "-Wextra", "-Wshadow", "-Werror",
    "-fsanitize=address,undefined,float-cast-overflow",
    "-fno-sanitize-recover=all", "-fno-omit-frame-pointer",
    "-I", File.join(ROOT, "firmware"),
    File.join(CONFORM_DIR, "aboard_trace.cpp"),
    "-o", driver
  )

  store_driver = File.join(scratch, "store_pool_trace")
  run_or_abort(
    "c++", "-std=c++20", "-O2", "-Wall", "-Wextra", "-Wshadow", "-Werror",
    "-fsanitize=address,undefined,float-cast-overflow",
    "-fno-sanitize-recover=all", "-fno-omit-frame-pointer",
    "-I", File.join(ROOT, "firmware"),
    File.join(CONFORM_DIR, "store_pool_trace.cpp"),
    File.join(ROOT, "firmware/core/store/sector.cpp"),
    File.join(ROOT, "firmware/core/store/sector_allocator.cpp"),
    File.join(ROOT, "firmware/core/flight/log_record.cpp"),
    File.join(ROOT, "firmware/core/flight/log_session.cpp"),
    File.join(ROOT, "firmware/core/flight/state.cpp"),
    File.join(ROOT, "firmware/protocols/adsl/flight_state.cpp"),
    File.join(ROOT, "firmware/protocols/common/geometry.cpp"),
    File.join(ROOT, "firmware/core/diagnostics/record.cpp"),
    File.join(ROOT, "firmware/core/comms/log_link.cpp"),
    File.join(ROOT, "firmware/core/util/cbor.cpp"),
    File.join(ROOT, "firmware/products/common/services/record_pool.cpp"),
    File.join(ROOT, "firmware/products/common/services/record_store.cpp"),
    "-o", store_driver
  )

  if sweep
    (1..sweep).each do |seed|
      trace_path = File.join(scratch, "s#{seed}.jsonl")
      File.write(trace_path, run_or_abort(driver, "random", seed.to_s, "250"))
      check_trace(everystate, "AboardConform.cfg", "Aboard.tla", trace_path, expect_exit: 0)

      store_path = File.join(scratch, "store_s#{seed}.jsonl")
      File.write(store_path, run_or_abort(store_driver, "random", seed.to_s, "80"))
      check_trace(everystate, "StorePoolConform.cfg", "StorePool.tla", store_path, expect_exit: 0)
    end
    warn "OK: #{sweep} seeds conformed to Aboard.tla and StorePool.tla"
  else
    runs = [
      [ "scripted", [ "scripted" ] ],
      [ "random-1", [ "random", "1", "250" ] ],
      [ "random-2", [ "random", "42", "250" ] ],
      [ "random-3", [ "random", "1337", "250" ] ]
    ]

    runs.each do |name, run_args|
      trace_path = File.join(scratch, "#{name}.jsonl")
      trace = run_or_abort(driver, *run_args)
      File.write(trace_path, trace)
      check_trace(everystate, "AboardConform.cfg", "Aboard.tla", trace_path, expect_exit: 0)
      warn "conform aboard #{name} (#{trace.lines.size} steps): ok"
    end

    broken_tick_path = File.join(scratch, "broken_tick.jsonl")
    lines = File.readlines(File.join(scratch, "scripted.jsonl"))
    mutated_tick = JSON.parse(lines[3])
    mutated_tick["state"]["held"] = true
    lines[3] = "#{JSON.generate(mutated_tick)}\n"
    File.write(broken_tick_path, lines.join)
    check_trace(everystate, "AboardConform.cfg", "Aboard.tla", broken_tick_path, expect_exit: 20)
    warn "conform aboard broken_tick (negative control): rejected as expected (exit 20)"

    broken_hear_path = File.join(scratch, "broken_hear.jsonl")
    hear_lines = File.readlines(File.join(scratch, "scripted.jsonl"))
    hear_idx = hear_lines.index { |line| JSON.parse(line).dig("action") == "Hear" && JSON.parse(line).dig("state", "held") == true }
    abort "FAIL: expected a held Hear step in scripted trace" unless hear_idx
    mutated_hear = JSON.parse(hear_lines[hear_idx])
    mutated_hear["state"]["leaderKey"] = mutated_hear["state"]["leaderKey"] == 1 ? 2 : 1
    hear_lines[hear_idx] = "#{JSON.generate(mutated_hear)}\n"
    File.write(broken_hear_path, hear_lines.join)
    check_trace(everystate, "AboardConform.cfg", "Aboard.tla", broken_hear_path, expect_exit: 20)
    warn "conform aboard broken_hear (negative control): rejected as expected (exit 20)"

    store_runs = [
      [ "scripted", [ "scripted" ] ],
      [ "random-1", [ "random", "1", "80" ] ],
      [ "random-2", [ "random", "42", "80" ] ],
      [ "random-3", [ "random", "1337", "80" ] ]
    ]

    store_runs.each do |name, run_args|
      trace_path = File.join(scratch, "store_#{name}.jsonl")
      trace = run_or_abort(store_driver, *run_args)
      File.write(trace_path, trace)
      check_trace(everystate, "StorePoolConform.cfg", "StorePool.tla", trace_path, expect_exit: 0)
      warn "conform store_pool #{name} (#{trace.lines.size} steps): ok"
    end

    broken_room_path = File.join(scratch, "broken_room.jsonl")
    store_lines = File.readlines(File.join(scratch, "store_scripted.jsonl"))
    room_idx = store_lines.index { |line| JSON.parse(line).dig("action") == "RoomCheck" }
    abort "FAIL: expected a RoomCheck step in store_scripted trace" unless room_idx
    mutated_room = JSON.parse(store_lines[room_idx])
    mutated_room["state"]["ramOwner"][0] = "None"
    store_lines[room_idx] = "#{JSON.generate(mutated_room)}\n"
    File.write(broken_room_path, store_lines.join)
    check_trace(everystate, "StorePoolConform.cfg", "StorePool.tla", broken_room_path, expect_exit: 20)
    warn "conform store_pool broken_room (negative control): rejected as expected (exit 20)"
    warn "OK: C++ traces conform to Aboard.tla and StorePool.tla, and mutated traces are rejected."
  end
end
