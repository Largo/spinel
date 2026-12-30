# A block's value that is a String or a nil the block writes, stored as a
# key by the method it is passed to: the Hash holds the nil key too.
def index_by(a)
  h = {}
  a.each { |x| h[yield(x)] = x }
  h
end
p index_by([1, 2, 3]) { |x| x > 1 ? "big" : nil }
p index_by(%w[a bb]) { |s| s.upcase if s.size > 1 }

g = [1, 2, 3].group_by { |x| x > 1 ? "big" : nil }
p g, g.keys, g[nil], g["big"]
g.each { |k, v| puts "#{k.inspect}: #{v.sum}" }
p %w[a bb].group_by { |s| next if s == "a"; s }
p [1, 2].group_by { |x| case x when 1 then "one" end }
p (1..4).group_by { |x| "even" if x.even? }
p({ a: 1, b: 2 }.group_by { |k, v| v == 1 ? nil : k.to_s })

class Shelf
  attr_reader :by
  def initialize(names)
    @by = names.group_by { |n| n.start_with?("x") ? nil : n[0] }
  end
  def unnamed = @by[nil]
end
s = Shelf.new(%w[apple xenon avocado])
p s.by, s.unnamed

# (no nil: the keys stay Strings)
h = %w[a bb cc].group_by { |s| s.size.to_s }
p h, h.keys.map(&:to_i)
p %w[a b a].tally

# a block that yields on, given to the method itself
def deep(n)
  h = {}
  h[yield] = n
  return h if n == 0
  deep(n - 1) { yield }
end
p deep(3) { 5 }, deep(2) { nil }
