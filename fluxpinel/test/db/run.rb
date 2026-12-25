# run.rb -- run the programs of test/db under CRuby and Fluxpinel and
# compare their output.
#
# Usage: ruby test/db/run.rb FLUXPINEL [ADAPTER...]
#
# The adapters are sqlite3, postgresql, mysql2 and trilogy (README.md). A program
# that prints "skip: REASON" under either Ruby is skipped: its server or
# its gem is not there.

require "open3"

fluxpinel, *adapters = ARGV
abort "usage: ruby test/db/run.rb FLUXPINEL [ADAPTER...]" unless fluxpinel
adapters = %w[sqlite3 postgresql mysql2 trilogy] if adapters.empty?
dir = __dir__
runs = adapters.map { |adapter| [File.join(dir, "active_record.rb"), adapter] }
runs << [File.join(dir, "mysql2.rb")] if adapters.include?("mysql2")
runs << [File.join(dir, "trilogy.rb")] if adapters.include?("trilogy")

env = { "LANG" => "C.UTF-8", "LC_ALL" => "C.UTF-8", "TZ" => "UTC" }
failed = 0
runs.each do |run|
  name = run.map { |part| File.basename(part) }.join(" ")
  want, = Open3.capture2e(env, "ruby", *run)
  got, = Open3.capture2e(env, fluxpinel, *run)
  skip = [want, got].find { |out| out.start_with?("skip: ") }
  if skip
    puts "skip #{name} (#{skip.lines.first.chomp.delete_prefix('skip: ')})"
  elsif want == got
    puts "ok #{name}"
  else
    failed += 1
    puts "NG #{name}"
    a, b = want.lines, got.lines
    at = (0...[a.size, b.size].max).find { |i| a[i] != b[i] }
    puts "   line #{at + 1}", "   ruby:      #{a[at].to_s.chomp[0, 300]}", "   fluxpinel: #{b[at].to_s.chomp[0, 300]}"
  end
end
exit(failed.zero? ? 0 : 1)
