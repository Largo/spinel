# Calls with keywords: the values go to the parameters of a def with no Hash
# in between. Each call runs several times from one place, before and after a
# change of the method, so a kept answer has to give way.

def err
  yield
rescue NoMethodError => e
  "#{e.class}: #{e.name}"
rescue ArgumentError, TypeError => e
  "#{e.class}: #{e.message.lines.first.chomp}"
end

class A
  def req(a:, b: 2) = [a, b]
  def pos(x, y = :y, *r, z, k: 1, **o) = [x, y, r, z, k, o.to_a]
  def rest(**o) = o
  def only(x, k: 0) = [x, k]
  def none(x) = x
  def anon(**) = req(**)
  def fwd(...) = pos(...)
  def dflt(a, b = a + 1, c: a + b, d: c * 2) = [a, b, c, d]
  def nokw(x, **nil) = x
  def blk(k:) = yield(k)
  def self.make(a:, b: 3) = [self, a, b]
end

o = A.new
order = []
t = ->(x) { order << x; x }
3.times do |i|
  p o.req(a: i), o.req(b: i, a: 5), o.req(a: i, b: nil)
  p o.pos(1, 2, k: i), o.pos(1, 2, 3, 4, 5, q: i, k: 9), o.pos(1, z: 1) rescue p :arity
  p o.rest(a: i, b: 2).to_a, o.rest.to_a, o.rest("a": 1).to_a
  p o.none(a: i).to_a
  p o.anon(b: 1, a: i), o.fwd(1, 2, k: 3, w: 4)
  p o.dflt(1), o.dflt(1, d: 0), o.dflt(1, 5, c: 7)
  p A.make(a: i), A.make(b: 1, a: 0)
  p o.blk(k: i) { |x| x * 2 }
end

# the order of the evaluation is that of the call, then the defaults
def ord(a, b = $t.(:db), c: $t.(:dc), d:, e: $t.(:de)) = [a, b, c, d, e]
$t = t
2.times do
  order.clear
  ord(t.(1), e: t.(2), d: t.(3))
  p order
end

# what the list does not take
3.times do
  puts err { o.req }, err { o.req(b: 1) }, err { o.req(a: 1, c: 2) }, err { o.req(a: 1, c: 2, "d": 3) }
  puts err { o.only(k: 1) }, err { o.only(1, 2, k: 1) }, err { o.only(1, l: 1) }
  puts err { o.nokw(1, a: 2) }, err { A.make(b: 1) }, err { A.make(1, a: 1) }
  puts err { o.pos(k: 1) }
end

# one call, several receivers and lists
class B
  def req(b:, a: :none, c: 0) = [:b, a, b, c]
end
class C
  def req(x) = [:c, x.to_a]
end
class D
  def req(**o) = [:d, o.to_a]
end
class E
  def req(*a) = [:e, a.map(&:to_a)]
end
class F
  def method_missing(n, *a, **k) = [n, a, k.to_a]
  def respond_to_missing?(*) = true
end
class G
  define_method(:req) { |a:, b: 0| [:g, a, b] }
end
class H
  attr_accessor :h
  def req(h = nil, a: 7, b: 8) = [:h, h, a, b]
end
[o, B.new, C.new, D.new, E.new, F.new, G.new, H.new, o].each { |r| p r.req(a: 1, b: 2) }

# **h, an empty one, a Hash in the last place, a repeated name
h = { a: 1, b: 5 }
2.times do
  p o.req(**h), o.req(a: 0, **{}), o.rest(**h).equal?(h), o.rest(x: 1, **h).to_a
  p o.none(h).equal?(h), o.none({ a: 1 }).to_a, err { o.req(h) }
end
begin
  verbose, $VERBOSE = $VERBOSE, nil
  p eval("o.rest(a: order.size, a: 2, b: 3).to_a")
ensure
  $VERBOSE = verbose
end

