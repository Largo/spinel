# frozen_string_literal: true
# The left operand is read before the right one runs, also where it is
# computed from an instance variable the right one assigns. `@n += 5` as a
# value is written ahead of the expression that holds it, so `(@n + c) -
# (@n += 5)` used to read the new @n on both sides. A bare `@n - (@n += 5)`
# was held already. The other way round, the right operand reads what the
# left one's code left.
class T
  attr_accessor :n

  def initialize
    @n = 7
    @f = 1.5
    @s = "ab"
    @a = [1, 2]
    @h = { "k" => 1 }
  end

  def bump = @n += 5
  def two(x, y) = "#{x}|#{y}"

  def bare(c) = @n - (@n += 5)
  def sum(c) = (@n + c) - (@n += 5)
  def product(c) = (@n * c) * ((@n += 5) >> 1)
  def band(c) = (@n & c) - (@n += 5)
  def operand_of_band(c) = (@n + c) & (@n += 5)
  def shift(c) = (@n + c) << (@n -= 5)
  def power(c) = (@n + c)**(@n -= 5)
  def less(c) = (@n + c) < (@n += 5)
  def spaceship(c) = (@n + c) <=> (@n += 5)
  def equal(c) = (@n > 8) == ((@n += 5) > 8)
  def divmod(c) = (@n + c).divmod(@n -= 5).inspect
  def float(c) = (@f * 2) - (@f += 0.5)
  def mixed(c) = (@f + @n) * (@n += 1)
  def negated(c) = -(@n + c) - (@n += 5)
  def chain(c) = (@n + c) + (@n += 1) + (@n + c) + (@n += 1)
  def middle(c) = (@n += 1) - (@n + c) - (@n += 1)
  def called(c) = (@n + c) - bump
  def reader(c) = (n + c) - (self.n += 5)
  def argument(c) = two(@n + c, @n += 5)
  def elements(c) = [@n + c, @n += 5, @n * 2, @n -= 1].inspect
  def element(c) = (@a[0] + c) - (@a[0] += 5)
  def value(c) = (@h["k"] * 3) + (@h["k"] += 4)

  def in_a_loop(c)
    y = 0
    y += (@n + 1) * (@n -= 2) while y < 200
    [y, @n].inspect
  end

  def in_a_condition
    i = 0
    while (@n + 1) < (@n += 2)
      i += 1
      break if i > 5
    end
    [i, @n].inspect
  end

  def in_a_block = [1, 2, 3].map { |v| (@n + v) - (@n += v) }.inspect
  def in_a_default(x = (@n + 1) - (@n += 5)) = x * 2 + @n
  def in_a_rescue = ((@n + 1) / (@n -= 7) rescue @n)

  # the right operand reads what the left one's code assigned
  def after_a_call(c) = (bump + c) ^ (@n - 4)
  def after_an_element(c) = (bump + c) ^ (@n - @a[0])
  def after_a_float(c) = (bump * 1.5) + (@n * 2.0)

  def max_of(c) = "#{[(@n = 1), (@n += 6)].max} #{@n}"
  def min_of(c) = [@n + 1, @n += 6].min
  def max_of_max(c) = "#{[[c, @n -= 9].max, [2, @n += 1].max].max} #{@n}"

  def string(c) = (@s + "x") + (@s += "b")
  def string_equal(c) = (@s + "x") == (@s += "x")
  def string_call(c) = @s.upcase + (@s += "q")
  def string_length(c) = @s.length - (@s += "bcd").length
  def string_twice(c) = (@s += "a") + (@s += "b")
  def string_append(c) = @s += "z"
  def string_after_a_call(c) = string_append(c) + (@s += "q")
end

puts "bare #{T.new.bare(3)}"
puts "sum #{T.new.sum(3)}"
puts "product #{T.new.product(3)}"
puts "band #{T.new.band(3)}"
puts "operand_of_band #{T.new.operand_of_band(3)}"
puts "shift #{T.new.shift(3)}"
puts "power #{T.new.power(3)}"
puts "less #{T.new.less(3)}"
puts "spaceship #{T.new.spaceship(3)}"
puts "equal #{T.new.equal(3)}"
puts "divmod #{T.new.divmod(3)}"
puts "float #{T.new.float(3)}"
puts "mixed #{T.new.mixed(3)}"
puts "negated #{T.new.negated(3)}"
puts "chain #{T.new.chain(3)}"
puts "middle #{T.new.middle(3)}"
puts "called #{T.new.called(3)}"
puts "reader #{T.new.reader(3)}"
puts "argument #{T.new.argument(3)}"
puts "elements #{T.new.elements(3)}"
puts "element #{T.new.element(3)}"
puts "value #{T.new.value(3)}"
puts "in_a_loop #{T.new.in_a_loop(3)}"
puts "in_a_condition #{T.new.in_a_condition}"
puts "in_a_block #{T.new.in_a_block}"
puts "in_a_default #{T.new.in_a_default}"
puts "in_a_rescue #{T.new.in_a_rescue}"
puts "after_a_call #{T.new.after_a_call(3)}"
puts "after_an_element #{T.new.after_an_element(3)}"
puts "after_a_float #{T.new.after_a_float(3)}"
puts "max_of #{T.new.max_of(3)}"
puts "min_of #{T.new.min_of(3)}"
puts "max_of_max #{T.new.max_of_max(3)}"
puts "string #{T.new.string(3)}"
puts "string_equal #{T.new.string_equal(3)}"
puts "string_call #{T.new.string_call(3)}"
puts "string_length #{T.new.string_length(3)}"
puts "string_twice #{T.new.string_twice(3)}"
puts "string_after_a_call #{T.new.string_after_a_call(3)}"

# a local and a global
def local(a, c) = ((a + c) * 2) - ((a += 5) >> 1)
puts "local #{local(7, 3)}"
$g = 7
puts "global #{($g + 3) - ($g += 5)}"
