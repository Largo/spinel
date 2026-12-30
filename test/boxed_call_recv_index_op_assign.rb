# spinel: gc-stress
# `recv[i] op= v` where recv is a call (an attribute reader, a method, a
# Struct member, an element read) whose value is only known at run time:
# the store is the receiver's own `[]=`. On a general Array a negative index
# was written in front of the elements, over the Array's own header: the
# update was lost and the Array read as frozen from then on. A String
# receiver's store was dropped, and a frozen Array took it in silence.

# Only ever given an empty Array, from outside.
class Bare
  attr_accessor :a
end

# Given values of several kinds.
class Holder
  attr_accessor :a, :h, :peer
  attr_reader :log

  def initialize
    @log = []
  end

  def items
    @a
  end

  def bump
    self.a[0] += 1
    self.a[-1] += 1
    a[-1] += 1
    @a[-1] += 1
  end

  def a_logged
    @log << :recv
    @a
  end

  def at
    @log << :index
    -1
  end

  def by
    @log << :value
    1
  end
end

# Builds its own Array.
class Kept
  attr_reader :a

  def initialize
    @a = []
  end
end

def try
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

# an Array that starts empty, reached through attr_accessor
b = Bare.new
b.a = []
b.a.concat([12])
b.a[-1] += 1
p b.a
b.a[0] += 1
b.a << 5
b.a[-2] -= 4
b.a[-1] <<= 2
p b.a, b.a.frozen?
r = (b.a[-1] *= 2)
p r, b.a

o = Holder.new
o.a = []
o.h = {}
o.a.concat([12, 20, 30])
o.a[0] += 1
p o.a
o.a[-1] += 1
p o.a
o.a[-2] -= 5
p o.a
o.a[1] <<= 2
p o.a
o.a[-3] *= 2
p o.a
# the Array is still one that takes a push
o.a << 99
p o.a, o.a.frozen?, o.a.size

# ||= and &&=, as a statement and as a value; a store past the end fills
# the gap with nil
o.a[5] ||= 7
p o.a
o.a[-1] ||= 8
p o.a
o.a[-1] &&= 9
p o.a
o.a[-2] ||= 4
p o.a
x = (o.a[-2] ||= 5)
y = (o.a[-1] &&= 11)
z = (o.a[-3] += 1)
p x, y, z, o.a

# an index that is a variable or a call; receiver, index and value run once,
# in that order
i = -2
o.a[i] += 10
o.a[i + 1] += 10
p o.a
o.a_logged[o.at] += o.by
p o.a, o.log
w = (o.a_logged[o.at] ||= o.by)
p w, o.log

# an index below the first element
try { o.a[-20] += 1 }
try { o.a[-20] ||= 1 }
try { p((o.a[-20] ||= 1)) }
p o.a

# a reader written with def, self and the bare reader inside the class, a
# chained receiver
o.items[-1] += 1
o.items[0] -= 1
p o.a
o.bump
p o.a
q = Holder.new
q.peer = o
q.peer.a[0] += 100
q.peer.a[-1] += 100
p o.a

# a Hash in the same place: any key, an Integer one too
o.h[:k] = 1
o.h[:k] += 1
o.h[3] = 1
o.h[3] += 1
o.h[-1] ||= 5
o.h[-1] += 1
v = (o.h[-2] ||= 6)
p o.h, v

# String, Float, mixed and nested elements
s = Holder.new
s.a = []
s.a << "x" << "y"
s.a[-1] += "z"
s.a[0] *= 2
p s.a
f = Holder.new
f.a = []
f.a << 1.5 << 2.5
f.a[-1] += 1.0
f.a[0] *= 2
p f.a
m = Holder.new
m.a = []
m.a << 1 << "a" << nil << :s << 2.0
m.a[-1] += 1
m.a[0] += 1
m.a[1] += "b"
m.a[-3] ||= 9
m.a[-3] &&= 10
m.a[-2] ||= :t
p m.a
n = Holder.new
n.a = []
n.a << [1, 2] << [3]
n.a[-1] += [4]
n.a[0] -= [1]
n.a[-1][-1] += 1
p n.a

