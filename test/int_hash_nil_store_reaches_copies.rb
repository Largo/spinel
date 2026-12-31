# A nil stored into a Hash of Integers: what was copied or computed from the
# Hash, and the places it is handed to, keep the kind they had.
h = {1 => 2}
o = {3 => 4}
o = h.dup
h[5] = o[ARGV.size]
p h.value?(nil), o, h

h = {1 => 2}
c = h.select { |k, v| v > 1 }
m = h.merge({3 => 4})
v = h.values
t = h.tap { |x| x[9] = 1 }
h[5] = v[ARGV.size + 4]
p h, c, m, v, t

h = {"a" => 2}
c = h.clone
c = h.dup.reject { |k, v| v > 5 }
h["b"] = c["z" * ARGV.size]
p h, c, h.sum { |k, v| v || 10 }

def dup_of(q)
  h = {1 => 2}
  h[5] = q[7]
  h.dup
end

def selected(q)
  h = {1 => 2}
  h[5] = q[7]
  return h.select { |k, v| k > 1 }
end

def given(q)
  h = {1 => 3}
  h[7] = q[9]
  yield(h)
  yield(h.dup)
end

def size_of(h) = h.size
def size_kw(h:) = h.size

p dup_of({1 => 2}), dup_of({7 => 1})
p selected({1 => 2}), selected({7 => 1})
given({9 => 8}) { |q| p q }
given({8 => 8}) { |q| p q[7] }

h = {1 => 2}
@i = h.dup
$g = h.dup
a, b = h, h.dup
Rec = Struct.new(:h)
s = Rec.new({1 => 2})
s.h = h.dup
h[5] = h[ARGV.size + 4]
p h, @i, $g, a, b, s, size_of(h.dup), size_kw(h: h), size_kw(h: h.dup)
@i[5] = h[5]
$g[5] = h[5]
s.h[5] = h[5]
p @i, $g, s.h.compact, s.h.value?(nil)
