# the methods of Array, Hash and Range that answer an Enumerator with no block
a = -> { [3, 1, 2] }
h = -> { { a: 1, b: 2 } }
{
  a => %i[index rindex find_index take_while drop_while max_by min_by minmax_by each_entry map! collect! select!
          filter! reject! delete_if keep_if sort_by! bsearch bsearch_index partition group_by],
  h => %i[find_index take_while drop_while max_by min_by minmax_by each_entry select! filter! reject! delete_if
          keep_if transform_keys! transform_values! transform_keys transform_values],
  -> { 1..3 } => %i[find_index take_while drop_while max_by min_by minmax_by each_entry bsearch]
}.each do |make, names|
  names.each do |name|
    e = make.call.public_send(name)
    puts "#{e.inspect} #{e.size.inspect}"
  end
end
p a[].index.with_index { |x, i| i == 1 }, a[].rindex.with_index { |x, i| x == 3 }
x = a[]
p x.delete_if.with_index { |_, i| i == 0 }, x
x = a[]
p x.map!.with_index { |v, i| v * i }, x
p a[].max_by.with_index { |_, i| -i }, a[].take_while.with_index { |_, i| i < 2 }
y = h[]
p y.reject!.with_index { |(_, _), i| i == 0 }, y
p a[].sort_by!.with_index { |_, i| -i }
