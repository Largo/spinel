# A general Array read at an index computed from Integers, and its rotate! and equal-length a[s, n] = b by Arrays of
# Integers, with nil, by itself, and at the edges.
class Window
  attr_accessor :h
  def initialize(other)
    @a = [0] * 16
    @a[15] = other
    @h = 5
  end

  def at_mod = @a[@h % 8]
  def at_sum = @a[@h + 11 - 1]
  def at_neg = @a[-(@h % 3) - 1]
  def at_div(d) = @a[@h / d]
  def turn(n) = @a.rotate!(n).dup
  def put(s, n, v)
    @a[s, n] = v
    @a.dup
  end

  def put_self(s, n)
    @a[s, n] = @a
    @a.size
  end
end

w = Window.new("x")
row = [[1, 2, 3, 4, 5, 6, 7, 8], [nil, 9], "one", nil, [], [1.5, :s]]
p w.at_mod, w.at_sum, w.at_neg, w.at_div(2)
begin
  w.at_div(0)
rescue ZeroDivisionError => e
  puts e.message
end
p w.put(3, 8, row[0])
[8, 1, 15, 16, 0, -3, 35, 7].each { |n| p w.turn(n) }
p w.put(8, 8, row[0]), w.put(9, 8, row[0]), w.put(-2, 2, row[1])
p w.put(0, 1, row[2]), w.put(1, 1, row[3]), w.put(2, 2, row[4]), w.put(0, 2, row[5])
p w.put_self(0, 15), w.turn(4).size
begin
  w.put(-99, 8, row[0])
rescue IndexError => e
  puts e.message
end
odd = [1, "two", 3.0]
p odd.rotate!, odd.rotate!(2), [1, "b"].rotate!, [].rotate!(3)
begin
  [1, "b"].freeze.rotate!
rescue FrozenError => e
  puts e.message
end
w.h = 2**30 + 3
p w.at_mod
