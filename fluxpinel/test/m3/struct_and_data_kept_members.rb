# The members of Struct and Data by their place: new in its forms, the readers and the writers, ==, [] and what the
# program changes after the calls ran often.
S = Struct.new(:a, :b)
K = Struct.new(:a, :b, keyword_init: true)
N = Struct.new(:a, :b, keyword_init: false)
D = Data.define(:a, :b)
class I < Struct.new(:a, :b)
  attr_accessor :extra
  def initialize(a, b = 7)
    @extra = a
    super
  end
end
class DI < Data.define(:a, :b)
  def initialize(a:, b: 9) = super(a: a.to_i, b: b)
end
class Late < S
  def set = @other = 1
end
def try
  yield
rescue ArgumentError, TypeError, NameError, IndexError, FrozenError => e
  [e.class, e.message]
end
def news
  [S.new, S.new(1), S.new(1, 2), S[3, 4], S.new(a: 1, b: 2), K.new(a: 1), K.new(b: 2, a: 1), K.new,
   N.new(1, 2), N.new({ a: 1 }).a.size, S.new(1, { b: 2 }).b.size, I.new(1), I.new(1, 2), Late.new(5, 6), D.new(1, 2), D.new(b: 2, a: 1), D[1, 2],
   DI.new(1), DI.new("3", 4), DI.new(b: 1, a: 2), D.new("a" => 1, "b" => 2)].map { |s| s.is_a?(Integer) ? s : [s.a, s.b, s.frozen?] }
end
def errors
  [try { S.new(1, 2, 3) }, try { S.new(a: 1, c: 2) }, try { K.new(1) }, try { K.new(c: 1, d: 2) }, try { D.new(1) },
   try { D.new(1, 2, 3) }, try { D.new(a: 1) }, try { D.new(a: 1, b: 2, c: 3) }, try { D.new },
   try { S.new(1)[2] }, try { S.new(1)[-3] }, try { S.new(1)[:c] }, try { S.new(1)["c"] }, try { S.new(1)[nil] },
   try { S.new(1)[2] = 1 }, try { S.new(1)[:c] = 1 }]
end
3.times { p news, errors }

s = S.new(1, 2)
i = 0
while i < 40
  s.a = s.b
  s[:b] = s[0] + i
  s["a"] = s[-1]
  s[1.to_i] = s.a - 1
  i += 1
end
to_i = Object.new
def to_i.to_int = -1
p s[1.9], s[to_i], s.dig(0.5), s.values_at(1.0, to_i, 0), try { s[true] }, try { s.dig(nil) }, try { s.values_at(:a) }
p s.to_a, s.values, s.members, s.to_h.to_a, s.size, s.each.to_a, s.hash == S.new(*s.to_a).hash, s.eql?(s.dup)
f = S.new(1, 2).freeze
l = Late.new(1, 2)
l.set
3.times do
  p [try { f.a = 2 }[0], try { f[0] = 2 }[0], try { f[:b] = 2 }[0], f.a, l.instance_variables, l.a,
     l.dup.to_a, l == Late.new(1, 2), l == S.new(1, 2), D.new(1, 2).with(b: 5).b, try { D.new(1, 2).instance_variable_set(:@x, 1) }[0]]
end

# ==, eql?, != and ===
class Odd
  def initialize(v) = @v = v
  attr_reader :v
  def ==(o) = (($log ||= []) << @v; o.is_a?(Odd) && v % 2 == o.v % 2)
end
def same(a, b) = [a == b, a != b, a === b, a.eql?(b), a.equal?(b), a <=> b]
rec = S.new(1)
rec.b = rec
rec2 = S.new(1)
rec2.b = rec2
odd = Odd.new(1)
4.times do
  p same(S.new(1, 2), S.new(1, 2)), same(S.new(1, 2), S.new(1.0, 2)), same(S.new(1, "x"), S.new(1, "x")), same(S.new(1, 2), 3),
    same(S.new(Odd.new(1), 2), S.new(Odd.new(3), 2)), same(rec, rec2), same(S.new(odd), S.new(odd)), same(D.new(1, [2]), D.new(1, [2.0])),
    same(S.new(S, :a), S.new(S, :a)), same(S.new(S.new(1, 2)), S.new(S.new(1, 2)))
end
p $log
x = S.new(1, 2)
y = S.new(1, 2)
class S
  def ==(o) = :program
end
p same(x, y), same(rec, 1), same(Late.new, 1)
class S; remove_method :==; end
p same(x, y)
def x.==(o) = false
p same(x, y), same(y, x)

# a reader, a writer and new that the program changes
class S
  def a = [:a, super()] rescue 1
  def b=(v)
    self[:b] = [:b, v]
  end
end
x = S.new(1, 2)
x.b = 3
p x.b, x[:b], x.to_a
class << S
  alias old_new new
  def new(*a) = [:new, old_new(*a)]
end
p S.new(1, 2)[1].to_a, S[1, 2].class
class K
  def initialize(**o)
    super
    self.a ||= :default
  end
end
p K.new(b: 1).to_a, K.new(a: 2).to_a, try { K.new(c: 1) }
class S; undef []; end
p try { x[0] }.first, x.to_a
E = Struct.new(:a)
class E; def initialize = nil; end
p E.new.a, E.allocate.a, Struct.new("Fx9", :q).new(1).q
B17 = Struct.new(*(1..17).map { :"m#{_1}" })
p B17.new(*1..17).m17, B17.new(m17: 1, m1: 2).to_a.compact, B17.new(1).m17
class Struct; def extra_of_struct = to_a.size; end
p B17.new.extra_of_struct, D.new(1, 2).respond_to?(:extra_of_struct)

# a Hash that was the keywords of a new is a plain argument afterwards
W = Struct.new(:a, :b)
def counts(*a, **k) = [a.size, k.size]
3.times do
  h = { a: 1, b: 2 }
  one = W.new(**h)
  two = W.new(h)
  three = W.new(5, b: 2)
  p one.a, two.a == h, two.b, three.b.size, W.new(three.b).a.size, W.new(three.b).b, counts(h), counts(three.b)
  p try { D.new(h) }, W.new(**{}).to_a
end

# == that leaves the comparison, a record inside its own members, and the same object as a member of both
class Out
  def initialize(&b) = @b = b
  def ==(o) = @b.call
end
def left(op)
  W.new(Out.new { return :left }, Out.new { p :never }).public_send(op, W.new(1, 2))
end
p left(:==), left(:!=), left(:===), catch(:x) { W.new(Out.new { throw :x, 3 }) == W.new(1) }
p try { W.new(Out.new { raise IndexError, "in ==" }) == W.new(1) }
def round(kind)
  w = W.new(1)
  w.b = [w, [w], { a: w }, W.new(2, w), [[W.new(1, [w])]]][kind]
  w
end
5.times { |k| p round(k) == round(k), round(k) != round(k) }
never = Object.new
def never.==(o) = p(:asked)
p W.new(never) == W.new(never), W.new(0.0) == W.new(-0.0), W.new(0.0).eql?(W.new(-0.0)), W.new(2**70) == W.new(2**70)
class Integer
  alias plain_eq ==
  def ==(o)
    $asked = $asked.to_i.succ
    plain_eq(o)
  end
end
r = W.new(1, 2) == W.new(1, 3)
n = $asked
class Integer; alias == plain_eq; end
p r, n
