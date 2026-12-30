# frozen_string_literal: true
# An Integer or Float that can be nil, an element of an Array, is checked for
# nil where a method is called on it. It was rendered twice for that, and an
# assignment inside it ran twice: `@buf[@i += 1].abs` moved @i on by two and
# read the element after the one it was asked for.
class T
  def initialize
    @i = -1
    @f = [1.25, -2.5]
    @l = [-4, 5, 6]
  end

  def int_abs = [@l[@i += 1].abs, @i].inspect
  def int_even = [@l[@i += 1].even?, @i].inspect
  def int_pred = [@l[@i += 1].pred, @i].inspect
  def int_argument = [@l[@i += 1].pow(@i += 2), @i].inspect
  def int_clamp = [@l[@i += 1].clamp(@i -= 9, @i += 20), @i].inspect
  def float_abs = [@f[@i += 1].abs, @i].inspect
  def float_round = [@f[@i += 1].round(1), @i].inspect
  def float_to_i = [@f[@i += 1].to_i, @i].inspect
  def first = [[@i += 1, 3].first.gcd(6), @i].inspect
  def max = [[@i += 1, @l[1]].max.abs, @i].inspect
  def missing = [(@l[@i += 5].abs rescue "nil at #{@i}"), @i].inspect

  def walk
    sum = 0
    sum += @l[@i += 1].abs while @i < 2
    [sum, @i].inspect
  end
end

puts T.new.int_abs
puts T.new.int_even
puts T.new.int_pred
puts T.new.int_argument
puts T.new.int_clamp
puts T.new.float_abs
puts T.new.float_round
puts T.new.float_to_i
puts T.new.first
puts T.new.max
puts T.new.missing
puts T.new.walk

def local(l)
  i = -1
  a = l[i += 1].abs
  [a, i].inspect
end
puts local([-7, 8])
