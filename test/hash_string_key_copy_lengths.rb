# A Hash copies an unfrozen String key and freezes the copy. The copy takes
# exactly its bytes: inside the String's own block up to 134 bytes, in a
# block of its own past that. Keys on both sides of each boundary, plain
# and binary, stay equal to their source, frozen, and apart from it.
lens = [0, 1, 9, 58, 59, 60, 61, 133, 134, 135, 136, 191, 192, 193, 1000, 70_000]
h = {}
hb = {}
src = []
lens.each do |n|
  s = +""
  i = 0
  while i < n
    s << (97 + (i + n) % 26).chr
    i += 1
  end
  src << s
  h[s] = n
  b = s.dup.force_encoding("BINARY")
  b << "\xff".b if n % 2 == 1
  hb[b] = n
end
GC.start
ok = true
h.each_key do |k|
  ok = false unless k.frozen?
end
src.each_with_index do |s, i|
  n = lens[i]
  ok = false unless h[s] == n
  ok = false unless h.key?(s.dup)
  s << "!"
  ok = false if h.key?(s)
  ok = false unless h[s[0, n]] == n
end
puts ok
puts h.size
puts hb.size
puts h.keys.map { |k| k.bytesize }.join(",")
puts hb.keys.map { |k| k.bytesize }.join(",")
puts hb.keys.all? { |k| k.encoding == Encoding::BINARY && k.frozen? }
puts h.keys.map { |k| k.encoding.to_s }.uniq.join(",")
# a key that is mutated after the insert leaves the stored copy alone
k = +"abc"
g = { k => 1 }
k << "def"
puts g.keys[0]
puts g["abc"]
puts g.key?("abcdef")
# many keys, deleted and stored again, under collections
m = {}
i = 0
while i < 20_000
  m["k#{i}-#{"x" * (i % 140)}"] = i
  m.delete("k#{i - 7}-#{"x" * ((i - 7) % 140)}") if i % 3 == 0
  i += 1
end
GC.start
puts m.size
t = 0
m.each { |kk, v| t += kk.bytesize + v }
puts t
