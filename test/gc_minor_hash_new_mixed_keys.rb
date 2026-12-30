# spinel: gc-minor
# spinel: gc-stress
# An old Hash of mixed values, of mixed keys and values, or of Integer keys
# and String values that takes new entries is not marked whole by a minor
# collection: only what was added since the last one is
# (gc_minor_hash_new_string_keys has the String-keyed ones). Whatever happens
# between two collections, every key and value stored must be reached.
def junk(n)
  i = 0
  a = nil
  while i < n
    a = "junk-#{i}" * 2
    i += 1
  end
  a
end

# After the return the Hashes are all that holds the new keys and values.
def add(h, g, r)
  j = 0
  while j < 4
    h["b#{r}-#{j}".freeze] = "sv#{r}-#{j}"
    g[[r, j]] = "av#{r}-#{j}"
    g["s#{r}-#{j}"] = [r, "in#{j}"]
    g["y#{(r * 4 + j) % 30}".to_sym] = r + 0.5
    g[r * 100 + j] = "iv#{r}-#{j}"
    j += 1
  end
  h["arr#{r}"] = ["e#{r}", r]
  h["int#{r}"] = r
end

def add_int(q, r)
  j = 0
  while j < 5
    q[r * 10 + j] = "qv#{r}-#{j}"
    j += 1
  end
end

def over(h, r)
  h["a#{r}"] = "over#{r}"
end

def over_any(g, r)
  g["k#{r}"] = ["over", r]
end

def over_int(q, r)
  q[-r] = "over#{r}"
end

# A key comes, goes with all the entries before it, and comes back at the
# first place.
def put_low(m, w, r)
  k = "p#{r}".freeze
  m[k] = "one"
  m.clear
  m[k] = "two#{r}"
  a = [r, "low"]
  w[a] = 1
  w.clear
  w[a] = "two#{r}"
end

def low_int(z, r)
  z[r] = "one#{r}"
  z.clear
  z[r] = "two#{r}"
end

def total(h)
  s = 0
  h.each { |k, v| s += k.to_s.size * 3 + v.to_s.size }
  s
end

h = { "first" => 1, "second" => "two", "third" => [3] }
g = { "first" => 1, :second => "two", 3 => [3], [4] => nil }
i = 0
while i < 40
  h["a#{i}"] = "v#{i}"
  h["i#{i}"] = i
  g["k#{i}"] = "v#{i}"
  g[-i] = [i]
  i += 1
end
m = { "m" => 1, "n" => "x" }
w = { "m" => 1, :n => "x" }
made = Hash.new { |hh, k| hh[k] = "made #{k}" }
made["zero"] = "0"
made[0] = :zero
q = { 0 => "q0" }
i = 0
while i < 40
  q[-i] = "q#{i}"
  i += 1
end
z = { 0 => "zero", 1 => "one" }
sum = 0
GC.start
r = 0
while r < 20
  add(h, g, r)
  junk(3)
  # the newest entry goes, another takes its place
  h.delete("int#{r}")
  h["c#{r}"] = "cv#{r}"
  g.delete(r * 100 + 3)
  g["m#{r}"] = "mv#{r}"
  # an old entry's value is replaced, older entries go
  over(h, r)
  junk(2)
  h.delete("i#{r}")
  over_any(g, r)
  junk(2)
  g.delete(-r)
  junk(2)
  # an older entry goes, one is added, and the order is closed up (keys
  # does that) with no collection since it came
  h.delete("a#{r + 20}")
  h["z#{r}"] = "zv#{r}"
  sum += h.keys.size
  g.delete("k#{r + 20}")
  g[[r]] = "zv#{r}"
  sum += g.keys.size
  junk(2)
  made["d#{r}"]
  made[r + 1]
  put_low(m, w, r)
  junk(2)
  sum += m["p#{r}"].size + w[[r, "low"]].size + m.size + w.size
  m["m"] = 1
  w[:n] = "x#{r}"
  add_int(q, r)
  junk(2)
  q.delete(r * 10 + 4)
  q[r * 10 + 5] = "again#{r}"
  over_int(q, r)
  junk(2)
  q.delete(-r - 20)
  q[1000 + r] = "end#{r}"
  sum += q.values.size
  junk(2)
  low_int(z, r)
  junk(2)
  sum += z[r].size + z.size
  z[-1] = "minus#{r}"
  if r % 4 == 3
    q.merge!({ 2000 + r => "m#{r}", -r - 1 => "mo#{r}" })
    q[3000 + r] = "after#{r}"
    q.reject! { |k, v| k % 10 == 2 }
    q[4000 + r] = "f#{r}"
    h.merge!({ "u#{r}" => "uv", "a#{r}" => [r] }) { |k, a, b| [k, a, b] }
    h["after#{r}"] = nil
    g.merge!({ "u#{r}" => "uv", "k#{r}" => :sym }) { |k, a, b| "#{k}#{a}#{b}" }
    g["after#{r}"] = nil
    h.delete_if { |k, v| v == "sv#{r}-1" }
    g.reject! { |k, v| v == "iv#{r}-1" }
    h["f#{r}"] = "fv"
    g[[r, r, r]] = "fv"
  end
  if r % 9 == 8
    x = g.dup
    x[[r, "dup"]] = "dv#{r}"
    junk(2)
    sum += total(x)
    g.compact!
    g[["compact", r]] = "cv#{r}"
    junk(2)
  end
  junk(2)
  r += 1
end
puts "#{h.size} #{total(h)} #{g.size} #{total(g)} #{sum}"
puts h.to_a.last(4).inspect
puts g.to_a.last(4).inspect
puts "#{made.size} #{made["d3"]} #{made[4]} #{made[0].inspect} #{made.to_a.last(2).inspect}"
puts m.to_a.inspect
puts w.to_a.inspect
s = 0
q.each { |k, v| s += k + v.size }
puts "#{q.size} #{s} #{q.to_a.last(4).inspect} #{z.to_a.inspect}"

# several old Hashes take an entry each between two collections
hs = []
gs = []
i = 0
while i < 30
  hs << { "base#{i}" => i, "s" => "x" }
  gs << { "base#{i}" => i, :s => "x" }
  i += 1
end
GC.start
r = 0
while r < 3
  i = 0
  while i < 30
    hs[i]["r#{r}-#{i}"] = "w#{r}-#{i}"
    gs[i][[r, i]] = "w#{r}-#{i}"
    gs[i][:s] = "o#{r}-#{i}" if i % 3 == r
    i += 1
  end
  junk(5)
  r += 1
end
tot = 0
i = 0
while i < 30
  tot += total(hs[i]) + total(gs[i])
  i += 1
end
puts "#{tot} #{hs[29].to_a.inspect} #{gs[7].to_a.inspect}"
