# The Hash that to_h builds of pairs found at run time takes a key of another kind afterwards, though all its keys
# were Symbols.
a = { b: 2, a: 1 }
a = a.min_by(4) { |k, v| [v, k] }.to_h
a[7] = 9
p a, a[7], a[:a]

h = { x: 1, y: 2 }
m = h.max_by(1) { |_, v| v }.to_h
m["s"] = :t
p m
g = h.group_by { |_, v| v.odd? }.values.first.to_h
g[nil] = 0
p g
q = h.partition { |_, v| v > 1 }.first.to_h
q.merge!([1] => 2)
p q
e = h.each_slice(1).first.to_h
e.store(1.5, 1)
p e

# the Hash itself where the value is one
def table(v) = v.to_h
same = [nil, { k: 1 }][1]
t = same.to_h
t[:z] = 2
p same, table({ k: 1 }), table([[:k, 1]]), table(nil)
# (a Symbol key keeps it as it is)
n = h.min_by(1) { |_, v| v }.to_h
n[:new] = 3
p n
begin
  bad = [nil, [1]][1].to_h
  bad[1] = 2
rescue TypeError => err
  puts err.message
end
