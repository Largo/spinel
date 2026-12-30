# Operators in compiled code: numbers in registers, the way out to Bignum and
# Float, and the methods of the program.
def add(a, b) = a + b
def sub(a, b) = a - b
def mul(a, b) = a * b
def div(a, b) = a / b
def mod(a, b) = a % b
def shl(a, b) = a << b
def shr(a, b) = a >> b
def band(a, b) = a & b
def bor(a, b) = a | b
def bxor(a, b) = a ^ b
def eq(a, b) = a == b
def ne(a, b) = a != b
def lt(a, b) = a < b
def le(a, b) = a <= b
def gt(a, b) = a > b
def ge(a, b) = a >= b
def neg(a) = -a
def if_eq(a, b) = if a == b then 1 else 2 end
def unless_eq(a, b)
  return 3 unless a == b
  4
end
def if_lt(a, b) = a < b ? 5 : 6
def while_ne(a, b)
  n = 0
  while a != b
    n += 1
    break if n > 2
  end
  n
end
OPS = %i[add sub mul div mod shl shr band bor bxor eq ne lt le gt ge if_eq unless_eq if_lt while_ne]
def try(m, a, b)
  send(m, a, b)
rescue ZeroDivisionError, TypeError, NoMethodError, ArgumentError, FloatDomainError, RangeError => e
  e.class
end
big = 2**62
max = 2**63 - 1
nan = 0.0 / 0
vals = [0, 1, -1, 7, -7, 3, 64, big, -big, max, -max - 1, 2**64, 0.0, -0.0, 1.5, -7.25, 1e300, Float::INFINITY, nan]
OPS.each do |m|
  45.times { try(m, 5, 3) }
  small = %i[shl shr].include?(m)
  puts "#{m}: #{vals.map { |a| vals.map { |b| small && (b > 100 || b < -100) ? 0 : try(m, a, b) }.inspect }.uniq.join(" ")}"
  45.times { try(m, 5.5, 3.25) }
  puts "#{m}: #{vals.map { |a| [1, 2.5, nil, "x", :s].map { |b| try(m, a, b) }.inspect }.uniq.join(" ")}"
end
p vals.map { |v| neg(v) }

class Vec
  attr_reader :x
  def initialize(x) = @x = x
  def ==(o) = o.is_a?(Vec) && @x == o.x
  def !=(o) = :never
  def [](i) = @x + i
  def +(o) = Vec.new(@x + o.x)
  def <(o) = @x < o.x ? :less : nil
  def coerce(n) = [Vec.new(n), self]
  def self.[](a) = new(a)
  def inspect = "<#{@x}>"
end
def at(a, i) = a[i]
v = [Vec.new(1), Vec.new(2), Vec.new(1)]
45.times { v.each { |a| v.each { |b| eq(a, b); ne(a, b); add(a, b); lt(a, b); if_eq(a, b); unless_eq(a, b); if_lt(a, b) } } }
p v.map { |a| v.map { |b| [eq(a, b), ne(a, b), add(a, b), lt(a, b), if_eq(a, b), unless_eq(a, b), if_lt(a, b)] } }
p at(v[0], 5), at(Vec, 6), at([7], 0), at({ 1 => 8 }, 1), at("abc", 1), add(1, v[0]), while_ne(v[0], v[1])

# Symbols, nil, true and false
same = [:a, :b, nil, true, false, "a", 1]
45.times { |i| same.each { |a| eq(a, same[i % 7]); ne(a, :a); if_eq(a, nil) } }
p same.map { |a| same.map { |b| [eq(a, b), ne(a, b), if_eq(a, b), unless_eq(a, b)] } }

# the program takes an operator, after it was compiled
def sum(n)
  t = 0
  i = 0
  while i < n
    t += i
    i += 1
  end
  t
end
45.times { sum(3) }
p sum(1000)
class Symbol; def ==(o) = :sym; end
p eq(:a, :a), ne(:a, :a), if_eq(:a, :b), eq(1, 1)
class NilClass; def ==(o) = false; end
p eq(nil, nil), ne(nil, nil), if_eq(nil, nil)
class String; def ==(o) = o.length; end
p eq("a", "bcd"), if_eq("a", "b"), at("abc", 0)
class Float; def +(o) = "float"; end
p add(1.5, 2.5), add(1, 2), sub(1.5, 1.0)
class Integer
  alias plus +
  def +(o) = plus(o).plus(1)
end
p add(1, 2)
r = sum(3)
class Integer; def +(o) = plus(o); end
p r, sum(3)
