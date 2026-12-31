# spinel: decisions
# The Integer `+`, `-` and `*` that have a proved range and so no overflow
# check (src/analyze_range.c, the decision int-range): counters, sums of small
# parts, products of bounded values, through locals, parameters, instance
# variables, constants, attributes and methods. The answers are the same with
# the check and without it. (test/reach/int_range_no_check.rb asserts that
# the checks are gone.)

WIDTH = 40
STEP = 3

class Grid
  attr_reader :rows, :cols
  attr_accessor :hits

  def initialize(rows, cols)
    @rows = rows
    @cols = cols
    @hits = 0
    @cells = Array.new(rows * cols) { |i| i % 7 }
  end

  def at(r, c)
    @hits += 1
    @cells[r * @cols + c]
  end

  def last = at(rows - 1, cols - 1)
  def edge = (rows + cols) * 2 - 4
end

def count_up(n)
  i = 0
  c = 0
  while i < n
    c += 1 if i % 3 == 0
    i += 1
  end
  c * 10 + i
end

def count_down(n)
  i = n
  s = 0
  until i <= 0
    s += i & 15
    i -= 2
  end
  s
end

def tak(x, y, z)
  return z unless y < x
  tak(tak(x - 1, y, z), tak(y - 1, z, x), tak(z - 1, x, y))
end

def checksum(text)
  a = 1
  b = 0
  i = 0
  while i < text.bytesize
    a = (a + text.getbyte(i)) % 65521
    b = (b + a) % 65521
    i += 1
  end
  b * 65536 + a
end

def area(w, h: 2, d: 1) = w * h * d + 1
def pick(n) = n > 2 ? n - 1 : (n == 0 ? 7 : -n)
def total(*parts, base)
  t = base
  parts.each_with_index { |_, i| t += i * STEP }
  t
end

g = Grid.new(6, 9)
puts g.at(2, 3) + g.at(5, 8) + g.last + g.edge
g.hits += 2
puts g.hits
puts count_up(100), count_down(99)
puts tak(9, 5, 1)
puts checksum("The quick brown fox jumps over the lazy dog")
puts area(3) + area(4, h: 5) + area(2, d: 3)
puts pick(9) + pick(0) + pick(2)
puts total(5, 6, 7, 100)
puts (1..10).each { |i| break i * i + WIDTH if i > 5 }
s = 0
4.upto(9) { |i| s += i * i }
9.downto(4) { |i| s -= i }
12.times { |i| s += [i, 5].min + [i, 3].max }
puts s
puts [WIDTH, STEP].max * 2 + (WIDTH >> 2) - -STEP
x = 0
[3, 1, 2].each_index { |i| x = x * 10 + i }
puts x + "héllo".size + "é".ord + -5.abs + 77.clamp(1, 50)
