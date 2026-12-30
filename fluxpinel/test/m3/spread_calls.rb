# Calls whose arguments are counted at run time: *a, **h, ... and what they hand to each kind of callee.

def try
  yield
rescue NoMethodError => e
  puts "#{e.class}: #{e.name}"
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message[0, 60]}"
end
def flat(x) = x.is_a?(Hash) ? x.to_a : x.is_a?(Array) ? x.map { |y| flat(y) } : x

class T
  def req(a, b) = [a, b]
  def opt(a, b = 2, *r) = [a, b, r]
  def all(*a) = flat(a)
  def kw(a = 0, k: 1, l: 2) = [a, k, l]
  def kreq(k:) = k
  def rest(*a, **o) = [flat(a), o.to_a]
  def krest(k: 1, **o) = [k, o.to_a]
  def nokw(a, **nil) = a
  def blk(*a, **o) = yield(*a, **o)
  def fwd(...) = rest(...)
  def fwd1(a, ...) = rest(a, 0, ...)
  def fwdkw(...) = kw(...)
  def fwdreq(...) = req(...)
  def fwdblk(...) = blk(...)
  def anon(*, **, &) = rest(*, **, &)
  def anonb(*, **, &) = blk(*, **, &)
  def named(*r, **k, &b) = rest(*r, **k, &b)
  def lits(*, **) = [[*], [1, *, 2], { ** }.to_a, { a: 1, ** }.to_a]
  def last(*a, z) = [a, z]
  attr_writer :wr
  def []=(*a, v)
    @set = [a, v]
    :ignored
  end
  attr_reader :set
end

t = T.new
none, one, two, big = [], [1], [1, 2], (1..40).to_a
e, h, h2, sk = {}, { k: 5 }, { k: 6, l: 7 }, { "s" => 1, k: 2 }
3.times do
  p t.req(*two), t.req(1, *one), t.req(*one, *one), t.req(*one, 5), t.req(*none, *two, *none)
  p t.opt(*one), t.opt(*two), t.opt(*two, *two), t.opt(0, *none), t.all(*big).size, t.all(*big, *big, 1).sum, t.all(*big[0, 21], *two).size
  p t.kw(**h), t.kw(**h2), t.kw(1, **h), t.kw(*one, **h2), t.kw(*one, k: 9), t.kw(k: 1, **h), t.kw(**h, k: 1), t.kw(**e), t.kw(*none, **e)
  p t.kw(**h, **h2), t.kw(**h2, **h), t.kw(**nil), t.kreq(**h)
  p t.rest(**h), t.rest(*two, **sk), t.rest(a: 1, **sk, k: 3), t.rest(**e), t.rest(e), t.rest(*[e]), t.rest(*[h]), t.rest("x" => 1, **h)
  p t.krest(**h2), t.krest(l: 1, **h, m: 2), t.krest(**sk.reject { |k, _| k.is_a?(String) })
  p t.all(**h), t.all(*one, **h), t.all(**e), t.all(1, k: 1, **e), t.nokw(*one), t.last(*two), t.last(*one), t.last(1, **h).size
  p t.blk(1, 2, k: 3) { |*a, **o| [a, o.to_a] }, t.blk([1, 2]) { |a, b| [a, b] }, t.blk(1) { |a, k: 4| [a, k] }, t.blk { |*a, **o| [a, o.size] }
  p t.fwd, t.fwd(1), t.fwd(1, k: 2), t.fwd(k: 2), t.fwd1(1), t.fwd1(1, 2, z: 3), t.fwdkw(3, l: 4), t.fwdkw, t.fwdreq(1, 2), t.fwdblk(1, 2) { |a, b| b }
  p t.anon, t.anon(1), t.anon(1, k: 2), t.anon(k: 2), t.anonb(4) { |a| a }, t.named, t.named(1, k: 2), t.named(*two, **h2)
  p t.lits, t.lits(5, 6, b: 7), [*none, *one], [*nil], { **h, **e }.to_a
  p (t[*two] = 9), t.set, (t[1, *two] = 8), t.set, (t.wr = *two)
  p t&.req(*two), t.send(:req, *two), t.public_send(:kw, *one, **h), t.method(:kw).call(*one, **h)
end

# values that are no Array and no Hash
class Lists
  def initialize(a) = @a = a
  def to_a = @a
end
class Keys
  def initialize(h) = @h = h
  def to_hash = @h
end
p t.all(*Lists.new([1, 2])), t.all(*(1..3)), t.all(*nil), t.all(*"s"), t.all(*{ a: 1 }), t.all(0, *Lists.new([3]), 4)
p t.kw(**Keys.new({ k: 4 })), t.kw(l: 1, **Keys.new({ k: 4 })), t.rest(**Keys.new({ "x" => 1 })), t.kw(**Keys.new({}))
try { t.all(*Lists.new(5)) }
try { t.kw(**5) }
class SubA < Array; end
class SubH < Hash; end
p t.all(*SubA.new([1, 2])), t.kw(**SubH.new.merge!({ k: 3 })), t.all(*Struct.new(:a, :b).new(1, 2))

