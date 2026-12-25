require_relative 'block_values'

def got
  p yield
rescue StandardError => e
  p [e.class, e.message]
end
class V
  attr_reader :v
  def initialize(v) = @v = v
  def +(other) = V.new(@v + other.v)
  def many(*all) = [@v, *all]
  def keyed(a, k: 1) = [@v, a, k]
end

# a Symbol
got { CextYield.y(5, 6, &:+) }
got { CextYield.y("abc", "b", &:index) }
got { CextYield.y([1], 2, &:push) }
got { CextYield.y([1], 2, 3, &:push) }
got { CextYield.y([1], 2, 3, 4, 5, 6, &:push) }
got { CextYield.y(3, &:succ) }
got { CextYield.y(&:succ) }
got { CextYield.y(3, 4, &:succ) }
got { CextYield.y(3, &:-@) }
got { CextYield.y(nil, &:!) }
got { CextYield.y([4, 5], 1, &:[]) }
got { CextYield.y([4, 5], 1, 9, &:[]=) }
got { CextYield.y([7, 8], &:first) }
got { CextYield.y([7, 8, 9], 2, &:first) }
got { CextYield.y({a: 1}, :b, 5, &:fetch) }
got { CextYield.y(V.new(1), V.new(2), &:+).v }
got { CextYield.y(V.new(1), 2, 3, &:many) }
got { CextYield.y(V.new(1), &:many) }
got { CextYield.y(1, 2, &:nope) }
got { CextYield.by_call(4, 5, &:+) }
got { CextYield.of_block(&:+) }
got { CextYield.of_block(&:succ) }
minus = :-
got { CextYield.y(5, 6, &minus) }
got { CextYield.y(5, &minus) }
[:+, :-, :*].each { |name| got { CextYield.y(10, 3, &name) } }
mixed = [:+, 3, ->(a, b) { a * b }][ARGV.size]
got { CextYield.y(10, 3, &mixed) }
ops = {op: :-, first: proc { |a| a }}
got { CextYield.y(10, 3, &ops[:op]) }
got { CextYield.y(10, 3, &ops[:first]) }
def handed(a, b, &block) = CextYield.y(a, b, &block)
def twice(a, b, &) = handed(a, b, &)
got { handed(8, 9, &:+) }
got { twice([1], 9, &:push) }
got { twice(8, 9, &minus) }
def ruby(a, b) = yield(a, b)
[:+, :-].each { |name| got { ruby(10, 3, &name) } }

# a Hash
keys = lambda { |a, k: 1| [a, k] }
got { CextYield.y(1, {k: 5}) { |a, k: 1| [a, k] } }
got { CextYield.y({k: 5}) { |a = 5, **o| [a, o] } }
got { CextYield.y({k: 5}) { |k: 1| k } }
got { CextYield.y([1, {k: 5}]) { |a, b = 7, k: 3| [a, b, k] } }
got { CextYield.y({k: 5}, &keys) }
got { CextYield.y(4, {k: 5}, &keys) }
got { CextYield.y({k: 5}) { |a, k: 3| raise "left #{a}" } }
got { keys.call(1, k: 3) }
class Steps
  def each
    yield 1, k: 2
    yield({k: 3})
    yield
  end
end
got { CextYield.each_of(Steps.new) }
got { keys.call(2, {k: 3}) }

# a Method
class Named
  def two(a, b = :d) = [:two, a, b]
  def one(a) = a.to_s * 2
  def add(a, b = 1) = a + b
  def rest(*all) = all
  def keyed(a, k: 1) = [a, k]
  def self.own(a, b = nil) = [self, a, b]
  attr_accessor :z
  def hidden_method = method(:hidden)
  private def hidden(a) = [:hidden, a]
end
named = Named.new
got { CextYield.y(3, 4, &named.method(:two)) }
got { CextYield.y("x", &named.method(:two)) }
got { CextYield.y([4, 5], &named.method(:two)) }
got { CextYield.y([1, 2], &named.method(:one)) }
got { CextYield.y(1, 2, &named.method(:one)) }
got { CextYield.y(3, 4.5, &named.method(:add)) }
got { CextYield.y("a", "b", &named.method(:add)) }
got { CextYield.y(1, "2", 3.0, &named.method(:rest)) }
got { CextYield.y(1, {k: 2}, &named.method(:keyed)) }
got { CextYield.y({k: 2}, &named.method(:keyed)) }
got { CextYield.y(1, 2, &Named.method(:own)) }
got { CextYield.y(5, &named.method(:z=)) }
got { named.z }
got { CextYield.y(5, &named.hidden_method) }
got { CextYield.y(6, 7, &5.method(:+)) }
got { CextYield.y(6, &5.method(:+)) }
