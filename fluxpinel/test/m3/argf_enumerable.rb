# The methods of Enumerable on ARGF, which read the lines as far as they need.
require "tempfile"
f = Tempfile.new("argf")
f.write("1\n2\n3\n")
f.close
def t(f)
  ARGV.replace([f.path])
  p yield
ensure
  ARGF.close
end
t(f) { ARGF.map(&:to_i) }
t(f) { ARGF.sum(&:to_i) }
t(f) { ARGF.each_with_index.map { |l, i| [l, i] } }
t(f) { [ARGF.first, ARGF.gets] }
t(f) { ARGF.sort }
t(f) { ARGF.each_slice(2).to_a }
t(f) { [ARGF.include?("2\n"), ARGF.gets] }
t(f) { ARGF.sum("") }
t(f) { ARGF.inject(:+) }
t(f) { ARGF.each_with_index { |l, i| p [l, i] }.equal?(ARGF) }
%i[sum map lazy first gets read each eof? lineno each_line argv fetch size nosuch].each { |m| p [m, ARGF.respond_to?(m)] }
