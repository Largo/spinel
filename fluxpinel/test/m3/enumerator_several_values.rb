# What each method of Enumerable gives its block, a proc or a lambda, for an element that is several values (`yield 1, 2`,
# or the element and the index of each_with_index): map, flat_map, any?, count, ... the values apart, so that |x| is the
# first one, and select, group_by, inject, ... one Array of them
es = { "gen" => -> { Enumerator.new { |y| y.yield 1, 2; y.yield 3, 4 } }, "ewi" => -> { [1, 3].each_with_index },
  "obj" => -> { o = Object.new; def o.each; yield 1, 2; yield 3, 4; self; end; o.extend(Enumerable) }, "to_enum" => -> { o = Object.new; def o.foo; yield 1, 2; yield 3, 4; self; end; o.to_enum(:foo) }, "mwi" => -> { [1, 3].map.with_index }, "ewi gen" => -> { Enumerator.new { |y| y << 1 << 3 }.each_with_index },
  "range ewi" => -> { (1..2).each_with_index }, "hash ewi" => -> { { a: 1 }.each_with_index } }
ms = %i[each map flat_map filter_map select reject partition group_by sort_by min_by max_by minmax_by find find_index any? all? none? one? count uniq to_h take_while drop_while each_entry each_with_index each_with_object with_index with_object each_slice each_cons inject cycle chunk_while slice_when zip tally_by detect find_all collect]
es.each do |en, e|
  ms.each do |m|
    next if en == "ewi gen" && %i[each each_with_index with_index].include?(m)
    args = { each_with_object: [0], with_object: [0], each_slice: [1], each_cons: [1], cycle: [1], zip: [[7, 8]] }[m] || []
    [[:x, ->(r) { proc { |x| r << x; x == :zz } }], [:xy, ->(r) { proc { |x, y| r << [x, y]; false } }], [:splat, ->(r) { proc { |*x| r << x; false } }], [:lam, ->(r) { ->(x) { r << x; false } }], [:lam2, ->(r) { ->(x, y) { r << [x, y]; false } }]].each do |bn, b|
      r = []
      begin
        q = e.().public_send(m, *args, &b.(r))
        q = q.to_a if Enumerator === q && !%i[each each_entry each_with_index].include?(m)
        q = q.class if q.inspect.include?("#<")
      rescue Exception => x
        q = x.class
      end
      puts "#{en}.#{m} #{bn}: #{r.inspect} => #{q.inspect}"
    end
  end
end

# the block can change the pair it gets: the collected element is the one before
p [1, 2].select.with_index.with_index.each { |pair, _| pair[0] = 99; true }
p [1, 2].map.with_index.with_index.each { |pair, _| pair.clear; pair }
p [3, 4].reject.with_index.with_index.with_object(:m) { |(pair, _), _| pair[0] = 0; false }
p [[1], [2]].select.with_index.with_index.each { |pair, _| pair[0] << 5; true }

# uniq asks the hash of each value once
class OneHash
  COUNT = [0]
  def hash = (COUNT[0] += 1; 5)
  def eql?(other) = equal?(other)
end
keys = [OneHash.new, OneHash.new]
p keys.each_with_index.uniq { |k, _| k }.size, OneHash::COUNT
OneHash::COUNT[0] = 0
p Enumerator.new { |y| keys.each { y << _1 }; y << keys[0] }.uniq { |k| k }.size, OneHash::COUNT

# minmax_by reads the steps one by one
p Enumerator.new { |y| loop { y << 1 } }.minmax_by { break :done }
log = []
p Enumerator.new { |y| [3, 1, 2, 1, 3].each { |x| log << [:give, x]; y << x } }.minmax_by { |x| log << [:ask, x]; x }
p log
p [[3, :a], [1, :b], [1, :c], [3, :d]].minmax_by(&:first), { a: 2, b: 1, c: 2 }.minmax_by { |_, v| v }, (1..6).minmax_by { |x| x % 4 }
p [[3, 1], [2, 5]].each_with_index.minmax_by { |(_, b), i| b + i }, [].minmax_by { 1 }, [7].each_entry.minmax_by { |x| x }
p({ a: 2, b: 1 }.minmax_by { |*a| a.size }, [5, 6].each_with_index.minmax_by { |*a| a.size })
begin
  [1, 2].minmax_by { |x| x == 1 ? x : "a" }
rescue ArgumentError => e
  p e.message
end