# the Hash of **rest is new at each call
r1 = nil
2.times { r = o.rest(a: 1); r[:z] = 1; p r.size, r.equal?(r1); r1 = r }

# x:, a String as a name, a block argument, &. and a call on self
a = 4
k = :to_s.to_proc
p o.req(a:), o&.req(a:), o.blk(k: 3, &k), nil&.req(a: raise)
class A
  def own(k) = req(a: k)
  def own2(k) = self.req(a: k)
end
p o.own(1), o.own2(2)

# new
class N
  attr_reader :v
  def initialize(x = 0, k: 1, **o, &b) = @v = [x, k, o.to_a, b&.call]
end
class N0; end
class N1 < Struct.new(:a, :b, keyword_init: true); end
class N2 < N
  def initialize(k:, **) = super(9, k: k + 1, **)
end
3.times do |i|
  p N.new(k: i).v, N.new(1, z: i).v, N.new(k: 2) { i }.v, N2.new(k: i, m: 0).v
  p N1.new(a: i, b: 2).to_a
  puts err { N0.new(a: 1) }, err { N2.new(j: 1) }
end

# redefinition, visibility, a singleton method, undef and prepend after the calls ran
call = -> { err { o.req(a: 1, b: 2).inspect } }
other = -> { err { A.new.req(a: 1, b: 2).inspect } }
puts call.(), call.()
class A
  def req(a:, b:, c: 3) = [:again, a, b, c]
end
puts call.()
def o.req(a:, b: 0) = [:single, a, b]
puts call.(), other.()
class << o; remove_method :req; end
puts call.()
class A; private :req; end
puts call.(), err { o.own(b: 1, a: 1).inspect }
class A; public :req; end
module Pre
  def req(a:, **o) = [:pre, a, o.to_a, super]
end
A.prepend(Pre)
puts call.(), call.()
class A; undef req; end
puts call.()
module Pre; undef_method :req; end
puts call.()

# super
class S0
  def m(x = 0, a: 1, b: 2, **o) = [x, a, b, o.to_a]
  def initialize(k: 0) = @k = k
  attr_reader :k
end
class S1 < S0
  def m(x, a: 3, **o) = super
  def initialize(j:, k: 5) = super(k: k + j)
end
class S2 < S1
  def m(x, a:, b: 9) = [super, super(x, a: 0), super(x, a: a, b: b)]
end
2.times do |i|
  p S1.new(j: 1).m(1), S1.new(j: i, k: 2).k
  p S2.new(j: 1).m(1, a: i)
end

# a refinement
module Ref
  refine String do
    def pad(n:, with: "-") = with * n + self
  end
end
class String
  def pad(n:) = "plain#{n}"
end
def refined = "x".pad(n: 2)
p refined
using Ref
2.times { p "x".pad(n: 2), "x".pad(with: "+", n: 1), refined }

# methods that the program gives a builtin class, and a builtin method with keywords
class Integer
  def scale(by: 2, plus: 0) = self * by + plus
end
2.times { p 5.scale(by: 3), 5.scale(plus: 1), "a b".split(" ", 1), 12.digits(10), Integer("z", exception: false) }
puts err { 5.scale(on: 1) }

# keywords with a splat, send, public_send, method objects and procs
args = [1, 2]
pr = proc { |x, k: 1| [x, k] }
la = lambda { |x = 0, k:| [x, k] }
2.times do
  p o.pos(*args, k: 3), o.send(:only, 1, k: 2), o.public_send(:only, 1, k: 2), o.method(:only).call(1, k: 3)
  p pr.call(1, k: 2), pr.(1), la.(k: 1), la.(2, k: 3), pr.call([5, 6], k: 3)
  puts err { la.(1) }, err { la.(k: 1, j: 2) }
end
def yk = yield(1, k: 2)
p yk { |x, k:| [x, k] }, yk { |x, o| [x, o.to_a] }, yk { |x, **o| [x, o.to_a] }, yk { |*a, k: 0| [a, k] }
