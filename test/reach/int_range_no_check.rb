# absent: sp_int_add
# absent: sp_int_sub
# absent: sp_int_mul
# present: sp_int_rg
# Each Integer `+`, `-` and `*` here has a proved range (src/analyze_range.c):
# none keeps its overflow check. A helper of the runtime's own checked
# arithmetic is not named in the C of a program that needs none.
WIDTH = 40

class Grid
  attr_reader :rows, :cols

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

  def edge = (rows + cols) * 2 - 4
  def hits = @hits + 1
end

def count_up(n)
  i = 0
  c = 0
  while i < n
    c += 1 if i % 3 == 0
    i += 1
  end
  c + i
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

g = Grid.new(6, 9)
g.at(2, 3)
puts g.at(5, 8), g.edge, g.hits
puts count_up(100), count_down(99), tak(9, 5, 1)
puts checksum("The quick brown fox jumps over the lazy dog")
puts area(3) + area(4, h: 5) + area(2, d: 3)
s = 0
4.upto(9) { |i| s += i }
(1..5).each { |i| s += i * i }
12.times { |i| s += [i, 5].min }
puts s, WIDTH * 3
