class A
  [1, 2].each { |i| define_method("m#{i}") { |x| x + i } }
  v = [3]
  define_method(:val) { v }
  define_method(:early) { |x| return :neg if x < 0; x * 2 }
  define_method(:who) { [self.class, __method__] }
  define_method(:two) { |a, b| [a, b, @z] }
  define_method(:up) { |x| super(x) } rescue 0
  def initialize = (@z = 9)
  def self.mk(n) = define_method(n) { |*a, k: 1, &b| [a, k, b&.call] }
  mk :rest
end
class B < A
  define_method(:val) { super() + [4] }
  define_method(:m1) { |x| super(x) * 10 }
end
a = A.new; b = B.new
r = nil
200.times { |i| r = [a.m1(i), a.m2(i), a.val, a.early(i - 100), a.who, a.two(i, 2), b.val, b.m1(3), b.who, a.rest(1, k: 2) { 5 }] }
p r
begin; a.m1; rescue ArgumentError; p $!.message; end
begin; a.two(1); rescue ArgumentError; p $!.message; end
sq = lambda { |x| return x * x; 5 }
sl = ->(x, y) { next x if y; -x }
s = 0
200.times { |i| s += sq.call(i) + sq.(i) + sl.call(i, i.odd?) }
p s
begin; sq.call; rescue ArgumentError; p $!.message; end
h = (1..50).to_h { |i| [i, i.to_s] }
p h.map { |k, v| k + v.size }.sum, h.sum { |k, v| k * v.size }, h.select { |k, v| v.size == 1 }.size, h.min_by { |k, v| -k }
p h.each_with_object([]) { |(k, v), acc| acc << k if v.size == 1 }.sum
p h.inject(0) { |t, (k, v)| t + k }
p (1..100).inject { |x, y| x + y }, (1..100).each_slice(3).map { |x, y| y || x }.sum
def brk(a) = a.each_with_index { |x, i| return [x, i] if x > 60 }
p brk((1..100).to_a)
p h.each { |k, v| break v if k == 45 }
p (1..60).sort_by { |x| -x }.first, h.sort_by { |k, v| v }.first
x = 0
100.times { x += 1; redo if x == 50 }
p x
def lam_ret = [1, 2, 3].map(&->(v) { return v * 2 })
p lam_ret
class C; def to_s = "c"; def <=>(o) = 0; def ==(o) = true; def hash = 1; def eql?(o) = true; def each = 3.times { yield _1 }; include Enumerable; def coerce(o) = [o, 1]; end
z = Array.new(100) { C.new }
p "#{z.first}", z.uniq.size, z.first.to_a, z.map(&:to_s).uniq, z.first.map { |q| q + 1 }, z.first.sum { _1 * 2 }
def kw(a, k: 0) = [a, k]
def opt(a, b = 2, *c) = [a, b, c]
p (1..100).map { |i| [send(:kw, i, k: i), send(:opt, i), method(:kw).call(i, k: 3), method(:opt).call(1, 2, 3)] }.last
def bl = yield(1, 2)
p (1..100).map { |i| [send(:bl) { |x, y| x + y + i }] }.last
def deep(n) = n.zero? ? 0 : 1 + [n].sum { |v| deep(v - 1) }
p deep(500)
def inf(n) = [n].each { |v| send(:inf, v + 1) }
# (on the smaller stack of a Fiber: a run under GC stress marks all of it at each allocation)
Fiber.new do
  inf(0)
rescue SystemStackError
  p :deep
end.resume
def gen = Enumerator.new { |y| 100.times { |i| y << i } }
p gen.lazy.map { |v| v * 2 }.select(&:positive?).first(3), gen.each_slice(7).map(&:sum).sum
e = gen; 60.times { e.next }; p e.next
p [3, 1, 2].sort { |x, y| y <=> x }, (1..80).to_a.sort { |x, y| y <=> x }.first(2)
p (1..100).each_with_object({}) { |i, hh| (hh[i % 3] ||= []) << i }.transform_values { |v| v.sum }
pr = proc { |a, b| [a, b] }
p (1..100).map { |i| [pr.call(i), pr.call([i, 2]), pr.yield(i, 2, 3)] }.last
