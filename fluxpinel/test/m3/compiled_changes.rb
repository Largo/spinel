# What compiled code counts on changes inside a call that it waits for.
def hot = 45.times { yield }

class Hook
  attr_accessor :x
  def initialize(x) = @x = x
  def <(o)
    $hook&.call
    @x < o.x
  end
  def ==(o)
    $hook&.call
    o.is_a?(Hook) && @x == o.x
  end
end
class Integer; alias plus +; end
def change(on)
  on ? Integer.class_eval { def +(o) = plus(o).plus(100) } : Integer.send(:alias_method, :+, :plus)
end

# the jump after a comparison that is a call
def less(a, b) = a < b ? 1 + 1 : :no
def same(a, b)
  if a == b then 1 + 1 else :no end
end
def turns(a, b)
  n = 0
  while a < b
    n += 1
    break if n > 2
  end
  n
end
a, b = Hook.new(1), Hook.new(2)
hot { less(a, b); less(b, a); same(a, a); same(a, b); turns(a, b); turns(b, a) }
n = 0
$hook = -> { n = n.succ; change(n.odd?) }
2.times { p [less(a, b), less(b, a), same(a, a), same(a, b), turns(a, b), turns(b, a)] }
change(false) if n.odd?
$hook = nil

# the turns of a loop after the change
def each_sum(x, a)
  s = 0
  a.each { |i| r = i + 1; x == i; s = s * 1000 | r }
  s
end
def times_sum(x, n)
  s = 0
  n.times { |i| r = i + 1; x == i; s = s * 1000 | r }
  s
end
def mapped(x, a) = a.map { |i| r = i + 1; x == i; r }
class Switch
  def ==(o)
    change(true) if $on && o == 2
    change(false) if $on && o == 4
    false
  end
end
x = Switch.new
hot { each_sum(x, [1, 2, 3, 4, 5]); times_sum(x, 5); mapped(x, [1, 2, 3, 4, 5]) }
$on = true
2.times { p each_sum(x, [1, 2, 3, 4, 5]), times_sum(x, 5), mapped(x, [1, 2, 3, 4, 5]) }

# a default of a parameter makes it
def maker(k)
  change(k == :on) if k
  7
end
def with_default(x, k, y = maker(k)) = x + 1
def calls_it(x, k) = with_default(x, k)
hot { calls_it(1, nil) }
p calls_it(1, nil), calls_it(1, :on), calls_it(1, nil), calls_it(1, :off), calls_it(1, nil)
def single(a, k)
  def a.[](i) = :single if k
  7
end
def first(a, k, y = single(a, k)) = a[0]
def asks(a, k) = first(a, k)
hot { asks([1], false) }
p asks([2], false), asks([2], true), asks([2], false)

# a to_proc gives the method of the call a new body
class ToProc
  def initialize(&b) = (@n = 0; @b = b)
  def to_proc
    @n += 1
    @b.call if @n == 50
    proc { 3 }
  end
end
def given(a) = [:old, a, yield]
def gives(a, t) = given(a, &t)
t = ToProc.new { Object.class_eval { def given(a) = [:new, a, yield] } }
49.times { gives(1, t) }
p gives(1, t), gives(1, t)
class Made
  attr_reader :x
  def initialize(a) = @x = [:old, a, yield]
end
def makes(a, t) = Made.new(a, &t)
t = ToProc.new { Made.class_eval { def initialize(a) = @x = [:new, a, yield] } }
49.times { makes(1, t) }
p makes(1, t).x, makes(1, t).x
def named(a, t) = a.map(&t)
hot { named([1, 2], :succ) }
p named([1, 2], :succ), named([1, 2], method(:gives).to_proc.curry(2)[5]) rescue p $!.class
p named([1, 2], nil).class, named([1, 2], { 1 => :one }), (named([1, 2], 5) rescue $!.class)

# an object with a class of its own, after the types of the others are known
class One; def go(x) = [:one, x]; end
class Two; def go(x) = [:two, x]; end
class Three; def go(x) = [:three, x]; end
class Four; def go(x) = [:four, x]; end
def many(list)
  i = 0; s = 1; u = 7; w = 9.5; z = 11
  out = []
  while i < list.size
    o = list[i]
    s += 3; u += 5; w += 11; z += 1
    out << [o.go(i), s, u, w, z]
    i += 1
  end
  out
end
list = [One.new, Two.new, Three.new, Four.new]
other = Four.new
def other.nothing = nil
hot { many(list) }
own = Four.new
def own.go(x) = [:own, x]
p many(list + [own, One.new, other, own])

# the operands of an operator that becomes a call for another receiver
class Plus; def +(o) = [:plus, o]; def ==(o) = o == 8; end
class Plus2 < Plus; def +(o) = [:plus2, o]; def ==(o) = o == 9; end
def adds(a, n) = a + (n + 1)
def equals(a, n)
  if a == (n + 1) then 1 else 2 end
end
hot { adds(Plus.new, 5); equals(Plus.new, 5) }
[Plus.new, Plus2.new, "s", [1], 3, 2.5, nil, Object.new].each { |v| p [(adds(v, 9) rescue $!.class), equals(v, 7), equals(v, 8), equals(v, 1.5)] }

# a block that keeps its locals in a Proc
def procs(a) = a.map { |x| y = x + 1; -> { y + x } }
def picks(a) = a.select { |x| $k = -> { x }; x > 1 }
def finds(a) = a.find { |x| $k = -> { x }; x > 1 }
hot { procs([1, 2, 3]); picks([1, 2, 3]); finds([1, 2, 3]) }
p procs([4, 5, 6]).map(&:call), picks([1, 2, 3]), $k.call, finds([1, 2, 3]), $k.call
