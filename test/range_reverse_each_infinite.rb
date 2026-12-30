# reverse_each of a Range up to Float::INFINITY with no block: the Enumerator
# is made, and raises where it is walked
e = (1..Float::INFINITY).reverse_each
puts e.size
e = (1..).reverse_each
begin
  e.next
rescue TypeError => x
  puts x.message
end
begin
  (1..).reverse_each { |i| puts i; break }
rescue TypeError => x
  puts x.message
end
begin
  (nil..2.5).reverse_each { |i| puts i; break }
rescue TypeError => x
  puts x.message
end
p (1..2.5).reverse_each.to_a
(nil..3).reverse_each { |i| puts i; break if i < 2 }
