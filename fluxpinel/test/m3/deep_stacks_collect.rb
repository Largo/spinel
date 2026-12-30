# Full collections beside fibers and threads whose stacks were deep and are
# shallow now, and deep again: what each one holds stays as it was.
def deep(n, tag, &leaf)
  own = "#{tag}#{n}"
  r = n == 0 ? leaf.call : deep(n - 1, tag, &leaf)
  raise "lost #{own}" unless own == "#{tag}#{n}"
  r + 1
end

# a fiber that yields at the bottom, at the top, and at the bottom again
fibers = 8.times.map do |i|
  Fiber.new do
    a = "a#{i}"
    x = deep(200, a) { Fiber.yield(a); 0 }
    b = Fiber.yield([a, x])
    y = deep(250, b) { Fiber.yield(b); GC.start if i == 3; 0 }
    [a, b, x, y]
  end
end
p fibers.map(&:resume)
GC.start
p fibers.map(&:resume)
2.times { GC.start }
p fibers.each_with_index.map { |f, i| f.resume("b#{i}") }
GC.start
p fibers.map(&:resume)
p fibers.map(&:alive?).uniq

# threads that wait for work at the top of their stacks
qs = 6.times.map { Queue.new }
done = Queue.new
ts = qs.each_with_index.map do |q, i|
  Thread.new do
    sum = 0
    while (n = q.pop)
      sum += deep(n, "t#{i}") { Thread.pass; "x" * 100; 0 }
      done << i
    end
    sum
  end
end
[150, 5, 250, 1].each do |n|
  qs.each { |q| q << n }
  6.times { done.pop }
  GC.start
end
qs.each { |q| q << nil }
p ts.map(&:value)

# stacks that ended threads leave, taken again after a collection
3.times do
  p 12.times.map { |i| Thread.new { deep(100 + i, "s") { 0 } } }.sum(&:value)
  GC.start
end

# an Enumerator's own, and the program's
e = Enumerator.new { |y| 5.times { |i| deep(100, "e") { y << i; 0 } } }
p e.next, e.next
GC.start
p e.next, deep(300, "m") { GC.start; e.next }
