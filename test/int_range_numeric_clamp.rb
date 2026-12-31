# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# spinel: not-cruby -- the default Integer overflow policy raises RangeError.
# clamp(1, 7) of an Integer is 1 to 7, and the `+` after it has no overflow
# check (src/analyze_range.c), but not where Numeric has a clamp of its own:
# it stands before Comparable's.
class Numeric
  def clamp(lo, hi) = self > 3 ? 0x7fff_ffff_ffff_fff0 : lo
end
begin
  puts 5.clamp(1, 7) + 100
rescue RangeError => e
  puts "#{e.class}, #{e.message}"
end
