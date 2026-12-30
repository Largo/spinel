# spinel: gc-minor
# spinel: gc-stress
# An old String-keyed Hash that takes new keys is not marked whole by a
# minor collection: only what was added since the last one is. Whatever
# happens between two collections (keys added, the newest deleted and
# another one added in its place, older entries deleted, the order closed
# up by a walk, a String value replaced), every key and value stored must
# be reached.
def junk(n)
  i = 0
  a = nil
  while i < n
    a = "junk-#{i}" * 2
    i += 1
  end
  a
end

# A key that is stored as it is (frozen): it comes, goes with all the
# entries before it, and comes back at the first place. After the return
# the Hash is all that holds it.
def put_low(m, r, c)
  k = "p#{r}".freeze
  m[k] = 1
  m.clear
  m[k] = c
end

h = {}
g = {}
i = 0
while i < 60
  h["a#{i}"] = i
  g["k#{i}"] = "v#{i}"
  i += 1
end
cnt = Hash.new(0)
hn = { "x" => 1 }
m = { "m0" => 0, "m1" => 1 }
msum = 0
GC.start
r = 0
while r < 24
  j = 0
  while j < 6
    h["b#{r}-#{j}"] = r * j
    g["n#{r}-#{j}"] = "w#{r}-#{j}"
    cnt["w#{(r * 7 + j) % 40}"] += 1
    j += 1
  end
  junk(3)
  # the newest entry goes, another takes its place
  h.delete("b#{r}-5")
  h["c#{r}"] = r
  g.delete("n#{r}-5")
  g["m#{r}"] = "m#{r}"
  # an old entry's value is replaced, older entries go
  g["k#{r}"] = "over#{r}"
  h.delete("a#{r * 2}")
  g.delete("k#{r + 30}")
  h["d#{r}"] = -r
  g["t#{r}"] = "t" * (r + 1)
  if r % 3 == 0
    hn["n#{r}"] = nil
  else
    hn["n#{r}"] = r
  end
  if r % 4 == 3
    # a walk closes the order up, then more keys
    c = 0
    h.each_key { |k| c += k.bytesize }
    h["e#{r}"] = c
    c = 0
    g.each_value { |v| c += v.bytesize }
    g["w#{r}"] = c.to_s
  end
  if r % 8 == 7
    h.delete_if { |k, v| v % 5 == 4 }
    h["f#{r}"] = 1
    g.reject! { |k, v| v.bytesize == 7 }
    g["x#{r}"] = "x" * 7
    h.merge!({ "u#{r}" => r, "v#{r}" => r + 1 })
    h["after#{r}"] = 9
  end
  junk(3)
  # an older entry goes, a key is added, and the order is closed up
  # (keys does that) with no collection since the key came
  h.delete("a#{r * 2 + 1}")
  h["z#{r}"] = r
  c = h.keys.size
  g.delete("k#{r + 31}") if r < 20
  g["z#{r}"] = "zv"
  c += g.keys.size
  junk(2)
  put_low(m, r, c)
  junk(2)
  msum += m.size + m["p#{r}"]
  m["m0"] = 0
  m["m1"] = 1
  # the same key kind with a String value made after it
  k2 = "q#{r}".freeze
  g[k2] = "qv#{r}"
  k2 = ""
  junk(2)
  r += 1
end
s = 0
h.each { |k, v| s += k.bytesize + v }
t = 0
g.each { |k, v| t += k.bytesize * 3 + v.bytesize }
puts "#{h.size} #{s} #{g.size} #{t}"
puts h.keys.last(4).inspect
puts g.to_a.last(3).inspect
u = 0
cnt.each { |k, v| u += k.bytesize * v }
nn = 0
hn.each { |k, v| nn += 1 if v.nil? }
puts "#{cnt.size} #{u} #{hn.size} #{nn} #{hn["n3"].inspect} #{hn["n4"].inspect}"
puts "#{m.size} #{msum}"

# several old hashes take a key each between two collections
hs = []
gs = []
i = 0
while i < 40
  hs << { "base#{i}" => i }
  gs << { "base#{i}" => "v#{i}" }
  i += 1
end
GC.start
r = 0
while r < 3
  i = 0
  while i < 40
    hs[i]["r#{r}-#{i}"] = r + i
    gs[i]["r#{r}-#{i}"] = "w#{r}-#{i}"
    gs[i]["base#{i}"] = "o#{r}-#{i}" if i % 3 == r
    i += 1
  end
  junk(5)
  r += 1
end
tot = 0
len = 0
i = 0
while i < 40
  hs[i].each { |k, v| tot += k.bytesize + v }
  gs[i].each { |k, v| len += k.bytesize + v.bytesize }
  i += 1
end
puts "#{tot} #{len} #{hs[39].to_a.inspect} #{gs[7].to_a.inspect}"
