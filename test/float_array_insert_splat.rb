# Array#insert on a Float array takes its values from a splat of an Array
# that is no literal: a copy, the array itself, an Integer array, a slot of an
# object, a method's answer.
def copy_and_self
  a = [1.5, 2.5, 3.5]
  b = a.dup
  a.insert(1, *b)
  p a
  a.insert(1, *a)
  p a
  p b
  p(a.insert(-2, *b).size)
  p a.last(5)
end
copy_and_self

def places
  b = [7.5, 8.5]
  a = [1.0, 2.0]
  a.insert(0, *b)
  p a
  a.insert(a.size, *b)
  p a
  a.insert(-1, *b, 9.0)
  p a
  a.insert(2, 0.5, *b, *b)
  p a
  a = [1.0]
  a.insert(3, *b)
  p a
  a.each { |f| p f }
  begin
    a.insert(-9, *b)
  rescue IndexError => e
    puts e.message
  end
  p a
end
places

def kinds
  a = [1.5]
  e = a.first(0)
  p a.insert(0, *e)
  p a.insert(0, *a.map { |f| f * 2 })
  n = [nil, 4.5]
  c = [0.5, 1.5]
  c.insert(1, *n)
  p c
  p c[1]
  i = [3, 4]
  d = [0.5, 1.5]
  d.insert(1, *i)
  p d
end
kinds

class Series
  attr_accessor :points
  def initialize(points)
    @points = points
  end

  def add(at, more)
    @points.insert(at, *more)
  end

  def tail
    @points.last(2)
  end
end
s = Series.new([0.25, 0.5])
p s.add(1, [1.0, 2.0])
s.points.insert(0, *s.tail)
p s.points
$g = [9.5, 8.5]
$g.insert(1, *s.points)
p $g
$g.insert(1, *$g)
p $g.size

frozen = [1.5].freeze
begin
  frozen.insert(0, *$g)
rescue => e
  puts e.class
end
p frozen

ints = [1, 2]
ints.insert(1, *ints)
p ints
strs = %w[a b]
strs.insert(1, *strs)
p strs
mixed = [1, "a", :b]
mixed.insert(1, *mixed)
p mixed
