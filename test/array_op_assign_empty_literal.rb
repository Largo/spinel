# spinel: gc-stress
# `a -= []` is `a = a - []`: an empty right side takes nothing away. The
# empty literal has no element kind of its own, so the slot lends it one, for
# `-=` as for `|=`, `&=` and `+=`, whatever the Array holds and wherever it is
# kept, and with the value read or not.

# every element kind, as a top-level local
ints = [1, 2, 2, 3]
ints -= []
p ints
floats = [1.5, 2.5, 2.5]
floats -= []
p floats
strs = ["x", "y", "x"]
strs -= []
p strs
syms = [:a, :b, :a]
syms -= []
p syms
mixed = [1, "x", nil, 2.5, :s]
mixed -= []
p mixed
holes = [1, nil, 3]
holes -= []
p holes
fholes = [1.5, nil]
fholes -= []
p fholes
nils = [nil, nil]
nils -= []
p nils
rows = [[1], [2]]
rows -= []
p rows
none = []
none -= []
p none
later = []
later -= []
later << 1
p later

# the four operators, on each kind
def ops_int
  a = [1, 2, 2, 3]
  a -= []
  p a
  a |= []
  p a
  a += []
  p a
  a &= []
  p a
end
def ops_float
  a = [1.5, 2.5, 2.5]
  a -= []
  p a
  a |= []
  p a
  a += []
  p a
  a &= []
  p a
end
def ops_str
  a = ["x", "y", "x"]
  a -= []
  p a
  a |= []
  p a
  a += []
  p a
  a &= []
  p a
end
def ops_mixed
  a = [1, "x", nil, 1]
  a -= []
  p a
  a |= []
  p a
  a += []
  p a
  a &= []
  p a
end
ops_int
ops_float
ops_str
ops_mixed

# the other spellings of an empty Array
e = [1, 2, 3]
e -= ([])
p e
e -= Array.new
p e
e -= Array[]
p e
w = ["a", "b"]
w -= %w[]
p w
w |= ([])
p w
w &= Array.new
p w

# beside a right side that takes something away
t = [1, 2, 3]
t -= []
t -= [2]
t -= []
p t

# the value of the write
v = [1, 2, 3]
p(v -= [])
u = (v -= [])
u << 4
p u, v
p((v -= []).size)
puts "#{v -= []}"
def tail(z)
  z -= []
end
p tail([3.5, 1.5])
def tail_end(z) = z -= []
p tail_end(["q"])
def tail_return(z)
  return z -= []
end
p tail_return([:k])

# a new Array each time, which is not frozen
orig = [1, 2].freeze
copy = orig
copy -= []
p copy.frozen?, copy.equal?(orig)
copy << 3
p copy, orig

# an instance variable, a class variable, an accessor
class Box
  attr_accessor :items
  @@all = ["a", "b"]
  def initialize
    @items = [1, 2, 3]
    @fl = [1.5, 2.5]
  end
  def minus
    @items -= []
    @fl -= []
    p @items, @fl
    p(@items -= [])
  end
  def cvar
    @@all -= []
    p @@all
    p(@@all -= [])
  end
  def through_self
    self.items -= []
    p items
    p(self.items -= [])
  end
end
box = Box.new
box.minus
box.cvar
box.through_self
box.items -= []
p box.items
p(box.items -= [])

# a top-level instance variable and a global
@top = [:a, :b]
@top -= []
p @top
$glob = [1, "two"]
$glob -= []
p $glob
p($glob -= [])

# an element of a Hash and of an Array
h = { k: [1, 2, 3] }
h[:k] -= []
p h
p(h[:k] -= [])
tbl = [[1, 2], [3, 4]]
tbl[0] -= []
p tbl
p(tbl[1] -= [])

# a local a block and a lambda hold
cap = [1, 2, 3]
[1, 2].each { cap -= [] }
p cap
fn = -> { cap -= []; cap }
p fn.call
3.times { |i| cap -= i == 1 ? [2] : [] }
p cap

# under a condition, and in a loop
c = [1, 2]
c -= [] if c.size > 1
p c
c.empty? ? (c |= []) : (c -= [])
p c
i = 0
while i < 3
  c -= []
  i += 1
end
p c

# nil where an Array was expected still raises
nope = nil
nope = [1] if c.empty?
begin
  nope -= []
rescue NoMethodError
  puts "NoMethodError"
end
