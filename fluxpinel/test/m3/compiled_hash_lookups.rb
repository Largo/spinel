# Lookups in a Hash from compiled code: keys of every kind, defaults, subclasses, fetch with a block.
class Key
  attr_reader :n
  def initialize(n) = @n = n
  def hash = @n.hash
  def eql?(o) = o.is_a?(Key) && @n == o.n
end
class Text < String; end

def at(h, k) = h[k]
def has(h, k) = [h.key?(k), h.has_key?(k), h.include?(k), h.member?(k)]
def get(h, k) = h.fetch(k, :none)
def got(h, k) = h.fetch(k) { |x| [:missing, x] }

keys = [:a, "a", "grün", "\xFF".b, "\xFF", 1, 1.0, 2**70, nil, true, [1, "x"], { a: 1 }, Key.new(3), Text.new("t"), 1..2, String]
h = {}
keys.each_with_index { |k, i| h[k] = i }
others = [:b, "b", "gruen", "a ", 2, 1.5, 2**71, false, [1, "y"], Key.new(4), Text.new("a"), "t", Text.new("u"), Integer]
r = nil
40.times { r = (keys + others).map { |k| at(h, k) } }
p r
40.times { r = (keys + others).map { |k| has(h, k).uniq } }
p r
40.times { r = (keys + others).map { |k| get(h, k) } }
p r
40.times { r = others.first(8).map { |k| got(h, k) } }
p r
p got(h, :a), got(h, "a")

# big enough for the index, with keys taken out
big = {}
300.times { |i| big["k#{i}"] = i; big[i] = "k#{i}"; big[:"s#{i}"] = i.to_f }
(0...300).step(3) { |i| big.delete("k#{i}"); big.delete(:"s#{i}") }
sum = [0, 0, 0]
300.times { |i| sum[0] += 1 if at(big, "k#{i}") == i; sum[1] += 1 if at(big, i) == "k#{i}"; sum[2] += 1 if at(big, :"s#{i}") == i }
p sum

# a String key that the program changes is another object
s = +"key"
h2 = { s => 1 }
s << "2"
p at(h2, "key"), at(h2, "key2"), at(h2, s), h2.keys[0].frozen?
a = [1]
h3 = { a => 1 }
a << 2
p at(h3, [1]), at(h3, [1, 2]), at(h3.rehash, [1, 2])

# defaults
d = Hash.new { |hh, k| k == :raise ? raise("no #{k}") : hh[k] = k.to_s * 2 }
e = Hash.new(7)
40.times { r = [at(d, :x), at(d, "y"), at(e, :x), at(e, "y"), at(e, nil)] }
p r, d.size, e.size
begin
  at(d, :raise)
rescue => x
  p x.message, x.backtrace.size
end
id = {}.compare_by_identity
k1 = "same"
k2 = +"same"
id[k1] = 1
id[k2] = 2
40.times { r = [at(id, k1), at(id, k2), at(id, +"same"), at(id, :a), get(id, k2), has(id, k1)] }
p r

# fetch with a block that leaves in other ways
def first_missing(h, ks) = ks.each { |k| h.fetch(k) { return k } } && nil
def with_break(h, k) = [h.fetch(k) { break :broke }, 1]
def with_next(h, k) = h.fetch(k) { |x| next [x, :next] if x; :no }
def with_local(h, k)
  n = 1
  v = h.fetch(k) { |x| n += 1; x }
  [n, v]
end
def nested(h, k) = h.fetch(k) { |x| h.fetch(x.to_s) { |y| [x, y] } }
def symbolic(h, k) = h.fetch(k, &:inspect)
40.times { r = [first_missing(h, [:a, 1, :zz, 2]), first_missing(h, [:a]), with_break(h, :zz), with_break(h, :a), with_next(h, :zz), with_next(h, false), with_local(h, :zz), with_local(h, :a), nested(h, :zz), nested(h, :a), nested(h, :b), symbolic(h, :zz)] }
p r
def error(h, k)
  h.fetch(k)
rescue KeyError => x
  [x.message, x.key, x.receiver.equal?(h)]
end
40.times { r = [error(h2, :nope), error(h2, "nope")] }
p r
def raises(h, k) = h.fetch(k) { |x| raise ArgumentError, "in block #{x}" }
40.times { r = begin raises(h, :zz) rescue [$!.class, $!.message, $!.backtrace_locations.first(3).map(&:label)] end }
p r

# Hash subclasses of the program
class Loose < Hash
  def [](k) = super(k.to_s)
  def []=(k, v)
    super(k.to_s, v)
  end
  def key?(k) = super(k.to_s)
end
class Counts < Hash
  def default(k = nil) = k ? "no #{k}" : nil
end
class Bare < Hash; end
class Boom < Hash
  def fetch(k, *d) = [:mine, super]
