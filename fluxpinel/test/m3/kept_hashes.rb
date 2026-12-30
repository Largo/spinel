# select, reject, transform_values and their kin of a Hash, whose answer is a copy of the entries;
# Time#dup and MatchData#[], warm.
def show(h) = p(h.to_a)
h = { a: 1, "b" => 2, 3 => nil, [4] => 4.0 }
2.times do
  show h.select { |k, v| v }
  show h.filter { |k, v| v.nil? }
  show h.reject { |k, v| v }
  show h.select { |k| k == :a }
  show h.reject { true }
  show h.select { true }
  show h.transform_values { |v| [v] }
  show h.transform_values(&:to_s)
  show h.transform_keys { |k| k.to_s }
  show h.transform_keys(&:to_s)
  show h.transform_keys { 1 }
  h.each_key { |k| p k }
  h.each_value { |v| p v }
  p h.each_key { |k| break k }, h.each_value { |v| break v }, h.select { |k, v| break k }, h.transform_values { |v| break v }
  p h.select { |k, v| next true if v; false }.size
end
show({}.select { true })
show({}.transform_values { true })

# the receiver changes in the block
g = { a: 1, b: 2 }
show g.select { |k, v| g[:"#{k}x"] = 1; g.delete(:b); true }
show g
g = { a: 1, b: 2 }
show g.transform_values { |v| g.clear; v + 1 }
show g
g = { a: 1, b: 2 }
begin
  g.each_key { |k| g[:c] = 1 }
rescue => e
  puts e.message
end
begin
  g.transform_keys { |k| g[:c] = 1 }
rescue => e
  puts e.message
end

# identity, the default and the frozen state
i = { "a" => 1, "b" => 2 }.compare_by_identity
p i.select { true }.compare_by_identity?, i.reject { false }.compare_by_identity?, i.transform_values { 1 }.compare_by_identity?
p i.transform_keys { 1 }.compare_by_identity?
d = Hash.new { |x, k| x[k] = 5 }
d[:a] = 1
p d.select { true }[:q], d.reject { false }[:q], d.transform_values { 1 }[:q], d.transform_keys { 1 }[:q], d.size
f = { a: 1 }.freeze
p f.select { true }.frozen?, f.transform_values { 1 }.frozen?

# a key whose content changed after its store goes with its entry
k = [1]
m = { k => 1, 2 => 3 }
k << 2
show m.reject { |a, b| b == 1 }
show m.select { |a, b| b == 1 }
s = m.select { |a, b| b == 1 }
p s.key?([1, 2]), s.key?([1]), s.rehash.key?([1, 2])

# larger tables
b = (1..200).to_h { |x| [x, x * 2] }
e = b.select { |x, y| x % 50 == 0 }
show e
p e[100], e[101], b.reject { |x, y| x % 50 == 0 }.size, b.transform_values { |y| y + 1 }.values.sum
e[1] = 1
e.delete(50)
show e
o = b.reject { |x, y| x > 3 }
(5..20).each { |x| o[x] = x }
show o

# a key is not hashed again
class Key
  attr_reader :n
  def initialize = @n = 0
  def hash = (@n += 1; 1)
  def eql?(o) = equal?(o)
end
z = Key.new
w = { z => 1, 2 => 3 }
c = z.n
w.select { true }
w.transform_values { 1 }
p z.n - c

# methods of the program
class Hash
  alias old_select select
  def select = :mine
end
p h.select { true }
class Hash
  alias select old_select
end
p h.select { true }.size
class Sub < Hash; end
u = Sub.new.merge!(a: 1)
p u.select { true }.class, u.transform_values { 1 }.class, u.reject { true }.class

# MatchData#[]
r = /(\d)(?<x>\w)?/.match("1a")
/(\d)(\w)?/.match("1a").then { |x| 3.times { p x[0], x[1], x[2], x[3], x[-1], x[0, 2], x[0..1] } }
3.times { p r[:x], r["x"] }
begin
  r[:nope]
rescue IndexError => e
  puts e.message
end
def r.[](x) = "single #{x}"
p r[0]
class MatchData
  alias old_aref []
  def [](x) = "mine #{old_aref(x)}"
end
p "ab".match(/b/)[0]
class MatchData
  alias [] old_aref
end
p "ab".match(/b/)[0], "ab".match(/b/).pre_match, "ab".match(/b/).to_a

# Time#dup
t = Time.utc(2020, 1, 2, 3, 4, 5)
x = t.dup
p x == t, x.equal?(t), x.utc?, x.year
x = Time.at(0).freeze
p x.dup.frozen?, x.clone.frozen?
class Time
  def initialize_dup(o) = (super; $seen = :copied)
end
p t.dup == t, $seen
