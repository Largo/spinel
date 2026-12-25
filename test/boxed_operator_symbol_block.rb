# A Symbol read from an Array, a Hash or a parameter (its value is boxed) and
# passed with `&` to a method that yields two values calls the operator on the
# first with the second. The proc such a Symbol becomes was built for named
# methods only, so an operator raised for want of its argument. Where the
# methods the call may run yield different counts, as an override that yields
# more than the method it overrides, the Symbol takes what each one yields.
def two(a, b, &k) = k.call(a, b)
def pair(a, b) = yield(a, b)
def one(a, &k) = k.call(a)
module M
  def self.two(a, b, &k) = k.call(a, b)
end
def show
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
[:+, :-, :*, :/, :%, :**, :<=>, :==, :<, :>=, :&, :|, :^, :<<, :>>].each { |o| show { two(10, 3, &o) } }
[:+, :-, :div, :gcd].each { |o| show { pair(10, 3, &o) } }
[:+, :gcd].each { |o| show { M.two(10, 4, &o) } }
[:-@, :+@, :~, :succ].each { |o| show { one(10, &o) } }
ops = {plus: :+, minus: :-, call: proc { |a, b| [b, a] }, none: nil}
show { two(10, 3, &ops[:plus]) }
show { two(10, 3, &ops[:minus]) }
show { two(10, 3, &ops[:call]) }
show { two("ab", "c", &ops[:plus]) }
show { two([1], [2], &ops[:plus]) }
show { two(1.5, 2, &ops[:minus]) }
show { two("ab", 3, &[:*, 1][0]) }
show { two(3, nil, &[:==, 1][0]) }
# writers, and !~
class Cell
  attr_accessor :value
  def initialize(v) = @value = v
end
cell = Cell.new(1)
show { two(cell, 5, &[:value=, 1][0]) }
show { cell.value }
show { two("abc", /b/, &[:!~, 1][0]) }
# read out of an Array by a method that takes it away, or by an Array's part
show { two(1, 2, &[1, :+].pop) }
show { two(1, 2, &[:-, 1].shift) }
[:*, 1].first(1).each { |o| show { two(3, 4, &o) } }
[1, :gcd].last(1).each { |o| show { two(12, 8, &o) } }
# a Method object's call: the method decides how many
show { method(:two).call(12, 8, &:gcd) }
show { method(:one).call(12, &:succ) }
# an override that yields another count
class Base
  def go(v) = yield(v, 0)
  def run(v, s) = go(v, &s)
  def named = go([1, 2, 3], &:slice)
  def local = (s = :[]; go([1, 2, 3], &s))
end
class Sub < Base
  def go(v) = yield(v, 0, 2)
end
names = [:[], :slice, ("fir" + "st").to_sym]
[Base.new, Sub.new].each do |o|
  show { o.run([1, 2, 3], names[0]) }
  show { o.run("hello", names[1]) }
  show { o.named }
  show { o.local }
end
# a method named as a builtin's, on a receiver that may be either
class Max
  def max = yield([5, 6, 7], 0, 2)
end
[Max.new, [1, 2]].each { |o| p((o.max(&names[0]) rescue $!.class)) }
