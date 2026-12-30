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
