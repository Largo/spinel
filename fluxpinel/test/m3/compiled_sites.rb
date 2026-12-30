# Compiled code makes no test for a change of methods at a call: the change itself looks at the calls of the name. Methods
# that come, go, change and come back while compiled code calls them.

class A; def f(x) = x + 1; def g = f(1) + f(2); def nilq = nil?; def isq(k) = is_a?(k); def h(o) = o.f(3); end
class B < A; end
module M1; def f(x) = super + 100; end
module M2; end
def warm(o, n = 60) = n.times { o.g; o.h(o); o.nilq; o.isq(B); o.isq(A) }
def show(o) = p([o.g, o.h(o), o.nilq, o.isq(B), o.isq(A)])
a, b = A.new, B.new
warm(a); warm(b); show(a); show(b)
class A; def f(x) = x + 2; end
show(a); show(b); warm(a); show(a); show(b)
class B; def f(x) = super * 2; end
show(a); show(b); warm(b); show(b)
class B; remove_method :f; end
show(b); warm(b); show(b)
class B; include M2; end
show(b)
module M2; def f(x) = super + 1000; end
show(b); warm(b); show(b)
class B; prepend M1; end
show(b); warm(b); show(b)
module M1; remove_method :f; end
show(b)
module M1; def nil? = true; end
show(b); show(a)
module M1; undef_method :nil?; end
begin; show(b); rescue NoMethodError => e; p e.name; end
module M1; def nil? = super; end
module M1; def is_a?(k) = :no; end
show(b)
module M1; remove_method :is_a?; end
show(b)
# changes within the call itself
class C
  def go(n) = n.zero? ? 0 : (step(n) + step(n) + go(n - 1))
  def step(n)
    if n == 5
      C.class_eval { define_method(:step2) { |k| k } }
      C.class_eval "def step(n) = n * 10"
      1000
    else n end
  end
end
c = C.new
50.times { c.go(4) }
p c.go(9), c.go(9)
class C; def step(n) = 1; end
p c.go(9)
200.times { |i| C.class_eval "def step(n) = n + #{i}"; c.go(3) if i % 7 == 0 }
p c.go(9)
# private and public
class C; private def step(n) = 5; end
p c.go(2)
def ask(o) = (o.step(1) rescue :priv)
40.times { ask(c) }
p ask(c)
class C; public :step; end
p ask(c); 40.times { ask(c) }; p ask(c)
class C; private :step; end
p ask(c)
# new and initialize
class D; attr_reader :v; def initialize(v) = @v = v; end
class D2 < D; end
def mk(k, v) = k.new(v).v
60.times { mk(D, 1); mk(D2, 2) }
p mk(D, 1), mk(D2, 2)
class D; def initialize(v) = @v = v * 2; end
p mk(D, 1), mk(D2, 2)
def D2.new(v) = super(v + 1)
p mk(D, 1), mk(D2, 2); 60.times { mk(D, 1); mk(D2, 2) }; p mk(D2, 2)
class << D2; remove_method :new; end
p mk(D2, 2)
class D2; def initialize(v); super; @v += 0.5; end; end
p mk(D2, 2); 60.times { mk(D2, 2) }; p mk(D2, 2)
# class methods, extend
class E; def self.a = 1; def self.b = a + 1; end
class E2 < E; end
def eb(k) = k.b
60.times { eb(E); eb(E2) }
p eb(E), eb(E2)
module X; def a = super + 10; end
E2.extend X
p eb(E), eb(E2); 60.times { eb(E2) }
module X; def a = 7; end
p eb(E), eb(E2)
def E2.a = 70
p eb(E), eb(E2)
class << E2; remove_method :a; end
p eb(E), eb(E2)
class Module; def zork = 1; end
def z(k) = k.zork
60.times { z(E); z(Comparable) }
p z(E), z(Comparable)
class Class; def zork = 2; end
p z(E), z(Comparable)
class Object; def zork = 3; end
p z(E), z(Comparable), z(1), z("a")
60.times { z(E); z(Comparable); z(1); z("a") }
class Integer; def zork = 4; end
class String; def zork = 5; end
p z(E), z(Comparable), z(1), z("a"), z("a".b)
# loops and builtin names
def sm(a) = a.map { |x| x + 1 }
def ea(a) = (s = 0; a.each { |x| s += x }; s)
def ew(a) = (s = 0; a.each_with_index { |x, i| s += x * i }; s)
60.times { sm([1, 2]); ea([1, 2]); ew([1, 2]) }
p sm([1, 2]), ea([1, 2]), ew([1, 2])
class Array; alias old_each each; def each; old_each { |x| yield x + 1 }; self; end; end
p sm([1, 2]), ea([1, 2])
class Array; alias each old_each; end
p sm([1, 2]), ea([1, 2])
# ===
class K1; end
def cs(x) = case x when K1 then 1 when String then 2 else 3 end
60.times { cs(K1.new); cs("a"); cs(1) }
p cs(K1.new), cs("a"), cs(1)
def K1.===(o) = o == 1
p cs(K1.new), cs("a"), cs(1)
class << K1; remove_method :===; end
p cs(K1.new), cs("a"), cs(1)
# TracePoint on and off, and the code comes back
60.times { a.g }
n = 0
5.times { t = TracePoint.new(:call) { n += 1 }; t.enable { a.g }; a.g }
p n, a.g
# singleton of an object
o = A.new; 60.times { o.g }
def o.f(x) = 0
p o.g, A.new.g, a.g
o2 = B.new; o2.extend(Module.new { def g = super + 1 })
p o2.g, b.g
# refinement
module R; refine(A) { def f(x) = -x }; end
using R
p a.f(1), a.g
# method_missing
class Q; def method_missing(n, *a) = [n, a]; def respond_to_missing?(*) = true; end
def qq(q) = q.foo(1)
q = Q.new; 60.times { qq(q) }
p qq(q)
class Q; def foo(x) = x; end
p qq(q); 60.times { qq(q) }
class Q; remove_method :foo; end
p qq(q)
