# Rows (and a Hash's values) that a block, a store's own value or a call answering
# its receiver builds as Arrays of one kind take an element of another kind later.
def default_product
  g = Hash.new { |h, k| h[k] = [0] * 3 }
  g[:a][0] += 1.5
  g[:a] << nil
  p g
end
def default_new
  g = Hash.new { |h, k| h[k] = Array.new(3) { 0 } }
  [["x", 1, 2.5], ["y", 2, 1]].each { |n, i, v| g[n][i] += v }
  p g
end
def default_store
  g = Hash.new { |h, k| h.store(k, k.to_s.chars) }
  g[10] << 1
  g[20] << 2
  p g
end
def default_of_method = Hash.new { |h, k| h[k] = Array.new(2, 0) }
def default_through_method
  s = default_of_method
  s["a"][1] += 0.5
  s["b"][1] = "n"
  p s
end
def stored_value
  h = {}
  w = h.store(:k, [1] * 2)
  w << "t"
  v = h[:l] = "m n".split
  v << nil
  q = h[:m] = h[:n] = [2.5] * 2
  q << :s
  p h, w.equal?(h[:k]), v.equal?(h[:l]), h[:m].equal?(h[:n])
  r = [1, nil]
  x = (r[0] = "a b".split)
  r[0] << 3
  y = (r[1] ||= "c d".chars)
  y << 4
  p r, x.equal?(r[0]), y.equal?(r[1])
end
def set_and_answer(h, k) = h[k] = [0] * 2
def stored_and_answered
  h = {}
  set_and_answer(h, :z) << "y"
  p h
end
def receiver_answered
  r = [1, nil]
  z = r.push("e".bytes)
  z[2] << "s"
  (r << "f".bytes)[3] << nil
  z = r << "g".bytes << "h".bytes
  z[5] << "s"
  z.last << 1.5
  p r
end
def receiver_answered_by_hash
  h = {a: 1}
  z = h.merge!(b: "f".bytes)
  z[:b] << "s"
  h.update(c: "g".bytes)[:c] << nil
  z = h.merge(d: "f".bytes)
  z[:d] << "s"
  z[:c] << 2.5
  p h, z
end
def literal_receiver
  a = [1, nil].push("e".bytes)
  a[2] << "s"
  b = [1, nil].insert(1, "e".bytes)
  b[1] << "s"
  c = [1, nil].concat(["e".bytes])
  c[2] << "s"
  d = [1, nil].unshift("e".bytes)
  d[0] << "s"
  e = [1, nil, nil].fill { "e".bytes }
  e[0] << "s"
  f = [1, "f".bytes].each_with_index { |x, i| x }
  f[1] << "s"
  p a, b, c, d, e, f
end
def grid(n) = Array.new(n) { Array.new(n) { |i| i } }
def rows_of_rows
  h = [grid(1), grid(2)]
  h[0][0] << :z
  h[1][1][1] = 2.5
  p h
  h = [Array.new(1) { "ab".chars }, 1]
  h[0][0] << :z
  p h
end
def memo
  a = [1, nil].each_with_object([1]) { |x, o| o << "g".bytes }
  a[2] << "s"
  b = [1, 2].each_with_object([]) { |x, o| o.unshift([x]) }
  b[1] << "s"
  c = {"a" => 1, b: nil}.each_with_object({}) { |(k, v), o| o[k] = "g".bytes }
  c[:b] << "s"
  p a, b, c
end
def fold
  a = [1, nil].inject([1]) { |o, x| o << "g".bytes }
  a[2] << "s"
  b = [1, 2].reduce({}) { |o, x| o[x] = [x]; o }
  b[1] << "s"
  c = [1, 2].reduce({}) { |o, x| o.merge(x => [x]) }
  c[1] << "s"
  d = [1, 2].reduce([]) { |o, x| o + [[x]] }
  d[1] << "s"
  p a, b, c, d
end
def of_hash
  a = {a: "x", b: "yz"}.transform_values { |x| x.chars }
  a[:a] << 1
  b = {a: "x", b: "yz"}.transform_values(&:chars)
  b[:b] << 1
  c = {a: 1, b: nil}.transform_values! { "g".bytes }
  c[:a] << "s"
  d = {a: "x", b: "yz"}.map { |k, v| v.chars }
  d[0] << 1
  e = {a: "x", b: "yz"}.map { |k, v| next [1] if v == "x"; v.chars }
  e[1] << 1
  p a, b, c, d, e
end
def part_of_rows
  a = [[3, 1], [2]].take_while { true }
  a[0] << "s"
  b = [[3, 1], [2]].drop_while { false }
  b[0] << "s"
  p a, b
end

default_product
default_new
default_store
default_through_method
stored_value
stored_and_answered
receiver_answered
receiver_answered_by_hash
literal_receiver
rows_of_rows
memo
fold
of_hash
part_of_rows