# an Array that starts with elements, and one that held another kind first
t = Holder.new
t.a = [1, 2, 3]
t.a[-1] += 1
t.a[0] -= 1
t.a[4] ||= 9
p t.a
u = Holder.new
u.a = "str"
u.a = [1, 2, 3]
u.a[-1] += 1.5
u.a[0] ||= 5
u.a[-2] &&= "two"
p u.a

# an Array its own class builds
kp = Kept.new
kp.a << 1 << "one"
kp.a[-1] += "!"
kp.a[-2] += 1
kp.a[3] ||= :three
e = (kp.a[-1] &&= :last)
p kp.a, e

# other holders: a Struct member, a Hash value, an Array element, a block's
# capture, a method's value
Pair = Struct.new(:a, :b)
pr = Pair.new([], "x")
pr.a << 1 << 2
pr.a[-1] += 1
pr.a[0] -= 1
c = (pr.a[-1] *= 3)
p pr.a, c
hv = { k: [], j: "str" }
hv[:k] << 1 << 2
hv[:k][-1] += 1
hv[:k][0] ||= 9
d = (hv[:k][-2] &&= 7)
p hv, d
el = [[], "s", 3]
el[0] << 1 << 2
el[0][-1] += 1
el[0][-2] <<= 3
p el
list = [o]
list[0].a[-1] += 100
list.first.a[-2] -= 100
list.each { |h| h.a[-1] += 1 }
bump = lambda { o.a[-1] += 1 }
bump.call
p o.a
p "#{o.a[-1] += 1}"
puts "big" if (o.a[-1] += 1) > 100
p o.a

def mixed
  [10, "s", nil]
end
p((mixed[-3] += 1), (mixed[-2] += "t"), (mixed[-1] ||= :n))

# typed Arrays and a String a method answers one of
class Shelf
  attr_reader :ints, :floats, :strs, :syms, :text

  def initialize
    @ints = [1, 2, 3]
    @floats = [1.5, 2.5]
    @strs = ["a", "b"]
    @syms = [:a, :b]
    @text = +"str"
  end

  def pick(n)
    case n
    when 0 then @ints
    when 1 then @floats
    when 2 then @strs
    when 3 then @syms
    else @text
    end
  end
end

sh = Shelf.new
sh.pick(0)[-1] += 1
sh.pick(0)[0] -= 1
sh.pick(0)[4] ||= 9
g = (sh.pick(0)[-1] &&= 8)
p sh.ints, g
sh.pick(1)[-1] += 1.25
sh.pick(1)[0] *= 2
p sh.floats
sh.pick(2)[-1] += "c"
sh.pick(2)[0] *= 2
p sh.strs, (sh.pick(2)[3] ||= "d")
p((sh.pick(3)[2] ||= :d), (sh.pick(3)[-3] &&= :e), sh.syms)
sh.pick(4)[0] += "T"
sh.pick(4)[-1] += "!"
p sh.text, (sh.pick(4)[1] += "-")
p sh.text

# a String, a Symbol and nil in a slot that held an Array
k = Holder.new
k.a = +"hello"
k.a[0] += "J"
k.a[-1] += "!"
p k.a
k.a = "frozen"
try { k.a[0] += "J" }
p k.a
k.a = :sym
try { k.a[0] += "J" }
k.a = nil
try { k.a[0] += 1 }

# a frozen Array raises, whatever the index
o.a.freeze
try { o.a[0] += 1 }
try { o.a[-1] += 1 }
try { o.a[9] ||= 1 }
try { p((o.a[9] ||= 1)) }
p o.a
b.a.freeze
try { b.a[-1] += 1 }
p b.a
