# dup and clone of an Enumerator that #next has started raise, also over an
# Array, a Hash, a Range or a String; a copy of one that has ended or was
# rewound starts over.
def t
  puts yield.inspect
rescue TypeError => e
  puts "TypeError: #{e.message}"
end

e = [1, 2].each
e.next
t { e.dup.next }
t { e.clone.next }
e.next
t { e.dup.next }
begin
  e.next
rescue StopIteration
  puts "end"
end
t { e.dup.next }
t { e.clone.next }
e.rewind
t { e.dup.next }

e = [3, 4].map
t { e.peek }
t { e.dup.next }
t { e.next }

e = { a: 1, b: 2 }.each
e.next
t { e.dup.next }
e = (5..7).each_slice(2)
t { e.dup.next }
e.next
t { e.dup.next }
e = "ab".each_char
e.next
t { e.dup.next }
e = [1, 2].each_with_index
e.next
t { e.clone.next }

# the runtime's own copies go on: with_index and a chain of one that is started
e = [7, 8, 9].each
e.next
t { e.with_index.to_a }
t { e.map.with_index { |x, i| x * i } }

# what the program does to an element that next gave is not in the next run
h = { a: 1, b: 2, c: 3 }
e = h.each_slice(2)
e.next << 5
e.rewind
t { e.next }
e = h.each_with_index
e.next[0] << 5
e.rewind
t { e.next }

# with_index reads the Array as it is when it is called
s = [1, 2, 3]
e = s.each_with_index
e.first
s << 9
e.each { }
t { e.with_index.to_a }
s = [1, 2, 3]
e = s.each_slice(2)
e.first
s << 9
e.to_a
t { e.with_index.to_a }
