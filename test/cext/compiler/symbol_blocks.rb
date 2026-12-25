require_relative 'symbol_blocks'

def got
  p yield
rescue StandardError => e
  p [e.class, e.message]
end
own = CextSymbols::Own.new

# a method that the receiver does not have
class Missing
  def method_missing(name, *all) = [:missing, name, all]
  def respond_to_missing?(*) = false
  def known(*all) = [:known, all]
  private def own(*all) = [:own, all]
end
class Some
  def method_missing(name, *all)
    return super unless name.to_s.start_with?("f")
    [:some, name, all]
  end
  def respond_to_missing?(*) = false
  def bar(*all) = [:bar, all]
end
class Plain
  def foo(*all) = [:plain, all]
end
[Missing, Some, Plain].each do |k|
  o = k.new
  foo = :foo
  boxed = [:foo, nil][0]
  got { CextSymbols.y(o, &:foo) }
  got { CextSymbols.y(o, 1, 2, &:foo) }
  got { CextSymbols.y(o, 1, 2, &foo) }
  got { CextSymbols.y(o, 1, 2, &boxed) }
  got { CextSymbols.y(o, 1, &:bar) }
  got { CextSymbols.y(o, &:foo.to_proc) }
end
got { CextSymbols.y(Missing.new, &:own) }
got { CextSymbols.y(Missing.new, 1, &:known) }
got { CextSymbols.y("abc", &:foo) }

# new, of classes that take their members in the call
Pair = Struct.new(:a, :b)
Point = Data.define(:x, :y)
class Any
  def initialize(*all) = @all = all
  def inspect = "Any#{@all}"
end
got { CextSymbols.y(Pair, 5, 6, &:new) }
got { CextSymbols.y(Pair, 5, &:new) }
got { CextSymbols.y(Point, 5, 6, &:new) }
got { CextSymbols.y(Any, 5, 6, &:new) }
boxed_new = [:new, nil][0]
got { CextSymbols.y(Pair, 5, 6, &boxed_new) }

# a writer, an operator that negates
class Cell
  attr_accessor :value
end
cell = Cell.new
got { CextSymbols.y(cell, 5, &:value=) }
got { CextSymbols.y(cell, 6, &[:value=, nil][0]) }
got { cell.value }
got { CextSymbols.y("abc", /b/, &:!~) }
got { CextSymbols.y("abc", /b/, &[:!~, nil][0]) }

# a receiver that a block passes, and one of several classes
class InRuby
  def go(a, b) = yield(a, b)
end
push = :push
got { own.go([1], 6, &push) }
[own].each { |r| got { r.go([1], 6, &push) } }
[own].each { |r| got { r.go([1], 6, &:push) } }
[own].each { |r| s = :push; got { r.go([1], 6, &s) } }
[own, InRuby.new].each { |r| got { r.go([1], 6, &push) } }
[own, InRuby.new].each { |r| got { r.go([1], 6, &:push) } }
mixed = [own, 1]
got { mixed[0].go([1], 6, &push) }
def by_param(r) = (s = :push; r.go([1], 6, &s))
got { by_param(own) }

# a receiver that may be a builtin's, whose method of the name takes the block
[own, "abc"].each { |x| got { x.then(&:upcase) } }
[own, "abc"].each { |x| got { x.tap(&:upcase) } }
[own, "abc"].each { |x| got { x.gsub("b", &:upcase) } }
[own, [1, 2]].each { |x| got { x.sum(&:succ) } }
[1, "abc"].each { |x| got { x.then(&:to_s) } }
got { {a: 1, b: "s"}[:b].then(&:to_s) }
