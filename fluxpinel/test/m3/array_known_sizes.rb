# An Array that is made for a known number of elements is as good as any
# other: each way to make one, then each way to change it.
def rest(*a) = a
def tail(_x, *a) = a
def yielded = yield(1, 2, 3)

MAKE = {
  literal: ->(n) { eval("[#{(0...n).to_a.join(", ")}]") },
  splat: ->(n) { [*0...n] },
  rest: ->(n) { rest(*0...n) },
  tail: ->(n) { tail(nil, *0...n) },
  masgn: ->(n) { _x, *a = [nil, *0...n]; a },
  dup: ->(n) { eval("[#{(0...n).to_a.join(", ")}]").dup },
  slice: ->(n) { (0..20).to_a[0, n] },
  map: ->(n) { (0...n).map { |i| i } },
  select: ->(n) { (0...20).select { |i| i < n } }
}
CHANGE = {
  push: ->(a) { a << :x },
  push_many: ->(a) { 20.times { |i| a.push(i, i) } },
  unshift: ->(a) { a.unshift(:x) },
  unshift_many: ->(a) { 12.times { |i| a.unshift(i) } },
  insert: ->(a) { a.insert(a.size / 2, :x, :y) },
  store: ->(a) { a[a.size + 3] = :x },
  store_in: ->(a) { a[0] = :x },
  range_store: ->(a) { a[1..1] = [7, 8, 9] },
  concat: ->(a) { a.concat([1, 2], a) },
  replace: ->(a) { a.replace((1..12).to_a) },
  replace_small: ->(a) { a.replace([1]) },
  fill: ->(a) { a.fill(0, 0, 11) },
  shift_push: ->(a) { a.shift; a << 1 << 2; a.shift(2); a.push(*1..9) },
  pop_push: ->(a) { a.pop; a << 1 << 2 },
  clear_push: ->(a) { a.clear; a << 1; a << 2 },
  delete_push: ->(a) { a.delete_if(&:even?); a << 1 },
  flatten: ->(a) { a << [1, [2]]; a.flatten! },
  sort: ->(a) { a.reverse!; a << -1; a.sort! },
  rotate: ->(a) { a.rotate!(1); a << 5 },
  uniq: ->(a) { a.concat(a.dup); a.uniq! },
  slice!: ->(a) { a.slice!(0, 2); a.push(1, 2, 3) },
  compact: ->(a) { a << nil; a.compact!; a << 1 },
  freeze: ->(a) { a.freeze; begin; a << 1; rescue => e; a = [e.class] end }
}
MAKE.each do |how, make|
  CHANGE.each do |what, change|
    out = (0..10).map do |n|
      a = make.(n)
      b = a.dup
      change.(a)
      GC.start if n == 5
      raise "#{how} #{what} #{n}: the dup changed" unless b == (0...n).to_a
      a
    end
    puts "#{how} #{what} #{out.inspect.sum} #{out.map(&:size).inspect}"
  end
end

# the pairs of a Hash and the values of a yield
h = { a: 1, "b" => 2 }
pairs = h.map { |x| x }
pairs.each { |x| x << 3 << 4 }
p pairs, h.to_a.each { |x| x.unshift(0) }, h.each_with_index.map { |x, i| x << i }
yielded { |*a| a.concat(a); p a }

# many that live, beside many that do not
keep = []
2000.times { |i| x = [i]; y = [i, i]; [i, x, y]; keep << x << y if i % 7 == 0; x << y if i % 14 == 0 }
GC.start
keep.each { |x| x << :more }
p keep.size, keep.first(4), keep.last(4), keep.sum(&:size)

# many empty ones that fill up side by side, some of them moved to a larger
# buffer more than once
lists = Array.new(3000) { rest }
40.times { |i| lists.each_with_index { |a, k| a << i * k if i < k % 41 } }
GC.start
p lists.each_with_index.all? { |a, k| a == (0...k % 41).map { |i| i * k } }
lists.each_with_index { |a, k| k.odd? ? a.clear : a.unshift(:first) }
GC.start
p lists.sum(&:size), lists[43], lists[84]
