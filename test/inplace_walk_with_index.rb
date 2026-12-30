# map!, select!, reject!, keep_if, delete_if and sort_by! with no block, and
# the block given to with_index or each_with_index: the walk changes the
# receiver, and the call answers what the walk does.
def show(n)
  r = yield
  puts "#{n}: #{r.inspect}"
end

# a literal
show(1) { [1, 2].map!.with_index { |x, i| i == 0 ? "a" : x } }
show(2) { [1, 2].map!.with_index { |x, i| nil } }
show(3) { [1, 2].map!.with_index { |x, i| "a#{i}" } }
show(4) { [1, 2].collect!.with_index(1) { |x, i| [x, i] } }
show(5) { [1, 2].map!.with_index { |x, i| x * 1.5 } }
show(6) { %w[b a].map!.with_index { |x, i| i } }
show(7) { [1, 2].map!.each_with_index { |x, i| x * i } }
show(8) { [1, 2, 3].reject!.with_index { |x, i| i == 0 } }
show(9) { [1, 2, 3].reject!.with_index { |x, i| false } }
show(10) { [1, 2, 3].select!.with_index(1) { |x, i| i == 1 } }
show(11) { [1, 2, 3].select!.with_index { |x, i| true } }
show(12) { [1, 2, 3].filter!.each_with_index { |x, i| i != 1 } }
show(13) { [1, 2, 3].keep_if.with_index { |x, i| true } }
show(14) { [1, 2, 3].delete_if.with_index { |x, i| x == 2 && i == 1 } }
show(15) { %w[b c a].sort_by!.with_index { |x, i| -i } }
show(16) { %w[b c a].sort_by!.each_with_index { |x, i| [x, i] } }
show(17) { [1, 2, 3].delete_if.with_index { |x, i| break x * 10 if i == 1 } }

# a local, a parameter and an instance variable: the Array itself changes
a = [1, 2, 3, 4]
b = a
show(20) { a.reject!.with_index { |x, i| i.odd? }.equal?(a) }
show(21) { [a, b] }
show(22) { a.map!.with_index { |x, i| x.to_s * i } }
show(23) { [a, b] }
def drop_first(v) = v.delete_if.with_index { |x, i| i.zero? }
def order(v) = v.sort_by!.with_index { |x, i| -i }
def only(v, at)
  v.select!.with_index(1) { |x, i| i == at }
end
c = %w[x y z]
show(24) { [drop_first(c), c] }
show(25) { [order(c), c] }
show(26) { [only(c, 2), only(c, 1), c] }
off = 5
show(27) { c.map!.with_index(off) { |x, i| x + i.to_s } }

class Hold
  attr_accessor :v
  def initialize(v) = @v = v
  def number = @v.map!.with_index(1) { |x, i| "#{i}. #{x}" }
  def trim = @v.keep_if.with_index { |x, i| i < 2 }
end
h = Hold.new(%w[p q r])
show(28) { [h.number, h.trim, h.v] }

# a Hash hands its pair and the index
e = { a: 1, b: 2, c: 3 }
show(30) { e.select!.with_index { |(k, v), i| i > 0 } }
show(31) { e.reject!.with_index { |pair, i| pair == [:b, 2] && i == 0 } }
show(32) { e.reject!.with_index { |(k, v), i| false } }
e[:d] = 4
show(33) { e.delete_if.each_with_index { |(k, v), i| i == 1 } }
show(34) { e.transform_values!.with_index(10) { |v, i| v + i } }
show(35) { e.transform_keys!.with_index { |k, i| :"#{k}#{i}" } }
show(36) { e }

# two blocks see their own counters
rows = [[1, 2], [3, 4]]
rows.each { |r| r.map!.with_index { |x, i| x * 10 + i } }
show(40) { rows }

# a frozen receiver raises, and a nil has no such call
[-> { [1].freeze.map!.with_index { |x, i| x } },
 -> { [1].freeze.select!.with_index { |x, i| x } }].each do |l|
  l.call
rescue => err
  puts "#{err.class}: #{err.message}"
end
n = [nil, [1]][0]
show(41) { n&.reject!&.with_index { |x, i| true } }
