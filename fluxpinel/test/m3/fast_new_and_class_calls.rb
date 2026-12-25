# The plain `new`, the calls on a class and the builtin calls that the
# interpreter answers from the cache of the call node: each call site runs
# again after the program changed what the name means.

class P
  attr_reader :a
  def initialize(a, b = 2)
    @a = [a, b]
  end
end
class Bare; end

def make(k, *args) = k.new(*args)
def one(k) = k.new(1)
def none(k) = k.new

def err
  yield
rescue Exception => e
  "#{e.class}: #{e.message}"
end

3.times { p one(P).a }
p make(P, 5, 6).a
p err { none(P) }
p err { P.new(1, 2, 3) }
3.times { p none(Bare).class }
p err { one(Bare) }

# initialize changes
class P
  def initialize(a) = @a = [:again, a]
end
p one(P).a
class Bare
  def initialize(*a) = @n = a.size
  attr_reader :n
end
p none(Bare).n, one(Bare).n

# a subclass with and without its own initialize
class Q < P; end
2.times { p one(Q).a, one(Q).class }
class Q
  def initialize(a)
    super(a + 1)
  end
end
p one(Q).a

# an own new, in the class, by extend and by prepend
class P
  def self.new(*a) = [:own, a.size]
end
p one(P), one(Q)
class E; def initialize(x) = @x = x; end
p one(E).class
module Mk; def new(*a) = [:ext, super.class]; end
E.extend(Mk)
p one(E)
class F; def initialize(x) = @x = x; end
p one(F).class
F.singleton_class.prepend(Mk)
p one(F)

# private new, and undef
class G; def initialize(x) = @x = x; end
p one(G).class
class G; private_class_method :new; end
p err { one(G) }
class H; def initialize(x) = @x = x; end
p one(H).class
class << H; undef_method :new; end
p err { one(H) }

# allocate and inherited hooks
class I
  def self.allocate = raise("not called")
  def initialize(x) = @x = x
end
p one(I).class
mod = Module.new
p err { none(mod) }.sub(/0x\h+/, "")

# an exception and a Struct are not plain
class Err < StandardError; def initialize(m) = super("<#{m}>"); end
2.times { p one(Err).message }
S = Struct.new(:v)
2.times { p one(S) }

# class methods: one call site, several classes, and instances in between
class C1; def self.id(x = 0) = [:c1, x]; def id(x = 0) = [:i1, x]; end
class C2 < C1; end
class C3; def self.id(x = 0, &b) = [:c3, x, b&.call]; end
module M4; def self.id(x = 0) = [:m4, x]; end
def id(o) = o.id(7)
2.times { [C1, C1.new, C2, C2.new, C3, M4].each { |o| p id(o) } }
class C2; def self.id(x) = [:c2, super]; end
p id(C2), id(C1)
class C1; class << self; private :id; end; end
p err { id(C1) }
p err { C3.id(1, 2) }
p C3.id { 9 }

# nil?, !, is_a?
def asks(o) = [o.nil?, !o, o.is_a?(C1), o.kind_of?(Comparable), o.is_a?(Object)]
p asks(C1.new), asks(C2.new), asks(C3.new)
p err { C1.new.is_a?(3) }
class C1; include Comparable; end
p asks(C2.new)
class C3; def nil? = :mine; def is_a?(k) = :isa; def ! = :not; end
p asks(C3.new)
class B < BasicObject; end
p err { B.new.nil? }
o = C1.new
def o.nil? = :single
p asks(o), asks(C1.new)

# Integer, Float, String, Array
def nums(n) = [n.even?, n.odd?, n.zero?, n.to_i, n.to_f, n.to_s, -n]
p nums(0), nums(-3), nums(2**62), nums(-2**63), nums(2**70)
def flt(x) = [x.to_i, x.to_f, -x]
p flt(2.9), flt(-2.9), flt(-0.0), flt(1e20)
p err { (0.0 / 0).to_i }, err { (1.0 / 0).to_i }
def add(a, b) = a + b
p add("a", "b"), err { add("a", 1) }, err { add("a", nil) }, add("é", "x").encoding
s = "x"
p s.to_s.equal?(s)
class Str < String; end
p Str.new("q").to_s.class, add(Str.new("q"), "r").class
def ends(a) = [a.pop, a.shift, a]
p ends([1, 2, 3]), ends([1]), ends([]), ends(%w[a b c])
p err { [1].freeze.pop }, err { [].freeze.shift }
p [1, 2, 3].pop(2), [1, 2, 3].shift(2)

class Integer
  def even? = :even
  def to_s(*) = "int"
end
p 2.even?, 2.to_s, 2.odd?
class Array
  def pop = :popped
end
p [1].pop, [1].shift
class String
  def +(o) = "plus"
end
p add("a", "b")
