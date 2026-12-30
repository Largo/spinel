# A long def that is its text yet, first called from compiled code in a Thread
# or a Fiber: the stack there can be too small for its parse to be sure
# (fx_def_short), so the interpreter runs the call once, and then it is compiled
LONG = "# #{'c' * 7000}\n"
eval <<RUBY, binding, __FILE__, 100
class Up
  def initialize(a)
    #{LONG}
    @a = a
  end
  def add(x)
    #{LONG}
    @a + x
  end
  def +(o)
    #{LONG}
    @a * o
  end
  def <(o)
    #{LONG}
    @a < o
  end
  def [](o)
    #{LONG}
    o + 1
  end
  def blk(x)
    #{LONG}
    yield(x) + 1
  end
  def kw(x, k: 1)
    #{LONG}
    x + k
  end
  def bang(x)
    #{LONG}
    raise ArgumentError, "no" if x > 5
    x
  end
end
class Sub < Up
  def add(x) = super
  def kw(x, k: 2) = super(x, k: k)
  def mine(x)
    #{LONG}
    x * 3
  end
  def self_call(x, on) = on ? (y = x + 1; mine(y) + y) : x
end
class Deep
  def leaf(x)
    #{LONG}
    x & 3
  end
end
RUBY

class Drive
  attr_accessor :on, :o
  def initialize(o) = (@o = o; @on = nil)
  def add(i) = @on == :add ? @o.add(i) + i : i
  def op(i) = @on == :op ? (a = i + 1; (@o + a) + a) : i
  def lt(i) = @on == :lt ? (@o < i ? 1 : 2) : i
  def ix(i) = @on == :ix ? @o[i] : i
  def blk(i) = @on == :blk ? (z = i + 2; @o.blk(z) { |q| q + z } + z) : i
  def kw(i) = @on == :kw ? @o.kw(i, k: 5) + i : i
  def mk(i) = @on == :mk ? Up.new(i).add(1) : i
  def me(i) = @o.self_call(i, @on == :me)

  def in_loop(i)
    s = 0
    j = 0
    f = 0.5
    while j < 6
      f += 0.25
      s += @on == :in_loop ? @o.add(j) : j
      j += 1
    end
    s + f
  end

  def bad(i)
    @on == :bad ? @o.bang(i) : i
  rescue ArgumentError => e
    e.backtrace_locations[0].lineno + i
  end
end

def go(kinds)
  kinds.map do |k|
    d = Drive.new(Sub.new(3))
    60.times { |i| d.send(k, i) }
    d.on = k
    [k, 40.times.sum { |i| d.send(k, i) }]
  end
end
Thread.new { p go(%i[add op lt blk mk]) }.join
Fiber.new { p go(%i[ix kw me in_loop bad]) }.resume

# the call comes near the end of the stack
class Rec
  attr_accessor :on
  def initialize = (@o = Deep.new; @on = false)
  def pick(i) = @on ? @o.leaf(i) : i
  def down(n) = n == 0 ? pick(1) : down(n - 1) + pick(n)
end
Thread.new do
  r = Rec.new
  200.times { r.down(5) }
  r.on = true
  begin
    r.down(10_000_000)
  rescue SystemStackError => e
    p e.class
  end
  p r.down(20), 50.times.sum { r.down(20) }
end.join
