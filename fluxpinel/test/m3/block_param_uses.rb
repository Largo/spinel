# &b in a def: called, passed on, tested, kept, read by a binding, and with a Proc#call of the program.

class Uses
  def call1(&b) = b.call(1)
  def call2(&b) = b.(1, 2)
  def yield1(&b) = b.yield(3)
  def arr(&b) = b.call([4, 5])
  def none(&b) = b ? b.call(1) : :none
  def unl(&b)
    return :none unless b
    b.call(6)
  end
  def land(&b) = b && b.call(7)
  def lor(&b) = b || :other
  def safe(&b) = b&.call(8)
  def pass(&b) = call1(&b)
  def pass2(&b) = [1, 2].map(&b)
  def nested(&b) = [1, 2].map { |x| b.call(x) }
  def nested2(&b) = [1, 2].map { |x| [x].map { |y| b.call(y) } }
  def nested3(&b) = [1, 2].map { |x| call1(&b) }
  def shadow(&b) = [1, 2].map { |b| b }
  def lamb(&b) = -> { b.call(9) }.call
  def lamb2(&b) = -> { b.call(9) }
  def ret(&b) = b
  def args(&b) = [b, b.class, b.arity, b.lambda?]
  def write(&b)
    b = proc { :mine } if b
    b.call
  end
  def orwrite(&b)
    b ||= proc { :default }
    b.call
  end
  def with(x, *r, k: 1, &b) = b.call(x, r, k)
  def both(&b) = [yield(1), b.call(2)]
  def blk(&b) = b.call(1) { |v| v * 100 }
  def kws(&b) = b.call(1, k: 2)
  def splat(*a, **o, &b) = b.call(*a, **o)
  def bind(&b) = binding
  def bind_later(&b)
    x = b.call(1)
    [x, bind_of(:itself), proc { x }.binding.local_variable_get(:b)]
  end
  def bind_of(x) = x
  def evals(&b) = eval("b")
  def send_eval(&b) = [b.call(1), eval("b.call(2)"), Kernel.eval("[b.class, 1]").first]
  def ieval(&b) = [b.call(1), instance_eval("b.call(3)")]
  def dflt(x = binding, &b) = [x.local_variable_get(:b).class, b.call(1)]
  def defd(&b) = [defined?(b), b.call(1)]
  def eqq(&b) = b === 5
  def ary(&b) = b[5]
  def same(&b) = b.equal?(b)
  def not1(&b) = !b
  def nil1(&b) = b.nil?
  def loops(&b)
    i = 0
    while b
      return b.call(i) if (i += 1) > 2
    end
  end
  def rest_of(&b) = store(&b)
  def store(&b) = @s = b
  def stored = @s
  def ens(&b)
    b.call(1)
  ensure
    print "ensure "
  end
  def sup(&b) = [b.call(1), self.class.name]
end

class Under < Uses
  def sup(&b) = super
  def call1(&b) = super(&b)
  def call2(&b) = super() { |x, y| b.call(y, x) }
end

u = Uses.new
3.times do |i|
  p u.call1 { |x| x + i }, u.call2 { |x, y| [x, y] }, u.call2 { |x| x }, u.yield1 { |x| x }, u.arr { |x, y| [y, x] }, u.arr { |x| x }
  p u.none { 1 }, u.none, u.unl { |x| x }, u.unl, u.land { |x| x }, u.land, u.lor, u.lor { 1 }.call, u.safe { |x| x }, u.safe
  p u.pass { |x| x }, u.pass2 { |x| x + 1 }, u.nested { |x| x + i }, u.nested2 { |x| x + i }, u.nested3 { |x| x + i }, u.shadow { 1 }
  p u.lamb { |x| x }, u.lamb2 { |x| x + i }.call, u.ret { |x| x + i }.call(1), u.args { |x| x }.drop(1)
  p u.write { 1 }, u.orwrite { 1 }, u.orwrite, u.with(1, 2, 3, k: 4) { |*a| a }, u.both { |x| x + i }
  p u.blk { |x, &c| c.call(x) }, u.kws { |x, k:| [x, k] }, u.splat(1, 2, k: 3) { |*a, **o| [a, o.to_a] }
  p u.bind { |x| x + i }.local_variable_get(:b).call(2), u.bind { |x| x + i }.eval("b.call(3)")
  a, b, c = u.bind_later { |x| x + i }
  p a, b, c.class, c.call(10)
  p u.evals { |x| x + i }.call(2), u.send_eval { |x| x + i }, u.ieval { |x| x + i }, u.dflt { |x| x }, u.defd { 3 }
  p u.eqq { |x| x + 1 }, u.ary { |x| x + 1 }, u.same { 1 }, u.not1 { 1 }, u.not1, u.nil1 { 1 }, u.nil1, u.loops { |x| x }
  u.rest_of { |x| x + i }
  p u.stored.call(100), u.ens { |x| x }
  p Under.new.sup { |x| x + i }, Under.new.call1 { |x| x + i }, Under.new.call2 { |x, y| [x, y, i] }
