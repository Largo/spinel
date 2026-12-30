# sort, min, max and minmax order true, false and nil by the <=> a reopening of
# TrueClass, FalseClass or NilClass gives them.
class TrueClass
  def <=>(o); o ? 0 : 1; end
end
class FalseClass
  def <=>(o); o ? -1 : 0; end
end
class NilClass
  def <=>(o); o.nil? ? 0 : -1; end
end
def t
  p yield
rescue ArgumentError => e
  puts e.message
end
t { [true, false].min }
t { [false, true].min }
t { [true, false].max }
t { [true, false, true, false].sort }
t { [false, true].sort }
t { [true, false].minmax }
t { [true, false, true].max(2) }
t { [true, false, true].min(2) }
t { [3, 1, 2].sort_by { |v| v > 1 } .first }
t { [3, 1, 2].min_by { |v| v > 1 } }
t { [3, 1, 2].max_by { |v| v > 2 } }
a = [true, false, false]
a.sort!
t { a }
t { [true, false].sort { |x, y| y <=> x } }
t { [[true, 1], [false, 2]].sort }
t { [[true, 1], [false, 2]].min }
t { [true] <=> [false] }
t { { true => 1, false => 2 }.sort }
t { { a: true, b: false }.min_by { |k, v| v } }
t { [true, 1].min }
t { [nil, nil].max }
t { [1, true].min }
t { ["a", nil].max }
t { [nil, 1].min }
t { [nil, "a"].minmax }
t { [nil, 1].sort }
t { [nil, nil, 2].sort }
t { [nil, nil].min }
t { [nil, true, nil].min }

# an Array asks the best so far for its <=>, an Enumerable each new item
class Pick
  def initialize(n); @n = n; end
  def <=>(o); puts "#{@n} <=>"; 1; end
  def inspect; "P#{@n}"; end
end
c = [Pick.new(1), Pick.new(2), true]
c.pop
t { c.min }
t { c.max }
t { c.each.min }
t { c.each.max }
