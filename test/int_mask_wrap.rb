# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# Integer arithmetic whose answer is masked at once: `(k * C) & M` with a
# literal M from 0 to 2**63 - 1, and `(k * C) % P` with P a literal power of
# two. The low bits of an exact answer depend only on the operands' low bits
# for + - * unary minus, << by a literal, & | ^ and ~, so the product may pass
# the word and the masked answer is still CRuby's. The default overflow mode
# raised RangeError at the product; wrap computed it; promote went through a
# Bignum. One answer in all three modes.

BIG = 0x7fff_ffff_ffff_fff0
NEG = -0x7fff_ffff_ffff_fff0

# hash steps: a product, and a product and a sum, past 2**63
def mix(k)
  (k * 0xcc9e2d51) & 0xffffffff
end
def lcg(s)
  (s * 6364136223846793005 + 1442695040888963407) & 0xffffffffffff
end
p mix(BIG), mix(NEG), mix(12345)
p lcg(42), lcg(BIG), lcg(NEG)

# the masks: 0xff, 0xffff_ffff, 2**62, 2**63 - 1, 0, and the mask first
def m8(a, b)
  (a * b) & 0xff
end
def m32(a, b)
  (a * b) & 0xffff_ffff
end
def top62(a, b)
  (a * b) & 4611686018427387904
end
def max63(a, b)
  (a * b + 1) & 9223372036854775807
end
def none(a, b)
  (a * b) & 0
end
def mask_first(a, b)
  0xffff & (a * b)
end
def mask_in_parens(a, b)
  (a * b) & (0xfff)
end
p m8(BIG, BIG), m8(NEG, 3), m8(-1, 1)
p m32(BIG, BIG), m32(NEG, BIG), m32(-1, -1)
p top62(BIG, 3), top62(NEG, 5), top62(3, 5)
p max63(BIG, BIG), max63(NEG, 3), max63(-1, 1)
p none(BIG, BIG)
p mask_first(BIG, BIG), mask_first(NEG, 3)
p mask_in_parens(BIG, BIG)

# sums and differences past the word, and a negation
def sum3(a, b, c)
  (a + b + c) & 0xff
end
def diff(a, b)
  (a - b) & 0xffff_ffff
end
def neg(a, b)
  (-(a * b)) & 0xffff
end
def neg_min(a)
  (-(a - 16)) & 0xff
end
p sum3(BIG, BIG, BIG), sum3(NEG, NEG, NEG)
p diff(NEG, BIG), diff(BIG, NEG)
p neg(BIG, BIG), neg(NEG, 77)
p neg_min(NEG)

# % by a power of two: never negative for a positive divisor
def mod4096(a, b)
  (a * b - 7) % 4096
end
def mod1(a, b)
  (a * b) % 1
end
def lcg_mod(s)
  (s * 1103515245 + 12345) % 2147483648
end
def mod_top(a, b)
  (a * b) % 4611686018427387904
end
p mod4096(BIG, BIG), mod4096(NEG, 3), mod4096(-5, 1), mod4096(0, 0)
p mod1(BIG, BIG)
p lcg_mod(BIG), lcg_mod(NEG), lcg_mod(12345)
p mod_top(BIG, 5), mod_top(NEG, 5)

# << by a literal, 0 to 62
def shl(a)
  ((a << 40) + (a << 3)) & 0x7fff_ffff
end
def shl62(a)
  ((a << 62) | (a << 0)) & 4611686018427387911
end
def rotl17(x)
  ((x << 17) | (x >> 46)) & 0x7fff_ffff_ffff_ffff
end
p shl(BIG), shl(NEG), shl(1)
p shl62(3), shl62(NEG), shl62(-1)
p rotl17(BIG), rotl17(0x1234_5678_9abc_def0)

# & | ^ ~ between the arithmetic and the mask
def bits(a, b, c)
  (((a * b) | c) ^ (a + b)) & 0xfff
end
def inv(a, b)
  (~(a * b)) & 0xffff
end
def xorshift(x)
  ((x ^ (x << 13)) * 0x1e3779b97f4a7c15) & 0xffff_ffff
end
def and_inside(a, b)
  ((a * b) & (a + b)) & 0xffff
end
p bits(BIG, BIG, 5), bits(NEG, BIG, -9)
p inv(BIG, BIG), inv(NEG, 7)
p xorshift(BIG), xorshift(NEG), xorshift(88172645463325252)
p and_inside(BIG, BIG), and_inside(NEG, BIG)

# a mask inside a mask, and a masked answer used on
def nested(a, b)
  ((((a * b) & 0xffff_ffff) * b + a) & 0xffff) + 1
end
p nested(BIG, BIG), nested(NEG, BIG)

# what ends the tree: a call, abs, >>, / and ** are computed exactly, and
# the arithmetic over their answers is masked
def square(n)
  n * n
end
def call_leaf(a)
  (square(a) * 3 + a.abs) & 0xffffff
end
def shr_leaf(a, b)
  ((a >> 3) * b) & 0xff
end
def div_leaf(a, b)
  ((a / 3) * b + 5) % 256
end
def pow_leaf(a)
  ((2**62 + a) * 3) & 0xff
end
p call_leaf(3_000_000_000), call_leaf(-3_000_000_000)
p shr_leaf(BIG, BIG), shr_leaf(NEG, BIG)
p div_leaf(BIG, BIG), div_leaf(NEG, BIG)
p pow_leaf(5), pow_leaf(-5)

# operands that are elements, instance variables that start out nil, and
# an operand evaluated ahead of its operator
class Reg
  def initialize
    @a = nil
    @n = 0
  end

  def load(v)
    @a = v
    self
  end

  def step(k)
    @a = (@a * k + @n) & 0xffff_ffff
    @n = (@n + 1) & 0xff
    @a
  end

  def unset
    @a = nil
    self
  end
end
r = Reg.new.load(BIG)
p r.step(BIG), r.step(NEG), r.step(3)
begin
  r.unset.step(3)
rescue NoMethodError => e
  puts "nil operand: #{e.class}"
end
words = [BIG, NEG, 7, -7]
acc = 0
words.each { |w| acc = (acc * 31 + w * w) & 0xffff_ffff_ffff }
p acc
def ticks
  $ticks = $ticks * 3 + 1
end
$ticks = BIG / 9
p (ticks * 5 + ticks * 7) & 0xffff, $ticks

# loops: FNV-1a, djb2 and a 48-bit generator over many steps
h = 2166136261
"the quick brown fox jumps over the lazy dog".each_byte do |b|
  h = ((h ^ b) * 16777619) & 0xffffffff
end
p h
d = 5381
i = 0
while i < 200
  d = ((d << 5) + d + i) & 0x7fff_ffff_ffff_ffff
  i += 1
end
p d
s = 0x1234_5678_9abc
sum = 0
i = 0
while i < 1000
  s = (s * 0x5DEECE66D + 0xB) & 0xffff_ffff_ffff
  sum = (sum + (s >> 16)) % 4294967296
  i += 1
end
p s, sum
