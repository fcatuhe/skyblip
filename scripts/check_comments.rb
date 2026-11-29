#!/usr/bin/env ruby
require_relative "../lib/comments"

found = Comments.new(File.expand_path("..", __dir__)).in(ARGV)
found.each { |comment| warn "FAIL: #{comment.path}:#{comment.line}: #{comment.text}" }
if found.empty?
  warn "OK: no comment but TODO, FIXME, OPTIMIZE and tool directives."
else
  warn "Say it in code or in a test name, or leave a TODO, FIXME or OPTIMIZE note."
  exit 1
end
