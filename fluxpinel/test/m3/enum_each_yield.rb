# The block of a method of Enumerable runs as each yields its value: an each
# can yield one object again and again with a new state
class Cursor
  include Enumerable
  attr_reader :at

  def each
    4.times do |i|
      @at = i
      yield self
    end
    self
  end
end

class Pairs
  include Enumerable

  def each
    yield 1, 2
    yield 3
    yield
    yield [4, 5]
  end
end

p Cursor.new.map(&:at), Cursor.new.collect { |c| c.at * 2 }
p Cursor.new.filter_map { |c| c.at if c.at.odd? }
Cursor.new.each_with_index { |c, i| p [c.at, i] }
p Cursor.new.each_with_object([]) { |c, a| a << c.at }
p Pairs.new.map { |a, b| [a, b] }, Pairs.new.map { |a| a }, Pairs.new.map { |*a| a }
p Pairs.new.filter_map { |_, b| b }
Pairs.new.each_with_index { |a, i| p [a, i] }
Pairs.new.each_with_index { |(a, b), i| p [a, b, i] }
p Pairs.new.each_with_object([]) { |a, m| m << a }
# the ways out of the block
p(Cursor.new.map { |c| break c.at if c.at == 2; next 9 if c.at == 1; c.at })
def first_odd = Cursor.new.map { |c| return c.at if c.at.odd? }
p first_odd
p(Cursor.new.each_with_index { |_, i| break :out if i == 3 })
p Cursor.new.each_with_index {}.class
begin
  Cursor.new.map { |c| raise "at #{c.at}" if c.at == 1 }
rescue => e
  p e
end
