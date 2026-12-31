# Exceptions, ensure, jumps, deep calls, fibers and threads through compiled
# methods.
def hot = 45.times { yield }

class Problem < StandardError; end
def low(x) = x == 7 ? raise(Problem, "seven") : x + 1
def middle(x) = low(x) * 2
def saved(x)
  a = x
  b = middle(a)
  [:ok, b]
rescue Problem => e
  [:rescued, e.message, a]
else
  [:else, b]
ensure
  $last = x
end
hot { saved(1) }
p saved(1), saved(7), $last, saved(2.5)

def lines(x)
  y = x + 1
  middle(y)
end
hot { lines(1) }
begin
  lines(6)
rescue Problem => e
  puts e.backtrace.first(4).map { |l| l[/\d+:in .*/].sub(/:in .*(low|middle|lines|<main>)'/, ' \1') }
end

def kind(x) = x.no_such_method
hot { kind(1) rescue 0 }
[1, nil, "a", :b].each { |v| puts((kind(v) rescue $!.class)) }

def retried
  n = 0
  begin
    n += 1
    raise Problem if n < 5
    n
  rescue Problem
    retry
  end
end
hot { retried }
p retried

def with_ensure(list)
  yield
  1
ensure
  list << :out
end
def leaves(how)
  log = []
  r = with_ensure(log) do
    case how
    when 0 then 5
    when 1 then next 6
    when 2 then break 7
    when 3 then return [8, log]
    when 4 then throw :done, [9, log]
    when 5 then raise Problem, "5"
    end
  end
  [r, log]
end
45.times { |i| catch(:done) { leaves(i % 5) } }
6.times { |i| p((catch(:done) { leaves(i) } rescue $!.message)) }

def deep(n) = n == 0 ? 0 : 1 + deep(n - 1)
hot { deep(5) }
p deep(3000)
def endless(n) = endless(n + 1) + 1
def overflow
  yield
rescue SystemStackError => e
  e.class
end
2.times { p overflow { endless(0) } }
def endless_block(n) = [n].each { |x| endless_block(x + 1) }
# (on the smaller stack of a Fiber: a run under GC stress marks all of it at each allocation)
p Fiber.new { overflow { endless_block(0) } }.resume
p deep(3000)

def loops(n)
  out = []
  i = 0
  while i < n
    i += 1
    next if i == 2
    break if i == 6
    begin
      next if i == 3
      out << i
    ensure
      out << -i
    end
  end
  until i == 0
    i -= 1
    redo_once = false
    out << i.to_f if i.odd?
  end
  out
end
hot { loops(3) }
p loops(10)

def many(a, b = a + 1, *c, d, e: b * 2, f: nil, **g, &h) = [a, b, c, d, e, f, g.to_a, h&.call]
hot { many(1, 2) }
hot { many(1, 2, 3, 4, 5, e: 1, z: 2) { 3 } }
p many(1, 2), many(1, 2, 3), many(1.5, 2, 3, 4), many(1, 2, f: 3), many(1, 2, zz: 3) { 4 }, many(*[1, 2, 3], **{ e: 5 })
begin
  many(1)
rescue ArgumentError => e
  puts e.message
end
def need(k:, o: 1) = [k, o]
hot { need(k: 1) }
p need(o: 2, k: 3)
[-> { need }, -> { need(k: 1, u: 2) }, -> { need(1, k: 1) }].each { |l| puts((l.call rescue $!.message)) }

# a Fiber changes the frame that runs, and so does a Thread
def counted(n)
  t = 0
  n.times { |i| t += Fiber.yield(t + i) }
  t
end
hot { f = Fiber.new { counted(2) }; f.resume; f.resume(1); f.resume(2) }
a = Fiber.new { counted(3) }
b = Fiber.new { counted(3) }
r = [a.resume, b.resume]
3.times { |i| r << a.resume(i) << b.resume(i * 1.5) }
p r

def work(q, n)
  s = 0
  i = 0
  while i < n
    s += i
    Thread.pass if i % 50 == 0
    i += 1
  end
  q << [n, s]
end
q = Queue.new
hot { work(q, 3) }
q.clear
8.times.map { |i| Thread.new { work(q, 1000 + i) } }.each(&:join)
p 8.times.map { q.pop }.sort
e = Enumerator.new { |y| hot { y << deep(3) }; y << :end }
p e.next, e.next, e.to_a.size, e.lazy.map { |x| x }.first(2)
