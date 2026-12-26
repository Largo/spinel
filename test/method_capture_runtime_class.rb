# klass.method(name) and o.method(name) where the class of the receiver is
# known only at run time, and the Method object leaves the method that made it
class Money
  attr_reader :c
  def initialize(c) = @c = c
  def self.build(d, scale: 1) = new(d.to_i * scale)
  def self.each_part(n)
    n.times { |i| yield i }
    :done
  end
  class << self
    attr_accessor :rate
    alias make build
    def [](x) = "Money[#{x}]"
  end
  def go(*a, k: 0, &b) = [c, a, k, b&.call]
end
class Dear < Money
  def self.build(d, scale: 1) = super(d + 1, scale: scale)
end
module Tool
  def self.build(d) = "tool #{d}"
  def self.name_it = "Tool!"
end
class Pair
  def initialize(c, k: 1) = (@c = c; @k = k)
  def c = @c * @k
end
class None; end

def cap(k, n) = k.method(n)
def lit(k) = k.method(:build)
def ctor(k) = k.method(:new)
def reg(klass, name)
  klass.method(name).to_proc
end
def t
  p yield
rescue NameError, ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

# the name written out or not, one class or several
t { cap(Money, :build).call("3").c }
t { cap(Dear, :build).call(3).c }
t { cap(Tool, :build).call(3) }
t { cap(None, :build) }
t { lit(None) }
t { lit(Dear).call(1, scale: 5).c }
t { lit(Tool).call(1, 2) }
t { cap(Money, :build).call(1, scale: 2).c }
t { cap(Money, :make).call(9).c }
t { cap(Money, :rate=).call(7); cap(Money, :rate).call }
t { cap(Money, :[]).call(1) }
t { [cap(Money, :build).arity, cap(Money, :build).name, cap(Tool, :name_it).arity] }
t { out = []; r = cap(Money, :each_part).call(3) { |i| out << i }; [r, out] }
t { h = {m: Money.method(:build), t: lit(Tool)}; h.map { |k, m| [k, m.call(4).class] } }
t { cap(Money, :nope) }

# as a block, and as a Proc
t { [1, 2].map(&cap(Tool, :build)) }
t { [1, 2].map(&lit(Money)).map(&:c) }
t { q = cap(Tool, "bui" + "ld").to_proc; [q.lambda?, q.call(5), q.(6), q[7]] }
t { reg(Money, :build).call("12").c }
t { reg(Tool, :build).call(3) }
t { reg(Money, :build).lambda? }
t { reg(Money, :nope) }

# new
t { ctor(Money).call(3).c }
t { ctor(Pair).call(3, k: 5).c }
t { [1, 2].map(&ctor(Money)).map(&:c) }
t { cap(Money, :new).call(8).c }
t { cap(Pair, :new).to_proc.call(3).c }
t { ctor(None).call.class }

# objects
t { cap(Money.new(5), :go).call(1, 2, k: 3) { :blk } }
t { cap(Money.new(5), :go).to_proc.call(1) }
t { cap([3, 1, 2], :first).call(2) }
t { cap("abc", :center).call(9, "*") }
t { cap(5, :+).call(6) }

# kept
def store(k) = (@ms ||= []) << k.method(:build)
store(Money); store(Tool); store(Dear)
t { @ms.map { |m| r = m.call(2); r.is_a?(Money) ? r.c : r } }
t { @ms.map(&:to_proc).map { |m| r = m.call(2); r.is_a?(Money) ? r.c : r } }
