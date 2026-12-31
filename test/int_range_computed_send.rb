# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# spinel: not-cruby -- the default Integer overflow policy raises RangeError.
# A send of a name the program computes hands its arguments to a method that
# every written call hands small ones: the parameter has no known range, and
# its `+` keeps the overflow check (src/analyze_range.c). So has an attribute
# such a send writes.
HUGE = 0x7fff_ffff_ffff_fff0

class Calc
  attr_accessor :kept
  def initialize = @kept = 1
  def op_one(a) = a + 100
  def op_two(a) = a + 200
  def after = @kept + 100
end

def check(what)
  puts "#{what}: #{yield}"
rescue RangeError => e
  puts "#{what}: #{e.class}, #{e.message}"
end

c = Calc.new
puts c.op_one(1) + c.op_two(1) + c.after
names = %w[one two]
names.each { |n| check("op_#{n}") { c.send("op_#{n}", HUGE) } }
writer = names.size == 2 ? "ke" : "none"
check("a writer") { c.send(writer + "pt=", HUGE); c.after }
