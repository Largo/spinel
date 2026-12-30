# The arithmetic a literal mask reads at once (int_mask_wrap.rb), where the
# word is 32 bits: the products here pass 2**31 and stay far below 2**63, so
# a 64-bit target computes them either way, and a 32-bit one answers only
# because the masked product wraps. Every mask, operand and answer fits 31
# bits; a mask of 0x8000_0000 or more is a Bignum literal on that target and
# is not this.

def mix(k, m)
  (k * m + 12345) & 0xffff
end
def top(k, m)
  (k * m) & 0x7fffffff
end
def step(s)
  (s * 1103515245 + 12345) % 1073741824
end
def shl(k)
  ((k << 30) + (k << 20) + k) & 0x7ff00fff
end
def diff(a, b)
  (a - b - b) & 0xff
end
def mask_first(a, b)
  0xfff & -(a * b)
end

p mix(70_000, 70_000), mix(-70_000, 70_000)
p top(70_000, 70_000), top(-70_000, 70_000), top(46_341, 46_341)
s = 1
5.times { s = step(s) }
p s
p shl(3), shl(-3), shl(2_000_000_000)
p diff(-2_000_000_011, 1_999_999_973), diff(2_000_000_011, -1_999_999_973)
p mask_first(2_000_000_011, 1_999_999_973), mask_first(-65_537, 65_539)
