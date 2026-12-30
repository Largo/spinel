# A short last slice is made when the Array has ended: the walk of #next is
# over then, also when the Array gets more elements before the next step
a = [1, 2, 3]
e = a.each_slice(2)
p e.next, e.next
a << 4 << 5
begin
  p e.next
rescue StopIteration
  puts "over"
end
e.rewind
p e.next, e.next, e.next

# a full last slice is not the end
b = [1, 2]
e = b.each_slice(2)
p e.next
b << 3
p e.next
b << 4
begin
  p e.next
rescue StopIteration
  puts "over"
end
