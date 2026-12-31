# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# spinel: not-cruby -- the default Integer overflow policy raises RangeError.
# A counter stepped in a loop has no overflow check where the loop's
# condition or its small steps keep it in the word (src/analyze_range.c).
# Here each loop leaves the word, by a bound at its end, by another step, by
# a loop that asks too late, or by growing faster than a step at a time: the
# operator raises RangeError, and does not wrap.

MAXI = 9223372036854775807
HALF = 4611686018427387904

def check(what)
  puts "#{what}: #{yield}"
rescue RangeError => e
  puts "#{what}: #{e.class}, #{e.message}"
end

# to the ends of the word
def upto_the_last(n)
  i = n - 3
  while i <= n
    i += 1
  end
  i
end
def down_to_the_first(n)
  i = n + 3
  i -= 1 while i >= n
  i
end
def no_condition(n)
  i = n - 2
  loop do
    i += 1
  end
end
check("to the last Integer") { upto_the_last(MAXI) }
check("to the first Integer") { down_to_the_first(-MAXI - 1) }
check("loop") { no_condition(MAXI) }

# `while i < 10` leaves i near 10, and i times 2**57 in the word, but not in
# these loops: each leaves i at 64 or more, where the product is past it
def held
  i = 0
  while i < 10
    i += 1
  end
  i * 0x200_0000_0000_0000
end
def asked_after
  i = 0
  100.times do
    begin
      i += 1
    end while i < 10
  end
  i * 0x200_0000_0000_0000
end
def another_way_round
  i = 1
  while i > 0
    i += 1
    break if i > 100
  end
  i * 0x200_0000_0000_0000
end
def until_another_way_round
  i = 1
  until i < 1
    i += 1
    break if i > 100
  end
  i * 0x200_0000_0000_0000
end
def down_another_way_round
  i = 1
  while i < 10
    i -= 1
    break if i < -100
  end
  i * 0x200_0000_0000_0000
end
def many_steps
  i = 0
  while i < 1
    i += 16; i += 16; i += 16; i += 16; i += 16
  end
  i * 0x200_0000_0000_0000
end
def in_a_block
  i = 0
  while i < 10
    100.times { i += 1 }
  end
  i * 0x200_0000_0000_0000
end
def in_a_loop_of_its_own
  i = 0
  while i < 10
    j = 0
    while j < 100
      i += 1
      j += 1
    end
  end
  i * 0x200_0000_0000_0000
end
def by_a_variable(s)
  i = 0
  while i < 10
    i += s
  end
  i * 0x200_0000_0000_0000
end
def written_too
  i = 0
  j = 9
  100.times do
    while i < 10
      i += 1
      i = j if i == 9
      i += 1
    end
    j = i
    i = 0
  end
  j * 0x200_0000_0000_0000
end
def by_a_closure
  i = 0
  j = 9
  f = -> { i = j }
  100.times do
    i = 0
    while i < 10
      f.call if i == 9
      i += 1
    end
    j = i
  end
  j * 0x200_0000_0000_0000
end
def another_variable
  i = 0
  j = 0
  while j < 100
    i += 1
    j += 1
  end
  i * 0x200_0000_0000_0000
end
def or_else
  i = 0
  j = 0
  while i < 10 || j < 100
    i += 1
    j += 1
  end
  i * 0x200_0000_0000_0000
end
def until_both
  i = 0
  j = 0
  until i > 10 && j > 100
    i += 1
    j += 1
  end
  i * 0x200_0000_0000_0000
end
def negated_test
  i = 20
  while !(i < 10)
    i += 1
    break if i > 100
  end
  i * 0x200_0000_0000_0000
end
check("held") { held }
check("begin ... end while") { asked_after }
check("the other way") { another_way_round }
check("until, the other way") { until_another_way_round }
check("down, the other way") { down_another_way_round }
check("many steps") { many_steps }
check("stepped in a block") { in_a_block }
check("stepped in a loop of its own") { in_a_loop_of_its_own }
check("a step in a variable") { by_a_variable(1); by_a_variable(100) }
check("written in the loop") { written_too }
check("written by a closure") { by_a_closure }
check("another variable's loop") { another_variable }
check("||") { or_else }
check("until ... &&") { until_both }
check("!") { negated_test }

# growing faster than a step at a time
def doubled
  x = 1
  100.times { x += x }
  x
end
def fibonacci
  a = 0
  b = 1
  100.times { a, b = b, a + b }
  a
end
def product
  x = 3
  50.times { x = x * 7 }
  x
end
def filled
  x = 1
  100.times { x = (x | (x - 1)) + 1 }
  x
end
def summed(l)
  s = 0
  l.each { |v| s += v }
  s
end
class Tally
  def initialize = @t = 1
  def grow = @t += @t
  def total = @t
end
check("doubled") { doubled }
check("fibonacci") { fibonacci }
check("product") { product }
check("a carry through filled bits") { filled }
check("sum of a list") { summed([HALF, HALF]) }
check("an instance variable doubled") { t = Tally.new; 100.times { t.grow }; t.total }

# iterators
def times_of(n)
  r = 0
  n.times { |i| r = i * n; break if i > 1 }
  r
end
def from_to(a, b)
  r = 0
  a.upto(b) { |i| r = i + 1 }
  r
end
def range_of(a, b)
  r = 0
  (a..b).each { |i| r = i + 1 }
  r
end
def endless
  (1..).each { |i| return i * 0x200_0000_0000_0000 if i > 100 }
end
def endless_nil
  (1..nil).each { |i| return i * 0x200_0000_0000_0000 if i > 100 }
end
def maybe_endless(n)
  (1..n).each { |i| return i * 0x200_0000_0000_0000 if i > 100 }
end
def of_a_list(l)
  r = 0
  l.each_with_index { |v, i| r = v + i }
  r
end
check("times") { times_of(MAXI) }
check("upto") { from_to(MAXI - 2, MAXI) }
check("a Range") { range_of(MAXI - 2, MAXI) }
check("an endless Range") { endless }
check("a Range to nil") { endless_nil }
check("a Range to a nil in a variable") { maybe_endless(5); maybe_endless(nil) }
check("each_with_index") { of_a_list([1, MAXI]) }

# at the edge of the word
def edge(a, b) = (a >> 1) + (b >> 1)
def edge3(a, b) = (a >> 1) + (b >> 1) + 2
def shifted(a) = (a >> 2) * 4
def shifted5(a) = (a >> 2) * 5
def modulo(a, m) = a % m + 100
def negated(a) = -a - 2
check("two halves") { edge(MAXI, MAXI) }
check("two halves and 2") { edge3(MAXI, MAXI) }
check("a quarter four times") { shifted(MAXI) }
check("a quarter five times") { shifted5(MAXI) }
check("a modulo") { modulo(-1, MAXI) }
check("a negated one") { negated(MAXI) }
