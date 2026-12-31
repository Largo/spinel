# Calls with a splat, a **, a block argument or `...` in compiled code: what
# the arguments are when a later one changes an earlier one, which Hash is
# keywords, and how such a call ends.

def got(*a, **k, &b) = [a, k, b ? b.call(1) : nil]
def opt(a, b = 2, *c, d, e: 5, **k) = [a, b, c, d, e, k]
def rest(a, k) = got(*a, 1, **k)
def block(a, &b) = got(0, *a, &b)
def forward(...) = got(...)
def forward_more(a, ...) = got(a, 0, ...)
def grows(a) = got(*a, a << 4)
def shrinks(a, k) = got(*a, **k, z: k.delete(:q))
def twice(a) = got(*a, *a, **{ m: a.size })
def safe(o, a) = o&.push(*a)
def nameless(*, **, &) = got(*, **, &)
def nameless_first(*) = got(9, *)
def store(o, i, v) = (o[*i] = v)
def fetch(o, i) = o[*i]
def spread(x) = got(*x)
def keys(k) = got(**k)
def to_proc_of(a, m) = a.map(&m)
def leaves(i) = got(*[i], (return i if i > 1; 5))
def setter(o, i) = (o.at = *i)
def send_of(o, m, a) = o.send(m, *a)
def lambda_of(l, a) = l.(*a)
def new_of(c, a, k) = c.new(*a, **k)

class Many
  attr_accessor :at
  attr_reader :a, :k
  def initialize(*a, **k) = (@a, @k = a, k)
  def [](*i) = [:get, i]
  def []=(*i, v)
    @set = [i, v]
  end
  attr_reader :set
  def to_a = (@asked = (@asked || 0) + 1; @a)
  attr_reader :asked
  def up(*a, **k) = self.class.superclass.instance_method(:then).name
end
class More < Many
  def initialize(*a, x: 1, **k) = super(*a, x, **k)
  def [](*i) = super(*i, :more)
end
class Plain < Many
  def initialize(*) = super
  def [](...) = super(...)
end

70.times do |i|
  r = []
  a = [i, 2]
  k = { q: i, r: 2 }
  r << rest(a, { a: 1 }) << rest(a, {}) << block(a) { i } << block([]) << forward(1, *a, k: 3) { 4 } << forward(k) << forward(**k)
  r << forward_more(1, 2, x: 3) << grows(a) << a << shrinks([1], k) << k << twice([i]) << safe(nil, [1]) << safe([1], [2, 3])
  r << nameless(1, 2, a: 3) << nameless(k) << nameless_first(1, { a: 1 }) << leaves(1) << leaves(2)
  m = Many.new(i, x: 1)
  r << store(m, [1, i], 7) << m.set << fetch(m, [1, i]) << spread(m) << m.asked << spread(nil) << spread(1..3) << spread({ a: 1 }) << spread("s")
  r << setter(m, [1, 2]) << m.at << setter(m, 5) << m.at << send_of(m, :[], [1, 2]) << lambda_of(->(*x) { x }, [i])
  r << new_of(More, [i], { z: 1 }).then { |x| [x.a, x.k, x[1]] } << new_of(Plain, [i], { z: 1 }).then { |x| [x.a, x.k, x[1, 2]] }
  r << to_proc_of([1, 2], :to_s) << to_proc_of([1, 2], nil.to_proc) rescue r << $!.class
  r << to_proc_of([1, 2], ->(x) { x + i }) << to_proc_of(%w[a b], :upcase.to_proc) << to_proc_of([3], method(:spread))
  r << opt(*[1, 2]) << opt(*[1, 2, 3, 4], **{ e: 6, f: 7 }) << keys({ "s" => 1, a: 2 })
  p r if i % 23 == 0 || i == 69
end

