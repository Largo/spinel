# The order in which the parameters of a call with keywords get their values, and calls that come back to the same node
# in the middle of it.
def err
  yield
rescue ArgumentError => e
  "#{e.class}: #{e.message}"
end
def say(x) = (print x, " "; x)

# a missing and an unknown keyword raise before any default runs
def need(a: say(:a), b:, c: say(:c)) = [a, b, c]
2.times do
  puts err { need }, err { need(a: 1) }, err { need(z: 1) }, err { need(b: 1, z: 1) }, err { need(b: 1, y: 1, z: 1) }
  puts err { need(**{ "s" => 1 }) }, err { need(**{ b: 1, "s" => 1 }) }
  p need(b: 1), need(c: 2, b: 1), need(**{ b: 1, a: 3 })
end

# the values in the order of the call, then the defaults in the order of the def; **rest is there before them
def all(a, b = say(:b), *r, c: say(:c), d: say(:d), **o) = [a, b, r, c, d, o.size]
def sees(a: binding.local_variable_get(:o).size, b: a + 1, **o) = [a, b]
2.times do
  p all(say(1), d: say(2), c: say(3)), all(say(1), d: say(2)), all(say(1), say(2), say(3), z: say(4), d: say(5))
  p all(*[say(1)], **{ d: say(2) }, c: say(3)), all(*[1, 2], **{ d: 3 })
  p sees, sees(z: 1), sees(z: 1, y: 2, b: 0), sees(**{ z: 1 }), sees(a: 3, z: 1)
end
def out(a: 1, b: (return [:out, a] if a == 1), c: say(:never)) = [a, b, c]
p out, out(c: 3), out(b: 2, c: 3)

# a default runs the same call with another callee
def go(o, n) = o.m(x: n)
class Two
  def m(x:, y: 0) = [:two, x, y]
end
class Three
  def m(z: 1, y: 2, x: 3) = [:three, x, y, z]
end
class ByKeyword
  def m(y: go(Two.new, 5), **r) = [y, r.to_a]
end
class ByOptional
  def m(a = go(Three.new, 6), y: 1, x: 2) = [a, x, y]
end
class ByRest
  def m(a = go(Two.new, 7), *r, w: 0, **k) = [a, w, k.to_a]
end
class ByMiss
  def m(a = (go(Object.new, 9) rescue :none), w: 1, v: 3, x: 1) = [a, x]
end
3.times { p go(ByKeyword.new, 1), go(ByOptional.new, 2), go(ByRest.new, 3), go(ByMiss.new, 4) }
def hand = yield(x: 1)
def back(n) = n == 0 ? hand { |x:, y: 0| [x, y] } : hand { |a = back(n - 1), y: 5, **r| [a, y, r.to_a] }
2.times { p back(1), back(2) }

# and another thread does
all = [Two, Three, ByKeyword, ByOptional, ByRest].map(&:new)
want = all.map { |o| go(o, 1) }
wrong = 0
4.times.map do |t|
  Thread.new { 500.times { |i| wrong += 1 unless go(all[(i + t) % 5], 1) == want[(i + t) % 5]; Thread.pass if i % 20 == 0 } }
end.each(&:join)
p wrong
