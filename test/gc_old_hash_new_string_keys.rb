# Old String-keyed hashes take young keys and values in every way the
# runtime offers, with collections in between: nothing that was stored
# may be lost, whichever part of the hash a collection looks at.
def churn_garbage(n)
  i = 0
  a = nil
  while i < n
    a = "garbage-#{i}" * 2
    i += 1
  end
  a
end

def check_si(h, tag)
  s = 0
  c = 0
  h.each do |k, v|
    s += k.bytesize + v
    c += 1
  end
  ks = h.keys
  t = 0
  ks.each { |k| t += h[k] }
  puts "#{tag}: n=#{h.size} c=#{c} s=#{s} t=#{t} first=#{h.first.inspect} last=#{ks[-1].inspect}"
end

def check_ss(h, tag)
  s = 0
  h.each { |k, v| s += k.bytesize * 3 + v.bytesize }
  vs = h.values
  t = 0
  vs.each { |v| t += v.bytesize }
  puts "#{tag}: n=#{h.size} s=#{s} t=#{t} first=#{h.first.inspect}"
end

# --- String => Integer ---
h = {}
i = 0
while i < 5000
  h["a#{i}"] = i
  i += 1
end
GC.start
GC.start
check_si(h, "si0")
# appends into the old hash, then garbage, then a minor collection
r = 0
while r < 30
  j = 0
  while j < 400
    h["b#{r}-#{j}"] = r * j
    j += 1
  end
  churn_garbage(3000)
  # delete the newest (no tombstone) and re-insert lower
  h.delete("b#{r}-399")
  h.delete("b#{r}-398")
  h["c#{r}"] = r
  # delete old places (tombstones), then appends
  h.delete("a#{r * 7}")
  h.delete("a#{r * 7 + 1}")
  h["d#{r}"] = -r
  h["a#{r * 7 + 2}"] += 1 if h.key?("a#{r * 7 + 2}")
  churn_garbage(2000)
  if r % 7 == 3
    # compaction through a walk after deletes
    nk = 0
    h.each_key { |k| nk += 1 }
    h["e#{r}"] = nk
    churn_garbage(3000)
  end
  if r % 10 == 9
    h.delete_if { |k, v| v % 5 == 0 }
    h["f#{r}"] = 1
    churn_garbage(3000)
    h.select! { |k, v| v % 7 != 1 }
    h["g#{r}"] = 2
    h.reject! { |k, v| k.bytesize > 6 && v == 3 }
    h["h#{r}"] = 3
    churn_garbage(3000)
  end
  r += 1
end
check_si(h, "si1")
GC.start
check_si(h, "si2")
# shift and re-append
fk = h.keys[0]
fv = h[fk]
h.shift
h["shifted-#{fk}"] = fv
churn_garbage(5000)
# merge! and update with young keys
other = {}
i = 0
while i < 300
  other["m#{i}"] = i
  i += 1
end
h.merge!(other)
churn_garbage(5000)
h.update({ "u1" => 1, "u2" => 2 })
h["after-update"] = 9
churn_garbage(5000)
check_si(h, "si3")
# clear, then refill (appends at low places again)
h.clear
i = 0
while i < 700
  h["z#{i}"] = i
  i += 1
end
churn_garbage(6000)
check_si(h, "si4")
# replace by another hash, then append
h.replace({ "r1" => 1, "r2" => 2, "r3" => 3 })
h["r4"] = 4
i = 0
while i < 600
  h["rr#{i}"] = i
  churn_garbage(40) if i % 50 == 0
  i += 1
end
churn_garbage(6000)
check_si(h, "si5")
# default-valued counting hash
cnt = Hash.new(0)
GC.start
i = 0
while i < 4000
  cnt["w#{i % 900}"] += 1
  churn_garbage(60) if i % 97 == 0
  i += 1
end
churn_garbage(6000)
check_si(cnt, "cnt")
# nil values (set_nil path)
hn = { "x" => 1 }
GC.start
i = 0
while i < 500
  if i % 3 == 0
    hn["n#{i}"] = nil
  else
    hn["n#{i}"] = i
  end
  i += 1
end
churn_garbage(6000)
nn = 0
hn.each { |k, v| nn += 1 if v.nil? }
puts "hn: #{hn.size} #{nn} #{hn["n3"].inspect} #{hn["n4"].inspect}"

# --- String => String ---
g = {}
i = 0
while i < 3000
  g["k#{i}"] = "v#{i}"
  i += 1
