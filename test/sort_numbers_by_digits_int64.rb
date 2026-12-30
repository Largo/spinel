# spinel: int64
# sort and sort_by of Integers past 32 bits (sort_numbers_by_digits.rb has the
# rest): the whole range, a common high part, a few far from the others, and
# sort_by keys too far apart to share a word with their places.
def numbers(seed)
  x = seed
  -> { x = (x * 1103515245 + 12345) & 0x7fffffff; x }
end
r = numbers(42)
def check(name, a)
  s = a.sort
  ok = s.size == a.size && (1...s.size).all? { |i| s[i - 1] <= s[i] }
  [0, 15, 30, 45].each { |b| ok &&= s.map { |v| (v >> b) & 0x7fff }.sum == a.map { |v| (v >> b) & 0x7fff }.sum }
  puts "#{name}: #{ok} #{s.first} #{s[s.size / 2]} #{s.last}"
end
[385, 1000, 5000, 70_000].each do |n|
  check("whole range #{n}", Array.new(n) { ((r.call << 32) ^ (r.call << 10)) - (1 << 62) })
  check("over 32 bits #{n}", Array.new(n) { r.call * 3 - 2_000_000_000 })
  check("high part shared #{n}", Array.new(n) { (5 << 50) | r.call })
  check("far apart #{n}", Array.new(n) { |i| i % 7 == 0 ? r.call << 20 : r.call % 100 })
  check("skewed #{n}", Array.new(n) { (r.call << 31 | r.call) >> (r.call >> 5) % 61 })
end
check("ends", Array.new(900) { |i| [9223372036854775807, -9223372036854775807 - 1, i, -i][i % 4] })

def by(name, a, s, keys)
  ok = (1...s.size).all? { |i| keys[i - 1] <= keys[i] }
  puts "#{name} #{a.size}: #{ok} #{s.map { |e| e[1] }.sort == (0...a.size).to_a} #{keys.first} #{keys.last}"
end
[100, 385, 4000].each do |m|
  a = Array.new(m) { |i| [(r.call >> 8 & 63) - 20, i] }
  s = a.sort_by { |e| e[0] << 40 }
  by("few", a, s, s.map { |e| e[0] << 40 })
  s = a.sort_by { |e| (e[0] << 56) + e[1] }
  by("wide", a, s, s.map { |e| (e[0] << 56) + e[1] })
end