# a flagged Hash is keywords again
class Old
  ruby2_keywords def initialize(*a) = @a = a
  ruby2_keywords def old(*a) = got(*a)
  ruby2_keywords def kept(*a) = @a = a
  def later = got(*@a)
  def flag = Hash.ruby2_keywords_hash?(@a.last)
end
o = Old.new
70.times do |i|
  r = [o.old(1, a: i), o.old(1, { a: i }), o.old, o.old({}), (o.kept(1, b: i); o.later), o.flag, (o.kept({ b: i }); o.later), o.flag]
  p r if i == 0 || i == 69
end

# what is no Array, no Hash and no Proc
class Bad
  def to_a = 5
  def to_hash = 5
  def to_proc = 5
end
def tries
  [(spread(Bad.new) rescue $!.message), (keys(Bad.new) rescue $!.message), (to_proc_of([1], Bad.new) rescue $!.message),
   (keys(5) rescue $!.message), (to_proc_of([1], 5) rescue $!.message), (opt(*[]) rescue $!.message), (opt(*[1, 2], **{ 3 => 4 }) rescue $!.message)]
end
r = nil
70.times { r = tries }
puts r

# the callee changes, and the call goes on
70.times { rest([1], { a: 2 }) }
alias old_got got
def got(*a, **k, &b) = [:new, a.size, k.size]
p rest([1], { a: 2 }), forward(1, 2, z: 1), nameless(1)
define_method(:got) { |*a, **k| [:block, a, k] } rescue self.class.send(:define_method, :got) { |*a, **k| [:block, a, k] }
p rest([1], { a: 2 }), forward(1, 2, z: 1), nameless(1)
self.class.send(:remove_method, :got)
def method_missing(n, *a, **k, &b) = [:missing, n, a, k]
p rest([1], { a: 2 }), forward(1, 2, z: 1), nameless(1)

# to_a and to_hash of a splat run ahead of the arguments after it
class Src
  def initialize = @n = 0
  def to_a = (@n += 1; [:a])
  def to_hash = (@n += 1; { h: 1 })
  def got(*a, **k, &b) = [a, k, b&.call]
  def one = got(*self, @n)
  def two = got(**self, n: @n)
  def three = got(*self, **self, k: [@n])
  def four = (@y = proc { 1 }; got(*self, &@n > 1 ? @y : nil))
  def five(l) = got(*l, *self, l.size)
end
def last_arg(*a) = a
def lazy(l) = last_arg(*l, Lazy)
def undefd(o) = last_arg(*o, Undefined1)
class Object; def self.const_missing(n) = n == :Lazy ? ($l << 2; :const) : super; end
class Grows
  def initialize(l) = @l = l
  def to_a = (@l << 9; [1])
end
def grows(l) = last_arg(*l, *Grows.new(l), l.size)
def local(o)
  x = 1
  o.set { x += 1 }
  last_arg(*o, x)
end
class Sets
  def set(&b) = @b = b
  def to_a = [@b.call]
end
class Raises; def to_a = raise("to_a"); end
class Key
  def hash = raise("hash")
end
def keyed(k, h) = got(k => ($l << 1), **h)
r = nil
[1, 60].each do |n|
  n.times do
    $l = [1]
    r = [Src.new.one, Src.new.two, Src.new.three, Src.new.four, Src.new.five([1, 2]), lazy($l), grows([1, 2]), local(Sets.new),
         (undefd(Raises.new) rescue $!.message), (undefd([]) rescue $!.class), ($l = []; (keyed(Key.new, {}) rescue $!.message)), $l]
  end
  r.each { |x| p x }
end

# the line of such a call
def three_lines(o)
  last_arg(
    1,
    *o,
    itself)
end
def two_lines(o)
  last_arg 1,
    *o,
    @x
end
def line = [(three_lines(Raises.new) rescue $!.backtrace_locations[1].lineno), (two_lines(Raises.new) rescue $!.backtrace_locations[1].lineno)]
p line
60.times { r = line }
p r
