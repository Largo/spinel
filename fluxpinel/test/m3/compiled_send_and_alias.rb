# send with a Symbol, aliases of builtin methods, calls with a splat, and super to a builtin method.
class Box
  attr_reader :v
  attr_writer :w
  def initialize(v = 0, *rest, k: nil)
    @v = v
    @rest = rest
    @k = k
  end
  def add(a, b = 2) = @v + a + b
  def block(x) = yield(x, @v)
  def kw(a, k: 1) = [a, k]
  define_method(:made) { |a, b| [a, b, @v] }
  def state = [@v, @rest, @k]
  private def hidden(a) = [:hidden, a]
  protected def guarded = :guarded
  def method_missing(n, *a) = n == :ghost ? [:ghost, a] : super
  def respond_to_missing?(n, all) = n == :ghost
end
class Sender
  def send(*a) = [:own, a]
end

def by_name(o, n, *a) = o.send(n, *a)
def one(o, n, a) = o.send(n, a)
def public_one(o, n, a) = o.public_send(n, a)
def none(o, n) = o.__send__(n)
def with_block(o, n, a) = o.send(n, a) { |x, y| [y, x] }
def with_kw(o, n) = o.send(n, 1, k: 5)
r = nil
o = Box.new(10)
40.times do
  r = [one(o, :add, 1), one(o, :hidden, 1), (public_one(o, :hidden, 1) rescue [$!.class, $!.name]), public_one(o, :add, 5), none(o, :v),
       none(o, :guarded), one(o, :ghost, 3), one(o, :w=, 4), with_block(o, :block, 7), with_kw(o, :kw), by_name(o, :made, 1, 2),
       one(5, :+, 6), one([3, 4], :push, 1), none("abc", :upcase), one(Sender.new, :add, 1), one(o, "add", 1), none(o, :state),
       (none(o, :nope) rescue [$!.class, $!.name]), (none(o, :add) rescue [$!.class, $!.message])]
end
p r
def always(o) = o.send(:add, 1)
40.times { always(o) }
p always(o)
class Box
  def add(a) = [:new, a]
end
p always(o)
def o.add(a) = [:single, a]
p always(o), always(Box.new(1))
class Box
  def send(*a) = [:mine, a]
end
p always(o), none(o, :v)

class String
  alias old_size size
  alias_method :up, :upcase
  alias plus +
  alias part []
end
class Array
  alias old_push push
  alias old_first first
  alias count_of size
end
class Hash
  alias old_get []
  alias old_fetch fetch
end
def aliases(s, a, h) = [s.old_size, s.up, s.plus("!"), s.part(1), s.part(0, 2), a.count_of, a.old_first, a.old_first(1), h.old_get(:a), h.old_get(:b), h.old_fetch(:a, 1), (h.old_fetch(:zz) rescue $!.class)]
40.times { r = aliases("abc", [1, 2], { a: 5 }) }
p r
class String
  def upcase = :changed
  def up = :changed_too
  def size = -5
end
p aliases("abc", [1, 2], { a: 5 })
class String
  remove_method :upcase, :size
  alias up downcase
end
p aliases("aBc", [1, 2], { a: 5 })
grown = []
40.times { |i| grown.old_push(i) }
p grown.size, (grown.freeze.old_push(1) rescue $!.class)

# more than three arguments of one kind
h = { a: 1, b: 2, c: 3, d: 4, e: 5 }
def but(h) = [h.except(:a, :b, :c, :d), h.slice(:a, :b, :c, :d, :zz), h.values_at(:a, :c, :zz, :e), h.dig(:a), [1, 2].push(3, 4, 5, 6), [1, 2, 3, 4, 5].values_at(0, 1, 2, 3, 9)]
40.times { r = but(h) }
p r
def mixed(h) = [h.except(:a, "b", :c, 4), h.values_at(:a, nil, "x", :e, 5), [].push(1, "a", nil, :b, 2.5)]
40.times { r = mixed(h) }
p r

# splats
def args(a, b = :b, *c, d: :d) = [a, b, c, d]
def three(a, b, c) = [a, b, c]
def spread(l) = [args(*l), args(1, *l), args(*l, 9), Box.new(*l).state]
def exact(l) = three(*l)
def options(l, h) = [args(*l, **h), Box.new(*l, k: 3).state, args(*l, &nil)]
40.times { r = [spread([5]), spread([5, 6, 7]), exact([1, 2, 3]), options([1], { d: 4 }), options([1, 2], {}), (exact([1]) rescue $!.message), (exact([1, 2, 3, 4]) rescue $!.message), exact(1..3)] }
p r
def back(*a, &b) = b ? b.(*a) : a
def passed(l, &b) = [back(*l, &b), back(*l)]
40.times { r = [passed([1, 2]) { |x, y| [y, x] }, passed([])] }
p r
def order_of(l) = args(*l, (l << 5).size)
p order_of([1]), order_of([1, 2])
sums = 0
100.times { |i| sums += Box.new(*[i, 1]).state[0] }
p sums

# super where only the builtin class has the method
class Named
  attr_reader :log
  def initialize(*a)
    super()
    @log = a
  end
  def respond_to?(n, all = false) = n == :magic || super
  def self.===(o) = o == :special || super
end
class List < Array
  def initialize(n)
    super(n) { |i| i * 2 }
    @n = n
  end
  attr_reader :n
end
class Err < StandardError
  def initialize(a, b)
    super("#{a} and #{b}")
    @a = a
  end
  attr_reader :a
end
40.times do |i|
  n = Named.new(1, i)
  r = [n.log, n.respond_to?(:magic), n.respond_to?(:log), n.respond_to?(:nope), n.respond_to?(:puts), n.respond_to?(:puts, true), Named === n, Named === :special, Named === 5,
       List.new(3), List.new(2).n, Err.new(1, 2).message, Err.new(3, 4).a]
end
p r

# An alias that is made private after its call was compiled
class String; alias up2 swapcase; end
class Array; alias size2 size; end
def up2_of(x) = x.up2
def size2_of(x) = x.size2
def both(x, y) = [(up2_of(x) rescue $!.class), (size2_of(y) rescue $!.class)]
def many(n) = (r = nil; n.times { r = both("a", [1]) }; r)
p many(50)
class String; private :up2; end
class Array; private :size2; end
p many(50)
class Array; public :size2; end
p many(50)
