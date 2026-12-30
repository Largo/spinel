# Keywords to a block, a lambda, a body of define_method and the method of a send go to the parameters with no Hash
# between; a callee that takes other names, or none, gets what CRuby gives it.
def y0 = yield(a: 1)
def y1(v) = yield(v, a: 1, b: v)
def ys(h) = yield(**h)
def msg
  yield
rescue ArgumentError, NoMethodError => e
  "#{e.class}: #{e.message}"
end

2.times do |round|
  p y0 { |a:| a }, y0 { |a: 5, b: 6| [a, b] }, y0 { |a: 5, **r| [a, r.size] }, y0 { |**r| r.keys }
  p y1(3) { |x, a:, b:| [x, a, b] }, y1(4) { |x, b:, a:| [x, a, b] }, y1(5) { |x, y = 7, *z, a:, b: 2| [x, y, z, a, b] }
  # no parameter for the keywords: a Hash is the last argument
  p y0 { |h| h.keys }, y1(3) { |x, h| [x, h.values] }, y1(3) { |x| x }, y0 { 9 }, y0 { _1.size }
  # an Array is not spread when keywords come with it
  p y1([1, 2]) { |x, y, a:, b:| [x, y, a, b] }, y1([1, 2]) { |x, a:, b:| [x, a, b] }, y1([1, 2]) { |(x, y), a:, **| [x, y, a] }
  puts msg { y0 { |b:| b } }, msg { y1(1) { |x, a:| x } }, msg { y1(1) { |x, a:, c:, **| x } }
  p ys({ a: 1 }) { |a:| a }, ys({}) { |a: 2| a }, ys({}) { |*r| r }
  # a default sees the parameters before it, and is evaluated only when it is needed
  p y1(2) { |x, a:, b:, c: (a + b), d: raise("no")| [c, d] } rescue p $!.message
  l = nil
  y0 { |a:, b: 2| l = -> { [a += 1, b] } }
  p l.call, l.call

  la = ->(x, k: 1, **o) { [x, k, o.to_a] }
  pr = proc { |x, y, k: 1| [x, y, k] }
  p la.call(1, k: 2), la.(1, k: 2, z: 3), la[1, z: 1], la.yield(1, k: 3), (la.===(1)), la.curry.(4)
  p pr.call(1, k: 2), pr.call([1, 2], k: 2), pr.(1, 2, 3, k: 4), pr.call([1, 2]), pr.yield(k: 1)
  puts msg { la.call(k: 2) }, msg { la.call(1, 2, k: 2) }, msg { ->(k:) { k }.call(j: 1) }, msg { ->(k:) { k }.call(j: 1, k: 2) }
  p ->(k:, &b) { b.call(k) }.call(k: 3) { |x| x * 2 }
end

class Defined
  define_method(:kw) { |a, b: 2, **o| [a, b, o.to_a, self.class] }
  define_method(:req) { |k:| return k; 0 }
  define_method(:blk) { |k:, &b| b ? b.call(k: k) : k }
  define_method(:rest) { |*r| r.map(&:class) }
  define_method(:pm, &->(x, k: 0) { [x, k] })
  def self.build(n) = define_method(n) { |by: n| [n, by] }
  build :one
  build :two
  def defd(a, k: 1) = [a, k]
  def load(a, k: 1) = [:load, a, k]
  alias aliased defd
  alias binding defd
  private def hid(k:) = k
  protected def prot(k:) = k
  def ask(o) = [send(:hid, k: 1), o.send(:prot, k: 2), (o.public_send(:hid, k: 3) rescue "private")]
  attr_accessor :acc
end
class Under < Defined
  define_method(:kw) { |a, b: 3, **o| super(a, b: b, **o) + [:under] }
  define_method(:req) { |k:| super(k: k + 1) }
  def pm(x, k: 9) = super(x, k: k)
  def defd(a, k: 2) = super
end
d = Defined.new
u = Under.new
2.times do
  p d.kw(1, b: 3), d.kw(1, c: 3), d.kw(1), u.kw(1, z: 4), d.req(k: 5), u.req(k: 5)
  p d.blk(k: 1), d.blk(k: 2) { |k:| k + 1 }, d.rest(a: 1), d.rest(1, a: 1), d.pm(1, k: 2), u.pm(1), u.pm(1, k: 3), d.one, d.two(by: 1)
  puts msg { d.req }, msg { d.req(j: 1) }, msg { d.req(1, k: 1) }, msg { d.kw(b: 1) }
  p d.send(:defd, 1, k: 2), d.__send__(:defd, 1, k: 3), d.public_send(:kw, 1, b: 5), u.send(:defd, 4, k: 5), d.send("defd", 1, k: 6)
  p d.send(:load, 1, k: 2), d.send(:aliased, 1, k: 2), d.send(:send, :defd, 1, k: 7), d.ask(Defined.new)
  p d.send(:binding, 1, k: 2)
  p msg { d.public_send(:hid, k: 1) }[/\A\w+: private method/], msg { d.send(:nope, k: 1) }[/\A\w+: undefined method/]
  h = { b: 8 }
  p d.kw(1, **h), d.send(:kw, *[1], **h), d.send(:defd, *[2], k: 3)
end

# a change after the node is warm
def warm(o) = [o.kw(1, b: 2), o.send(:defd, 1, k: 2)]
2.times { p warm(d) }
s = Defined.new
def s.defd(a, k: 1) = [:single, k]
p warm(s), warm(d)
class Defined
  define_method(:kw) { |a, h = {}, **k| [:new, a, k.size] }
  def defd(*a, **k) = [:later, a, k.size]
end
p warm(d), warm(s)
class Sender
  def send(*a, **k) = [:own, a, k.size]
  def defd(k:) = k
end
def snd(o) = o.send(:defd, k: 1)
p snd(Sender.new), snd(d)
class Sender
  remove_method :send
end
p snd(Sender.new)
class Miss
  def method_missing(n, *a, **k) = [n, a, k.size]
  def respond_to_missing?(*) = true
end
p snd(Miss.new), Miss.new.defd(1, k: 2)
class NoSend
  undef_method :send
  def defd(k:) = k
end
p((snd(NoSend.new) rescue $!.class))

# a call of a Proc after the program gave Proc a call
def pc(x) = x.call(k: 1)
def given(&b) = b.call(k: 1)
2.times { p pc(->(k:) { k }), given { |k:, z: 2| [k, z] } }
class Proc
  alias old_call call
  def call(*a, **k) = [:mine, k.size]
end
p pc(->(k:) { k }), given { |k:| k }
class Proc
  alias call old_call
end
p pc(->(k:) { k }), given { |k:| k }

# break, next, return and redo leave as ever
def leave = [1, 2].each { |x| y0 { |a:| return [x, a] } }
n = 0
p leave, y0 { |a:| next a + 1; 0 }, y0 { |a:| break a + 2 }, (y0 { |a:| n += 1; redo if n < 3; [n, a] })
def line
  yield(a: 1,
        b: 2)
end
begin
  line { |a:, b:| raise "here" }
rescue => e
  p e.backtrace.first(3).map { |x| x[/:(\d+)/, 1].to_i - __LINE__ }
end
begin
  d.send(:req,
         j: 1)
rescue ArgumentError => e
  p e.message
end
