# `recv.walk.with_index { }` as the last expression of a method: it answers
# what the walk answers, the receiver of an each and the like.
def slices(v) = v.each_slice(2).with_index { |x, i| i }
def conses(v) = v.each_cons(2).with_index(1) { |x, i| i }
def back(v) = v.reverse_each.with_index { |x, i| i }
def entries(v) = v.each_entry.with_index { |x, i| i }
def each(v) = v.each.with_index(1) { |x, i| i }
def taken(v) = v.take_while.with_index { |x, i| i < 1 }
def dropped(v) = v.drop_while.with_index { |x, i| i < 1 }
def grouped(v) = v.group_by.with_index { |x, i| i.even? }
def parted(v) = v.partition.with_index { |x, i| i == 1 }
def flat(v) = v.flat_map.with_index { |x, i| [i] }
def first(v) = v.find.with_index { |x, i| i == 1 }

[[1, 2, 3], { a: 1, b: 2 }, 1..3].each do |v|
  p slices(v), conses(v), back(v), entries(v), each(v)
  p taken(v), dropped(v), grouped(v), parted(v), flat(v), first(v)
end

def ary = [3, 4, 5].each_slice(2).with_index { |x, i| i }
def at = [3, 4, 5].each_index.with_index { |x, i| i }
def at_kept
  r = [3, 4, 5].each_index.with_index { |x, i| i }
  r
end
def pairs = [3, 4, 5].combination(2).with_index { |x, i| i }
def perms = [3, 4].permutation(2).with_index { |x, i| i }
def keys = { a: 1 }.each_key.with_index { |k, i| i }
def vals = { a: 1 }.each_value.with_index { |v, i| i }
def range = (1..4).each_slice(2).with_index { |x, i| i }
def steps = (1..9).step(3).with_index { |x, i| i }
def step = 1.step(5, 2).with_index { |x, i| i }
def chars = "ab".each_char.with_index { |x, i| i }
def clusters = "ab".each_grapheme_cluster.with_index { |x, i| i }
def lines = "a\nb".each_line.with_index { |x, i| i }
def times = 3.times.with_index { |x, i| i }
def again = [1, 2].cycle(2).with_index { |x, i| i }
p ary, at, at_kept, pairs, perms, keys, vals, range, steps, step
p chars, clusters, lines, times, again

# the Array the method was given, not a copy
row = [1, 2, 3]
p slices(row).equal?(row), back(row).equal?(row)

# an early exit's value is still the call's
def until_two(v) = v.each_slice(1).with_index { |x, i| break x if i == 1 }
def leave(v)
  v.reverse_each.with_index { |x, i| return x if i == 1 }
end
p until_two(row), leave(row), leave([1])
