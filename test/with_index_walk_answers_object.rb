# with_index with a block over a walk of an object of the program's answers
# what the walk answers, the object, and each_with_index takes one in turn.
S = Struct.new(:a, :b)
def each_wi(s) = s.each.with_index { |x, i| p [x, i] }
def each_wi_from(s) = s.each.with_index(1) { |x, i| p [x, i] }
def each_ewi(s) = s.each.each_with_index { |x, i| p [x, i] }
def ewi_wi(s) = s.each_with_index.with_index { |x, i| p [x, i] }
def slice_wi(s) = s.each_slice(1).with_index { |x, i| p [x, i] }
def reverse_wi(s) = s.reverse_each.with_index { |x, i| p [x, i] }
def pair_wi(s) = s.each_pair.with_index { |x, i| p [x, i] }
def pair_ewi(s) = s.each_pair.each_with_index { |(k, v), i| p [k, v, i] }
def pair_wi_from(s, n) = s.each_pair.with_index(n) { |x, i| p [x, i] }
def pair_break(s) = s.each_pair.with_index { |x, i| break x }
def map_wi(s) = s.map.with_index { |x, i| [x, i] }
def broken(s) = s.each.with_index { |x, i| break x }
s = S.new(1, 2)
p each_wi(s), each_wi_from(s), each_ewi(s), ewi_wi(s), slice_wi(s), reverse_wi(s), map_wi(s), broken(s)
p s.each.with_index { |x, i| p i }
r = s.each.with_index { |x, i| p i }
p r.equal?(s)
p pair_wi(s), pair_ewi(s), pair_wi_from(s, 3), pair_break(s)
def make = (puts "made"; S.new(3, 4))
p make.each_pair.with_index { |x, i| p i }
p make.each.with_index { |x, i| p i }
b = [s, 1][0]
p b.each.with_index { |x, i| p [x, i] }
p b.each_pair.with_index { |x, i| p [x, i] }
p b.each_with_index.with_index { |x, i| p [x, i] }
p b.each, b.each_pair.each { |x| p x }

class List
  include Enumerable
  def initialize(*a) = @a = a
  def each
    @a.each { |x| yield x }
    :walked
  end
  def inspect = "List"
end
l = List.new(5, 6)
l.each_with_index.with_index { |x, i| p [x, i] }
p l.each_with_index.with_index(1) { |(x, j), i| p [x, j, i] }
p l.each_with_index.with_index { |x| break x }
p l.each_slice(1).with_index { |x, i| p [x, i] }
p l.each_cons(2).with_index { |x, i| p [x, i] }
p l.each_entry.with_index { |x, i| p [x, i] }
p l.reverse_each.with_index { |x, i| p [x, i] }
p l.each_with_index.with_index.to_a

# an Enumerator's each_with_index answers what that Enumerator's each does
def twice(e) = e.each_with_index.with_index { |x, i| p [x, i] }
p twice([1, 2].each), twice([3].each_slice(1)), twice({ a: 1 }.each), twice([4, 5].map), twice([6].each.each_with_index)
