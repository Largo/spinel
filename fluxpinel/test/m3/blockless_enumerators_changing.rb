# The methods that answer the Enumerator of enum_for with no block: a block
# given to it later runs the method, on the receiver itself for the ones that
# change it.
a = [3, 1, 2]
p a.sort_by!.with_index { |_, i| -i }, a
p a.map!.with_index { |x, i| x * i }, a, a.collect!.with_index(1) { |x, i| x + i }, a
p a.select!.with_index { |_, i| i > 0 }, a, a.reject!.each_with_index { |_, i| i == 5 }, a
p a.keep_if.with_index { |_, i| i == 0 }, a, a.delete_if.with_index { |_, i| i == 0 }, a
b = [4, 5, 6]
p b.find_index.with_index { |_, i| i == 1 }, b.index.with_index { |_, i| i == 2 }, b.rindex.with_index { |_, i| i == 1 }
p b.min_by.with_index { |_, i| -i }, b.max_by.with_index { |_, i| -i }, b.minmax_by.with_index { |_, i| -i }, b.max_by(2).with_index { |_, i| -i }
p b.take_while.with_index { |_, i| i < 1 }, b.drop_while.with_index { |_, i| i < 1 }, b.each_entry.to_a, b.bsearch.each { |x| x >= 5 }
p b.map!.size, b.find_index.size, b.sort_by!.next, b.map!.inspect, b.max_by(2).inspect
h = { a: 1, b: 2 }
p h.transform_values!.with_index { |v, i| v * 10 + i }.to_a, h.max_by.with_index { |(_, v), _| v }
p h.select!.with_index { |_, i| i > 0 }.to_a, h.to_a, h.delete_if.size
p (1..4).min_by.with_index { |_, i| -i }, (1..4).find_index.with_index { |_, i| i == 2 }, (1..).find_index.each { |x| x > 7 }
