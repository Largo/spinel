# `a[k] <<= v` pushes into the element itself, so the element's Array takes v
# whatever its kind; `a[k] **= e` stores a Rational for a negative exponent.
h = { k: [1, 2] }
h[:k] <<= "x"
p h
a = [[1, 2]]
b = a[0]
a[0] <<= "x"
a[0] <<= nil
p a, b
p(a[0] <<= [3])
s = [["a"], ["b"]]
s[1] <<= 3
p s
f = [[1.5]]
f[-1] <<= :y
p f

n = { a: { b: [1] } }
n[:a][:b] <<= "x"
p n
m = { a: [1], b: 1 }
m[:a] <<= "x"
m[:b] <<= 2
p m
f = {}
f[:a] = [1]
f[:b] = 2
f[:a] <<= "x"
f[:b] <<= 3
p f
q = [[1], 2].map { |x| x }
q[0] <<= "x"
p q
def key(x) = (print x; 0)
o = [[1]]
o[key(1)] <<= key(2).to_s
p o
z = [[1].freeze]
begin
  z[0] <<= "x"
rescue => e
  p e.class
end
p z
t = [[1]]
3.times { |i| t[0] <<= i.to_s }
p t

class Holder
  attr_accessor :v
  def initialize = @v = [[7], [8]]
  def add = @v[0] <<= "x"
  def pow = (@w = [7, 1]; @w[0] **= -1; @w)
end
g = Holder.new
g.add
g.v[1] <<= :z
p g.v, g.pow
$rows = [[1]]
$rows[0] <<= "x"
p $rows
ROWS = { r: [1] }
ROWS[:r] <<= "x"
p ROWS
def push(rows, v) = (rows[0] <<= v; rows)
p push([[1]], "x")
c = [[2], [3]]
c[0][0] **= -1
p c

a = [7, 3]
a[0] **= -1
p a
a = [7, 3]
e = -2
p(a[1] **= e)
a = [2, 3]
a.each_index { |i| a[i] **= i }
p a, a.sum
a = [2, 3]
a.each_index { |i| a[i] **= -i }
p a
h = { 1 => 7 }
h[1] **= -1
p h
def pow(a, e) = (a[0] **= e; a)
p pow([4], 2), pow([4], -2)
$cells = [7]
$cells[0] **= -1
p $cells
S = Struct.new(:v)
s = S.new([7])
s.v[0] **= -1
p s
