# The builtin methods with a block of an Array, a Range, a Hash and an Integer.
def t
  yield
rescue Exception => e
  p [e.class, e.message.lines.first.chomp]
end
def twice = 2.times.map { yield }

a = [3, 1, 2]
h = { a: 1, "b" => 2, 3 => nil }
def all(x)
  r = []
  r << x.each { |v| r << v } << x.each_with_index { |v, i| r << [v, i] } << x.map { |v| [v] } << x.collect { _1 }
  r << x.flat_map { |v| [v, v] } << x.filter_map { |v| v && [v] } << x.select { |v| v } << x.reject { |v| v }
  r << x.filter { |v, w| w } << x.find { |v| v } << x.detect { |v| !v } << x.any? { |v| !v } << x.all? { |v| v } << x.none? { |v| v }
  r << x.each_with_object([]) { |v, m| m << v } << x.inject { |s, v| [s, v] } << x.reduce(0) { |s, v| [s, v] }
  r
end
[a, (1..3), (1...3), (3..1), [], h, {}].each { |x| twice { all(x) }.each { |r| puts r.map { |v| v.is_a?(Hash) ? v.to_a : v }.inspect } }

# a pair goes to two parameters, to one, to a destructured one, to a lambda and to a method
def pair(k, v) = p([k, v])
def one(x) = p(x)
2.times do
  h.each { |k, v| p k, v }
  h.each_pair { |k, v| p k, v }
  h.each { |x| p x }
  h.each { |k,| p k }
  h.each { |k, *r| p k, r }
  h.each { |k, v, w| p k, v, w }
  h.each { |k, v = 5| p k, v }
  h.each { |(k, v)| p k, v }
  h.each_with_index { |(k, v), i| p k, v, i }
  h.each_with_index { |k, i| p k, i }
  h.each_with_object([]) { |(k, v), m| m << k }
  h.map { |k, v| p v; k }
  h.map { p _1, _2 }
  h.map { |k, v| k = v = 1 }
  h.find { |k, v| v == 2 }.then { p _1 }
  h.any? { |k, v| v.nil? }.then { p _1 }
  h.each(&:first)
  p h.map(&:last)
  h.each(&method(:one))
  t { h.each(&method(:pair)) }
  h.each(&->(x) { p x })
  p h.inject { |(a, b), (c, d)| [a, c] }
  p a.each_with_index.map { |x, i| x * i }
end

# break, next, redo and return
def ret(x) = x.each { |v| return v }
def brk(x) = x.each { |v| break [v] }
def nxt(x) = x.map { |v| next 5 if v; 6 }
def rd(x)
  n = 0
  x.each { |v| n += 1; redo if n == 2 }
  n
end
[a, 1..3, h].each { |x| p ret(x), brk(x), nxt(x), rd(x) }
p 5.times { |i| break i if i == 3 }, 5.upto(7) { |i| break i if i == 6 }, 5.downto(3) { }, 0.times { p 1 }, -3.times { p 1 }, 3.upto(1) { p 1 }

# the block changes the receiver
b = [1, 2, 3]
b.each { |x| b << 9 if b.size < 6; p x }
b = [1, 2, 3, 4]
b.each { |x| b.delete(x); p x }
p b, (b = [1, 2, 3]).map { |x| b.clear; x }, b
b = [1, 2, 3]
p b.reject { |x| b.pop; false }, b
g = { a: 1, b: 2 }
t { g.each { |k, v| g[:c] = 1 } }
t { g.map { |k, v| g[:c] = 1 } }
g.each { |k, v| g.delete(k) }
p g.size
g = { a: 1, b: 2, c: 3 }
g.each { |k, v| g[k] = v + 1; g.delete(:b) if k == :a }
p g.to_a
g[:z] = 1
p g.size
g = { a: 1 }
begin
  g.each { raise "x" }
rescue
  g[:n] = 1
end
p g.size

# Procs that keep the variables of the block
p a.map { |x| -> { x } }.map(&:call), 3.times.map { |i| -> { i } }.map(&:call), h.map { |k, v| -> { [k, v] } }.map(&:call)

# delete and fetch ask the hash of a key once
class Key
  attr_reader :n
  def initialize = @n = 0
  def hash = (@n += 1; 7)
  def eql?(o) = true
end
g = { Key.new => 1 }
2.times { k = Key.new; p g.fetch(k), k.n }
k = Key.new
p g.delete(k), k.n, g.size
d = Hash.new { |x, y| x[y] = 1 }
2.times { p d.delete(:a), d.delete("a") { |z| z + "!" }, d.size }
d = { a: nil, "s" => 1 }
p d.delete(:a), d.delete(:a) { 5 }, d.delete("s") { 5 }, d.size
t { {}.freeze.delete(1) }
t { {}.freeze.delete(2) { 5 } }
d = { a: 1, b: 2, c: 3 }.compare_by_identity
p d.delete(:b), d.keys, d.delete("a")

# a program that defines the method, or the each of the class
def each_twice(x) = x.each { |v| p v }
def map_it(x) = x.map { |v| [v] }
2.times { each_twice([1]); map_it([1]); map_it(1..2) }
class Array
  alias old_map map
  def map(&b) = old_map(&b) + [:mine]
end
p map_it([1]), map_it(1..2)
class Array
  alias map old_map
end
p map_it([1])
class Own < Array
  def each = yield(:own)
end
each_twice(Own[1, 2])
p map_it(Own[1, 2])
s = [1, 2]
def s.each = yield(:single)
each_twice(s)
each_twice([3])
class Range
  alias old_each each
  def each = yield(:range)
end
each_twice(1..2)
class Range
  alias each old_each
end
each_twice(1..2)
class Integer
  alias old_times times
  def times = yield(:t)
end
3.times { |x| p x }
class Integer
  alias times old_times
end
2.times { |x| p x }
class Hash
  def each = yield(:h)
end
each_twice({ a: 1 })

# no block
p [1].each.class, [1].map.size, (1..2).each.next, 3.times.to_a, [1].each_with_index.to_a