end

# a Proc, a lambda, a Symbol and a Method given with &
pr = proc { |x, y| [x, y] }
la = ->(x) { x }
3.times do
  p u.call1(&pr), u.call1(&la), u.call1(&:to_s), u.call1(&[5, 6].method(:at)), u.call1(&{ 1 => :h })
  p u.ret(&pr).equal?(pr), u.pass(&la)
  begin
    u.call2(&la)
  rescue ArgumentError => e
    puts e.message
  end
end

# break, next and return of the block, and the lines of an exception
def leaves(u)
  a = u.call1 { |x| break :broken }
  b = u.nested { |x| next x * 2 if x == 1; break [:out, x] }
  c = u.pass { |x| next :nexted }
  d = u.call1 { |x| break u.nested { |y| break y } }
  u.pass { |x| return [a, b, c, d, :returned] }
  :never
end
3.times { p leaves(u) }
begin
  u.pass { |x| raise "deep" }
rescue => e
  puts e.backtrace.map { |l| l[/uses\.rb:(\d+):/, 1] }.compact.join(" ")
end

# the block writes the variables of its scope
def counts(u)
  n = 0
  u.call1 { |x| n += x }
  u.nested { |x| n += x }
  k = -> { n += 10 }
  u.call1 { |x| k.call }
  u.lamb2 { |x| n += 100 }.call
  n
end
3.times { p counts(u) }

# the block lives on after its scope: a Proc that a nested block made
def later(u)
  z = [1]
  l = u.lamb2 { |x| z << x; z }
  z << 2
  l
end
2.times { l = later(u); GC.start; p l.call, l.call }

# in a Thread, a Fiber and an Enumerator
class Uses
  def thr(&b) = Thread.new { b.call(1) }.value
  def fib(&b) = Fiber.new { Fiber.yield b.call(1); b.call(2) }.then { |f| [f.resume, f.resume] }
  def enu(&b) = Enumerator.new { |y| y << b.call(1); y << b.call(2) }.to_a
  def nxt(&b) = [3, 4].each_with_index.map { |x, i| b.call(x, i) }
end
2.times { |i| p u.thr { |x| x + i }, u.fib { |x| x + i }, u.enu { |x| x + i }, u.nxt { |x, j| [x, j, i] } }

# recursion: each run has the block of its own
class Uses
  def rec(n, &b) = n == 0 ? b.call(0) : [b.call(n), rec(n - 1) { |x| b.call(x) + 1 }]
  def walk(n, &b)
    b.call(n)
    walk(n - 1, &b) if n > 0
  end
end
p u.rec(4) { |x| x * 10 }
out = []
u.walk(5) { |x| out << x }
p out

# a method that the program gives to Proc, and one that it takes away, after the calls are warm
warm = -> { [u.call1 { |x| x }, u.none { |x| x }, u.pass { |x| x }, u.nested { |x| x }] }
3.times { warm.() }
class Proc
  alias old_call call
  def call(*a) = [:mine, old_call(*a), arity, self.class]
end
p warm.()
class Proc
  alias call old_call
end
p warm.()
module Early
  def call(*a) = [:early, super]
end
Proc.prepend(Early)
p warm.()
module Early
  remove_method :call
end
p warm.()
module Quick
  refine(Proc) { def call(*) = :refined }
end
class Refines
  using Quick
  def go(&b) = b.call(1)
  def go2(&b) = b.yield(1)
end
3.times { p Refines.new.go { 1 }, Refines.new.go2 { 2 }, u.call1 { 3 } }

# with a TracePoint
seen = []
tp = TracePoint.new(:c_call) { |t| seen << [t.method_id, t.self.class] if t.method_id == :map }
r = tp.enable { [u.call1 { |x| x }, u.nested { |x| x }] }
p r, seen
p u.call1 { |x| x }
