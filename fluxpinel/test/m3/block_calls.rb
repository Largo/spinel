# Calls of blocks, Procs and lambdas by the count of their arguments, and the calls that hold back when the program
# changes Proc#call, block_given? or instance_exec after the call site is warm.

def err
  r = yield
  "no error: #{r.inspect}"
rescue NoMethodError => e
  "#{e.class} #{e.name}"
rescue Exception => e
  "#{e.class}: #{e.message}"
end

def show(tag, v) = puts("#{tag}: #{v.inspect}")

def y0; yield; end
def y1(a); yield a; end
def y2(a, b); yield a, b; end
def y3(a, b, c); yield a, b, c; end

class Pair
  def initialize(a, b); @a = a; @b = b; end
  def to_ary = [@a, @b]
  def inspect = "pair"
end
class NoPair
  def to_ary = nil
  def inspect = "nopair"
end
class BadPair
  def to_ary = 5
end
class Row < Array; end

20.times do |i|
  puts "-- counts" if i == 19
  r = []
  r << y0 { 1 } << y0 { |a| a } << y0 { |a, b| [a, b] }
  r << y1(1) { 2 } << y1(1) { |a| a } << y1(1) { |a, b| [a, b] }
  r << y1([1, 2]) { |a| a } << y1([1, 2]) { |a, b| [a, b] } << y1([1, 2, 3]) { |a, b| [a, b] } << y1([1]) { |a, b| [a, b] }
  r << y1([]) { |a, b| [a, b] } << y1([[1, 2], 3]) { |a, b| [a, b] }
  r << y2(1, 2) { 3 } << y2(1, 2) { |a| a } << y2(1, 2) { |a, b| [a, b] } << y2(1, 2) { |a, b, c| [a, b, c] }
  r << y2([1, 2], 3) { |a, b| [a, b] } << y3(1, 2, 3) { |a, b| [a, b] }
  r << y1(Row.new([7, 8])) { |a, b| [a, b] } << y1(Row.new([7, 8])) { |a| a.class }
  r << y1(Pair.new(5, 6)) { |a, b| [a, b] } << y1(Pair.new(5, 6)) { |a| a } << y1(NoPair.new) { |a, b| [a, b] }
  r << y1({ a: 1 }) { |a, b| [a, b].size } << y1(nil) { |a, b| [a, b] } << y1("s") { |a, b| [a, b] } << y1(1..2) { |a, b| [a, b] }
  r << y1([1, 2]) { _1 } << y1([1, 2]) { [_1, _2] } << y2(3, 4) { _1 } << y2(3, 4) { [_1, _2] } << y0 { _1 } << y1(9) { [_1, _2] }
  r << y1([1, [2, 3]]) { |a, (b, c)| [a, b, c] } << y1([1, 2, 3]) { |a, *b| [a, b] } << y1([1, 2]) { |a, b = 5| [a, b] }
  r << y1([1, 2]) { |a, | a } << y1([1, 2]) { |*a| a } << y1(1) { |a, b = (a + 1)| [a, b] } << y2(1, 2) { |a; b| [a, b] }
  puts r.map(&:inspect) if i == 19
end
puts err { y1(BadPair.new) { |a, b| a } }

puts "-- lambdas"
l0 = lambda { 0 }
l1 = lambda { |a| a }
l2 = lambda { |a, b| [a, b] }
ln = -> { [_1, _2] }
20.times do |i|
  r = [y0(&l0), y1(1, &l1), y2(1, 2, &l2), y1([1, 2], &l1), err { y1(1, &l2) }, err { y0(&l1) },
       err { y2(1, 2, &l1) }, err { y1(1, &l0) }, l0.call, l0.(), l1.call(4), l1.([4, 5]), l1[4], l1 === 4, l1.yield(4), l2.(1, 2), ln.(3, 4),
       err { l0.call(1) }, err { l1.call }, err { l1.call(1, 2) }, err { l2.([1, 2]) }, err { ln.(1) }, err { l1[] }]
  r.each { |x| p x } if i == 19
end

