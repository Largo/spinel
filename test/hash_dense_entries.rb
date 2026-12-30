# The String- and Integer-keyed Hashes keep their entries one after the other
# in insertion order, with an index of places beside them. Each kind is
# compared here with two parallel Arrays that model it, through deletes in the
# middle, at both ends and during a walk, through growth, and in a Hash big
# enough that a walk remembers its place.
def model_delete(ks, vs, k)
  i = ks.index(k)
  return if i.nil?
  ks.delete_at(i)
  vs.delete_at(i)
end

def check_si(h, ks, vs)
  raise "keys" unless h.keys == ks
  raise "size" unless h.size == ks.size
  i = 0
  h.each do |k, v|
    raise "walk #{i}" unless k == ks[i] && v == vs[i]
    i += 1
  end
  ks.each_with_index { |k, j| raise "get #{k}" unless h[k] == vs[j] }
end

h = {"a" => 1}
ks = ["a"]
vs = [1]
i = 0
while i < 900
  k = "k#{(i * 7919) % 211}"
  if h.key?(k) && i % 3 != 0
    h.delete(k)
    model_delete(ks, vs, k)
  else
    h[k] = i
    at = ks.index(k)
    if at.nil?
      ks << k
      vs << i
    else
      vs[at] = i
    end
  end
  if i % 90 == 89
    h.shift
    ks.shift
    vs.shift
  end
  check_si(h, ks, vs) if i % 60 == 0
  i += 1
end
check_si(h, ks, vs)
puts h.size, h.first.inspect, h.values.sum

# nil values follow their entries when the order closes up
src = {1 => 10}
n = {0 => 5}
i = 1
while i < 300
  n[i] = i % 4 == 0 ? src[i + 500] : i
  i += 1
end
i = 0
while i < 300
  n.delete(i) if i % 3 != 0
  i += 1
end
puts n.size, n.count { |k, v| v.nil? }, n.values.include?(nil), n.compact.size
puts n.to_a.first(6).inspect, n[12].inspect, n[15].inspect, n.fetch(24, -1).inspect
m = n.merge({3 => 33, 1000 => 1})
puts m.size, m[3], m[4].inspect, m.keys.last, m.count { |k, v| v.nil? }

# a full table whose places are mostly live grows, one with many deleted
# places takes them back; steady deletes and inserts keep the order
q = {}
i = 0
while i < 5000
  q["j#{i}"] = "v#{i}"
  q.delete("j#{i - 7}") if i >= 7
  i += 1
end
puts q.inspect
puts q.invert.keys.join(" ")
puts "j4993 j4999 j1".gsub(/j\d+/, q)

# deletes during a walk, and the entry a walk is at
d = {}
40.times { |x| d[x] = "s#{x}" }
seen = []
d.each do |k, v|
  seen << k
  d.delete(k) if k.even?
  d.delete(k + 1) if k % 10 == 4
end
puts seen.inspect, d.keys.inspect

# more than 4096 slots: walks by the place they are at
b = {}
i = 0
while i < 6000
  b[i * 3] = i
  i += 1
end
s = 0
b.each { |k, v| s += k - 3 * v }
b.delete(9)
b.delete(0)
b.each { |k, v| s += k - 3 * v }
puts s, b.size, b.first.inspect, b[9].inspect, b[12], b.key?(17997), b.key?(17998)
c = b.dup
b.clear
puts b.size, c.size, b.key?(12), c == b, c == c.dup
b.replace(c)
puts b == c, b.length

# a store that reads the Hash it stores into
w = {"a" => 1, "b" => 2, "c" => 3}
w.delete("a")
w["c"] += w.keys.size
w["c"] += w.values.size
puts w.inspect
