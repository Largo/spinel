# The short ways of the interpreter for a builtin call: operators on
# numbers, functions of Math, dup, and blocks with plain parameters. Each
# one gives way when the program defines a method of the name.

def show
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

# operators, at and over the ends of an Integer of one word
big = 9223372036854775807
2.times do
  show { big + 1 }
  show { -big - 2 }
  show { big * big }
  show { 7 / 0 }
  show { -7 / 2 }
  show { -7 % 3 }
  show { 7.0 / 0 }
  show { 1 <=> 2.5 }
  show { 1 + nil }
  show { 1 < "a" }
  show { 1 == 1.0 }
end

# Math: a value outside the domain, and arguments that convert or not
2.times do |i|
  show { Math.sqrt(16) }
  show { Math.sqrt(-1.0) }
  show { Math.sqrt("4") }
  show { Math.sqrt(nil) }
  show { Math.cos(0) + Math.log2(8) }
end

def fails
  Math.sqrt(-1)
rescue Math::DomainError => e
  e.backtrace.first(2).map { |l| l[/in .*/] }
end
p fails

roots = lambda { Math.cbrt(27.0) }
p roots.call
def Math.cbrt(x) = "mine #{x}"
p roots.call

# dup: the ivars go along, a frozen value gives one that is not
a = [1, [2]]
a.instance_variable_set(:@tag, :kept)
copies = lambda { [a, "text".freeze, { k: 1 }, 5, nil, :s].map { |v| v.dup } }
b = a.dup
p b, b.equal?(a), b[1].equal?(a[1]), b.instance_variable_get(:@tag)
p copies.call, copies.call[1].frozen?

class Array
  def initialize_copy(other)
    replace(other)
    push(:copied)
  end
end
p copies.call, a.dup, a

# names that a stage or a table of the interpreter answers
p [3, 1, 2].sum, [0.5, 1].sum, 2.7.floor, -2.7.ceil, 12.gcd(18), 5.abs, "z".ord, 65.chr
show { [1].no_such }
show { 5.no_such }

# blocks: more and fewer values than parameters, break, next, redo, and a
# block in a block
p [[1, 2], [3, 4]].map { |x, y| x * y }
p [[1, 2], [3, 4]].map { |x| x }
p [1, 2, 3].each { |x| break x * 10 if x == 2 }
p [1, 2, 3].map { |x| next 0 if x == 2; x }
tries = 0
p [1, 2].map { |x| tries += 1; redo if tries == 1; [x, tries] }
p (1..3).inject { |s, x| s + [x].sum { |y| y * 2 } }
p [1, 2, 3].count { |x| x.odd? }, [1, 2, 3].each_slice(2).to_a
p({ a: 1, b: 2 }.sum { |k, v| v })

# a method that comes later takes the place of the builtin one
calls = lambda { [5.abs, "ab".reverse, [1, 2].first, 1 + 1] }
p calls.call
class Integer
  def abs = "my abs"
end
class String
  def reverse = "my reverse"
end
p calls.call
class Integer
  alias_method :plus, :+
  def +(other) = plus(other).plus(100)
end
p calls.call
