# In a program with threads a delete near the front of a Hash moves the
# entries before it, and the tables begin a place later. What refills such a
# Hash starts at the beginning again.
Thread.new { 1 }.join

def ints(n)
  h = {}
  n.times { |i| h[i] = i * 2 }
  h
end

def texts(n)
  h = {}
  n.times { |i| h["k#{i}"] = "v#{i}" }
  h
end

def text_ints(n)
  h = {}
  n.times { |i| h["k#{i}"] = i }
  h
end

def int_texts(n)
  h = {}
  n.times { |i| h[i] = "v#{i}" }
  h
end

def mixed(n) = n.times.to_h { |i| [i.even? ? i : "k#{i}", i.odd? ? i : "v#{i}"] }

a = ints(40)
b = texts(40)
c = text_ints(40)
d = int_texts(40)
e = mixed(40)

40.times { a.shift; b.shift; c.shift; d.shift; e.shift }
p [a, b, c, d, e].map(&:size)
a.replace(ints(30))
b.replace(texts(30))
c.replace(text_ints(30))
d.replace(int_texts(30))
e.replace(mixed(30))
p a.size, a[29], a.keys.sum, b["k29"], c["k29"], d[29], e["k29"], e[28]

# the oldest leaves, a new one comes; one from the middle; the last
1000.times do |i|
  a.delete(i); a[30 + i] = i
  b.delete("k#{i}"); b["k#{30 + i}"] = "v#{i}"
  c.delete("k#{i}"); c["k#{30 + i}"] = i
  d.delete(i); d[30 + i] = "v#{i}"
  e.delete(i.even? ? i : "k#{i}"); e[i.even? ? 30 + i : "k#{30 + i}"] = i
end
p a.first, b.first, c.first, d.first, e.first
p a.keys == (1000...1030).to_a, a[1029], b["k1029"], c["k1029"], d[1029], e["k1029"]
[5, 20, 11, 0, 25].each do |at|
  a.delete(a.keys[at]); b.delete(b.keys[at]); c.delete(c.keys[at]); d.delete(d.keys[at]); e.delete(e.keys[at])
end
p a, b.keys, c.values, d.keys, e.keys
f = a.dup
f.merge!({ 1 => 1, 1010 => 7 })
p f.size, f[1010], f[1], a[1010], e.dup == e, a.select { |k, _| k > 1024 }
a.clear
a[3] = 4
p a

# a nil value stays with its key
g = { "a" => 1, "b" => nil, "c" => 3, "d" => nil, "e" => 5, "f" => 6 }
g.delete("a")
g["z"] = nil
g.delete("c")
p g, g.key(nil), g.compact

# deletes all over a larger Hash, beside inserts, against what an Array of
# the keys says
def churn(h, n, seed)
  order = n.times.map { |i| yield i }
  order.each_with_index { |k, i| h[k] = i }
  x = seed
  fresh = n
  bad = 0
  2500.times do |i|
    x = (x * 1103515245 + 12345) & 0x7fffffff
    at = (x >> 8) % order.size
    at = at % 3 if i % 7 == 0
    k = order.delete_at(at)
    bad += 1 if h.delete(k).nil?
    bad += 1 if h.key?(k)
    next if i % 5 == 0 && order.size > n / 2
    k = yield(fresh)
    h[k] = fresh
    order << k
    fresh += 1
    bad += 1 if h[order[(x >> 4) % order.size]].nil?
  end
  bad += 1 if h.keys != order || order.any? { |k| !h.key?(k) }
  copy = h.dup
  bad += 1 if copy != h || copy.keys != order
  [bad, h.size]
end

numbers = { 0 => 0 }
words = { "" => 0 }
both = { 0 => 0, "" => 0 }
numbers.delete(0)
words.delete("")
both.clear
p churn(numbers, 700, 1) { |i| i * 3 }
p churn(words, 700, 2) { |i| "w#{i}" }
p churn(both, 700, 3) { |i| i.odd? ? "w#{i}" : i }
