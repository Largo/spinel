# Enumerator#with_object, Enumerator::Lazy#with_object and #each_with_object without a block
a=[1,2,3]
p((a.each_slice(2).with_object([]) rescue $!))
p((a.each.with_object([]) rescue $!))
p((a.each_with_object([]) rescue $!))
p((a.map.with_object([]) rescue $!))
p((a.map.with_object([]).to_a rescue $!))
p((a.each_with_object([]).each { |x, m| m << x } rescue $!))
p((a.map.with_index.with_object([]) rescue $!))
p((3.times.with_object([]) rescue $!))
m = []
e = a.each_slice(2).with_object(m)
p e.each { |x, q| q << x.size }.equal?(m), m, e.size, e.next, e.map { |x, q| q.size }, e.to_a, e.with_index.to_a
p a.map.with_object(:z).each { |x, q| [x, q] }, a.select.with_object(3).each { |x, q| x == q }
p a.each_with_index.with_object([]).each { |(x, i), q| q << x + i }
m << 7; p e
begin; a.each.with_object; rescue ArgumentError => x; p x.message; end
p e.respond_to?(:with_object), a.each.with_object(1).with_index(2).map { |(x, y), i| [x, y, i] }
class A < Array; def each = (yield 9; self); end
class B < Array; def size = 99; end
class E
  include Enumerable
  def each = (yield 1; yield 2, 3; :e)
  def size = 7
end
p [1].enum_for(:transform_keys).with_object([])
p(([1].enum_for(:transform_keys).with_object([]).to_a rescue $!.class))
[A[1, 2], B[1, 2], E.new, { a: 1 }, 1..3, "ab".each_char, "a\nb".each_line, Enumerator.new { |y| y << 1; y.yield 2, 3; :r }, 1.upto(3), 1.step(9, 3), (1..).each, "a".."c"].each do |o|
  e = Enumerator === o ? o : o.to_enum
  w = e.with_object([])
  p w.size, w.to_a, w.each { |x, m| m << x }, w.map { |x, m| x }, w.with_index(1).to_a if o != (1..) && !(o.inspect =~ /1\.\.:each/)
  p w.next, w.next
  p w.first
rescue => x
  p x.class, x.message[0, 50]
end
p E.new.each_with_object(1).to_a, E.new.each_entry.with_object(1).to_a
p E.new.to_enum(:each_slice, 2).with_object(1).to_a
l = ([1, 2].lazy.map { |x| x + 1 }.with_object(5) rescue $!)
p l
p((l.to_a rescue $!))
l = [1, 2, 3].lazy
m = []
p l.each_with_object(m), l.with_index.with_index, l.each_with_index
p l.each_with_object(5).to_a, l.with_object(5) { |x, o| p [x, o] }
p l.each_with_object(5).map { |x, y| [x, y] }.first(2)
p l.map { |x| x + 1 }.with_object(:q).select { |x, o| x > 2 }.to_a
p l.each_with_object([]) { |x, o| o << x }, l.each_with_object(5).size, l.with_object(5).with_object(6).to_a
p l.each_with_object([]) { |x, o| break x if x == 2 }
p l.zip([4, 5, 6]).with_object(0).map { |(x, y), z| [x, y, z] }.first
p (1..).lazy.with_object(:a).first(2), (1..).lazy.each_with_object([]) { |x, a| a << x; break a if x > 3 }
p l.respond_to?(:with_object), l.method(:with_object).arity
