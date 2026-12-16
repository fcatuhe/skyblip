#!/usr/bin/env ruby
shard_index = Integer(ARGV.fetch(0) { abort("usage: scripts/system_test_shard.rb INDEX TOTAL") })
shard_total = Integer(ARGV.fetch(1) { abort("usage: scripts/system_test_shard.rb INDEX TOTAL") })
abort("shard index out of range") unless shard_index.between?(1, shard_total)

files = Dir.glob("test/system/**/*_test.rb").sort
weighted = files.map do |path|
  count = File.read(path).scan(/^\s*test\s+"/).size
  factor = path.end_with?("firmware_test.rb", "screen_test_test.rb") ? 1.5 : 1.0
  [ path, count * factor ]
end.sort_by { |path, weight| [ -weight, path ] }

buckets = Array.new(shard_total) { { weight: 0.0, files: [] } }
weighted.each do |path, weight|
  target = buckets.min_by { |b| b[:weight] }
  target[:files] << path
  target[:weight] += weight
end

chosen = buckets[shard_index - 1][:files].sort
puts "Running system test shard #{shard_index}/#{shard_total}: #{chosen.size} files"
exec("bin/rails", "test", *chosen)
