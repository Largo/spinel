# compiled calls whose methods change between two runs
class P
  attr_reader :v
  def initialize(v = 0) = @v = v
  def name = "P"
end
class Q < P
  def name = "Q" + super
end
def make(k, n) = k.new(n).v
def none(k) = k.new.v
def kind(k, x)
  case x
  when k then 1
  when Q then 2
  else 3
  end
end
def name_of(x) = x.name
out = []
round = ->(tag) do
  a = 0
  300.times { |i| a += make(i.even? ? P : Q, i) + none(P) + kind(Q, i % 3 == 0 ? Q.new : P.new) }
  names = 4.times.map { |i| name_of(i.even? ? P.new : Q.new) }.uniq
  out << [tag, a, names]
end
round.(:start)
class Other1; def self.new(*) = 1; end
round.(:other)
class P; def initialize(v = 0) = @v = v + 1; end
round.(:init)
def P.new(*a) = super(*a.map { |x| x * 2 })
round.(:smethod)
class << P; remove_method :new; end
round.(:removed)
def Q.===(x) = !super
round.(:eqq)
class << Q; remove_method :===; end
round.(:eqq_removed)
class P; def name = "p"; end
round.(:name)
class Q; undef_method :name; def name = "q"; end
round.(:undef)
module M; def name = "M" + super; end
Q.prepend M
round.(:prepend)
class Class; def new(*a) = allocate.tap { |x| x.send(:initialize, *a.map { |y| y + 5 }) }; end
round.(:class_new)
Class.send(:remove_method, :new) if Class.instance_method(:new).owner == Class && RUBY_ENGINE == "none"
# the epoch changes at every run
class R; def self.make(x) = new(x); def initialize(x) = @x = x; def x = @x; end
r = 0
60.times do |i|
  40.times { |j| r += R.make(j).x }
  R.define_method(:"m#{i}") { i }
  R.define_method(:x) { @x + i } if i % 7 == 0
  R.class_eval { attr_accessor :"a#{i}" } if i % 5 == 0
end
out << r
# blocks that go on as &block
class F
  def fetch(n, &block) = block ? block.call(n) : n
  def each_two(&b) = [1, 2].each(&b)
  def pass(n, &b) = fetch(n, &b)
  def anon(n, &) = fetch(n, &)
  def kept(n, &b) = (@b = b; fetch(n, &b))
  def yields(n) = yield(n)
  def through(n, &b) = yields(n, &b)
  attr_reader :b
end
f = F.new
s = 0
200.times do |i|
  s += f.pass(i) + f.pass(i) { |x| x + 1 } + f.anon(i) + f.anon(i) { |x| x * 2 } + f.kept(i) { |x| i - x }
  s += f.b.call(1) if i % 9 == 0
  s += f.through(i) { |x| next 7 if x == 3; x }
  f.each_two { |x| s += x }
  s += [3, 4].map(&:succ).sum
  s += [i].map(&f.method(:fetch)).first
end
out << s
def stop(f) = f.through(4) { |x| return x * 3 }
def brk(f) = f.pass(4) { |x| break x * 5 }
40.times { s += stop(f) + brk(f) }
out << s
puts out.map(&:inspect)
