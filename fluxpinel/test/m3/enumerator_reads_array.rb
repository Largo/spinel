# The Enumerator of a blockless each_with_index, each_slice, each_cons, ... over an Array reads the Array while it is
# walked: what the block adds is seen, a second walk sees what changed since, and #next has a place of its own.
def show(label)
  puts "#{label}: #{yield.inspect}"
rescue StandardError, StopIteration => e
  puts "#{label}: #{e.class}: #{e.message}"
end

a = [10, 20, 30, 40, 50]
kinds = {
  "each" => ->(x) { x.each },
  "each_with_index" => ->(x) { x.each_with_index },
  "each.with_index(1)" => ->(x) { x.each.with_index(1) },
  "each_with_index.with_index" => ->(x) { x.each_with_index.with_index },
  "map" => ->(x) { x.map },
  "map.with_index" => ->(x) { x.map.with_index },
  "select.with_index(2)" => ->(x) { x.select.with_index(2) },
  "each_slice(2)" => ->(x) { x.each_slice(2) },
  "each_slice(2).with_index" => ->(x) { x.each_slice(2).with_index },
  "each_cons(3)" => ->(x) { x.each_cons(3) },
  "each_cons(9)" => ->(x) { x.each_cons(9) },
  "reverse_each" => ->(x) { x.reverse_each },
  "reverse_each.with_index" => ->(x) { x.reverse_each.with_index },
  "each_with_index.each_slice(2)" => ->(x) { x.each_with_index.each_slice(2) },
  "each_slice(2).each_cons(2)" => ->(x) { x.each_slice(2).each_cons(2) },
}
uses = {
  "inspect" => ->(e) { e },
  "size" => ->(e) { e.size },
  "count" => ->(e) { e.count },
  "to_a" => ->(e) { e.to_a },
  "entries" => ->(e) { e.entries },
  "map" => ->(e) { e.map { |x| x } },
  "map 2" => ->(e) { e.map { |x, y| [y, x] } },
  "map lambda" => ->(e) { e.map(&->(x) { x }) },
  "flat_map" => ->(e) { e.flat_map { |x, i| [x, i] } },
  "select" => ->(e) { e.select { |x, i| i.nil? || i.to_s != "1" } },
  "reject" => ->(e) { e.reject { |x, i| i.nil? || i.to_s == "1" } },
  "partition" => ->(e) { e.partition { |x, i| i == 1 } },
  "group_by" => ->(e) { e.group_by { |x, i| i.to_s.size } },
  "each_with_object" => ->(e) { e.each_with_object([]) { |x, m| m << x } },
  "with_object" => ->(e) { e.with_object([]) { |x, m| m << x } },
  "inject" => ->(e) { e.inject { |s, x| [s, x].flatten } },
  "inject(0)" => ->(e) { e.inject(0) { |s, x| s + x.to_s.size } },
  "find" => ->(e) { e.find { |x, i| i == 1 } },
  "find_index" => ->(e) { e.find_index { |x, i| i == 1 } },
  "first" => ->(e) { e.first },
  "first(2)" => ->(e) { e.first(2) },
  "take(3)" => ->(e) { e.take(3) },
  "drop(1)" => ->(e) { e.drop(1) },
  "take_while" => ->(e) { e.take_while { |x, i| i != 2 } },
  "min" => ->(e) { e.min },
  "max" => ->(e) { e.max },
  "max(2)" => ->(e) { e.max(2) },
  "minmax" => ->(e) { e.minmax },
  "sort" => ->(e) { e.sort },
  "sort_by" => ->(e) { e.sort_by { |x, i| -x.to_s.size } },
  "min_by" => ->(e) { e.min_by { |x, i| i.to_s } },
  "to_h" => ->(e) { e.to_h },
  "to_h {}" => ->(e) { e.to_h { |x, i| [x, i] } },
  "to_set" => ->(e) { e.to_set.size },
  "zip" => ->(e) { e.zip([1, 2, 3]) },
  "zip as arg" => ->(e) { [1, 2, 3].zip(e) },
  "include?" => ->(e) { [e.include?([20, 1]), e.include?(20), e.include?([10, 20])] },
  "each_slice(2)" => ->(e) { e.each_slice(2).to_a },
  "each_slice(2).map" => ->(e) { e.each_slice(2).map { |x| x.size } },
  "each_cons(2)" => ->(e) { e.each_cons(2).to_a },
  "each_entry" => ->(e) { r = []; e.each_entry { |x| r << x }; r },
  "each" => ->(e) { r = []; [e.each { |x| r << x }, r] },
  "each 2" => ->(e) { r = []; [e.each { |x, i| r << [i, x] }, r] },
  "with_index" => ->(e) { r = []; [e.with_index(5) { |x, i| r << [x, i] }, r] },
  "each_with_index" => ->(e) { r = []; [e.each_with_index { |x, i| r << [x, i] }, r] },
  "reverse_each" => ->(e) { r = []; e.reverse_each { |x| r << x }; r },
  "splat" => ->(e) { [*e] },
  "multiple assignment" => ->(e) { x, y = *e; [x, y] },
  "next" => ->(e) { [e.next, e.peek, e.next, e.next] },
  "next to the end" => ->(e) { r = []; begin; loop { r << e.next }; e.next; rescue StopIteration => s; r << s.result; end; r },
  "loop result" => ->(e) { loop { e.next } },
  "next then walk" => ->(e) { [e.next, e.map { |x| x }, e.next, e.to_a, e.next] },
  "rewind" => ->(e) { [e.next, e.next, e.rewind.next, e.size] },
  "end, rewind" => ->(e) { loop { e.next }; e.rewind; [e.next, e.to_a.size] },
  "end, walk" => ->(e) { loop { e.next }; [e.to_a, e.map { |x| x }, (e.next rescue "end")] },
  "dup" => ->(e) { e.dup.to_a },
  "+" => ->(e) { (e + [1]).to_a },
  "lazy" => ->(e) { e.lazy.map { |x, i| [i, x] }.first(2) },
  "tally" => ->(e) { e.tally.size },
  "each_with_index.to_a" => ->(e) { e.each_with_index.to_a },
  "chunk_while" => ->(e) { e.chunk_while { |x, y| true }.to_a },
  "sum" => ->(e) { e.sum { |x, i| x.to_s.size } },
  "cycle" => ->(e) { r = []; e.cycle(2) { |x| r << x }; r },
  "uniq" => ->(e) { e.uniq { |x, i| i.to_s.size } },
  "reduce(:+)" => ->(e) { e.reduce(:+) },
  "any?" => ->(e) { [e.any?, e.all?, e.none?, e.one?, e.any? { |x, i| i == 3 }] },
  "filter_map" => ->(e) { e.filter_map { |x, i| i && x } },
  "each_entry.to_a" => ->(e) { e.each_entry.to_a },
  "break" => ->(e) { e.each { |x| break x } },
  "frozen" => ->(e) { e.freeze.to_a },
}
kinds.each do |kn, k|
  uses.each { |un, u| show("#{kn} / #{un}") { u.(k.(a.dup)) } }
  show("#{kn} / of nothing") { e = k.([]); [e.to_a, e.size, e.map { |x| x }, (e.next rescue "end")] }
