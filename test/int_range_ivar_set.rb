# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# spinel: not-cruby -- the default Integer overflow policy raises RangeError.
# instance_variable_set writes a variable that every written assignment gives
# a small value: it has no known range, and its `+` keeps the overflow check
# (src/analyze_range.c).
HUGE = 0x7fff_ffff_ffff_fff0

class Slot
  def initialize = @small = 1
  def after = @small + 100
end
s = Slot.new
puts s.after
s.instance_variable_set(:@small, HUGE)
begin
  puts s.after
rescue RangeError => e
  puts "#{e.class}, #{e.message}"
end
