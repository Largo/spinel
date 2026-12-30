# Arguments beside a splat: each runs once, after the receiver and after the
# arguments to its left, for one that leaves the expression too.
def f(x) = (puts "f#{x}"; x)
def m(a, *r, k: 0) = [a, r, k]
$t = { 1 => [5] }
$o = { k: 4 }
p m(f(0), *$t[f(1)], **$o)
def m2(a, b = f(9)) = [a, b]
p m2(f(0), *$t[f(1)])
def m3(a, k: f(9)) = [a, k]
p m3(*$t[f(1)])
def two(x) = (puts "two"; [x, x + 1])
class C1
  def initialize(c) = @c = c
  def m(a, *r, k: f(3)) = [a, r, k]
  def go = m(f(1), *(@c ? two(2) : nil))
  def g2 = m(f(1), *(@c && two(2)))
end
p C1.new(true).go, C1.new(nil).go, C1.new(true).g2
class K
  def each_of(*r) = yield(r)
  def pr(*r) = yield(r, 1)
  def re(*r, **k) = yield([r, k])
  def r2(a, *r) = yield([a, r])
end
class T
  def initialize = (@n = 0; @a = [7])
  def n = @n += 1
  def k = (@n += 1; @a = [@n, 9]; K.new)
  def m = k.each_of(*[@n]) { |r| r }
  def m1 = k.pr(*[@n]) { |a, b| [a, b] }
  def m2 = k.pr(n, *[@n]) { |a, b| [a, b] }
  def m3 = k.re(*[@n], @n) { |r| r }
  def m4 = k.re(*@a, **{ k: @n }) { |r| r }
  def m5 = k.each_of(*@a, @n) { |r| r }
  def m6 = k.r2("#{@n}", *@a) { |r| r }
end
t = T.new
p t.m, t.m1, t.m2, t.m3, t.m4, t.m5, t.m6
class U
  def initialize = (@i = 0; @a = [7])
  def n = @i += 1
  def all(*r) = r
  def m = [1, 2].map { |x| all(0, [n], *@a, (next :skip if x == 1; [x])) }
  def b = [1, 2].map { |x| all(0, { a: n }, *@a, (break [:b, @i] if x == 2; [x])) }
  def d(z) = (all(0, [n], *@a, [1 / z]) rescue @i)
  def go(x) = all(n, *[2], [x ? (return @i) : 3])
  def nx = [1, 2].map { |x| all(n, *[2], [(next @i if x == 1)]) }
  def kw = all(n, *[2], k: n)
  def kw2 = all(n, *[2], k: [n, n])
  def kw3 = all([n], *@a, "s#{n}": n)
  def kw4(h) = all(n, *[2], **h, z: n)
  def kw5(h) = all(n, *[2], **(n; h))
  def lit = all(n, *[2], [3, 4], { b: 1 }, "x#{@i}")
end
u = U.new
p u.m, u.b, u.d(0), u.d(1), u.go(true), u.go(false), u.nx, u.kw, u.kw2, u.kw3, u.kw4({ q: 1 }), u.kw5({ q: 1 }), u.kw5({}), u.lit
def pfx(x) = (puts "pfx#{x}"; "z")
class L
  attr_reader :c
  def initialize(c) = @c = c
  def a(l) = l.start_with?("#", c)
  def b(l) = l.start_with?("#", pfx(1))
  def d(l) = l.end_with?("#", pfx(1), pfx(2))
  def e(l) = l.end_with?(pfx(1), "#", pfx(2), c)
  def g(l) = l.start_with?((@q = "#"), (@q += "/"))
end
l = L.new("//")
["#ab#", "//x//", "none", "z"].each { |x| p l.a(x), l.b(x), l.d(x), l.e(x), l.g(x) }