# errors
try { t.req(*one) }
try { t.req(*big) }
try { t.kw(**{ zz: 1 }) }
try { t.kw(k: 1, **{ zz: 1, yy: 2 }) }
try { t.kreq(**e) }
try { t.nokw(1, **h) }
try { t.fwdreq(1) }
try { t.fwdkw(nope: 1) }
try { t.nothing(*two, **h) }

# the callee has a Hash and an Array of its own
class T
  def grow(*a, **o)
    a << :more
    o[:more] = 1
    [a.size, o.size]
  end
  def keep(o) = o.equal?($h)
  def keepr(*a) = a.last.equal?($h)
end
$h = { k: 1 }
p t.grow(*two, **h), two, h.to_a, t.keep($h), t.keepr(*[$h]), t.keepr(**$h)
three = [1, 2, 3]
p t.all(*three, (three << 4; 5)), t.all((three.clear; 0), *three), t.all(*three, *(three << 6; three))
hh = { a: 1 }
p t.rest(**hh, b: (hh[:c] = 3)), t.rest(**hh)

# the order of the evaluation, a jump and an exception on the way
def say(x) = (print x, " "; x)
p t.rest(*[say(1)], say(2), *[say(3)], a: say(4), **{ b: say(5) }, c: say(6))
def leave(t) = [1, 2].each { |x| t.rest(*[1], a: 1, **(return :left if x == 1; {})) }
p leave(t), [1, 2].map { |x| t.rest(x, *(next :next if x == 1; [3])) }
try { t.rest(*[1], **(raise ArgumentError, "on the way")) }

# builtin callees
p [1, 2, 3].values_at(*[0, 2]), [3, 1].push(*two), "%d-%d" % two, format("%d %s", *two), [1, 2, 3].first(*one), [[1, 2]].map { |x| x.sum(*none) }
p Struct.new(:k, :l, keyword_init: true).new(**h2).to_a, [1, 2].each_slice(*one).to_a, "a,b".split(*[","]), Array.new(*two), Hash.new(*one)[0]
puts(*two)
p(*none)
p(*two)

# new, define_method, a lambda, a block and method_missing
class N
  attr_reader :v
  def initialize(a = 0, *r, k: 1, **o) = @v = [a, r, k, o.to_a]
  def self.make(...) = new(...)
  def self.make2(*a, **o, &b) = new(*a, **o, &b)
  define_method(:dm) { |a, *r, k: 1, **o| [a, r, k, o.to_a] }
  def method_missing(n, *a, **o) = [n, a, o.to_a]
  def pass(...) = unknown(...)
end
l = ->(a, b = 2, k: 3) { [a, b, k] }
2.times do
  p N.new(*two, **h2).v, N.make(1, k: 2, z: 3).v, N.make2(*two).v, N.make2.v, N.make.v
  n = N.new
  p n.dm(*two, **h2), n.dm(1, **e), n.zork(*two, **h), n.pass(1, k: 2), n.pass
  p l.call(*one), l.(*two, **h), l[*one], proc { |a, b| [a, b] }.call(*one), n.instance_exec(*two) { |a, b| [a, b] }
end

# super
class P
  def go(*a, k: 0, **o) = [a, k, o.to_a]
  def fix(a, b) = [a, b]
  def ini(...) = go(...)
end
class C < P
  def go(*a, k: 1, **o) = super
  def fix(*a) = super(*a)
  def ini(...) = super(...)
end
class C2 < P
  def go(*, **) = super
  def fix(*) = super
  def ini(...) = super
end
class C3 < P
  def go(a, b = 5, *r, z, k: 7, m: 8, **o)
    o[:own] = 1
    r << 9
    super
  end
  def fix(*a, **o) = super(*a, **o)
  def ini(*a, **o) = super(*a, **o, more: 1)
end
2.times do
  [C, C2, C3].each do |c|
    x = c.new
    p x.go(1, 2, 3, k: 4, y: 5), x.go(*big[0, 30]).first.size, x.go(1, 2), x.fix(1, 2), x.ini(1, 2, j: 3)
    try { x.fix(1) }
  end
end

# yield
def y1(*a, **o) = yield(*a, **o)
def y2(...) = y1(...)
p y1(1, 2) { |a, b| [a, b] }, y1([1, 2]) { |a, b| [a, b] }, y1(1, k: 2) { |a, k:| [a, k] }, y1(k: 2) { |a| flat(a) }, y1 { |a| a }, y2(1) { |a| a }

# ruby2_keywords
class R
  ruby2_keywords def old(*a) = t(*a)
  ruby2_keywords def old2(*a) = t(0, *a)
  ruby2_keywords def old3(*a) = t(*a, 1)
  ruby2_keywords def old4(*a) = [yield(*a), a.size]
  def t(*a, **o) = [flat(a), o.to_a]
end
r = R.new
2.times do
  p r.old(1, k: 2), r.old(1), r.old({ k: 2 }), r.old2(k: 1), r.old3(k: 1), r.old(**e), r.old4(1, k: 2) { |a, k: 0| [a, k] }
  p t.rest(*two, **h), t.req(*two)
end
