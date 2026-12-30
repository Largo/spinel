# A step of several values in Enumerator::Lazy: map, filter_map, flat_map,
# take_while and drop_while give them to the block apart, the other stages
# and the end of the chain as one Array.
def gen = Enumerator.new { |y| y.yield 1, 2; y.yield [3, 4]; y.yield 5; :gen }

def show(label)
  seen = []
  answer = yield(seen)
  answer = answer.to_a if answer.is_a?(Enumerator::Lazy)
  p [label, answer, seen]
rescue => e
  p [label, e.class, e.message]
end

plain = %i[map collect select filter reject filter_map flat_map collect_concat take_while drop_while with_index
           each_with_index uniq find find_index any? all? none? one? count partition group_by min_by minmax_by each]
plain.each { |m| show(m) { |seen| gen.lazy.send(m) { |*a| seen << a; true } } }
show(:grep) { |seen| gen.lazy.grep(Object) { |*a| seen << a; a } }
show(:grep_v) { |seen| gen.lazy.grep_v(String) { |*a| seen << a; a } }
show(:any_pattern) { gen.lazy.any?(Array) }
show(:find_index_value) { gen.lazy.find_index([3, 4]) }

# the stages that keep the values of the step together, before a map
stages = [[:with_index], [:with_index, 3], [:each_with_index], [:with_object, 9], [:each_with_object, 9], [:zip, [7, 8]],
          [:compact], [:take, 9], [:drop, 0], [:uniq], [:grep, Object], [:grep_v, String]]
stages.each do |s|
  %i[each map select filter_map flat_map take_while drop_while with_index find first to_a].each do |m|
    show([s, m]) do |seen|
      lz = gen.lazy.send(*s)
      %i[first to_a].include?(m) ? lz.send(m) : lz.send(m) { |*a| seen << a; true }
    end
  end
end
show(:select_map) { |seen| gen.lazy.select { true }.map { |*a| seen << a; a } }
show(:map_map) { |seen| gen.lazy.map { |*a| a }.map { |*a| seen << a; a } }
show(:flat_map_map) { |seen| gen.lazy.flat_map { |*a| [a, a] }.map { |*a| seen << a; a } }
show(:grep_map) { |seen| gen.lazy.grep(Object) { |a| a }.map { |*a| seen << a; a } }
show(:with_index_block_map) { |seen| gen.lazy.with_index { }.map { |*a| seen << a; a } }

# one parameter gets the first value
p [[1], [2]].lazy.with_index.map { |a| a }.to_a
p [[1], [2]].lazy.with_index.map { it }.to_a
p [[1], [2]].lazy.with_index.map { _1 }.to_a
p [[1], [2]].lazy.with_index.map { [_1, _2] }.to_a
p [[1], [2]].lazy.with_index.select { |a| p a }.to_a
p({ a: 1, b: 2 }.lazy.with_index.map { |(k, v), i| [k, v, i] }.to_a)
p({ a: 1, b: 2 }.lazy.map { |*a| a }.to_a)
p [[1, 2]].lazy.with_index.map(&->(a, b) { [a, b] }).to_a
def two(a, b) = [a, b]
p [5].each_with_index.lazy.map(&method(:two)).to_a

# with_object: two values for each, and the memo as its answer
show(:with_object) { |seen| [7].lazy.with_object(:memo).each { |*a| seen << a } }
show(:with_object_lambda) { [7].lazy.with_object(:memo).each(&->(a, b) { p [a, b] }) }
show(:with_object_block) { [7].each_with_index.lazy.with_object([]) { |v, memo| memo << v } }
show(:each_with_object_block) { [7].each_with_index.lazy.each_with_object([]) { |v, memo| memo << v } }
p (1..Float::INFINITY).lazy.map { _1 * 2 }.with_object([]).each { |x, memo| break memo if x > 6; memo << x }
p (1..Float::INFINITY).lazy.with_object(:m).first(2)
p [[1, 2].lazy.with_object(3).size, gen.lazy.with_object(3).size, [1, 2].lazy.map { _1 }.with_object(3).size]
puts [1, 2].lazy.with_object(3).inspect, [1, 2].lazy.map { _1 }.each_with_object(3).with_index(1).inspect

# each_with_index, each_slice and each_cons with a block run at once
show(:each_with_index_at_once) { |seen| r = [4, 5].lazy.each_with_index { |*a| seen << a }; [r, seen.dup] }
show(:each_with_index_after_map) { |seen| r = [4, 5].lazy.map { _1 }.each_with_index { |*a| seen << a }; [r, seen.dup] }
show(:each_slice_at_once) { |seen| l = [4, 5, 6].lazy; r = l.each_slice(2) { |a| seen << a }; [r.equal?(l), seen.dup] }
show(:each_cons_at_once) { |seen| l = [4, 5, 6].lazy; r = l.each_cons(2) { |a| seen << a }; [r.equal?(l), seen.dup] }
e = [4, 5].lazy.each_with_index
p e.to_a, e.to_a

# Lazy.new
p Enumerator::Lazy.new([5].each_with_index) { |y, *v| y << v }.to_a
p Enumerator::Lazy.new([5].each_with_index) { |y, *v| y.yield(*v) }.map { |*a| a }.to_a
p Enumerator::Lazy.new([[5, 6]]) { |y, *v| y << v }.to_a
p Enumerator::Lazy.new([[5, 6]]) { |y, *v| y.yield(*v) }.each { |*a| p a }

e = [1, 2].lazy.map { _1 * 2 }
p e.next_values, e.peek_values, e.next, (e.next_values rescue $!.class)
