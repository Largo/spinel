# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# spinel: not-cruby -- the default Integer overflow policy raises RangeError.
# What the masked arithmetic of int_mask_wrap.rb does not cover keeps the
# default mode's checked operators: a product past the word raises RangeError
# where CRuby answers through a Bignum.
#  - a mask of 2**63 or more, or a negative one: the answer keeps bits past
#    the word, so the product's own are needed;
#  - `>>` and `/` over the product: they bring its high bits down;
#  - a `%` by anything but a literal power of two, or by a negative one;
#  - a `<<` by a count that is not a literal, or by 63;
#  - the product kept in a variable and masked on the next line.

BIG = 0x7fff_ffff_ffff_fff0

def check(what)
  v = yield
  puts "#{what}: #{v}"
rescue RangeError => e
  puts "#{what}: #{e.class}, #{e.message}"
end

def mask_2_63(a, b)
  (a * b) & 9223372036854775808
end
def mask_64_ones(a, b)
  (a * b) & 0xffff_ffff_ffff_ffff
end
def mask_negative(a, b)
  (a * b) & -256
end
def mask_inverted(a, b)
  (a * b) & ~0x20
end
def shr_over(a, b)
  ((a * b) >> 60) & 0xff
end
def div_over(a, b)
  ((a * b) / 4) & 0xff
end
def mod_ten(a, b)
  (a * b) % 1000
end
def mod_negative(a, b)
  (a * b) % -4096
end
def shl_by(a, n)
  (a << n) & 0xff
end
def shl_63(a)
  (a << 63) & 0xff
end
def stored(a, b)
  t = a * b
  t & 0xff
end
def unmasked_operand(a, b)
  (a * b).abs & 0xff
end

check("mask 2**63") { mask_2_63(BIG, 3) }
check("mask 2**64 - 1") { mask_64_ones(BIG, 3) }
check("mask -256") { mask_negative(BIG, 3) }
check("mask ~0x20") { mask_inverted(BIG, 3) }
check(">> over the product") { shr_over(BIG, 3) }
check("/ over the product") { div_over(BIG, 3) }
check("% 1000") { mod_ten(BIG, 3) }
check("% -4096") { mod_negative(BIG, 3) }
check("<< by a variable") { shl_by(BIG, 8) }
check("<< 63") { shl_63(BIG) }
check("stored first") { stored(BIG, 3) }
check("abs between") { unmasked_operand(BIG, 3) }

# the same expressions on values that stay in the word answer as before
check("mask -256, small") { mask_negative(1000, 3) }
check("mask ~0x20, small") { mask_inverted(1000, 3) }
check(">>, small") { shr_over(1 << 40, 1 << 21) }
check("% -4096, small") { mod_negative(1000, 3) }
check("<< by a variable, small") { shl_by(3, 8) }
check("stored first, small") { stored(1000, 3) }
