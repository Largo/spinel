# first, take, count and reverse_each read what they need, not a copy.
c = 0
big = Array.new(300_000) { |i| i }
e = big.each_slice(3)
t = Process.clock_gettime(Process::CLOCK_MONOTONIC)
20_000.times { c += e.first[0] + e.first(2).size }
puts Process.clock_gettime(Process::CLOCK_MONOTONIC) - t < 60, c
[[:each], [:each_slice, 2], [:each_cons, 2], [:each_with_index], [:map], [:reverse_each], [:each_entry]].each do |m|
  [{ a: 1, b: 2, c: 3 }, [3, 4, 5], (1..4), {}, []].each do |x|
    e = x.send(*m)
    p [e.first, e.first(2), e.take(2), e.first(0), e.first(9), e.take(1.9), e.count, e.count(3)]
    [-> { e.first(-1) }, -> { e.take(-1) }, -> { e.first(nil) }, -> { e.first("a") }, -> { e.first(1 << 70) }].each do |f|
      f.call
      puts "no error"
    rescue => x
      p x.class
    end
  end
end

# reverse_each reads the Array as it is
a = [1, 2, 3, 4, 5]
a.reverse_each { |x| p x; a.pop(2) if x == 4 }
p a
a = [1, 2]
a.reverse_each { |x| p x; a << 9 if a.size < 4 }
(1..4).reverse_each { |x| p x; break if x == 2 }
(nil..3).reverse_each { |x| p x; break if x == 0 }
p (1..2.5).reverse_each { |x| p x }
{ a: 1, b: 2 }.reverse_each { |k, v| p k, v }

# a Range with no end has no last element
def t
  p yield
rescue TypeError => x
  puts "TypeError: #{x.message}"
end
t { (1..Float::INFINITY).reverse_each }
t { (1..Float::INFINITY).reverse_each.size }
t { (1..).reverse_each { break 1 } }
t { (1..).reverse_each.next }
t { ("a"..).reverse_each { break 1 } }
t { (nil..2.5).reverse_each { break 1 } }
t { (1.5..3).reverse_each { break 1 } }

# a run after rewind has Arrays of its own
h = { a: 1, b: 2, c: 3 }
[[:each], [:each_slice, 2], [:each_cons, 2], [:each_with_index], [:map], [:reverse_each]].each do |m|
  e = h.send(*m)
  x = e.next
  x << 5
  x[0] << 6 if x[0].is_a?(Array)
  e.rewind
  p e.next
end
[[:each_slice, 2], [:each_cons, 2], [:each_with_index]].each do |m|
  e = h.send(*m)
  e.first << 5
  p e.next
  e = h.send(*m)
  e.to_a.each { |x| x << 6 }
  p e.next
end

# find_all of a lazy Enumerator is lazy as select is
p (1..Float::INFINITY).lazy.find_all(&:even?).map { |x| x * 3 }.first(3)