end

# the Array changes: before the walk, in the walk, between two walks. (An Enumerator over an Enumerator, whose elements
# are laid out when it is made, is left out.)
kinds.each do |kn, k|
  next if kn.end_with?("each_with_index.with_index", "each_slice(2).with_index", "reverse_each.with_index", "each_with_index.each_slice(2)", "each_slice(2).each_cons(2)")
  show("#{kn} / added before") { x = [1, 2]; e = k.(x); x << 3; [e.to_a, e.size] }
  show("#{kn} / added in map") { x = [1, 2, 3]; r = k.(x).map { |v| x << 9 if x.size < 6; v }; [r, x] }
  show("#{kn} / taken in map") { x = [1, 2, 3, 4, 5, 6]; r = k.(x).map { |v| x.pop; v }; [r, x] }
  show("#{kn} / shifted in each") { x = [1, 2, 3, 4, 5, 6]; r = []; k.(x).each { |v| x.shift; r << v }; [r, x] }
  show("#{kn} / two walks") { x = [1, 2]; e = k.(x); p1 = e.to_a; x.replace([7, 8, 9]); [p1, e.to_a, e.map { |v| v }] }
  show("#{kn} / in #next") { x = [1, 2, 3]; e = k.(x); r = [e.next]; x << 4 << 5; loop { r << e.next }; r }
  show("#{kn} / cleared in #next") { x = [1, 2, 3, 4]; e = k.(x); r = [e.next]; x.clear; loop { r << e.next }; r }
end

# a stored collector collects with its block
show("map!.with_index") { x = [1, 2, 3]; x.map!.with_index { |v, i| v * i }; x }
show("each_with_index.map with next") { a.each_with_index.map { |x, i| next 0 if i == 1; x } }
show("nested") { e = a.each_with_index; e.map { |x, i| e.count { |y, j| j < i } } }
show("strings are the same objects") { x = [+"a", +"b"]; x.each_with_index.map { |s, i| s << i.to_s }; x }
show("each_cons windows are new") { x = [1, 2, 3, 4]; r = x.each_cons(2).map { |w| w << 0; w }; [r, x] }
show("each_slice slices are new") { x = [1, 2, 3, 4]; r = x.each_slice(2).map { |w| w.clear; w }; [r, x] }
show("pairs are new") { x = [1, 2]; e = x.each_with_index; r = e.to_a; r[0] << 9; [r, e.to_a] }
show("a Hash") { h = { a: 1, b: 2, c: 3 }; [h.each_with_index.map { |(k, v), i| [k, v, i] }, h.each_slice(2).to_a, h.each_cons(2).map { |x| x }, h.map.with_index { |(k, v), i| i }] }
show("a Hash changed") { h = { a: 1 }; e = h.each_with_index; h[:b] = 2; [e.to_a, e.next, e.size] }
show("in a Thread") { e = a.each_with_index; Array.new(3) { Thread.new { e.map { |x, i| x + i } } }.map(&:value) }
show("in a Fiber") { e = a.each_with_index; f = Fiber.new { e.each { |x, i| Fiber.yield(x + i) }; :done }; Array.new(6) { f.resume } }
show("exception in the walk") { a.each_with_index.map { |x, i| raise "at #{i}" if i == 2; x } }
