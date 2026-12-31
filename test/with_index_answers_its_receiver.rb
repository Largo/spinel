# each.with_index { } answers the object it was called on, also where the block gives the variable another one
Point = Struct.new(:x, :y)
class Walk
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b)
    return to_enum(:each) unless b
    @a.each(&b)
    self
  end
end

s = o = Point.new(1, 2)
r = s.each_pair.with_index { |pair, i| p pair, i; s = Point.new(3, 4) }
p r.equal?(o), r, s
s = o = Point.new(1, 2)
r = s.each.with_index { |v, i| p v, i; s = Point.new(3, 4) }
p r.equal?(o), r, s
s = o = Point.new(1, 2)
r = s.each_pair.with_index(1) { |(k, v), i| p k, v, i; s = nil }
p r.equal?(o), r, s
s = o = Point.new(1, 2)
r = s.each_pair.with_index { |pair, i| s = nil; break i if i == 1 }
p r, s
s = o = Point.new(1, 2)
r = s.each_pair.with_index { |pair, i| s = nil; break i if i == 5 }
p r.equal?(o), s

w = o = Walk.new(1, 2)
r = w.each.with_index { |v, i| p v, i; w = nil }
p r.equal?(o), w
w = o = Walk.new(1, 2)
r = w.each_with_index { |v, i| w = nil }
p r.equal?(o), w
u = t = Walk.new(1, 2)
r = u.each_slice(1).with_index { |v, i| u = Walk.new }
p r.equal?(t), u.to_a

h = o = { a: 1 }
r = h.each.with_index { |pair, i| p pair, i; h = {} }
p r.equal?(o), h
def pairs(h)
  o = h
  r = h.each_pair.with_index { |(k, v), i| p k, v, i; h = {} }
  p r.equal?(o), h
end
pairs({ a: 1 })
def items(a)
  o = a
  r = a.each.with_index { |v, i| a = [] }
  p r.equal?(o), a
end
items([1, 2])
def last(s) = s.each_pair.with_index { |pair, i| s = i }
p last(Point.new(5, 6))
