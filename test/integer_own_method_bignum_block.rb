# A method the program gives Integer runs on a big Integer held in a variable
# of any class with whatever call reaches it: with a block, a splat, a `**`,
# and with arguments it refuses.
module Own
  def yl(a) = yield(self + a)
  def bk(a, &blk) = blk.call(self + a)
  def maybe(a) = block_given? ? yield(self + a) : a
  def tag(s) = "#{s}#{self}"
  def via(s) = yield(tag(s), tag(s).size)
  def walk(depth, &blk)
    return blk.call(self) if depth == 0
    (self / 2).walk(depth - 1, &blk)
  end
  def steps(depth)
    yield self
    (self / 2).steps(depth - 1) { |v| yield v } if depth > 0
  end
  def digit_sum(base = 10)
    n = self
    s = 0
    while n > 0
      n, r = n.divmod(base)
      s += r
      yield r, s if block_given?
    end
    s
  end
  def all(a, b = a, *rest, sep: "-", **o, &blk) = [self, a, b, rest, sep, o, blk ? blk.call(a) : nil]
  def two(a, b) = [self, a, b]
  def key(a, k: 0) = [self, a, k]
  def careful
    yield self
  rescue ArgumentError => e
    "rescued #{e.message}"
  end
end
class Integer
  include Own
  def each = (yield 1; yield self; self)
end
class Box
  def initialize(v) = @v = v
  def each = (yield @v; self)
  def walk(d, &blk) = blk.call([@v, d])
  def all(*a, **k, &blk) = blk.call([a, k])
end

def try
  yield
rescue ArgumentError, NoMethodError => e
  [e.class, e.message]
end
def pass(x, &blk) = x.yl(1, &blk)
def out(x) = x.walk(1) { |v| return [:out, v] }

big = 2**70
x = [big, 5, nil][ARGV.size]
mix = [big, 7, Box.new("obj")]
arr = [1, 2, 3][0, 3 - ARGV.size]
opt = {k: 7}
triple = proc { |v| v * 3 }

# blocks
p x.yl(1) { |v| v + 1 }, x.bk(1) { |v| v + 1 }, x.maybe(1), x.maybe(1) { |v| v - 1 }
p x.yl(1, &triple), x.bk(1, &triple), x.yl(1, &:to_s), x.walk(2, &:itself)
p x.via("n") { |s, n| [s, n] }
seen = []
x.steps(2) { |v| seen << v }
p seen
c = 0
p x.digit_sum, x.digit_sum(16) { |_, s| c += s }, c, x.digit_sum { |r, s| break [r, s] if s > 9 }
p x.careful { |v| raise ArgumentError, "no #{v}" }, x.careful { |v| next v if v > 9; 0 }
p pass(big) { |v| v * 2 }, pass(3) { |v| v * 2 }, out(big), out(3)
mix.each { |m| m.each { |v| p v } }
p mix.map { |m| m.walk(1) { |v| [v] } }
mix.each { |m| m.all(1, k: 2) { p _1 } }

# a splat, keywords of a Hash
p x.all(*arr), x.all(0, *arr) { |v| v + 1 }, x.all(1, **opt), x.all(*arr, sep: "s", **opt)
p x.key(1, **opt), x.key(*arr.first(1), **opt), big.key(1, **opt)

# what the method refuses
p try { x.two(1) }, try { x.two(1, 2, 3) }, try { x.two(*arr) }, try { big.two(1) }
p try { x.key(1, z: 2) }, try { x.key }, try { x.all }

200.times { |i| x.all("s" * i, [i]) { |v| v.size == i or p :bad } }
