# super and super(...): what the parameters pass on, and the kept answers of the method above.

def try
  yield
rescue NoMethodError => e
  puts "#{e.class}: #{e.message[0, 26]} #{e.name}"
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end

class Base
  def req(a, b) = [:req, a, b]
  def opt(a, b = :base) = [:opt, a, b.is_a?(Hash) ? b.to_a : b]
  def rest(*a) = [:rest, a]
  def post(a, *r, z) = [:post, a, r, z]
  def kw(a, k: 1, l: 2) = [:kw, a, k, l]
  def kwreq(k:, l: 3) = [:kwreq, k, l]
  def kwrest(*a, **o) = [:kwrest, a.map { |x| x.is_a?(Hash) ? x.to_a : x }, o.to_a]
  def hash(h) = [:hash, h.to_a]
  def nokw(a, **nil) = [:nokw, a]
  def blk(a) = [:blk, a, block_given? ? yield(a) : nil]
  def all(a, b = 2, *c, d, e:, f: 6, **g, &h) = [a, b, c, d, e, f, g.to_a, h && h.call]
  def none = [:none]
end

class Sub < Base
  def req(a, b) = super
  def opt(a, b = :sub)
    b = :changed if a == 1
    super
  end
  def rest(*a)
    a << :more if a.size == 1
    super
  end
  def post(a, *r, z) = super
  def kw(a, k: 10, l: 20)
    k += 1
    super
  end
  def kwreq(k:, l: 30) = super
  def kwrest(*a, k: 5, **o) = super
  def hash(k: 1, l: 2) = super
  def nokw(a) = super
  def blk(a) = super
  def all(a, b = 20, *c, d, e:, f: 60, **g, &h) = super
  def none = super
end

s = Sub.new
2.times do |i|
  p s.req(1, 2), s.opt(1), s.opt(2), s.opt(2, 3), s.rest, s.rest(1), s.rest(1, 2, 3)
  p s.post(1, 2), s.post(1, 2, 3, 4)
  p s.kw(1), s.kw(1, k: 5), s.kw(1, l: i, k: 3)
  p s.kwreq(k: 1), s.kwreq(l: 2, k: 1)
  p s.kwrest(1, 2), s.kwrest(k: 1, z: 2), s.kwrest({ z: 1 })
  p s.hash, s.hash(l: 5)
  p s.nokw(1), s.blk(1), s.blk(2) { |x| x * 10 }
  p s.all(1, 2, e: 5), s.all(1, 2, 3, 4, 5, e: 5, f: 7, q: 8) { :h }
  p s.none
end
try { s.req(1) }
try { s.kwreq }
try { s.kwreq(k: 1, x: 2) }

# explicit arguments
class Sub2 < Base
  def req(a, b) = super(b, a)
  def kw(a, **o) = super(a + 1, k: a, l: o[:l])
  def kwreq(n) = n == 0 ? super(l: 1) : n == 1 ? super(k: 1, zz: 2) : super(k: n)
  def kwrest(*) = super(1, a: 1, b: 2)
  def hash = super(a: 1, "b": 2)
  def nokw(a) = a ? super(a) : super(1, k: 2)
  def rest(*a) = super(0, *a, 9)
  def opt(a, b) = super(a, k: b)
  def blk(a) = a == 0 ? super(a, &nil) : a == 1 ? super(a) { |x| x + 100 } : super(a, &:to_s)
  def none(a) = a ? super() : super(1)
  def all(h) = super(1, 2, **h)
end
t = Sub2.new
2.times do
  p t.req(1, 2), t.kw(1, l: 7), t.kwreq(5), t.kwrest, t.hash, t.nokw(3), t.rest(1, 2), t.opt(1, 2)
  p t.blk(0), t.blk(0) { 1 }, t.blk(1), t.blk(2), t.none(true), t.all({ e: 1, z: 2 })
end
try { t.kwreq(0) }
try { t.kwreq(1) }
try { t.nokw(nil) }
try { t.none(false) }

# the same keyword twice, a value that raises, and one that leaves
class Sub3 < Base
  def kw(a, k) = super(a, k: (return :left if k == 0; k), l: (raise "in value" if k == 1; 4))
end
p Sub3.new.kw(1, 0), Sub3.new.kw(1, 5)
try { Sub3.new.kw(1, 1) }

# a super in a block
class Pat
  def blk(a, k: 1) = [:blk, a, k]
end
class Pat2 < Pat
  def blk(a, k: 2)
    r = [1, 2].map { |i| a += i; k = i; super }
    r << [3].each_with_object([]) { |a, m| m << super }
    r
  end
end
p Pat2.new.blk(0)
p Pat2.new.blk(0, k: 9)

# define_method
class Def < Base
  define_method(:req) { |a, b| super(a, b + 1) }
  define_method(:none) { super }
  define_method(:kw) { |a, k: 3| super(a, k: k) }
  define_method(:blk) { |a, &b| super(a, &b) }
end
d = Def.new
2.times { p d.req(1, 2), d.kw(1), d.kw(1, k: 8), d.blk(1) { |x| -x }, d.blk(1) }
begin
  d.none
rescue RuntimeError => e
  puts e.class, e.message[0, 45]
end

# class methods, modules, and what changes after the call is warm
class Base
  def self.make(*a, k: 0) = [name, a, k]
  def self.inherited(c) = (@seen ||= []) << 1
end
class Sub
  def self.make(a, k: 1) = super
end
p Sub.make(1), Sub.make(1, k: 2), Class.new(Sub).make(3)

module Loud
  def req(a, b) = [:loud, super]
end
module Louder
  def req(a, b) = [:louder, super]
end
class Warm < Base
  def req(a, b) = [:warm, super]
