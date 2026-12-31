# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# String#slice! with a Range (string_slice_bang_open_range.rb):
# a begin at the smallest Integer is before the start, not an open one
low = -9223372036854775808..0
s = "abc".dup
p s.slice!(low), s, s[low]
s = "".dup
p s.slice!(low), s
s = "abc".dup
p s.slice!(-9223372036854775808..), s.slice!(..0), s
begin
  [1, 2].values_at([low, 1][0])
rescue RangeError => e
  puts e.message
end