puts "-- procs"
p0 = proc { 0 }
p1 = proc { |a| a }
p2 = proc { |a, b| [a, b] }
pk = proc { |a, k: 1, **o| [a, k, o.size] }
pb = proc { |a, &b| b ? b.call(a) : a }
20.times do |i|
  r = [p0.call, p0.(1, 2), p1.call, p1.(1, 2), p1.([1, 2]), p2.(1), p2.([1, 2]), p2.([1, 2], 3), p2[[1, 2, 3]], p2.yield([4, 5]), p2 === [6, 7],
       pk.(1, k: 2), pk.(1, z: 2), pk.call([1, 2]), pb.call(3) { |x| x * 2 }, pb.(3), p2.(Pair.new(1, 2)), p2.(Row.new([1, 2])),
       p1.call(a: 1).size, p1.(*[1, 2]), p1.call(*[], **{})]
  r.each { |x| p x } if i == 19
end

puts "-- jumps"
def nx = y1(1) { |a| next a + 1 if a == 1; 5 }
def br = [1, 2, 3].each { |a| break a * 10 if a == 2 }
def rt; y1(1) { |a| return a + 5 }; :no; end
def rd; n = 0; y1(1) { |a| n += 1; redo if n < 3; [a, n] }; end
def pr_ret; pr = proc { return 7 }; pr.call; 8; end
def la_ret; l = -> { return 7 }; l.call; 8; end
def mk_ret = proc { return 1 }
def mk_brk = proc { break 1 }
20.times do |i|
  r = [nx, br, rt, rd, pr_ret, la_ret, err { mk_ret.call }, err { mk_brk.call }, -> { break 3; 4 }.call, proc { next 6; 4 }.call]
  p r if i == 19
end
def redo_keeps(a) = yield(a)
n = 0
p(redo_keeps([1, 2]) { |a, b| n += 1; a += 1; redo if n < 3; [a, b, n] })

puts "-- define_method"
class D
  define_method(:d0) { :d0 }
  define_method(:d1) { |a| [a, @v] }
  define_method(:d2) { |a, b| [a, b, self.class] }
  define_method(:dn) { [_1, _2] }
  define_method(:db) { |a, &b| b ? b.call(a) : block_given? }
  define_method(:dr) { |a| return a if a; :none }
  define_method(:dl, lambda { |a| a })
  define_method(:dk) { |a, k: 2| [a, k] }
  define_method(:dm, instance_method(:d1))
  define_method(:to_s) { "d(#{super().class})" }
  private define_method(:dp) { :private }
  define_method(:call_dp) { dp }
  def initialize; @v = :v; end
  def plain(a) = [:plain, a]
end
class E < D
  define_method(:d1) { |a| [:e, super(a)] }
  define_method(:plain) { |a| [:e, super(a)] }
  define_singleton_method(:sing) { |a| [a, self] }
end
d = D.new
e = E.new
20.times do |i|
  r = [d.d0, d.d1(1), d.d1([1, 2]), d.d2(1, 2), d.dn(1, 2), d.db(1), d.db(1) { |x| x + 1 }, d.dr(3), d.dr(nil), d.dl(1), d.dk(1), d.dk(1, k: 3), d.dm(1),
       d.to_s, d.call_dp, e.d1(1), e.plain(2), E.sing(1), err { d.dp }, err { d.d0(1) }, err { d.d1 }, err { d.d1(1, 2) }, err { d.d2([1, 2]) }, err { d.dn(1) }]
  r.each { |x| p x } if i == 19
end

puts "-- block_given?"
class G
  def g = block_given?
  def gb = [1].map { block_given? }.first
  def gp = proc { block_given? }.call
  def gx = instance_exec { block_given? }
  def self.s = block_given?
  define_method(:gd) { block_given? }
end
class String; def given_ = block_given?; end
class Integer; def given_ = block_given?; end
module Mo; def self.m = block_given?; end
def top_given = block_given?
g = G.new
all = lambda do
  [g.g, g.g {}, g.gb, g.gb {}, g.gp, g.gp {}, g.gx, g.gx {}, G.s, G.s {}, g.gd {}, "".given_, "".given_ {}, 1.given_ {}, Mo.m, Mo.m {}, top_given, top_given {},
   g.g(&nil), g.g(&:x)]
