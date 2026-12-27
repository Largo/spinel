require_relative 'method_names'
class CextNames
  include Enumerable
  def boom = raise("boom")
end
c = CextNames.new([3, 1, 2])
p c.each.class, c.each.to_a, c.each.next
e = c.each
p e.next, e.next, e.next
begin
  e.next
rescue StopIteration
  puts "stop"
end
p c.each_times(4).to_a, c.each_times(2).with_index.to_a, c.each_times(10).map { |x| x + 1 }
p c.each_pair_of(:a, :b).to_a, c.each_pair_of.to_a, c.each_pair_of(1).map { |a, i| [a, i] }
p c.each { |x| x }.equal?(c), c.each_times(1) { |x| x }
p c.sort, c.each_with_index.to_a, c.each_slice(2).to_a, c.lazy.map { |x| x * 2 }.first(2)
p CextNamesM.count_to(3).to_a, CextNamesM.count_to(4).each_slice(3).to_a
n = 0
CextNamesM.count_to(3) { |i| n += i }
p n
p c.who, c.what?, c.what?(1, 2), c.what? { 3 }, CextNamesM.send(:who=, 1)
p c.nested(c), c.nested(c) { |o| o.what? }, c.nested(c) { |o| o.nested(o) { |q| q.who } }
p c.after_raise(c), c.after_raise(c) { 1 }
mapped, made, own = c.from_blocks([5, 6]) { |x| x * 2 }
p mapped, own, made.call(7), c.from_blocks([1]).first
p c.given, c.given { |x| x + 1 }.call(4)
class Sub < CextNames; end
s = Sub.new(["x"])
p s.each.to_a, s.who, s.each_times(3).first
p c.each_pair_of(1, 2, 3).size, c.each_pair_of.size, c.asked, c.each.size, c.each_times(2).size
p c.slices(2).to_a, c.times(3).to_a, c.slices(2).next, c.two.to_a, c.two.size
def named(e) = e.inspect.sub(/#<CextNames.*>:/, "C:")
p named(c.each), named(c.each_times(4)), named(c.each_pair_of(1, "b", nil)), c.slices(2)
e = c.two
begin
  loop { p e.next }
rescue StopIteration
end
2.times { e.next rescue p($!.class, $!.result) }
e.rewind
p e.peek, e.next, e.next, c.two.each { |x| p x }, c.two.with_index(1).to_a
mixed = [c.each, [7, 8].each, c.each_times(2)]
p mixed.map(&:to_a), mixed.map(&:class).uniq
threads = 3.times.map { |i| Thread.new { c.each_times(i).to_a } }
p threads.map(&:value)
f = Fiber.new { c.each { |x| Fiber.yield(x) }; :end }
p Array.new(4) { f.resume }
begin
  c.each_times.to_a
rescue ArgumentError => error
  p error.message
end
broken = CextNames.new([1, nil])
b = broken.each_times(2)
p b.next
begin
  b.next
rescue NoMethodError
  puts "raised from the walk"
end
