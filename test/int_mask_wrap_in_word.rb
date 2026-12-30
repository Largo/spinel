# spinel: decisions
# The arithmetic a literal mask reads at once (int_mask_wrap.rb), on values
# that never leave the word, checked or wrapping: an 8-bit register machine,
# a 16-bit checksum and a small generator answer the same with the
# mask-wrap decision taken and with it denied.

class Machine
  def initialize
    @a = 0
    @x = 0
    @pc = 0
    @carry = 0
  end

  def adc(v)
    t = @a + v + @carry
    @carry = t > 0xff ? 1 : 0
    @a = t & 0xff
  end

  def inx
    @x = (@x + 1) & 0xff
  end

  def dex
    @x = (@x - 1) & 0xff
  end

  def asl
    @carry = @a >> 7
    @a = (@a << 1) & 0xff
  end

  def branch(rel)
    @pc = (@pc + (rel < 128 ? rel : rel - 256) + 2) & 0xffff
  end

  def neg
    @a = (-@a) & 0xff
  end

  def state
    [@a, @x, @pc, @carry]
  end
end

m = Machine.new
300.times { |i| m.adc(i & 0x3f); m.inx; m.asl if i % 7 == 0 }
5.times { m.dex }
m.branch(250)
m.branch(17)
m.neg
p m.state

def fletcher16(bytes)
  a = 0
  b = 0
  bytes.each do |v|
    a = (a + v) % 256
    b = (b + a) % 256
  end
  (b << 8) | a
end
p fletcher16([1, 2, 3, 250, 251, 252, 0, 7])

def lfsr(s)
  ((s >> 1) | (((s ^ (s >> 2) ^ (s >> 3) ^ (s >> 5)) & 1) << 15)) & 0xffff
end
s = 0xACE1
20.times { s = lfsr(s) }
p s

def rnd15(seed)
  (seed * 1103 + 12345) % 32768
end
r = 42
out = []
6.times { r = rnd15(r); out << r }
p out

def mixed(a, b, c)
  ((a * 31 + b) ^ (c - a)) & 0x3ff
end
p mixed(1000, 7, 3), mixed(-1000, 7, 30), 0x7f & (5 - 9)
