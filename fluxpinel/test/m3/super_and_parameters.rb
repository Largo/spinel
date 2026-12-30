class A
  attr_reader :v
  def initialize(a, b = 2, *r, k: 5, **o, &blk) = (@v = [a, b, r, k, o, blk&.call])
  def opt(a, b = 7, c = nil, d = :s, e = 1.5, f = true) = [a, b, c, d, e, f]
  def dyn(a, b = a + 1, c = [a, b]) = [a, b, c]
  def kws(a, k:, l: 3, m: a) = [a, k, l, m]
  def rest(a, *b, c) = [a, b, c]
  def blk(a, &b) = b ? b.call(a) : :none
  def yl(a, b = 3) = yield(a, b)
  def re(s, x = 1)
    return nil unless s =~ /(\w+)-(\d+)/
    [$1, $2, $~[0], x]
  end
  def re2(s) = (s.match?(/z/) ? 1 : re(s))
  def esc(a, b = 2)
    l = -> { a += 1; b }
    l.call
    [a, b, binding.local_variables.sort]
  end
end
class B < A
  def initialize(a, b = 2, *r, k: 6, **o, &blk)
    super
    @w = 1
  end
  def opt(a, b = 8, c = 1) = super(a, b) + [c] + super(a) + super
  def dyn(a, b = 0)
    super(a).concat(super)
  end
  def kws(a, k: 1, **o) = [super, super(a, k: 9), super(a, k: k, l: 2)]
  def rest(*a) = super
  def blk(a, &b) = [super, super(a), super(a) { |x| x * 3 }, super(a, &nil)]
  def yl(a, b = 4) = super + super(a) { |x, y| x - y }
  def re(s, x = 2)
    s =~ /(.)/
    r = super
    [r, $1, super("q-9"), $1]
  end
  def esc(a, b = 1) = super
end
class C < B
  def opt(*) = super
  def kws(...) = super
  def yl(a, b = 5) = super
end
def t
  yield
rescue => e
  "#{e.class}: #{e.message}"
end
def round(o, i)
  r = []
  r << o.opt(i) << o.opt(i, 1) << o.opt(i, 1, 2)
  r << o.dyn(i) << o.dyn(i, 5)
  r << t { o.kws(i, k: 3) } << t { o.kws(i, k: 3, l: i) } << t { o.kws(i) } << t { o.kws(i, k: 1, z: 3) }
  h = { k: i, l: 2 }
  r << t { o.kws(i, **h) } << t { o.kws(i, h) }
  r << t { o.rest(i, 2) } << t { o.rest(i, 2, 3, 4) } << t { o.rest(i) }
  r << o.blk(i) << o.blk(i) { |x| x + 1 }
  r << o.yl(i) { |a, b| a * b } << o.yl(i, 2) { |a, b| a * b }
  r << t { o.yl(i) }
  r << o.re("ab-12") << $~ << o.re("nix") << o.re2("ab-1")
  r << o.esc(i) << o.esc(i, 9)
  r << t { o.opt } << t { o.dyn(1, 2, 3, 4) }
  r
end
[A, B, C].each do |k|
  out = nil
  60.times { |i| o = k.new(i, *([1] * (i % 4)), k: i, z: 1) { i }; out = [round(o, i), o.v] }
  p k; out.each { |x| x.each { |y| p y } }
end
class A
  def self.make(a, b = 1) = [self, a, b]
  def fz = "lit".frozen?
end
class B
  def self.make(a, b = 2) = super
  class << self
    def inherited(k)
      super
      ($i ||= []) << k.name
    end
  end
end
50.times { |i| $r = [B.make(i), C.make(i, 3)] }
p $r
module M
  def opt(a, *r) = [:m, super]
end
o = B.new(1)
f = ->(x) { x.opt(5) }
40.times { f.(o) }
p f.(o)
B.include M
p f.(o), B.ancestors.first(3)
A.class_eval { def opt(a, b = 1) = :new }
p f.(o) rescue p $!
B.prepend M
p f.(o) rescue p $!
def o.opt(a) = [:single, super]
p f.(o) rescue p $!
A.class_eval { undef_method :opt }
p f.(o) rescue p $!.class
