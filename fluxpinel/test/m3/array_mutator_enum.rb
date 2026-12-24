# A mutator of an Array with no block answers an Enumerator, and a block
# given to that later changes the Array.
a = [3, 1, 2]
r = a.sort_by!.with_index { |x, i| [x == 2 ? 0 : 1, i] }
p r, a, r.equal?(a)

%i[map! collect! select! filter! reject! keep_if delete_if].each do |m|
  b = [4, 5, 6]
  e = b.send(m)
  p m, e.class, e.size, b
  p e.with_index { |x, i| i > 0 ? x + i : false }, b
end

s = %w[c a b]
s.sort_by!.each { |x| x }
p s
p s.map!.with_index(1) { |x, i| "#{x}#{i}" }, s
p s.select!.with_index { |_, i| i < 9 }, s
