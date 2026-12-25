# x[i] op= v, @x op= v, and, or and Symbols of the source, which the
# evaluator takes by a short way
a = [1, 2.5, "s", nil, 9223372036854775807]
i = 0
a[i] += 1
a[1] *= 2
a[2] += "t"
a[4] += 1
a[-1] -= 1
p a
begin
  a[3] += 1
rescue NoMethodError
  puts "nil"
end
begin
  a[9] += 1
rescue NoMethodError
  puts "past the end"
end
# the value moves the index, the Array and the variable that holds it
b = [10, 20]
kept = b
b[i] += (i = 1; b = nil; GC.start; 5)
p kept, b, i
c = [1, 2, 3]
c[2] += (c.clear; 7)
p c
f = [1].freeze
begin
  f[0] += 1
rescue FrozenError => e
  puts e.class
end
p [5].tap { |x| x[0] += (break :left if x; 1) }

class Counter
  def initialize = (@n = 1; @s = +"a")
  def run
    3.times { @n += @n; @s += "b" }
    @n -= (@n = 100; 1)
    [@n, @s, (@none and 1), (@none or :other), (@n && @s)]
  end
end
p Counter.new.run
p Counter.new.freeze.then { |x| x.run rescue $!.class }
2.times { p [:plain, :"with space", :"é", %s(x)] }

class Array
  def []=(at, v)
    insert(at, v)
  end
end
d = [1, 2]
d[0] += 5
p d
