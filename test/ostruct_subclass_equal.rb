# An OpenStruct and an instance of a subclass of OpenStruct with the same members are equal both ways round, boxed
# or not, and in a container.
require "ostruct"
class Settings < OpenStruct; end
class Deep < Settings
  def extra = 1
end
class Loud < OpenStruct
  def ==(other) = :loud
end
class Other
  def ==(o) = true
  def table = { a: 1 }
end
z = OpenStruct.new(a: 1)
s = Settings.new(a: 1)
d = Deep.new(a: 1)
f = OpenStruct.new(a: 1.0)
g = Settings.new(a: 1.0)
p s == z, z == s, z == d, d == z, s == d, d == s
p z.eql?(s), s.eql?(z), z.eql?(d), f == s, f.eql?(s), s == f, s.eql?(f), z == g, z.eql?(g), z.equal?(s)
p z != s, s != z, z != Settings.new(b: 1), z == Settings.new, z == nil, z == Other.new, z != Other.new
p z == Loud.new(a: 1), z == Loud.new(a: 2)
p z.hash == s.hash, z.hash == OpenStruct.new(a: 1).hash, z.hash == OpenStruct.new(a: 2).hash
p [z].include?(s), [s].include?(z), [z].index(s), [s, z].uniq.size, [z] == [s], [s] == [z]
p({ z => 1 }[s], { s => 1 }[z], { k: z } == { k: s })
p [z].include?(Other.new), [z] - [s], [s] - [z], [z] | [s], [z].count(s)
def eq(a, b) = [a == b, a.eql?(b), a != b, a.equal?(b)]
[z, s, d, f, g, 1, nil, Other.new].each { |x| [z, s, f, g].each { |y| p eq(x, y) } }
case s when z then puts "case" else puts "no case" end
p(z === s, s === z)
n = OpenStruct.new(in: s)
m = OpenStruct.new(in: z)
p n == m, m == n, n.eql?(m), n
Pair = Struct.new(:a)
p Pair.new(z) == Pair.new(s), Pair.new(s) == Pair.new(z)
