# frozen_string_literal: true
# The arguments a rest parameter gathers beside a splat run where they
# stand. An Array or Hash literal, or a block's loop, is written ahead of the
# expression that holds it, and for `m(f, *g, [h])` that was ahead of f and
# g too. The same held for a literal argument beside a receiver that runs
# code: `r.each_with_object([f]) { }`.
class Pair
  def initialize(t) = @t = t
  def pair(a, b = 7) = (yield a, b, @t)
  def rest(*r) = (yield r)
  def key(a, k: 1) = (yield a, k)
end

class T
  def initialize
    @i = 0
    @p = nil
    @a = [4, 5]
  end

  def n = @i += 1
  def two(x) = [x, n]
  def all(*r) = r
  def self.of_class(*r) = r
  def last(a, *r, z) = [a, r, z]
  def key(a, *r, k: 0) = [a, r, k]
  def yielded(*r) = yield(*r)
  def rows = (n; [[1], [2]])
  def made = Pair.new(n)
  def kept = (n; @p ||= Pair.new(0))

  def t01 = all(n, *two(5), [n])
  def t02 = all(n, [n], *two(5), [n], n)
  def t03 = all(*two(5), *two(6), [n])
  def t04 = all(*two(5), [n, *two(6)], [n])
  def t05 = all(n, *two(5), "#{n}", [n].map { |x| x + n })
  def t06 = T.of_class(n, *two(5), [n], *two(6))
  def t07 = T.new.all(n, *two(5), [n])
  def t08 = send(:all, n, *two(5), [n])
  def t09 = last(n, *two(5), [n])
  def t10 = key(n, *two(5), [n], k: n)
  def t11 = yielded(n, *two(5), [n]) { |*r| [r, n] }
  def t12 = [[1, 1], [2, 2]].each_with_index.map { |(a, b), i| all(n, *two(a), [n, i, b]) }
  def t13 = lambda { |*r| r }.call(n, *two(5), [n])
  def t14 = [0].push(n, *two(5), [n])
  def t15 = all(@i, *two(5), [@i = 9], @i)
  def t16(x = 1) = all(x, *two(5), [(x = 4)], [x], x)

  def t17 = all(2, *@a, [@a[1] += 1], *@a)
  def t18 = all(@a[1], *@a, [@a.push(n).size], *@a)

  def t20 = rows.each_with_object([n]) { |s, v| v << s.size }
  def t21 = [n, rows.each_with_object([n]) { |s, v| v << 9 }, n]
  def t22 = rows.each_with_object({ "a" => n }) { |s, v| v["b#{s.size}"] = n }.to_a
  def t23 = rows.inject([n]) { |v, s| v << s.size }
  def t24 = made.pair([n]) { |*x| x }
  def t25 = kept.pair([n], n) { |*x| x }
  def t26 = kept.rest([n], [n], n) { |x| x }
  def t27 = kept.key([n], k: [n]) { |*x| x }
end

p T.new.t01, T.new.t02, T.new.t03, T.new.t04, T.new.t05, T.new.t06, T.new.t07, T.new.t08
p T.new.t09, T.new.t10, T.new.t11, T.new.t12, T.new.t13, T.new.t14, T.new.t15, T.new.t16, T.new.t17, T.new.t18
p T.new.t20, T.new.t21, T.new.t22, T.new.t23, T.new.t24, T.new.t25, T.new.t26, T.new.t27
