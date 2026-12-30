# value? and has_value? of nil, or of an Integer that can be nil, on a Hash
# whose values are Integers and nils.
h = {1 => 2}
o = {3 => 4}
h[5] = o[ARGV.size + 9]
p h.value?(nil), h.has_value?(nil), h.value?(o[77]), h.value?(2)
p o.value?(nil), o.has_value?(nil), o.value?(o[77]), o.value?(4)
n = o[77]
p h.value?(n), o.value?(n)
n = o[3]
p h.value?(n), o.value?(n)
m = o.merge(h)
p m.value?(nil), m.key(nil)
h.delete(5)
p h.value?(nil), m.value?(nil)
m[5] = 6
p m.value?(nil)

s = {"a" => 2}
t = {"b" => 4}
s["c"] = t["z" * ARGV.size]
puts s.value?(nil) ? "nil value" : "none"
p s.has_value?(t["q"]), s.value?(t["b"]), t.value?(nil), t.value?(t["b"])
p s.value?(puts("argument"))

class Box
  attr_reader :h
  def initialize; @h = nil; end
  def fill(o); @h = {1 => 2}; @h.merge!(o); end
  def ask = @h.value?(nil)
  def ask_of(x) = @h.has_value?(x)
end
b = Box.new
begin; b.ask; rescue NoMethodError => e; puts e.message; end
begin; b.ask_of(o[88]); rescue NoMethodError => e; puts e.message; end
o[9] = o[88]
b.fill(o)
p b.ask, b.ask_of(o[88]), b.ask_of(4), b.ask_of(5), b.h.value?(nil)
