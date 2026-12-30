# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# The operands of masked arithmetic (int_mask_wrap.rb) run left to right, as
# those of any other operator: the left one is read before the right one
# moves what it read, and when both raise it is the left one's error.
class Cpu
  def initialize(mem)
    @mem = mem
    @pc = 0
    @base = 100
  end

  def fetch
    v = @mem[@pc]
    @pc += 1
    v
  end

  def relative = (@pc + @base + fetch) & 0xffff
  def word = (fetch * 256 + fetch) & 0xffff
  def little = (fetch + fetch * 256) % 65536
  def back = (@pc * 1000 - fetch) & 0xffff
  def twice = (@pc * 10 + (@pc * fetch - @pc)) & 0xff
end

cpu = Cpu.new([5, 1, 2, 3, 4, 9, 7])
p cpu.relative, cpu.word, cpu.little, cpu.back, cpu.twice

def bump(a, z) = (a * z + (z += 1)) & 0xff
def scaled(a, z) = ((a * z) + ((z *= 3) * a)) & 0xffff
p bump(3, 5), scaled(3, 5)

i = 3
p((i * 10 + (i += 1)) & 0xff)
p((i * 10 - (i -= 2)) % 256)
p(0xff & (i * (i += 5)))

$n = 1
def step(by) = $n += by
p(($n * 2 + step(4)) & 0xff)

# (an operand taken ahead of its operator wraps as the one written in place does)
$seen = []
def tick(x)
  $seen << x
  x
end
def under_not(a, b) = ((~(tick(a) * tick(b))) | tick(0)) & 0xffff
def under_minus(a, b) = (-(tick(a) * tick(b)) ^ tick(1)) & 0xffff
def not_twice(a, b) = (~(~(tick(a) * tick(b)) - tick(1))) % 65536
def not_then_moved(a, b) = (~(a * b) + (a -= 1)) & 0xffff
big = 4_000_000_000
p under_not(big, big + 1), under_minus(big, big + 1), not_twice(big, big + 1), not_then_moved(big, big + 1)
p $seen

io = [1, 2, 3, 4]
p((io.shift * 16 + io.shift) & 0xff, (io.shift - io.shift) & 0xff)

def both(a, b, s) = (a / b * 2 + Integer(s)) & 0xff
begin
  both(1, 0, "zz")
rescue ZeroDivisionError, ArgumentError => e
  puts e.class
end
