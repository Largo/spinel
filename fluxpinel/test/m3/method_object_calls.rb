# call, .(), [] and === of a Method, and bind_call, run the method straight from the node of the call.
class Base
  def m(x) = [:base, x, self.class]
  def k(a, b: 1) = [a, b]
  def blk(a) = yield(a)
  def given = block_given?
  def boom(x) = raise("boom #{x}")
  attr_accessor :acc
  def self.make(x) = [name, x]
  define_method(:dm) { |x, k: 0| [x, k, self.class] }
  private def hid = :hid
end
module Tail
  def m(x) = [:tail, super]
end
class Sub < Base
  include Tail
  def m(x) = [:sub, super(x + 1)]
end
class Other; end
def err
  yield
rescue TypeError, ArgumentError, NoMethodError => e
  "#{e.class}: #{e.message}"
end

def c(m, *a) = m.call(*a)
def c1(m, x) = [m.call(x), m.(x), m[x], m === x]
b = Base.new
s = Sub.new
3.times do
  p c1(b.method(:m), 1), c1(s.method(:m), 2), c1(Base.method(:make), 3), c1(Sub.method(:make), 4), c1(b.method(:dm), 5)
  p b.method(:k).call(1), b.method(:k).call(1, b: 2), b.method(:k).(1, **{ b: 3 }), b.method(:dm).call(1, k: 2), c(b.method(:k), 7)
  p b.method(:blk).call(1) { |x| x + 1 }, b.method(:given).call, b.method(:given).call {}, b.method(:hid).call
  p b.method(:acc=).call(5), b.method(:acc).call, 3.method(:+).call(4), [1, 2].method(:map).call { |x| x * 2 }, "a".method(:upcase).call
  p c1(5.method(:+), 1), c1([3, 4, 5].method(:at), 1), Kernel.method(:Integer).call("12"), method(:Integer).call("0x1f", 16)
  p s.method(:m).super_method.call(1), s.method(:m).unbind.bind(s).call(1)
  p Base.instance_method(:m).bind_call(s, 1), Base.instance_method(:m).bind_call(b, 2), Tail.instance_method(:m).bind_call(s, 3)
  p Base.instance_method(:k).bind_call(s, 1, b: 5), Base.instance_method(:blk).bind_call(s, 1) { |x| -x }, Base.instance_method(:dm).bind_call(s, 1, k: 3)
  p Base.instance_method(:acc=).bind_call(s, 4), Base.instance_method(:acc).bind_call(s)
  p Kernel.instance_method(:class).bind_call(s), Array.instance_method(:size).bind_call([1, 2]), Object.instance_method(:hash).bind_call(s) == s.hash
  puts err { b.method(:m).call }, err { b.method(:m).call(1, 2) }, err { b.method(:k).call(1, z: 2) }
  puts err { Base.instance_method(:m).bind_call(Other.new, 1) }, err { Base.instance_method(:m).bind_call }, err { Base.instance_method(:m).bind_call(b) }
  puts err { Base.instance_method(:m).call(1) }[/\A\w+: undefined method/], err { Base.method(:make).unbind.bind_call(Other, 1) }
  p Base.method(:make).unbind.bind_call(Sub, 1)
end

# an alias, a method with a new owner, a copy of a singleton
class Base
  alias other m
  def one = 1
end
o = Object.new
def o.sing(x) = [:sing, x]
2.times { p b.method(:other).call(1), Base.instance_method(:other).bind_call(s, 1), o.method(:sing).call(2), o.method(:sing).unbind.bind_call(o, 3) }
puts err { o.method(:sing).unbind.bind_call(Object.new, 3) }

# a Method keeps the method that it was made with
kept = b.method(:one)
um = Base.instance_method(:one)
read = -> { [kept.call, um.bind_call(b), b.method(:one).call] }
p read.call, read.call
class Base
  def one = 2
end
p read.call
class Base
  remove_method :one
end
p kept.call, um.bind_call(b), (b.method(:one) rescue $!.class)

# the lines of an error
x = 0
trace = lambda do |&run|
  run.call
rescue => e
  p e.message, e.backtrace.map { |l| l[/:(\d+):/, 1].to_i }.first(2).map { |n| n - __LINE__ }
end
trace.call { b.method(:boom).call(1) }
trace.call { Base.instance_method(:boom).bind_call(b, 2) }
trace.call { [1].each(&b.method(:boom)) }

# the program gives Method a call of its own, after the node is warm
use = ->(m) { [m.call(1), m.(1), m[1], (m === 1)] }
ub = ->(m) { m.bind_call(b, 1) }
p use.(b.method(:m)), ub.(Base.instance_method(:m))
class Method
  alias kept_call call
  def call(*a) = [:mine, a]
end
class UnboundMethod
  alias kept_bind_call bind_call
  def bind_call(*a) = [:bound, a.size]
end
p use.(b.method(:m))[0], use.(b.method(:m))[2..], ub.(Base.instance_method(:m))
class Method
  alias call kept_call
end
class UnboundMethod
  alias bind_call kept_bind_call
end
p use.(b.method(:m)), ub.(Base.instance_method(:m))
mm = b.method(:m)
def mm.call(x) = [:single, x]
p use.(mm)[0], use.(b.method(:m))[0]
class Method
  undef_method :[]
end
p((b.method(:m)[1] rescue $!.class))
