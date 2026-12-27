#!/usr/bin/env ruby
shard_index = Integer(ARGV.fetch(0) { abort("usage: scripts/system_test_shard.rb INDEX TOTAL") })
shard_total = Integer(ARGV.fetch(1) { abort("usage: scripts/system_test_shard.rb INDEX TOTAL") })
abort("shard index out of range") unless shard_index.between?(1, shard_total)

WEIGHT_FACTORS = {
  "pair_firmware_test.rb" => 4.0,
  "presentations_test.rb" => 2.5,
  "firmware_test.rb" => 1.5,
  "screen_test_test.rb" => 1.5,
  "usb_link_test.rb" => 1.5,
  "tango_test.rb" => 1.5,
  "devices_test.rb" => 1.3
}.freeze

files = Dir.glob("test/system/**/*_test.rb").sort
weighted = files.map do |path|
  count = File.read(path).scan(/^\s*test\s+"/).size
  factor = WEIGHT_FACTORS.fetch(File.basename(path), 1.0)
  [ path, count * factor ]
end.sort_by { |path, weight| [ -weight, path ] }

buckets = Array.new(shard_total) { { weight: 0.0, files: [] } }
weighted.each do |path, weight|
  target = buckets.min_by { |b| b[:weight] }
  target[:files] << path
  target[:weight] += weight
end

DEFAULT_TIMEOUT_SECONDS = 300
DUMP_GRACE_SECONDS = 2
TERM_GRACE_SECONDS = 5

def wait_for_exit(pid, deadline)
  loop do
    _, status = Process.waitpid2(pid, Process::WNOHANG)
    return status if status
    return nil if Process.clock_gettime(Process::CLOCK_MONOTONIC) >= deadline

    sleep 0.1
  end
end

def signal_group(pid, signal)
  Process.kill(signal, -pid)
rescue Errno::ESRCH
  nil
end

chosen = buckets[shard_index - 1][:files].sort
timeout_seconds = Integer(ENV.fetch("SYSTEM_TEST_TIMEOUT_SECONDS", DEFAULT_TIMEOUT_SECONDS))
$stdout.sync = true
$stderr.sync = true
puts "Running system test shard #{shard_index}/#{shard_total}: #{chosen.size} files (timeout #{timeout_seconds}s)"

pid = Process.spawn("bin/rails", "test", *chosen, pgroup: true)
%w[INT TERM].each do |sig|
  Signal.trap(sig) do
    signal_group(pid, sig)
    exit 130
  end
end
now = Process.clock_gettime(Process::CLOCK_MONOTONIC)
status = wait_for_exit(pid, now + timeout_seconds)

if status
  exit(status.exitstatus || (128 + status.termsig))
end

$stderr.puts "System test shard #{shard_index}/#{shard_total} timed out after #{timeout_seconds}s. Sending SIGUSR1 to dump threads."
signal_group(pid, "USR1")
sleep DUMP_GRACE_SECONDS
signal_group(pid, "TERM")
unless wait_for_exit(pid, Process.clock_gettime(Process::CLOCK_MONOTONIC) + TERM_GRACE_SECONDS)
  signal_group(pid, "KILL")
  Process.waitpid2(pid) rescue nil
end
exit 124
