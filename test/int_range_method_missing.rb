# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# spinel: not-cruby -- the default Integer overflow policy raises RangeError.
# A method_missing may answer for any name, so the small value another
# class's method of that name has is no bound of the call's, and its `+`
# keeps the overflow check (src/analyze_range.c).
HUGE = 0x7fff_ffff_ffff_fff0

class Plain
  def amount = 1
end
class Ghost
  def method_missing(name, *args)
    name == :amount ? HUGE : super
  end
  def respond_to_missing?(name, all = false) = name == :amount || super
end

def add_to(o) = o.amount + 100
puts add_to(Plain.new)
begin
  puts Ghost.new.amount + 100
rescue RangeError => e
  puts "#{e.class}, #{e.message}"
end
