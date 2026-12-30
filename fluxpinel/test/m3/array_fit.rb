# An Array that has room for just the elements it starts with: every way to
# make one, then every way to grow, shrink and copy it, with garbage and
# collections between.

SIZES = [0, 1, 2, 3, 7, 8, 9, 15, 16, 123, 124, 125, 126, 300]

def lit(n)
  case n
  when 0 then []
  when 1 then [0]
  when 2 then [0, 1]
  when 3 then [0, 1, 2]
  when 7 then [0, 1, 2, 3, 4, 5, 6]
  when 8 then [0, 1, 2, 3, 4, 5, 6, 7]
  when 9 then [0, 1, 2, 3, 4, 5, 6, 7, 8]
  when 15 then [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14]
  when 16 then [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15]
  else eval("[#{(0...n).to_a.join(", ")}]")
  end
end

def rest(*a) = a
def tail(_, *a, _) = a
def list(n)
  l = []
  n.times { |i| l << i }
  l
end

MAKERS = {
  literal: ->(n) { lit(n) },
  new: ->(n) { Array.new(n) { |i| i } },
  fill: ->(n) { Array.new(n, 0).fill { |i| i } },
  rest: ->(n) { rest(*(0...n)) },
  tail: ->(n) { tail(:a, *(0...n), :z) },
  map: ->(n) { lit(n).map { |x| x } },
  hash_map: ->(n) { (0...n).to_h { |i| [i, i] }.map { |k, _| k } },
  keys: ->(n) { (0...n).to_h { |i| [i, i] }.keys },
  concat: ->(n) { lit(n)[0, n / 2] + lit(n)[n / 2..] },
  splat: ->(n) { [*(0...n / 2), *(n / 2...n)] },
  dup: ->(n) { lit(n).dup },
  clone: ->(n) { lit(n).clone },
  slice: ->(n) { [:x, *lit(n), :y][1, n] },
  range: ->(n) { (0...n).to_a },
  list: ->(n) { list(n) },
  brackets: ->(n) { Array[*(0...n)] },
  sub: ->(n) { Class.new(Array).new(lit(n)).to_a },
  marshal: ->(n) { Marshal.load(Marshal.dump(lit(n))) },
}

CHANGES = {
  push: ->(a) { a.push("p"); a.push(1.5, :q); a << nil },
  push_many: ->(a) { 40.times { |i| a << "s#{i}" } },
  append_self: ->(a) { a.concat(a) },
  concat: ->(a) { a.concat([:x] * 20, [], [:y]) },
  unshift: ->(a) { 12.times { |i| a.unshift("u#{i}") } },
  insert: ->(a) { a.insert(a.size / 2, "i", "j", "k") },
  shift_push: ->(a) { 20.times { |i| a.shift; a << "q#{i}" } },
  queue: ->(a) { 30.times { |i| a << "r#{i}"; a << i; a.shift } },
  store: ->(a) { a[a.size + 5] = "far"; a[0] = "first" },
  splice: ->(a) { a[0, 1] = %w[a b c d]; a[1, 2] = [] },
  replace: ->(a) { a.replace((0..19).map { |i| "n#{i}" }) },
  clear: ->(a) { a.clear; a << "again" },
  pop: ->(a) { a.pop; a.pop; a << "end" },
  slice!: ->(a) { a.slice!(0, 2); a << 3 << 4 << 5 },
  delete_if: ->(a) { a.delete_if { |x| x.is_a?(Integer) && x.odd? }; a << "kept" },
  fill: ->(a) { a.fill("f", 0, a.size + 3) },
  flatten: ->(a) { a << [1, [2, [3] * 9]]; a.flatten! },
  uniq: ->(a) { a << 0 << 0; a.uniq! },
  sort: ->(a) { a << -1; a.sort!; a.reverse! },
  rotate: ->(a) { a << :r; a.rotate!(2) },
  compact: ->(a) { a << nil << nil << 1; a.compact! },
  map!: ->(a) { a.map!(&:to_s); a << "m" },
}

def digest(a) = "#{a.size}:#{a.inspect.sum}:#{a.first.inspect}:#{a.last.inspect}"

SIZES.each do |n|
  want = (0...n).to_a
  bad = MAKERS.reject { |_, make| make.(n) == want }
  puts "#{n}: #{bad.keys}"
  CHANGES.each do |name, change|
    all = MAKERS.map do |_, make|
      a = make.(n)
      b = a.dup
      change.(a)
      raise "#{name} of #{n} changed the copy" unless b == want
      digest(a)
    end
    puts "  #{name} #{all.uniq.join(" | ")}"
  end
  GC.start if n % 5 == 0
end

# neighbours of the same size keep what they hold
rows = Array.new(300) { |i| ["a#{i}", "b#{i}"] }
rows.each_with_index { |r, i| r << "c#{i}" if i.even? }
rows.each_with_index { |r, i| r.concat(["d"] * 9) if i % 3 == 0 }
GC.start
p rows.each_with_index.all? { |r, i|
  r == ["a#{i}", "b#{i}"] + (i.even? ? ["c#{i}"] : []) + (i % 3 == 0 ? ["d"] * 9 : [])
}

# the elements stay when the block of `new` or `map` changes the Array or leaves it
a = [1, 2, 3]
p a.map { |x| a << x * 10 if a.size < 7; x }, a
p Array.new(100_000_000) { |i| break i if i == 20; i }
p Array.new(9) { |i| next if i.odd?; i }
begin
  Array.new(-1)
rescue ArgumentError => e
  puts e.message
end

# frozen ones
f = [1, 2].freeze
[-> { f << 3 }, -> { f.push }, -> { f.concat([1]) }, -> { f[0] = 1 }, -> { f.unshift(0) }, -> { f.clear }].each do |w|
  w.call
  puts "no error"
rescue FrozenError => e
  puts e.message
end
p f, f.dup.push(3), f.clone.frozen?, [].freeze.dup << 1

# a long literal, and a list that holds itself
long = eval("[#{(["1", ":a", "'s'", "nil", "2.5"] * 2000).join(",")}]")
p long.size, long[9999], long.tally.size
long << :more
p long.size, long.last
s = [1]
s << s
p s, s.dup.size, (s + s).size

# lists of several threads
p Array.new(4) { |t|
  Thread.new do
    l = []
    500.times { |i| l << [t, i]; l.last << i * 2 if i % 7 == 0; Thread.pass if i % 100 == 0 }
    l.sum { |x| x.sum }
  end
}.map(&:value)
