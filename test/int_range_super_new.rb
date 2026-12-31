# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# spinel: not-cruby -- the default Integer overflow policy raises RangeError.
# A `super` in a class's own self.new is Class#new: what it passes reaches
# initialize, so the instance variable has no known range and the `+` of it
# keeps its overflow check (src/analyze_range.c).

HUGE = 0x7fff_ffff_ffff_fff0

def check(what)
  puts "#{what}: #{yield}"
rescue RangeError => e
  puts "#{what}: #{e.class}, #{e.message}"
end

class Raw
  def initialize(r) = @r1 = r
  def sum4 = @r1 + 100
  def self.new(x)
    super(x == 2 ? HUGE : x)
  end
end
check("super of self.new") { Raw.new(1); Raw.new(2).sum4 }
class Raw2
  def initialize(r) = @r2 = r
  def sum5 = @r2 + 100
  def self.new(y)
    y = HUGE if y == 2
    super
  end
end
check("super of self.new after a write") { Raw2.new(1); Raw2.new(2).sum5 }
