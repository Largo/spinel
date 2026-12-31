# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# spinel: not-cruby -- the default Integer overflow policy raises RangeError.
# `while i < 10` bounds i, and the product after it has no overflow check
# (src/analyze_range.c), but not where a redo runs the body again and does
# not ask. (In a file of its own: a redo anywhere counts for the program.)

def with_redo
  i = 0
  while i < 10
    i += 1
    redo if i > 5 && i < 100
  end
  i * 0x200_0000_0000_0000
end
begin
  p with_redo
rescue RangeError => e
  puts "#{e.class}, #{e.message}"
end
