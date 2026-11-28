#!/usr/bin/env ruby
require "open3"
require "tmpdir"

USAGE = "usage: scripts/check_tla.rb TLA2TOOLS_JAR"
FOLDER = File.expand_path("../firmware/test/tla", __dir__)
EXPECTED = {
  "Lr2021Receiver.cfg" => [ "Lr2021Receiver.tla", :holds ],
  "Lr2021ReceiverAsWas.cfg" => [ "Lr2021Receiver.tla", :breaks ],
  "Lr2021ReceiverNoLadder.cfg" => [ "Lr2021Receiver.tla", :breaks ]
}

def outcome(jar, spec, config)
  output, = Dir.mktmpdir do |meta|
    Open3.capture2e("java", "-XX:+UseParallelGC", "-cp", jar, "tlc2.TLC", "-workers", "auto", "-cleanup",
                    "-metadir", meta, "-config", config, spec, chdir: FOLDER)
  end
  if output.include?("Model checking completed. No error has been found.") then :holds
  elsif output.match?(/is violated|were violated/) then :breaks
  else output
  end
end

jar = ARGV.fetch(0) { abort USAGE }
unchecked = Dir.children(FOLDER).grep(/\.cfg\z/) - EXPECTED.keys
abort "FAIL: no expected outcome for #{unchecked.join(', ')}" if unchecked.any?
failed = EXPECTED.reject do |config, (spec, expected)|
  found = outcome(jar, spec, config)
  warn found.is_a?(Symbol) ? "#{config}: #{found}" : "#{config}: TLC did not finish\n#{found}"
  found == expected
end
abort "FAIL: #{failed.keys.join(', ')} did not end as expected" if failed.any?
warn "OK: every model holds, and every as-was configuration breaks."