end
l = Loose.new
40.times { |i| l[:"k#{i % 5}"] = i; r = [l["k1"], l[:k1], l.key?(:k1), l.key?(:z), l[:z], l.size, l.empty?, l.has_key?("k1"), l.has_key?(:k1)] }
p r, l
c = Counts.new
c[:a] = 1
b = Bare.new { |hh, k| "auto #{k}" }
b[:a] = 1
b2 = Bare.new(9)
40.times { r = [at(c, :a), at(c, :b), c.size, at(b, :a), at(b, :b), at(b2, :b), has(b, :a), has(b, :b), get(b, :a), get(b, :b), got(b, :b), b.length, b2.empty?, b.empty?] }
p r
m = Boom.new
m[:a] = 1
40.times { r = [m.fetch(:a), m.fetch(:b, 2), (m.fetch(:c) rescue $!.class)] }
p r
f = Bare.new
f.freeze
def put(h, k, v) = h[k] = v
40.times { r = begin put(f, :a, 1) rescue [$!.class, $!.message] end }
p r
40.times { |i| put(b, i, i) }
p b.size, put(b, :z, 5)
def once(h, k) = h[k] ||= [k]
40.times { r = [once(l, :new), once(b2, :new), once({}, 1), once(Bare.new, 1)] }
p r, l["new"]

# x[k] ||= v on objects of the program, and on classes
class Store
  def initialize = @h = {}
  def [](k) = @h[k]
  def []=(k, v)
    @h[k] = v
  end
  def self.[](k) = (@all ||= {})[k]
  def self.[]=(k, v)
    (@all ||= {})[k] = v
  end
  private def hidden = 1
end
st = Store.new
def keep(s, k, v) = s[k] ||= v
40.times { |i| r = [keep(st, :a, i), keep(Store, :a, i), keep(st, i, i)] }
p r

# a private or protected [] and []= : only self reaches the first
def said
  yield
rescue NoMethodError => e
  e.message
end
class Closed
  def own = [(self[1] ||= 2), (self[1] += 3), (self[2] &&= 1), said { self.w ||= 3 }]
  def of(o) = [said { o[2] ||= 5 }, said { o[1] += 5 }, said { o[2] &&= 6 }, said { o[2], _ = 5, 6 }, said { o.w ||= 1 }, said { o.w, _ = 1, 2 }]
  private
  def [](k) = (@h ||= {})[k]
  def []=(k, v)
    (@h ||= {})[k] = v
  end
  attr_accessor :w
end
class Guarded
  def of(o) = [(o[1] ||= 5), (o[1] += 5)]
  protected
  def [](k) = (@h ||= {})[k]
  def []=(k, v)
    (@h ||= {})[k] = v
  end
end
40.times { r = [Closed.new.own, Closed.new.of(Closed.new), Guarded.new.of(Guarded.new)] }
p r
p said { keep(Closed.new, 1, 2) }, said { keep(Guarded.new, 1, 2) }
class Ghost
  def method_missing(n, *a) = [n, a]
  def respond_to_missing?(*) = true
end
40.times { r = [keep(Ghost.new, 1, 2), at(Ghost.new, 5)] }
p r

# merge with keywords, a Hash and a block
def mix(h, x) = [h.merge(b: 2), h.merge(b: x, "c" => 1), h.merge(x), h.merge(**x), h.merge(x) { |k, o, n| [k, o, n] }, h.merge]
40.times { r = mix({ a: 1 }, { a: 5, d: 6 }) }
p r
base = Hash.new(:dflt).merge(a: 1)
p base[:zz], base
sub = Bare.new.merge(a: 1)
p sub.class, sub

# The frame of the method in a backtrace of the hash of a key, under a class of the program too
class RaisingKey; def hash = raise("no hash"); end
class NamingKey; def hash = (p caller_locations(1, 1)[0].label; 5); end
class PlainSub < Hash; end
class SuperSub < Hash
  def [](k) = super
  def []=(k, v)
    super
  end
  def key?(k) = super
end
def trace_of = (yield; nil) rescue $!.backtrace[0, 3].map { |l| l[/'.*'/] }
def t_aref(h, k) = h[k]
def t_aset(h, k) = (h[k] = 1)
def t_key(h, k) = h.key?(k)
def t_fetch(h, k) = h.fetch(k, 0)
3.times do
  [{ 1 => 2 }, PlainSub.new.merge!(1 => 2)].each do |h|
    k = RaisingKey.new
    p h.class, trace_of { t_aref(h, k) }, trace_of { t_aset(h, k) }, trace_of { t_key(h, k) }, trace_of { t_fetch(h, k) }
    t_aref(h, NamingKey.new)
    t_aset(h, NamingKey.new)
    p t_aref(h, 1), t_key(h, 1), t_key(h, "a"), t_fetch(h, 1)
  end
end
s = SuperSub.new.merge!(1 => 2)
3.times { p t_aref(s, 1), t_key(s, [1]), t_aset(s, [1]), t_key(s, [1]), t_aref(s, [1]), (t_aref(s, RaisingKey.new) rescue $!.message) }