end
GC.start
GC.start
check_ss(g, "ss0")
r = 0
while r < 30
  j = 0
  while j < 300
    g["nk#{r}-#{j}"] = "nv#{r}-#{j}"
    j += 1
  end
  # overwrite old entries with young values
  j = 0
  while j < 50
    g["k#{(r * 53 + j) % 3000}"] = "over#{r}-#{j}" if g.key?("k#{(r * 53 + j) % 3000}")
    j += 1
  end
  churn_garbage(3000)
  g.delete("nk#{r}-299")
  g["again#{r}"] = "x" * (r + 1)
  g.delete("k#{r * 11}")
  g["tomb#{r}"] = "t#{r}"
  churn_garbage(2000)
  if r % 6 == 5
    c = 0
    g.each_value { |v| c += v.bytesize }
    g["walk#{r}"] = c.to_s
    g.delete_if { |k, v| v.bytesize == 9 }
    g["dd#{r}"] = "d" * 9
    churn_garbage(3000)
  end
  r += 1
end
check_ss(g, "ss1")
GC.start
check_ss(g, "ss2")
g.merge!({ "mm1" => "a", "mm2" => "b" })
g["after"] = "merge"
churn_garbage(5000)
inv = g.invert
inv["new-in-inv"] = "yes"
churn_garbage(5000)
puts "inv: #{inv.size} #{inv["merge"]} #{inv["yes"].inspect} #{inv["new-in-inv"]}"
sl = g.slice("mm1", "after", "nope")
sl["s-new"] = "s"
churn_garbage(4000)
puts "sl: #{sl.to_a.inspect}"
g.clear
i = 0
while i < 500
  g["c#{i}"] = "cv#{i}"
  i += 1
end
churn_garbage(6000)
check_ss(g, "ss3")
d = g.dup
GC.start
d["dup-new"] = "dn"
g["orig-new"] = "on"
churn_garbage(6000)
check_ss(d, "dup")
check_ss(g, "orig")
tv = g.transform_values { |v| v + "!" }
tv["tv-new"] = "?"
churn_garbage(4000)
check_ss(tv, "tv")

# --- between two collections: the first key added goes again together with
# the entry before it and another takes the lower place; older entries go,
# keys are added and the order is closed up (value? does that) ---
w = {}
x = {}
i = 0
while i < 4000
  w["o#{i}"] = i
  x["o#{i}"] = "v#{i}"
  i += 1
end
GC.start
GC.start
r = 0
prev = ""
while r < 40
  if r > 0
    k1 = "p#{r}".freeze
    w[k1] = 1
    w.delete(k1)
    w.delete(prev)
    w[k1] = r
    k1 = ""
    churn_garbage(20000)
  end
  j = 0
  while j < 10
    w.delete("o#{r * 10 + j}")
    x.delete("o#{r * 10 + j}")
    j += 1
  end
  j = 0
  while j < 50
    w["y#{r}-#{j}"] = j
    x["y#{r}-#{j}"] = "yv#{r}-#{j}"
    j += 1
  end
  c = 0
  c += 1 if w.value?(-1)
  c += 1 if x.value?("none")
  k2 = "q#{r}".freeze
  x[k2] = "qv#{r}"
  k2 = ""
  churn_garbage(20000)
  prev = "last#{r}"
  w[prev] = r + c
  GC.start
  r += 1
end
check_si(w, "walk-si")
check_ss(x, "walk-ss")

# --- many old hashes, each given a few young keys between two collections ---
hs = []
i = 0
while i < 1300
  hs << { "base#{i}" => i }
  i += 1
end
gs = []
i = 0
while i < 1300
  gs << { "base#{i}" => "v#{i}" }
  i += 1
end
GC.start
GC.start
r = 0
while r < 6
  i = 0
  while i < 1300
    hs[i]["r#{r}-#{i}"] = r + i
    gs[i]["r#{r}-#{i}"] = "w#{r}-#{i}"
    gs[i]["base#{i}"] = "o#{r}-#{i}" if i % 3 == r % 3
    i += 1
  end
  churn_garbage(20000)
  r += 1
end
tot = 0
len = 0
i = 0
while i < 1300
  hs[i].each { |k, v| tot += k.bytesize + v }
  gs[i].each { |k, v| len += k.bytesize + v.bytesize }
  i += 1
end
puts "many: #{tot} #{len} #{hs[1299].to_a.inspect} #{gs[7].to_a.inspect}"
