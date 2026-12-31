# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# spinel: not-cruby -- the default Integer overflow policy raises RangeError.
# An Integer operator with a proved range has no overflow check
# (src/analyze_range.c). What a method of the program's own named by an
# operator takes and answers has no range: the runtime calls it too (`sum`,
# `+=`), so the Integer operators its values reach raise RangeError.

HUGE = 0x7fff_ffff_ffff_fff0

def check(what)
  puts "#{what}: #{yield}"
rescue RangeError => e
  puts "#{what}: #{e.class}, #{e.message}"
end

class Money
  def initialize(n) = @n = n
  def +(other) = @n + other
end
def op_assign
  m = 0
  m = Money.new(HUGE - 1)
  m += 1
  m - -100
end
class Coin
  def initialize(n) = @cents = n
  attr_reader :cents
  def +(coin) = Coin.new(coin.cents)
  def -(less) = less * 2
end
class Acc
  def initialize(v) = @v = v
  attr_reader :v
  def +(n) = Acc.new(n * 2)
  def ===(n) = n * 2 > 4
end
class Low
  def -(less) = HUGE
end
check("a += of an object's own +") { op_assign }
check("a member behind sum") { [Coin.new(1), Coin.new(HUGE)].sum(Coin.new(0)).cents * 2 }
check("a parameter by an operator") { Coin.new(1) - 1; Coin.new(1) - HUGE }
check("a parameter by sum") { Acc.new(0) + 1; [1, HUGE].sum(Acc.new(0)).v }
check("a parameter by when") { Acc.new(0) === 1; case HUGE when Acc.new(1) then 1 end }
check("a parameter by send") { Coin.new(1) - 1; Coin.new(1).public_send(:-, HUGE) }
check("an operator's value") { (Low.new - 1) * 2 }
