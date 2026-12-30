# The Enumerators of a Hash, a Range and Integer#times without a block read them while they are walked, as those of an
# Array do (enumerator_reads_array.rb)
h = { a: 1, b: 2, c: 3, d: 4, e: 5 }
%i[each_slice each_cons].each do |m|
  e = h.send(m, 2)
  p e, e.size, e.to_a, e.next, e.next, e.peek, e.map { |x| x.size }, e.with_index(1).to_a, e.first, e.include?([[:a, 1], [:b, 2]]), e.count
  p e.each_with_index.map { |x, i| [i, x.to_h] }, e.next
  e.rewind
  p e.next, e.each { |x| x }.equal?(h), e.lazy.map { |x| x.size }.first(1)
  h = h.dup; e = h.send(m, 2); h[:f] = 6
  p e.size, e.to_a.last
  h.delete(:f)
  begin; e.each { h[:zz] = 1 }; rescue => x; p x.class, x.message; end
  p h.size
  r = []
  e.each { |x| r << x; h.delete(:c) }
  p r, h
  h = { a: 1, b: 2, c: 3, d: 4, e: 5 }
end
a = [1, 2, 3, 4, 5]
e = a.each_slice(2); x = []
e.each { |s| x << s; a << 9 if a.size < 7 }
p x, a
a = [1, 2, 3, 4, 5]
e = a.each_cons(3); x = []
e.each { |s| x << s.dup; s.clear; a.pop if a.size > 4 }
p x, a
p a.each_slice(100).to_a, a.each_cons(100).to_a, [].each_slice(2).to_a, [].each_cons(1).to_a, {}.each_slice(1).to_a
p (1..5).each_slice(2).to_a, (1...1).each_slice(2).to_a, (1..5).each_cons(5).to_a, (1..5).reverse_each.to_a, (3..1).reverse_each.to_a
a = [1, 2, 3, 4, 5]
x = []; a.reverse_each.each { |v| x << v; a.pop; a.pop }; p x, a
a = [1, 2, 3]
e = a.reverse_each; p e.next, e.next; a.concat([4, 5]); p e.next, (e.next rescue $!.class), e.to_a
p a.each_entry.map { |v| v + 1 }, a.each_entry, a.each_entry.size, h.each_entry.to_a, (1..3).each_entry.with_index.to_a
p a.each_slice(2) { |s| s }.equal?(a), a.each_slice(2).each { |s| s }.equal?(a), a.each_cons(2).with_index { |s, i| s }.equal?(a)
b = a.each_slice(2).select.with_index { |s, i| i == 0 }; p b
p a.each_slice(2).with_object([]).each { |s, m| m << s }, a.each_cons(2).inject(0) { |s, (x, y)| s + x * y }
p 5.times, 5.times.size, 0.times.to_a, -3.times.to_a, 3.times.each { }, 3.times.with_index(1).to_a, 3.times.each_slice(2).to_a, 5.times.next, 3.times.reverse_each.to_a, 3.times.include?(2), 3.times.inject(:+)
p 4.times.each_cons(2).map(&:sum), 4.times.lazy.map { |q| q * 2 }.to_a, 3.times.cycle.first(5), 3.times.zip(3.times), (3.times + [1]).to_a, 3.times.sum, 3.times.min, 3.times.each_with_object([]).to_a
e = 3.times; loop { p e.next }; p (e.next rescue $!.message), (begin; e.next; rescue StopIteration => s; s.result; end)
p 3.times.dup.next, 3.times.frozen?, 3.times == 3.times, 1_000_000_000_000.times.size, 1_000_000_000_000.times.first(2), 1_000_000_000_000.times.lazy.map { |v| v }.first(1)

# a Range that has no end, or a great many elements, is not listed
p (1..).map.first(2), (1..).each_with_index.first(2), (1..).each_entry.next, (1..).each.size, (1..).select.with_index { |v, i| break [v, i] if i == 2 }
p (1..10**12).each_with_index.first(2), (1..10**12).map.with_index { |v, i| break v + i if i == 3 }, (1..10**12).each.size
p (1..Float::INFINITY).map.first(2), (1..2.5).map.with_index.to_a, (1...3.0).each_with_index.to_a
p (5..1).each_with_index.to_a, (1...1).each_slice(2).to_a, (2**62..2**62 + 1).each_with_index.to_a, (-3..-1).reverse_each.with_index.to_a
[-> { (..5).each_with_index.to_a }, -> { (1..2.5).reverse_each.to_a }, -> { (1.5..2).each_slice(2).to_a }].each { |f| f.call rescue p $!.class }