end
20.times { all.call }
p all.call
class G; def block_given? = :own; end
p all.call
class G; remove_method :block_given?; end
p all.call
class G; def self.block_given? = :sown; end
p all.call
class G; class << self; remove_method :block_given?; end; end
class String; def block_given? = :string; end
p all.call
class String; remove_method :block_given?; end
class G; undef block_given?; end
p err { g.g }, err { g.gb }, G.s, top_given
class Bare < BasicObject
  def g = block_given?
  def method_missing(n, *) = [:missing, n]
end
p Bare.new.g

puts "-- instance_exec"
class X
  def initialize(v) = @v = v
  def run(*a, &b) = instance_exec(*a, &b)
  def ev(&b) = instance_eval(&b)
  def one(a, &b) = instance_exec(a, &b)
end
x = X.new(4)
lx = ->(a) { [a, @v] }
20.times do |i|
  r = [x.run { @v }, x.run(1) { |a| [a, @v] }, x.run(1, 2) { |a, b| [a, b, @v] }, x.run([1, 2]) { |a, b| [a, b] }, x.ev { @v }, x.ev { |o| o.equal?(self) },
       x.ev { |o, z| [o.class, z] }, x.one(2) { [_1, @v] }, x.one(3, &lx), err { x.run(1, 2, &lx) }, err { x.run(&lx) }, x.instance_exec(5) { |a| a + @v },
       err { x.instance_eval }, err { x.instance_exec }]
  r.each { |z| p z } if i == 19
end
x.instance_exec { def only_x = :only_x }
p x.only_x, X.new(1).respond_to?(:only_x)
class X; def instance_exec(*a) = [:mine, a]; end
p x.run(1) { 2 }, x.instance_exec(5) { |a| a }
class X; remove_method :instance_exec; end
p x.one(1) { |a| a + @v }
class X; undef instance_eval; end
p err { x.ev { 1 } }
y = X.new(8)
def y.instance_exec(*) = :singleton
p y.one(1) { 1 }, x.one(1) { 1 }

puts "-- send"
class S
  def b(*a) = [a, yield(1)]
  def k(a, k: 0) = [a, k, block_given?]
  private def pv(a = 0) = [:pv, a, block_given?]
  protected def pt = :pt
  def self.c(a) = [a, block_given?]
  def sends = [send(:pv) {}, __send__(:pt), self.send(:pv, 1)]
end
s = S.new
20.times do |i|
  r = [s.send(:b) { |a| a }, s.public_send(:b, 2) { |a| a }, s.__send__(:b, 1, 2) { |a| a }, s.send(:k, 1, k: 2) {}, s.public_send(:k, 1, k: 2), s.send(:pv) {}, s.send("pv", 3),
       err { s.public_send(:pv) {} }, err { s.public_send(:pt) }, err { s.send(:none) {} }, S.send(:c, 1) {}, S.public_send(:c, 2), s.sends]
  r.each { |z| p z } if i == 19
end

puts "-- match registers"
def under(s)
  s =~ /b/
  r = yield(s)
  [r, $~ && $~[0]]
end
def outer
  "xyz" =~ /y/
  a = under("abc") { |q| q }
  b = under("abc") { |q| q =~ /c/; $~[0] }
  c = under("abc") { |q| $~ && $~[0] }
  [a, b, c, $~[0]]
end
20.times { outer }
p outer

puts "-- Proc#call changed"
q = proc { |a| [:body, a] }
calls = lambda { [q.call(1), q.(2), q[3], q.yield(4), q === 5] }
20.times { calls.call }
p calls.()
def q.call(a) = [:singleton, a]
p calls.()
q = proc { |a| [:body, a] }
module Loud; def call(*a) = [:loud, super]; end
class Proc; prepend Loud; end
p q.call(1), q.(2), q[3]
class Proc; def [](*a) = [:aref, a]; end
p q[1], q.yield(2)
module Quiet
  refine Proc do
    def yield(*a) = [:refined, a]
  end
end
def warm_yield(q) = q.yield(7)
20.times { warm_yield(q) }
using Quiet
p q.yield(1), warm_yield(q)
class Proc; undef ===; end
p err { q === 1 } =~ /NoMethodError/ ? :undef : (q === 1).class
