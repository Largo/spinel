# String#slice! with a beginless or endless Range, as a value and as a
# statement: a beginless one starts at the beginning, where it answered nil
# and removed nothing, and an endless one runs to the end, where its length
# overflowed as a statement.
s = String.new("abcdef")
p s.slice!(..1), s
s = String.new("abcdef")
p s.slice!(...2), s
s = String.new("abc")
p s.slice!(..-1), s
s = String.new("abc")
p s.slice!(nil..nil), s
s = String.new("abcdef")
p s.slice!(..-3), s

s = String.new("abcdef")
s.slice!(..1)
p s
s = String.new("abcdef")
s.slice!(nil..-3)
p s
s = String.new("abcdef")
s.slice!(2..)
p s
s = String.new("abcdef")
s.slice!(-2..)
p s
@s = String.new("xyz")
p @s.slice!(..0), @s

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
