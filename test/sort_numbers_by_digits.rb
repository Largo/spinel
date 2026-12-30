# Sorting numbers: a long run goes to a sort by digits, a short or a mostly
# ordered one to the introsort, and sort_by packs number keys with their
# places. Every form must give the elements in order and lose none. (The order
# of a sort_by's equal keys is not CRuby's to rely on, so none is shown.)
# (Integers past 32 bits: sort_numbers_by_digits_int64.rb)
def numbers(seed)   # 30 bits each
  x = seed
  y = seed ^ 0x5a5a
  -> { x = (x * 1309 + 13849) & 0xffff; y = (y * 2053 + 6925) & 0xffff; (x << 14) ^ y }
end

def check(name, a)
  s = a.sort
  ok = s.size == a.size && (1...s.size).all? { |i| s[i - 1] <= s[i] }
  # the same elements: sums of their low and of their high bits
  ok &&= s.map { |v| v.to_i & 0xffff }.sum == a.map { |v| v.to_i & 0xffff }.sum
  ok &&= s.map { |v| (v.to_i >> 12) * 7 % 1009 }.sum == a.map { |v| (v.to_i >> 12) * 7 % 1009 }.sum
  b = a.dup
  b.sort!
  puts "#{name}: #{ok} #{b == s} #{s.first} #{s[s.size / 2]} #{s.last}"
end

r = numbers(42)
[2, 3, 24, 25, 127, 128, 129, 383, 384, 385, 1000, 5000].each do |n|
  check("wide #{n}", Array.new(n) { r.call * 2 - 1_000_000_000 })
  check("bytes #{n}", Array.new(n) { r.call % 200 - 100 })
  check("floats #{n}", Array.new(n) { (r.call - 500_000_000) / 4096.0 })
end
n = 3000
check("equal", Array.new(n, 7))
check("two values", Array.new(n) { r.call >> 12 & 1 })
check("in order", Array.new(n) { |i| i * 3 })
check("in reverse", Array.new(n) { |i| -i })
check("reverse with ties", Array.new(n) { |i| -(i / 3) })
check("nearly", Array.new(n) { |i| i % 50 == 0 ? r.call % n : i })
check("far apart", Array.new(n) { |i| i % 7 == 0 ? r.call : r.call % 100 })
check("high part shared", Array.new(n) { (1 << 29) | (r.call >> 9) })
check("skewed", Array.new(n) { r.call >> (r.call >> 5) % 29 })
check("small floats", Array.new(n) { (r.call >> 8) * 1.0e-300 })
check("float signs", Array.new(n) { |i| (i.odd? ? -1.0 : 1.0) * (r.call >> 6) * 2.0**(i % 20 - 16) })

# sort_by: keys of a few values, of many, Floats, and ones too far apart to be
# packed with their places
def by(a, s, keys)
  ok = (1...s.size).all? { |i| keys[i - 1] <= keys[i] }
  puts "#{ok} #{s.map { |e| e[1] }.sort == (0...a.size).to_a} #{keys.first} #{keys.last}"
end
[2, 5, 100, 128, 129, 1000, 4000].each do |m|
  a = Array.new(m) { |i| [(r.call >> 8 & 63) - 20, i] }
  s = a.sort_by { |e| e[0] }
  by(a, s, s.map { |e| e[0] })
  s = a.sort_by { |e| e[0] * -0.25 }
  by(a, s, s.map { |e| e[0] * -0.25 })
  s = a.sort_by { |e| e[0] << 20 }
  by(a, s, s.map { |e| e[0] << 20 })
  s = a.sort_by { |e| e[0].abs / 3.0 + e[1] }
  by(a, s, s.map { |e| e[0].abs / 3.0 + e[1] })
  s = a.sort_by { |e| (e[0] << 24) + e[1] }
  by(a, s, s.map { |e| (e[0] << 24) + e[1] })
end
z = [[0.0, 1], [-0.0, 2], [1.5, 3], [0.0, 4], [-1.5, 5], [-0.0, 6]]
p z.sort_by { |e| e[0] }.first, z.sort_by { |e| -e[0] }.last, z.sort_by { |e| e[0] }.map { |e| e[1] }.sort
p [3.5, 2, 1.25].sort_by { |v| v }, [3, 2.5, 1].sort
nan = 0.0 / 0.0
[[1.0, nan, 2.0], [1.5, nil, 2.0], [1, "a", 2], [nan, 1.0]].each do |bad|
  begin
    bad.sort_by { |v| v }
    puts "sorted"
  rescue ArgumentError => e
    puts e.class
  end
end
# a general Array of numbers
mixed = [3, 1.5, 2]
mixed.pop
g = (mixed + Array.new(600) { r.call % 1000 }).select { |v| v.is_a?(Integer) }
h = (mixed + Array.new(600) { r.call % 1000 / 8.0 }).select { |v| v.is_a?(Float) }
p g.sort.each_cons(2).all? { |u, v| u <= v }, h.sort.each_cons(2).all? { |u, v| u <= v }, h.sort.last, g.sort.first
p [0.0, -0.0, 1.0, -1.0].sort.map(&:to_s).sort, Array.new(900) { |i| i.odd? ? 0.0 : -0.0 }.sort.size
# orders of their own, of which some are merged: up then down, runs one after
# the other, two and three runs dealt out in turn, neighbours swapped
[["up, down", ->(i) { i < 500 ? i : 1000 - i }], ["runs", ->(i) { i % 130 }],
 ["two runs", ->(i) { i.odd? ? 1000 + i : i }], ["three runs", ->(i) { i % 3 * 1000 + i }],
 ["swapped", ->(i) { i ^ 1 }], ["swinging", ->(i) { i.odd? ? -i : i }]].each do |name, f|
  a = Array.new(1000) { |i| f.call(i) }
  k = (mixed + a).last(1000)
  u = a.sort
  puts "#{name}: #{(1...1000).all? { |i| u[i - 1] <= u[i] }} #{k.sort == u} #{a.sort_by { |v| v } == u} #{k.map { |v| v * 0.5 }.sort == u.map { |v| v * 0.5 }}"
end
# -0.0 stays one
low = (mixed + Array.new(600) { |i| i % 50 == 0 ? -0.0 : r.call % 1000 / 8.0 }).last(600).sort
p low.size, low.count { |v| v == 0 && 1 / v < 0 } >= 12, low.first
p g.max(3) == g.sort.reverse.first(3), h.min(2) == h.sort.first(2), g.minmax == [g.sort.first, g.sort.last]
