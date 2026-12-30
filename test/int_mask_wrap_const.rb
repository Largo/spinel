# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# The mask of int_mask_wrap.rb need not be a literal: a constant the program
# writes once with one is as well known, and so is `+ - << **` of the two.
# The arithmetic under it passes the word and answers as CRuby's does.
MASK32 = 0xffffffff
WORD = 64
SEED = 6364136223846793005
MOD = 4294967296

def by_const(k) = (k * 0xcc9e2d51) & MASK32
def by_const_first(k) = MASK32 & (k * 0xcc9e2d51)
def by_shift(k) = (k * 0xcc9e2d51) & ((1 << 32) - 1)
def by_power(s) = (s * SEED + 1) % 2**48
def by_power_less_one(s) = (s * SEED + 1) & (2**48 - 1)
def by_const_modulus(s) = (s * SEED + 1) % MOD
def by_shifted_const(s) = (s * SEED) & ((1 << WORD - 33) - 1)
def largest(a, b) = (a * b) & (2**62 - 1 + 2**62)

[123456789012345, -123456789012345, 0x4000_0000_0000_0000, -0x7fff_ffff_ffff_ffff, 0].each do |v|
  p by_const(v), by_const_first(v), by_shift(v)
  p by_power(v), by_power_less_one(v), by_const_modulus(v), by_shifted_const(v)
  p largest(v, 3)
end

# A constant found by nesting, and one that is a class's own.
class Mix
  M16 = 0xffff
  def initialize(s) = @s = s
  def step
    @s = (@s * SEED + 12345) & MASK32
    (@s * SEED) & M16
  end
end
m = Mix.new(0x2000_0000_0000_0000)
p Array.new(4) { m.step }

# Written before the constant is: the read raises, the product does not.
def early(k) = (k * SEED) & LATE
begin
  early(0x4000_0000_0000_0000)
rescue NameError => e
  puts e.class
end
LATE = 0xff
p early(0x4000_0000_0000_0001)
