# A Hash with no entry, and one that grows entry by entry: each table size, full and with
# deletions, answers as any other
def show(what, h) = puts("#{what}: #{h.size} #{h.to_a.inspect}")
def err = yield && nil rescue puts("#{$!.class}: #{$!.message[0, 60]}")

# every method that reads or empties a Hash, on one that never held an entry
e = {}
p e.size, e.empty?, e[:a], e.key?(:a), e.value?(nil), e.fetch(:a, 1), e.dig(:a), e.keys, e.values, e.to_a, e.first, e.shift
p e.delete(:a), e.delete(:a) { |k| [k] }, e.any?, e.min_by { 1 }, e.sum { 1 }, e.each { p 1 }.equal?(e), e.map { 1 }
p e.clear.equal?(e), e.rehash.equal?(e), e.compact!.nil?, e.compact.size, e.reject! { true }.nil?, e.select! { true }.nil?
p e.delete_if { true }.size, e.keep_if { true }.size, e.transform_values { 1 }.size, e.transform_keys { 1 }.size
p e.invert.size, e.sort, e.group_by { 1 }.size, e.hash == {}.hash, e == {}, e.eql?({}), e.merge({}).size, e.slice(:a).size
p e.except(:a).size, e.dup.size, e.clone.size, e.replace({}).equal?(e), e.update({}).size, Marshal.load(Marshal.dump(e)).size
p e.assoc(1), e.rassoc(1), e.key(1), e.values_at(1), e.fetch_values, e.compare_by_identity.compare_by_identity?, e.size
err { e.fetch(:a) }
err { {}.freeze[:a] = 1 }
err { {}.freeze.clear }
err { {}.freeze.delete(1) }
e.clear
e[:b] = 1
show "filled after a clear", e

# a copy, a default and a default proc go with an empty Hash
d = Hash.new(5)
p d[:x], d.dup[:x], d.clone[:x], d.merge({})[:x], d.size
pr = Hash.new { |h, k| h[k] = k.to_s }
c = pr.dup
c[:p]
show "default proc", c
show "original", pr
a = {}
b = a.dup
b[1] = 2
a[3] = 4
show "a", a
show "b", b
show "merged into empty", {}.merge({ 1 => 2, 3 => 4 })
show "replaced", {}.replace({ 1 => 2 })
class Sub < Hash; end
s = Sub.new
p s.size, s[1], s.to_a, s.dup.class
s[1] = 2
show "subclass", s
show "subclass copy", s.merge({ 3 => 4 })

# 0 to 40 entries, one by one: found, missed, in order; written again; taken out again
def key(i) = [i, :"k#{i}", "s#{i}", [i], i * 1.5, nil][i % 6]
(0..40).each do |n|
  h = {}
  want = []
  n.times do |i|
    k = i < 6 ? key(i) : "x#{i}"
    k = [i, :"k#{i}", "s#{i}", [i], i * 1.5][i % 5] if i >= 6 && i.odd?
    h[k] = i
    want << k
    raise "size #{n} #{i}" unless h.size == want.size
    raise "found #{n} #{i}" unless want.each_with_index.all? { |w, j| h[w] == j && h.key?(w) }
    raise "missed #{n} #{i}" if h.key?(:none) || h.key?(-1) || h.key?("none") || h.key?([:none])
  end
  raise "order #{n}" unless h.keys == want && h.values == (0...n).to_a
  want.each_with_index { |k, i| h[k] = i + 1 }
  raise "again #{n}" unless h.keys == want && h.values == (1..n).to_a
  c, m, r = h.dup, h.merge({ zz: 1 }), h.rehash.to_a
  raise "copy #{n}" unless c == h && m.size == n + 1 && m.keys.last == :zz && r == h.to_a && h.hash == c.hash
  kept = want.each_with_index.reject { |_, i| i % 3 == 1 }.map(&:first)
  want.each_with_index { |k, i| raise "delete" unless i % 3 != 1 || h.delete(k) == i + 1 }
  raise "left #{n}" unless h.keys == kept && kept.all? { |k| h.key?(k) } && c.size == n
  c = h.dup
  h[:more] = 0
  raise "more #{n}" unless h.keys == kept + [:more] && c.keys == kept
  h.shift while h.size > 1
  raise "shift #{n}" unless h.to_a == [[:more, 0]]
  h.clear
  raise "clear #{n}" unless h.empty? && !h.key?(:more)
  (n + 3).times { |i| h[i] = i }
  raise "refill #{n}" unless h.keys == (0...n + 3).to_a
end
puts "sizes"

# keys that all have one hash: a full small table still ends each probe
class Same
  attr_reader :n
  def initialize(n) = @n = n
  def hash = 7
  def eql?(o) = o.is_a?(Same) && o.n == n
end
(1..20).each do |n|
  h = {}
  n.times { |i| h[Same.new(i)] = i }
  raise "same #{n}" unless n.times.all? { |i| h[Same.new(i)] == i } && h[Same.new(n)].nil? && !h.key?(Same.new(-1))
  h.delete(Same.new(0))
  raise "same less #{n}" unless h.size == n - 1 && (1...n).all? { |i| h[Same.new(i)] == i } && h[Same.new(0)].nil?
end
puts "one hash"

# an object with the hash of an Integer or a Symbol, asked for by either side
class Like
  def initialize(v) = @v = v
  def hash = @v.hash
  def eql?(o) = (o.is_a?(Like) ? o.v : o) == @v
  attr_reader :v
end
[5, :five].each do |v|
  h = { v => 1 }
  h[Like.new(v)] = 2
  p h.size, h[v], h[Like.new(v)]
  h = { Like.new(v) => 1 }
  h[v] = 2
  p h.size, h[v], h.values
end

# a key it holds can be stored while it is walked, a new one cannot, at each size
[1, 3, 4, 7, 8, 9].each do |n|
  h = n.times.to_h { |i| [i, i] }
  h.each { |k, v| h[k] = v + 1 }
  p h.values
  err { h.each { h[:new] = 1 } }
  p h.size
end
err { {}.each { 1 }[:x] = 1; raise "stored" }

# by identity from the empty Hash on
i = {}.compare_by_identity
k1, k2 = "a".dup, "a".dup
i[k1] = 1
i[k2] = 2
i[:s] = 3
i[1] = 4
p i.size, i[k1], i[k2], i["a".dup], i[:s], i[1], i.dup.compare_by_identity?

# a String key is copied when it goes in, also where the table grows for it
h = {}
ks = Array.new(9) { |j| "key#{j}".dup }
ks.each { |k| h[k] = k }
ks.each { |k| k << "!" }
p h.keys, h.keys.all?(&:frozen?), h["key3"], h["key3!"]

# many small ones, with collections between
all = Array.new(3000) { |j| (j % 10).times.to_h { |x| [x.even? ? x : "k#{x}", [j, x]] } }
GC.start
p all.each_with_index.all? { |x, j| x.size == j % 10 && x.values == (j % 10).times.map { |y| [j, y] } }
t = 4.times.map { |n| Thread.new { 500.times.map { |j| (j % 9).times.to_h { |x| [x, n] } }.sum(&:size) } }
p t.map(&:value)
def kw(a: 0, **rest) = [a, rest.to_a]
def pass(**o) = kw(**o)
p kw, kw(a: 1), kw(a: 1, b: 2), kw(b: 1, c: 2, d: 3, e: 4), pass, pass(a: 1), pass(z: 1, a: 2)
