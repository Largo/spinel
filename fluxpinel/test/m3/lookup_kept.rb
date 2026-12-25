# What a lookup found is kept; each later change must show at the very next call.
class A; def a = 1; def r = respond_to?(:late); end
class B < A; end
module M; def a = "M#{super}"; end
def go(x) = x.a
b = B.new
p go(b), go(b)
b.extend(M); p go(b), go(B.new)
def b.a = "single"; p go(b)
b.singleton_class.send(:remove_method, :a); p go(b)
class B; def a = 2; end; p go(b), go(B.new)
class B; undef a; end
begin; go(B.new); rescue NoMethodError => e; puts e.message; end
class B; def a = 3; end; p go(B.new)
A.prepend(Module.new { def a = "pre" }); p go(A.new)
class B; remove_method :a; end; p go(B.new)

x = A.new
def rs(o, n) = o.respond_to?(n)
p rs(x, :late), x.r
class A; def late = 1; end
p rs(x, :late), x.r
class A; private :late; end
p rs(x, :late), x.r
class A; def respond_to_missing?(n, all) = n == :magic; end
p rs(x, :magic), rs(x, :none)
class A; def respond_to?(n, all = false) = "own"; end
p rs(x, :magic)

class C; def pub = 1; private def priv = 2; def s1 = send(:priv); def s2 = public_send(:priv); def me = itself; def k = self.class; def io = instance_of?(C); end
c = C.new
2.times do
  p c.send(:pub), c.__send__(:priv), c.s1, c.me.equal?(c), c.k, c.io, c.instance_of?(Object)
  begin; c.s2; rescue NoMethodError => e; puts e.message; end
  begin; c.public_send(:priv); rescue NoMethodError => e; puts e.message; end
end
class C; def class = "mine"; def send(*) = "sent"; end
p c.class, c.send(:pub), c.__send__(:pub), c.itself.equal?(c)

# Program methods on builtin values
class Object; def tagged? = false; def shape = "obj"; end
def tg(v) = v.tagged?
p tg("a"), tg(1), tg(nil), tg([]), tg({}), tg(:a), tg(1.5)
class String; def tagged? = true; end
p tg("a"), tg(:a), tg(1)
module Comparable; def shape = "cmp"; end
p "a".shape, 1.shape, [].shape, nil.shape
class NilClass; def shape = "nil"; end
p nil.shape
class S < String; def tagged? = "S"; end
p tg(S.new("x")), tg("x")
s = +"q"; def s.tagged? = :one; p tg(s), tg("q")

# A Hash with a class of its own
class H < Hash; def default(k = nil) = "d#{k.inspect}"; end
h = H.new; h[:a] = 1; h["s"] = 2
def at(h, k) = h[k]
p at(h, :a), at(h, "s"), at(h, :none)
class H; def [](k) = "own"; end; p at(h, :a)
key = A.new; hk = { key => 1 }
def ft(h, k) = h.fetch(k)
p ft(hk, key), hk.key?(key), hk[key]
begin; ft(hk, C.allocate); rescue KeyError; puts "KeyError"; end
class K; def initialize(i) = @i = i; attr_reader :i; def hash = @i.hash; def eql?(o) = o.is_a?(K) && @i == o.i; end
hk = { K.new(1) => :one }
p hk.fetch(K.new(1)), hk[K.new(1)], hk.key?(K.new(2)), hk.delete(K.new(1)), hk

# new with several counts of arguments, a block, and later changes
class N; def initialize(a = 0, b = 0, &k) = @v = [a, b, k&.call]; attr_reader :v; end
def nw(*a, &b) = N.new(*a, &b).v
2.times { p N.new.v, N.new(1).v, N.new(1, 2).v, N.new(1) { 3 }.v, nw(4) { 5 } }
begin; N.new(1, 2, 3); rescue ArgumentError => e; puts e.message; end
class N; def self.new(*) = "own new"; end
p N.new(1)
class N0; end
p N0.new { 1 }.class
class N0; def initialize = @x = yield; attr_reader :x; end
p N0.new { 7 }.x

# Class instance variables, of classes, copies and exceptions
class V; @a = 1; class << self; attr_accessor :a, :b; end; end
class W < V; end
p V.a, W.a, V.b; W.a = 5; W.b = 6; p V.a, W.a, V.b, W.b
d = W.dup; d.a = 7; p W.a, d.a, d.b, W.instance_variables, d.instance_variables
W.remove_instance_variable(:@a); p W.a, W.instance_variable_defined?(:@a)
class E1 < StandardError; def initialize(c) = (@c = c; super("m#{c}")); attr_reader :c; end
begin; raise E1.new(4); rescue E1 => e; p e.c, e.message, e.instance_variables; end

# Names of classes
z = Class.new(StandardError); p z.name
begin; raise z, "x"; rescue => e; p e.class.equal?(z); end
Named = z; p z.name, z
begin; raise Named, "y"; rescue Named => e; p e.class, e.message; end

# == of classes and nil
def eq(a, b) = a == b
p eq(A, A), eq(A, B), eq(nil, x), eq(nil, nil), nil === nil, nil === x
class V; def self.==(o) = "eq"; end
p eq(V, 1), eq(W, 1)

# The current thread's own values
Thread.current[:q] = 1; Thread.current.thread_variable_set(:t, 2)
def tl = [Thread.current[:q], Thread.current.thread_variable_get(:t)]
p tl, Thread.new { tl }.value, Fiber.new { tl }.resume

re = /b(.)/
def mt(r, s) = r.match?(s)
p mt(re, "abc"), mt(re, "x"), mt(re, nil), mt(re, :abc)
class Regexp; def match?(*) = "own"; end
p mt(re, "abc")

# A hook that takes itself away, and the thread of Process.detach
class Q; def respond_to_missing?(*) = (Q.send(:remove_method, :respond_to_missing?); true); end
q = Q.new
p rs(q, :ghost), rs(q, :ghost)
class Thread; def pid = :thread; end
def pidof(t) = t.pid
w = Process.detach(fork { exit!(0) })
p pidof(Thread.new { }), pidof(w).is_a?(Integer), pidof(Thread.current)
w.join
class String; def respond_to_missing?(*) = (String.send(:remove_method, :respond_to_missing?); true); end
p rs("a", :ghost), rs("a", :ghost)
