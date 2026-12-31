# A Hash of String keys and mixed values keeps its entries in insertion
# order, in one block with an index beside them. What moves entries, or
# copies them, keeps each value with its key.
def mixed(n)
  h = { "int" => 1, "text" => "x", "float" => 2.5, "none" => nil }
  n.times { |i| h["k#{i}"] = i % 3 == 0 ? i : i % 3 == 1 ? "v#{i}" : [i] }
  h
end

def show(h) = p(h.size, h.keys.first(3), h.values.last(3))

[0, 3, 4, 5, 12, 13, 60, 600].each do |n|
  h = mixed(n)
  show h
  p h["none"], h.key?("none"), h["nope"], h["k#{n - 1}"]

  # holes, then what closes them up
  h.delete("text")
  h.delete("k#{n / 2}")
  h.delete("k0")
  p h.first, h.size, h.include?("k0"), h.value?(nil), h.key(2.5)
  h["text"] = :again
  show h
  p h.shift, h.keys.first

  c = h.dup
  c["float"] = "changed"
  c.delete("none")
  p h == c, h == h.dup, h["float"], c["float"], h.eql?(h.dup)
  c.merge!({ "k1" => "new", "extra" => 7.5 })
  show c
  p h.merge({ "float" => 0, "z" => nil }).values.last(2)
  c.replace({ "only" => 1, "two" => "2" })
  p c, c.compact.size
  c.clear
  c["a"] = nil
  c["b"] = 1
  p c, c.compact, c.any? { |_, v| v.nil? }
  p h.reject { |_, v| v.is_a?(Integer) }.size, h.sort_by { |k, _| k }.first
end

# the oldest leaves, a new one comes
h = mixed(20)
500.times { |i| h.shift; h["n#{i}"] = i.even? ? i : i.to_s }
show h
p h.keys == (476...500).map { |i| "n#{i}" }

# a walk that deletes and one that replaces values
h.each { |k, v| h.delete(k) if v.is_a?(String) }
h.each { |k, v| h[k] = v.to_s if v % 4 == 0 }
p h

# a default block, a default, a key that changes after it was stored
d = Hash.new { |x, k| x[k] = k.size.odd? ? k.size : k * 2 }
p d["abc"], d["ab"], d
e = Hash.new(0)
e["x"] += 1
e["y"] = "s"
p e["nope"], e
key = +"grow"
h[key] = [1]
key << "ing"
p h["grow"], h["growing"], h.keys.last
