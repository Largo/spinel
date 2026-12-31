# A block that goes on in a Fiber or a Thread after the method around it has returned: its break finds no call to end.
def in_fiber(&b)
  $f = Fiber.new { b.call }
  $f.resume
end
def fiber_home
  in_fiber { Fiber.yield 1; break 5 }
  :home
end
def in_thread(&b)
  $q = Queue.new
  $t = Thread.new { b.call rescue [$!.class, $!.message] }
  sleep 0.01 until $q.num_waiting == 1
end
def thread_home
  in_thread { $q.pop; break 5 }
  :home
end
def each_in_fiber(a, &b)
  $f = Fiber.new { a.each(&b) }
  $f.resume
end
def loop_home(a)
  each_in_fiber(a) { |x| Fiber.yield x if x == 40; break x if x == 60 }
  :home
end
r = nil
40.times do
  r = [fiber_home, ($f.resume rescue [$!.class, $!.message]), thread_home, ($q << 1; $t.value),
       loop_home((1..80).to_a), ($f.resume rescue [$!.class, $!.message])]
end
r.each { |x| p x }

# the same with the scope still there
def running
  f = nil
  v = [1, 2, 3].each { |x| f = Fiber.new { Fiber.yield x; 7 }; f.resume; break x * 10 if x == 2 }
  [v, f.resume]
end
40.times { r = running }
p r

# a Proc of a Fiber that is gone, whose frames were deep
def deep(n, &b) = n.zero? ? b.call : deep(n - 1, &b)
def once = yield(1)
def make(n)
  x = 0
  Fiber.new { deep(n) { $pr = proc { |q| x += q }; 40.times { once(&$pr) }; Fiber.yield 1 } }.resume
  nil
end
4.times do |i|
  make(400)
  make(400) if i > 1
  Thread.new { GC.start; GC.start }.join
  pr = $pr
  p once(&$pr), once(&$pr)
  make(1)
  GC.start
  p once(&pr), [1, 2].map(&pr)
end
