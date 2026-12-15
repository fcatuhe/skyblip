#!/usr/bin/env ruby
require "digest"
require "etc"
require "fileutils"
require "open3"
require "shellwords"

tidy = ARGV.shift || abort("usage: scripts/run_tidy.rb TIDY TIDY_ARGS FILE...")
tidy_args = Shellwords.split(ARGV.shift || "")
files = ARGV.dup
abort("no files") if files.empty?

cpus = Etc.nprocessors
cache_dir = ENV["TIDY_CACHE_DIR"]
cache_dir = nil if cache_dir && cache_dir.empty?

preprocess_flags = tidy_args.each_with_object([]).with_index do |(flag, acc), i|
  if flag.start_with?("-std=", "-I", "-D", "-U", "-isystem", "-isysroot")
    acc << flag
    acc << tidy_args[i + 1] if %w[-I -D -U -isystem -isysroot].include?(flag) && tidy_args[i + 1]
  end
end

to_check = []
cache_files = {}

if cache_dir
  FileUtils.mkdir_p(cache_dir)
  ver_out, ver_st = Open3.capture2e(tidy, "--version")
  abort ver_out unless ver_st.success?
  cfg_path = File.join(Dir.pwd, ".clang-tidy")
  base_digest = Digest::SHA256.new
  base_digest.update(ver_out)
  base_digest.update(File.exist?(cfg_path) ? File.read(cfg_path) : "")
  base_digest.update(tidy_args.join("\0"))
  base_hex = base_digest.hexdigest
  cxx = ENV.fetch("TIDY_CXX", "c++")

  queue = Thread::Queue.new
  files.each { |f| queue << f }
  mutex = Thread::Mutex.new
  preprocess_err = nil

  Array.new([ cpus, files.size ].min) do
    Thread.new do
      while (file = queue.pop(true) rescue nil)
        out, st = Open3.capture2e(cxx, "-E", "-P", "-dD", "-CC", *preprocess_flags, file)
        unless st.success?
          mutex.synchronize { preprocess_err ||= "preprocess failed for #{file}:\n#{out}" }
          next
        end
        key = Digest::SHA256.hexdigest("#{base_hex}\0#{file}\0#{out}")
        marker = File.join(cache_dir, "#{key}.ok")
        next if File.exist?(marker)
        mutex.synchronize do
          to_check << file
          cache_files[file] = marker
        end
      end
    end
  end.each(&:join)

  abort preprocess_err if preprocess_err
  to_check.sort!
else
  to_check = files
end

if to_check.empty?
  puts "clang-tidy: #{files.size} files cached"
  exit 0
end

batches = to_check.each_slice(2).to_a
queue = Thread::Queue.new
batches.each { |b| queue << b }
mutex = Thread::Mutex.new
failures = []

Array.new([ cpus, batches.size ].min) do
  Thread.new do
    while (batch = queue.pop(true) rescue nil)
      out, st = Open3.capture2e(tidy, "--quiet", *batch, "--", *tidy_args)
      if st.success?
        batch.each { |f| File.write(cache_files[f], "ok\n") if cache_files[f] }
      else
        mutex.synchronize { failures << [ batch, out ] }
      end
    end
  end
end.each(&:join)

if failures.any?
  failures.each { |batch, out| warn "FAIL (#{batch.join(' ')}):\n#{out}" }
  exit 1
end

cached_count = files.size - to_check.size
puts "clang-tidy: checked #{to_check.size} files (#{cached_count} cached)"
