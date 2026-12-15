#!/usr/bin/env ruby
require "etc"
require "open3"

bin = ARGV.shift || abort("usage: scripts/run_doctest.rb BINARY [ARGS...]")
args = ARGV.dup

passthrough = args.any? do |arg|
  arg.start_with?("--list-", "--count", "--first", "--last", "--order-by", "--out", "--reporters", "--version", "--help", "-h", "-r=", "-o=")
end
workers = Integer(ENV.fetch("TEST_JOBS", Etc.nprocessors.to_s))

exec(bin, *args) if passthrough || workers <= 1

count_out, count_status = Open3.capture2e(bin, "--count", *args)
abort count_out unless count_status.success?
total = count_out[/(\d+)\s*\z/, 1]&.to_i
exec(bin, *args) unless total && total > 100

chunks = [ workers * 2, total ].min
step = (total + chunks - 1) / chunks
ranges = (0...chunks).filter_map do |i|
  first = i * step + 1
  last = [ (i + 1) * step, total ].min
  [ first, last ] if first <= total
end

queue = Thread::Queue.new
ranges.each { |range| queue << range }
failures = []
mutex = Thread::Mutex.new

threads = Array.new([ workers, ranges.size ].min) do
  Thread.new do
    while (range = queue.pop(true) rescue nil)
      first, last = range
      out, status = Open3.capture2e(
        bin,
        "--order-by=rand",
        "--rand-seed=1",
        "--first=#{first}",
        "--last=#{last}",
        "--minimal",
        *args
      )
      next if status.success?
      mutex.synchronize { failures << [ first, last, status.exitstatus, out ] }
    end
  end
end
threads.each(&:join)

if failures.any?
  failures.each do |first, last, code, out|
    warn "FAIL shard #{first}..#{last} (exit #{code}):\n#{out}"
  end
  exit 1
end

puts "[doctest] #{total} test cases passed (#{workers} workers)"
