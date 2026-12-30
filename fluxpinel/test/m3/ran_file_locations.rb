# The locations of an exception that a required file raised and kept, when the code of the file is gone (fx_ran_drop,
# src/load.c): each has the line of its frame
require_relative "lib_ran_file/raised"

junk = 300.times.map { |i| eval("def junk#{i}(a) = [a + #{i}, [1, 2, 3].size * 77]; :junk") }
GC.start
p junk.size, RanRaised::LIST.map(&:message)
RanRaised::LIST.each do |e|
  p e.backtrace_locations.map { |l| [File.basename(l.path), l.lineno] }.reject { |path, _| path.start_with?("<") }.uniq
  p e.backtrace_locations.first.lineno == e.backtrace.first[/:(\d+)/, 1].to_i
  p e.backtrace_locations.size == e.backtrace.size, e.backtrace_locations.equal?(e.backtrace_locations)
end
