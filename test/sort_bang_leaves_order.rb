# sort! sorts a copy and puts it in the receiver's place at the end: a block or
# a <=> that raises, breaks or throws leaves the receiver as it was, and a
# write to the receiver meanwhile is overwritten. The Array was sorted in place
# before, so it kept a half sorted order.
def tr
  yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end
class V
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = @v == 0 || o.v == 0 ? raise("cmp") : @v <=> o.v
  def inspect = "V#{@v}"
end

a = [3, 1, "a"]
tr { a.sort! { |x, y| x <=> y } }
p a
b = [5, 4, 3, 1, 2]
tr { b.sort! { |x, y| raise "no" if x == 2 || y == 2; x <=> y } }
p b
c = [3.5, 1.5, 2.5]
tr { c.sort! { |x, y| x == 2.5 || y == 2.5 ? nil : x <=> y } }
p c
d = %w[d c b a]
r = d.sort! { |x, y| break 7 if x == "a" || y == "a"; x <=> y }
p r, d
e = [3, 1, 2]
e.sort! { |x, y| e << 9 if e.size < 5; x <=> y }
p e
f = [3, 1, "x"]
f.sort! { |x, y| f.clear; x.to_s <=> y.to_s }
p f
g = [V.new(3), V.new(1), V.new(0)]
tr { g.sort! }
p g
tr { g.sort! { |x, y| x <=> y } }
p g
h = [:c, :b, :a]
p catch(:out) { h.sort! { |x, y| throw :out, 5 if x == :a || y == :a; x <=> y } }, h
i = [[3, 1], [1, 2], [2, nil], [2, 1]]
tr { i.sort! }
p i
j = [3.0, 1.0, Float::NAN]
tr { j.sort! }
p j
k = [2, 1, nil]
tr { k.sort! }
p k
l = ["b", "a", nil]
tr { l.sort! }
p l
m = [:b, :a, 1]
tr { m.sort! }
p m
o = [3, 1, "a", 2]
tr { o.map!(&:itself).sort!.reverse! }
p o
q = [3, 1, 2]
tr { q.sort! { |x, y| "s" } }
p q
u = [3, 1, 2]
tr { u.sort_by! { |x| raise "k" if x == 2; x } }
p u

# what sort! answers, and the receivers it refuses
s = [3, 1, 2]
p s.sort! { |x, y| y <=> x }.equal?(s), s
t = [2, 1].freeze
tr { t.sort! { |x, y| x <=> y } }
tr { [].freeze.sort! { |x, y| x <=> y } }
class N
  def set(v) = @a = v
  def go = @a.sort! { |x, y| y <=> x }
end
n = N.new
tr { n.go }
n.set([1, 2, 3])
p n.go
