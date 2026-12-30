# Compiled code: a, b = x, y and a, b = v.

class T
  attr_reader :a, :b
  def initialize(x, y) = (@a, @b = x, y)
  def set(v); @a, @b = v; [@a, @b]; end
  def swap; @a, @b = @b, @a; self; end
end
def fibs(n) = (a, b = 0, 1; n.times { a, b = b, a + b }; a)
def un2(v) = (a, b = v; [a, b])
def un3(v) = (a, b, c = v; [a, b, c])
def val(v) = (x = (a, b = v); [x, a, b])
def val2(u, v) = (x = (a, b = u, v); [x, a, b])
def few = (a, b, c = 1, 2; [a, b, c])
def many = (a, b = 1, 2, 3; [a, b])
def one(v) = (a, = v; a)
def last(u, v) = (a, b = u, v)
def last2(v) = (a, b = v)
def same(v) = (v, w = v; [v, w])
def rot(a, b, c) = (a, b, c = b, c, a; [a, b, c])
def flt(a, b) = (a, b = b, a + b; [a, b])
def cond(v) = (if (a, b = v) then [a, b] else :no end)
def nested(v) = (a, (b, c) = v; [a, b, c])
def splat(v) = (a, *b = v; [a, b])
def spl2(v) = (a, b = *v; [a, b])
def order = (o = []; a, b = (o << 1; 1), (o << 2; 2); [o, a, b])
def clos = (a, b = 1, 2; f = -> { a, b = b, a }; f.(); [a, b])
def inblk(v) = v.map { |x| p1, p2 = x; [p2, p1] }
def outer(v) = (a = b = nil; v.each { |x| a, b = b, x }; [a, b])
class Ary2; def initialize(n) = @n = n; def to_ary = [@n, @n + 1]; end
class Ary3; def to_ary = nil; end
class Ary4; def to_ary = 3; end
class Sub < Array; end
def bad(v) = (un2(v) rescue [$!.class, $!.message])
def ex(v) = (a, b = v, raise("x"); a) rescue :r
vs = [[1, 2], [1], [], [1, 2, 3], nil, 5, "s", 1.5, :s, { a: 1 }, Ary2.new(4), Ary3.new, Sub.new([7, 8]), 1..2, [nil, true], [2.5, "x"]]
go = lambda {
  r = []
  r << fibs(30) << vs.map { |v| [un2(v), un3(v), val(v), one(v), last2(v), same(v), cond(v), splat(v), spl2(v)] }.inspect
  r << val2(1, 2) << few << many << last(1, 2) << rot(1, 2.0, "3") << flt(1, 2) << flt(1.5, 2) << flt("a", "b")
  r << nested([1, [2, 3]]) << order << clos << inblk([[1, 2], [3], 4]) << outer([1, 2, 3])
  r << bad(Ary4.new) << ex(1)
  t = T.new(1, "z"); t.swap; r << [t.a, t.b] << t.set([3, 4]) << t.set(5) << t.set(nil) << [t.a, t.b]
  r
}
60.times { go.call }
go.call.each { |x| puts x.inspect.gsub(/#<(\w+)[^>]*>/, '\1') }
def tk(e) = (k, v = e; "#{k}#{v}")
p({ a: 1, b: 2 }.map { |e| tk(e) }, { a: 1 }.each_with_index.map { |e, i| k, v = e; [k, v, i] })
def frz = (@q, @r = 1, 2)
o = Object.new.freeze
begin; o.instance_eval { @q, @r = 1, 2 }; rescue => e; p e.class; end
def poly(v) = (a, b = v; a + b)
100.times { poly([1, 2]) }; p poly([1.5, 2]), poly(["a", "b"]), poly([[1], [2]]), poly([1, 2])
def ens(v) = (a, b = v; begin; a, b = b, a; ensure; a, b = [b, a]; end; [a, b])
p ens([1, 2])
i, j = 0, 10
while i < j do i, j = i + 1, j - 1 end
p [i, j]
def wl(n) = (i, a, b = 0, 0, 1; while i < n; a, b, i = b, a + b, i + 1; end; a)
50.times { wl(3) }; p wl(90), wl(100)
