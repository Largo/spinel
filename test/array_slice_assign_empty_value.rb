# spinel: gc-stress
# `a[i, n] = []` and `a[range] = []` delete the span and answer the empty
# Array on the right, an Array of its own that is no part of the receiver:
# the value is read as that Array whatever the receiver holds, by `p`, a
# local or an argument.

# an Integer, a Float and a String Array, each index form
ints = [1, 2, 3, 4]
p(ints[1, 2] = [])
p ints
ints = [1, 2, 3, 4]
p(ints[1..2] = [])
p ints
ints = [1, 2, 3, 4]
p(ints[1...3] = [])
p ints
ints = [1, 2, 3, 4]
p(ints[..ints.size] = [])
p ints
ints = [1, 2, 3, 4]
p(ints[2..] = [])
p ints
ints = [1, 2, 3, 4]
p(ints[-2, 2] = [])
p ints
ints = [1, 2, 3, 4]
p(ints[4, 0] = [])
p ints

floats = [1.5, 2.5, 3.5, 4.5]
p(floats[1, 2] = [])
p floats
p(floats[0..0] = [])
p floats

strs = ["x", "y", "z"]
p(strs[..strs.size] = [])
p strs
strs = ["x", "y", "z"]
p(strs[0, 1] = [])
p strs

# Symbols, mixed values, and numbers beside nil
syms = [:a, :b, :c]
p(syms[0, 2] = [])
p syms
mixed = [1, "x", nil, 2.5]
p(mixed[1..2] = [])
p mixed
holes = [1, 2, 3, 4].map { |v| v.odd? ? v : nil }
p(holes[1, 2] = [])
p holes
fholes = [1.5, 2.5, 3.5].map { |v| v > 2 ? v : nil }
p(fholes[0, 1] = [])
p fholes

# the answered Array is the caller's own: it takes any element
a = [1, 2, 3, 4]
x = (a[0, 1] = [])
p x
x << 7 << "s" << nil << 1.5
p x, a
f = [1.5, 2.5]
y = f[0, 1] = []
y << :sym
p y, f
s = ["a", "b"]
z = (s[1..] = [])
z.push(1, 2)
p z, s

# chained stores answer the same Array
u = [1, 2, 3]
v = [4.5, 5.5, 6.5]
w = (u[0, 1] = v[1, 2] = [])
p u, v, w

# read by a call, a condition, an interpolation and a literal
def id(o) = o
t = [1, 2, 3, 4, 5]
p id(t[0, 1] = [])
puts "none" if (t[0, 1] = []).empty?
puts "v=#{t[0, 1] = []}"
p((t[0, 1] = []).size)
p [(t[0, 0] = []), t.size]
p({ k: (t[0, 0] = []) })
p t

# the receiver in an instance variable, a class variable, behind an
# accessor, in a global, a Hash and a block
class Box
  attr_accessor :items
  @@all = ["a", "b", "c"]
  def initialize
    @items = [1, 2, 3, 4]
  end
  def cut
    r = (@items[1, 2] = [])
    p @items
    r
  end
  def cut_all = p(@@all[0..1] = [])
  def all = @@all
  def through_self
    p(self.items[0, 1] = [])
  end
end
box = Box.new
p box.cut
p box.items
box.cut_all
p box.all
box = Box.new
box.through_self
p(box.items[0, 1] = [])
p box.items
$glob = [1.5, 2.5, 3.5]
p($glob[1..] = [])
p $glob
h = { k: ["a", "b", "c"] }
p(h[:k][0, 2] = [])
p h
blk = [1, 2, 3, 4]
p [1, 2].map { blk[0, 1] = [] }
p blk
fn = -> { blk[0, 1] = [] }
p fn.call
p blk

# the other spellings of an empty Array
o = [1, 2, 3, 4]
p(o[0, 1] = ([]))
p(o[0, 1] = Array.new)
p(o[0, 1] = Array[])
p o

# a store past the end fills with nil, one before the start raises
pad = [1, 2]
q = (pad[4, 0] = [])
p q, pad
begin
  p(pad[-9, 1] = [])
rescue IndexError => e
  puts e.message
end
fz = [1, 2, 3].freeze
begin
  p(fz[0, 1] = [])
rescue FrozenError => e
  puts e.message
end
p fz

# the statement, and right sides that are not empty
st = [1, 2, 3, 4]
st[1, 2] = []
p st
st[0..0] = []
p st
ne = [1, 2, 3, 4]
p(ne[1, 2] = [7, 8, 9])
p ne
p(ne[0, 2] = 5)
p ne
nf = [1.5, 2.5, 3.5]
p(nf[0..1] = [9.5])
p nf
ns = ["a", "b", "c"]
p(ns[1, 1] = "q")
p(ns[0, 1] = nil)
p ns
