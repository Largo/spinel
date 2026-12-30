# spinel: gc-stress
# `recv.slice(range)` where recv is a call (an attribute reader, a method, a
# Struct member, an element read) whose value is only known at run time: the
# Array, String or Symbol side is `recv[range]`, which holds its receiver
# while the Range is boxed. That hold was written ahead of the whole call,
# before the receiver had been read, so the slice was taken of whatever the
# root slot held before: `o.a.slice(0..1)` answered 0 for an empty Array.

# Only ever given an empty Array, from outside.
class Bare
  attr_accessor :a
end

# Given values of several kinds.
class Holder
  attr_accessor :a, :peer
  attr_reader :log

  def initialize
    @log = []
  end

  def own
    @a.slice(0..1)
  end

  def through_self
    self.a.slice(0..1)
  end

  def through_reader
    a.slice(0..1)
  end

  def items
    @a
  end

  def a_logged
    @log << :recv
    @a
  end

  def lo
    @log << :lo
    0
  end

  def hi
    @log << :hi
    1
  end
end

def try
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

def one
  1
end

def give(o)
  o.a
end

# An end of the Range that runs the program's code and allocates.
def zero
  [0, 1].map { |v| v.to_s }.first.to_i
end

def either(i)
  i == 0 ? [[1, 2], [3], [4]] : "hello"
end

def fresh
  [[7], "s", nil, 2.5]
end

Pair = Struct.new(:a, :b)

b = Bare.new
b.a = []
o = Holder.new
o.a = []
q = Holder.new
q.peer = o
pr = Pair.new([], "x")
hv = { k: [], j: "str" }
el = [[], "s", 3]
$held = []
$held = "gs" if o.a.size > 100
r = (0..1)

2.times do |round|
  # the reproducer's forms, on an Array that starts empty
  p b.a.slice(b.a.size..1)
  p b.a.slice(0..1)
  p b.a[0..1]

  # every kind of Range
  p o.a.slice(o.a.size..1)
  p o.a.slice(0..1)
  p o.a.slice(0...1)
  p o.a.slice(1..)
  p o.a.slice(..1)
  p o.a.slice(r)
  p o.a.slice(one..2)
  p o.a.slice(0..one)
  p o.a.slice(-2..-1)
  p o.a.slice(-3..-2)
  p o.a.slice(0...-1)
  p o.a.slice(2..0)
  p o.a.slice(4..)
  p o.a.slice(5..)
  p o.a.slice(nil..1)
  p o.a.slice(1..nil)
  p o.a.slice(0.5..1.5)
  try { p o.a.slice((0..3) % 2) }

  # the other argument forms, and the readers next to slice
  p o.a.slice(1)
  p o.a.slice(-1)
  p o.a.slice(1, 2)
  p o.a.slice(one, one)
  p o.a.slice(*[0..1])
  p o.a.slice(*[1, 2])
  p o.a.first(2), o.a.last(2), o.a.take(2), o.a.drop(1)
  p o.a.values_at(0, 2), o.a.values_at(0..1), o.a.rotate, o.a.rotate(-1)

  # the receiver reached in other ways
  p o.own, o.through_self, o.through_reader
  p o.items.slice(0..1)
  p q.peer.a.slice(0..1)
  p pr.a.slice(0..1)
  p hv[:k].slice(0..1)
  p el[0].slice(0..1)
  p $held.slice(0..1)
  p give(o).slice(0..1)
  p fresh.slice(0..1), fresh.slice(2..)
  p o&.a&.slice(0..1)
  p [0, 1].map { |i| o.a.slice(i..) }
  cut = lambda { o.a.slice(0..1) }
  p cut.call

  # the value used, unused, and sliced again
  o.a.slice(0..1)
  kept = o.a.slice(1..2)
  p kept, o.a.slice(0..1).size, o.a.slice(0..1) == [], "#{o.a.slice(0..1)}"
  p [o.a.slice(0..1), o.a.slice(1..2)]
  p o.a.slice(0..2).slice(1..), o.a.slice(0..1).slice(0..0).slice(0..0)
  p o.a.slice(0..1).frozen?, o.a.slice(r).equal?(o.a)
  p(o.a.slice(5..) || :none)

  # receiver, then the Range's ends, each once
  p o.a_logged.slice(o.lo..o.hi), o.log
  p o.a.slice((o.log << :arg; 0)..1), o.log
  o.log.clear

  # slice! in the same place
  d = Bare.new
  d.a = []
  d.a.concat(o.a)
  p d.a.slice!(0..1), d.a.slice!(d.a.size..), d.a

  break if round == 1
  # elements arrive later, so the Array's kind is learned at run time
  b.a << 1 << 2 << 3
  o.a << [1, 2] << [3] << [4, 5] << [6]
  pr.a << 1 << "two" << :three
  hv[:k] << 1.5 << nil << 2
  el[0] << "a" << "b" << "c"
  $held << 1 << 2 << 3
end

# a Range whose ends run the program's code: the hold is taken for a
# receiver in a local too
x = either(0)
p x.slice(zero..1), x.slice(0..zero), x.slice(zero...)
y = either(1)
p y.slice(zero..1), y.slice((zero + 1)..)
p either(0).slice(zero..1), either(1).slice(zero..1)
p o.a.slice(zero..1), o.a.slice((zero + 1)..), b.a.slice(zero..)

# a String, a Symbol and a Hash in a slot that held an Array; nil and an
# Integer have no slice
k = Holder.new
k.a = [1]
k.a = "hello"
p k.a.slice(1..2), k.a.slice(1..), k.a.slice(r), k.a.slice(1, 2), k.a.slice("ell"), k.own
k.a = :symbol
p k.a.slice(0..1), k.a.slice(2), k.through_reader
k.a = { a: 1, b: 2, c: 3 }
p k.a.slice(:a, :c), k.a.slice(:b), k.a.slice(0..1)
k.a = nil
try { k.a.slice(0..1) }
k.a = 42
try { k.a.slice(0..1) }
try { k.a.slice(0) }
