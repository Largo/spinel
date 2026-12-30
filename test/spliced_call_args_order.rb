# The arguments of a call whose block is spliced into the method run after
# the receiver, each in its turn. What an argument needs built ahead of its
# value, an Array or Hash literal or the Array a splat is gathered in, was
# built ahead of the whole call: before the receiver ran, and before the
# arguments to the left of it. And a `to_s` that ran ahead of the call and
# went into a boxed parameter ran a second time there.
class Pair
  def initialize(t) = @t = t
  def rest(*r) = (yield r)
  def two(a, b) = (yield a, b)
  def last(a, *r) = (yield a, r)
  def post(*r, z) = (yield r, z)
  def key(a, *r, k: 1) = (yield a, r, k)
  def opt(a, b = 7, *r) = (yield a, b, r)
  def thru(*r, &b) = rest(*r, &b)
  def plain(a, *r, k: 1) = [a, r, k]
end

class Low < Pair
  def rest(*r) = super(*r, [r.size]) { |x| yield x }
end

class T
  attr_reader :i

  def initialize
    @i = 0
    @p = nil
    @s = "a"
    @a = [100, "x"]
  end

  # an Integer in a box, and one that is not
  def n = (@i += 1; @i > 1000 ? "s" : @i)
  def m = @i += 1
  def pair(x) = [x, n]
  def kept = (n; @p ||= Pair.new(0))
  def low = (n; Low.new(0))
  def maybe = (n; @i > 1000 ? nil : @p ||= Pair.new(0))
  def fresh = (@a = [n]; @p ||= Pair.new(0))
  def own(*r, z) = (yield r, z)

  def t01 = kept.rest([n], n, [n]) { |x| x }
  def t02 = kept.rest([m], m, [m]) { |x| x }
  def t03 = kept.rest(*[n, n], n) { |x| x }
  def t04 = kept.rest(*pair(5), n) { |x| x + [n] }
  def t05 = kept.last([n], n, [n]) { |*x| x }
  def t06 = kept.last(m, *@a, m) { |*x| x }
  def t07 = kept.last("#{n}", *@a, n.to_s) { |*x| x }
  def t08 = kept.post(m * 2, [[m, 7]], (@i += 2)) { |x, y| [x, y, n] }
  def t09 = kept.post(*pair(5), [n]) { |*x| x }
  def t10 = kept.key(*pair(5), [n], k: [n]) { |*x| x }
  def t11 = kept.opt(*pair(5), *pair(6)) { |*x| x }
  def t12 = kept.two([@i], { "k" => n }) { |x, y| [x, y.to_a] }
  def t13 = kept.thru(*pair(5), n) { |x| x }
  def t14 = maybe.rest(*pair(5), n) { |x| x }
  def t15 = maybe&.rest(*[n], [n], n) { |x| x }
  def t16 = own([n], n, [n]) { |*x| x }
  def t17 = own({ "k" => n }, n, [@i, n]) { |x, y| [x[0].to_a, x[1], y] }
  def t18 = fresh.rest(*@a) { |x| x }
  def t19 = low.rest([n], n) { |x| x }
  def t20 = [1, 2].map { |q| kept.rest(*pair(q), [n]) { |x| x } }
  def t21 = kept.rest(*pair(5), n) { |x| break [x, n] }
  def t22 = [n, kept.rest([n], n) { |x| x }, n]
  def t23 = kept.rest([kept.rest([n], n) { |x| x }], n) { |x| x }
  def t24 = kept.rest(@a.map { |_| @i }, [[1].sum]) { |x| x }

  def t30 = Pair.new(0).plain([n], k: n.to_s)
  def t31 = Pair.new(0).plain([1], n, [n], k: n.to_s)
  def t32 = kept.key(@s, n.to_s, k: [n.to_s]) { |*x| x }
  def flag = (@i += 1; "a")
  def t33(a, s) = a[0].sub("p", s&.end_with?("z", flag).to_s)
end

def show(name, t, r) = puts("#{name} #{r.inspect} #{t.i}")
t = T.new; show("t01", t, t.t01)
t = T.new; show("t02", t, t.t02)
t = T.new; show("t03", t, t.t03)
t = T.new; show("t04", t, t.t04)
t = T.new; show("t05", t, t.t05)
t = T.new; show("t06", t, t.t06)
t = T.new; show("t07", t, t.t07)
t = T.new; show("t08", t, t.t08)
t = T.new; show("t09", t, t.t09)
t = T.new; show("t10", t, t.t10)
t = T.new; show("t11", t, t.t11)
t = T.new; show("t12", t, t.t12)
t = T.new; show("t13", t, t.t13)
t = T.new; show("t14", t, t.t14)
t = T.new; show("t15", t, t.t15)
t = T.new; show("t16", t, t.t16)
t = T.new; show("t17", t, t.t17)
t = T.new; show("t18", t, t.t18)
t = T.new; show("t19", t, t.t19)
t = T.new; show("t20", t, t.t20)
t = T.new; show("t21", t, t.t21)
t = T.new; show("t22", t, t.t22)
t = T.new; show("t23", t, t.t23)
t = T.new; show("t24", t, t.t24)
t = T.new; show("t30", t, t.t30)
t = T.new; show("t31", t, t.t31)
t = T.new; show("t32", t, t.t32)
t = T.new; show("t33", t, t.t33(["pq", nil], ["za", nil][0]))
