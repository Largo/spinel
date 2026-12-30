# What an Enumerator hands to the method that it stands for, and what that
# method gives the block.

# each_entry answers nothing to the method that walks
h = { a: 1, b: 2 }
h.delete_if.each_entry { |x| true }
p h
a = [7, 8, 9]
r = []
a.find_index.each_entry { |x| r << x; true }
p r
a.map!.each_entry { |x| [1, x] }
p a

# a blockless select, group_by, ... over an Enumerator of several values gives one Array
%i[select filter reject partition group_by sort_by min_by max_by find each_entry drop_while map flat_map filter_map].each do |m|
  r = []
  [7, 8].each_with_index.send(m).each { |x| r << x; 1 }
  p [m, r]
  r = []
  Enumerator.new { |y| y.yield 1, 2; y.yield 3 }.send(m).each { |x| r << x; 1 }
  p [m, r]
end
r = []
[7, 8].each.with_index(1).select.map { |x| r << x }
p r

# Hash#select, filter and reject walk a copy and answer a Hash
h = { a: 1, b: 2, c: 3 }
p h.reject.map { |k, v| h.delete(:b); k }
p h
h.select.each_with_index { |(k, v), i| h[:z] = 2; true }
p h
p h.select.with_index { |(k, v), i| i > 0 }
p h.reject.with_index.each { |(k, v), i| i > 0 }
p h.filter.size, h.select.inspect

# StopIteration#result of a pairing Enumerator over one that collects
[h, [1, 2], 1..3].each do |c|
  %i[map select reject group_by partition flat_map sort_by min_by].each do |m|
    e = c.send(m).with_index
    p [m, loop { e.next }]
  end
end

# one? stops at the second hit
r = []
p [1, 2, 3].each.one? { |x| r << x; true }
p r

# to_set reads step by step
g = Enumerator.new { |y| puts "a"; y << 1; puts "b"; y << 2 }
p g.to_set { |x| puts x; x + 1 }

# a yield of nothing gives the block nothing
g = Enumerator.new { |y| y.yield; y.yield 1; y.yield 1, 2; y.yield nil }
%i[each map select flat_map any? find_index find min_by group_by uniq take_while each_entry with_index].each do |m|
  r = []
  g.send(m) { |*x| r << x; m == :take_while || (m == :min_by ? 1 : nil) }
  p [m, r]
end
p g.to_a
p g.next_values, g.next_values, g.next_values, g.next_values
def nothing = (yield; yield 1; yield 1, 2)
to_enum(:nothing).each { |*x| p x }

# sum, inject and reduce with no block
[%w[a b].each, %w[a b].map, Enumerator.new { |y| y << "a" << "b" }, "ab".each_char].each do |e|
  p e.sum(""), e.inject(:+), e.inject("x", :+), e.reduce("+")
end
p [[1], [2]].each.sum([]), (1..3).each_with_index.sum([])

# also through more than one Enumerator, and in next_values
e = [7, 8].each_with_index
g = Enumerator.new { |y| y.yield 1, 2 }
p e.select.next_values, e.drop_while.next_values, g.find.next_values, e.map.next_values
p e.select.map.map { |x| x }
p e.select.map.each { |x| x }
p e.select.to_enum.map { |x| x }
p g.select.map { |x| x }, g.each_entry.map { |x| x }
p h.select.map { |k| k }, h.select.next_values, h.select.partition.next_values

# each_slice and each_cons over a blockless each or each_entry read the Array
%i[each each_entry].each do |m|
  s = [1, 2, 3, 4, 5]
  s.send(m).each_slice(2).map { |x| p x; s.clear }
  s = [1, 2, 3, 4]
  r = []
  s.send(m).each_cons(2).each { |x| r << x; s << 9 if s.size < 6 }
  p r
  s = [1, 2, 3]
  e = s.send(m).each_slice(2)
  s << 4
  p e.to_a, e.size, e, e.each { }
  p loop { e.next }
end