end
w = Warm.new
3.times { w.req(1, 2) }
p w.req(1, 2)
Warm.include(Loud)
p w.req(1, 2)
Warm.prepend(Louder)
p w.req(1, 2)
w.extend(Loud)
p w.req(1, 2)
def w.req(a, b) = [:single, super]
p w.req(1, 2)
p Warm.new.req(1, 2)
class Base
  def req(a, b) = [:again, a, b]
end
p w.req(1, 2)
class Base
  undef_method :req
end
try { w.req(1, 2) }
class Base
  def req(a, b) = [:back, a, b]
end
p w.req(1, 2)
class Base
  remove_method :req
end
try { w.req(1, 2) }
class Object
  def req(*a) = [:object, a]
end
p w.req(1, 2)
class Object
  remove_method :req
end

# a method above that comes while the call runs
class Late
  def go(n) = [:late, n]
end
class Late2 < Late
  def go(n)
    if n == 1
      Late.class_eval { def go(n) = [:later, n] }
    end
    [super, super]
  end
end
p Late2.new.go(0), Late2.new.go(1), Late2.new.go(2)

# an alias keeps the name of the super
class Al < Base
  def rest(*a) = [:al, super]
  alias other rest
  alias_method :third, :rest
end
class Al2 < Al
  def other(*a) = [:al2, super]
end
2.times { p Al.new.other(1), Al2.new.other(1), Al2.new.third(2) }

# method_missing and respond_to_missing?
class Miss
  def method_missing(name, *a, **o, &b)
    return [name, a, o.to_a, b && b.call] if name.to_s.start_with?("dyn")
    super
  end
  def respond_to_missing?(name, priv = false) = name.to_s.start_with?("dyn") || super
end
m = Miss.new
2.times { p m.dyn_a(1, k: 2) { 3 }, m.respond_to?(:dyn_b), m.respond_to?(:other), m.respond_to?(:puts, true) }
begin
  m.other(1)
rescue NoMethodError => e
  puts e.name.inspect, e.args.inspect, e.message[0, 16]
end
class NoAbove
  def lone(a, k: 1) = super
  def lone2 = super(k: 1)
  def method_missing(n, *a, **o) = [:missing, n, a, o.to_a]
end
class NoAbove2
  def lone(a) = super
end
p NoAbove.new.lone(1), NoAbove.new.lone2
begin
  NoAbove2.new.lone(1)
rescue NoMethodError => e
  puts e.message[0, 26]
end

# initialize, and the builtin methods above
class Init
  attr_reader :v
  def initialize(a, k: 1) = @v = [a, k]
end
class Init2 < Init
  def initialize(a, k: 2, z: 3)
    super(a, k: k)
    @z = z
  end
end
class Init3 < Init
  def initialize(*, **) = super
end
class Init4
  def initialize(a) = super()
end
2.times { p Init2.new(1).v, Init2.new(1, z: 4, k: 5).v, Init3.new(7).v, Init3.new(7, k: 8).v, Init4.new(1).class }
Pt = Struct.new(:x, :y) do
  def initialize(x, y = 5) = super
  def to_s = "pt" + super[0, 9]
  def ==(o) = super && x == 1
end
KPt = Struct.new(:x, :y, keyword_init: true) do
  def initialize(x:, y: 6) = super
end
p Pt.new(1).to_a, Pt.new(1, 2).to_a, Pt.new(1).to_s, Pt.new(1) == Pt.new(1), Pt.new(2) == Pt.new(2)
p KPt.new(x: 1).to_a, KPt.new(x: 1, y: 2).to_a
class Arr < Array
  def push(*a) = super(*a, :end)
  def map = super { |x| [yield(x)] }
  def [](i) = super || :none
  def initialize(n) = super(n, 0)
end
a = Arr.new(2)
p a.push(1), a.map { |x| x.to_s }.first(2), a[0], a[9]
class Err < StandardError
  def initialize(msg = "default", code: 4)
    super(msg)
    @code = code
  end
  def message = super + " #{@code}"
end
try { raise Err }
try { raise Err.new("own", code: 5) }

# exceptions: the lines of the calls
class Trace
  def go(a, k: 1) = raise("deep")
end
class Trace2 < Trace
  def go(a, k: 2)
    super
  end
end
class Trace3 < Trace2
  def go(a, k: 3)
    super(a, k: k)
  end
end
begin
  Trace3.new.go(1)
rescue => e
  puts e.backtrace.map { |l| l[/:(\d+):/, 1] }.join(" ")
end

# protected and private methods above
class Vis
  private def pri(a) = [:pri, a]
  protected def pro(k: 1) = [:pro, k]
end
class Vis2 < Vis
  def pri(a) = super
  def pro(k: 2) = super
end
p Vis2.new.pri(1), Vis2.new.pro, Vis2.new.pro(k: 3)

# the keywords of a super keep their order for **rest, and a Hash stays the caller's
class Ord
  def go(b: 0, **o) = [b, o.to_a]
  def one(h) = h
end
class Ord2 < Ord
  def go(z, y) = super(z: z, b: 1, y: y)
  def one(h) = super
  def two(**o) = Ord.instance_method(:go).bind_call(self, **o)
end
p Ord2.new.go(1, 2)
h = { a: 1 }
p Ord2.new.one(h).equal?(h), Ord2.new.two(q: 1)

# a singleton class value, and Class.new
class Meta
  class << self
    def go(k: 1) = [self.name, k]
  end
end
class Meta2 < Meta
  class << self
    def go(k: 2) = super
  end
end
k3 = Class.new(Meta2) { def self.go(k: 3) = super }
p Meta2.go, Meta2.go(k: 5), k3.go
