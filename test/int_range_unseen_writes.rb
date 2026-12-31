# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# spinel: not-cruby -- the default Integer overflow policy raises RangeError.
# An Integer `+`, `-` or `*` whose operands have a proved range has no
# overflow check (src/analyze_range.c). Each variable, parameter, instance
# variable, constant and method here is written with small values where it is
# easy to see, and once with a huge one by a way that is easy to miss, so its
# operator has to keep the check: it raises RangeError, not a wrapped number.
# The names are one set for each case, as a range belongs to a name. (No class
# here has a `+` or `*` of its own: then no `+` or `*` of the program is
# proved, and nothing would be tested. See int_range_own_operator.rb.)

HUGE = 0x7fff_ffff_ffff_fff0

def check(what)
  puts "#{what}: #{yield}"
rescue RangeError => e
  puts "#{what}: #{e.class}, #{e.message}"
end

# the value of a break
def walk_twice
  yield 1
  yield 2
  3
end
def break_value(n)
  b = walk_twice { |i| break n if i == 2 }
  b + 100
end
check("break with a value") { break_value(HUGE) }

# aliases, define_method, alias_method
class Named
  def tiny = 1
  def big_one = HUGE
  alias small_one tiny
  alias_method :small_two, :big_one
  define_method(:small_three) { HUGE }
end
class Named2
  def small_one = 2
  def small_two = 2
  def small_three = 2
end
class Renamed
  def real_one(x) = x + 100
  alias other_one real_one
end
check("alias_method") { Named.new.small_two + 100 }
check("define_method") { Named.new.small_three + 100 }
check("an alias's parameter") { Renamed.new.real_one(1); Renamed.new.other_one(HUGE) }

# attributes
class Attr
  attr_accessor :p1, :p2, :p3, :p4, :p5, :p6
  def initialize = @p1 = @p2 = @p3 = @p4 = @p5 = @p6 = 1
  def s1 = @p1 + 100
  def s2 = @p2 + 100
  def s3 = @p3 + 100
  def s4 = @p4 + 100
  def s5 = @p5 + 100
  def s6 = @p6 + 100
end
check("attribute written") { a = Attr.new; a.p1 = HUGE; a.s1 }
check("attribute +=") { a = Attr.new; a.p2 += HUGE - 1; a.s2 }
check("attribute &&=") { a = Attr.new; a.p3 &&= HUGE; a.s3 }
check("attribute of a list") { a = Attr.new; a.p4, _ = HUGE, 1; a.s4 }
check("attribute sent") { a = Attr.new; a.send(:p5=, HUGE); a.s5 }
check("attribute by each") { a = Attr.new; [2, HUGE].each { |v| a.p6 = v }; a.s6 }

# parameters
class Par
  def opt(a, o = 1) = a + o
  def kw(k: 1) = k + 100
  def kwopt(a, b = 2, k: 1) = a + b + k
  def rest1(a, *r) = a + 100
  def splat(a, b) = a + b
  def obj(a) = a + 100
  def sym(a) = a + 100
  def pub(a) = a + 100
  def blk(&b) = b.call(HUGE)
  def red(a, b) = a + b
end
class Integer
  def reopened(a) = a * 2
end
check("optional parameter") { Par.new.opt(1); Par.new.opt(100, HUGE) }
check("keyword") { Par.new.kw(k: 2); Par.new.kw(k: HUGE) }
check("keyword after optional") { Par.new.kwopt(1); Par.new.kwopt(100, 2, k: HUGE) }
check("ahead of a rest") { Par.new.rest1(1, 2); Par.new.rest1(HUGE, 2) }
check("splat") { l = [100, HUGE]; Par.new.splat(1, 2); Par.new.splat(*l) }
check("Method object") { Par.new.obj(1); Par.new.method(:obj).call(HUGE) }
check("sent") { Par.new.sym(1); Par.new.send(:sym, HUGE) }
check("sent by a String") { Par.new.pub(1); Par.new.public_send("pub", HUGE) }
check("block parameter") { Par.new.blk { |v| v + 100 } }
check("a builtin's block") { [1].fetch(HUGE) { |j| j + 100 } }
check("a reopened Integer's") { 1.reopened(2); 100.reopened(HUGE) }

# initialize and super
class Base1
  def initialize(b) = @b1 = b
  def sum1 = @b1 + 100
  def up(u) = u + 100
  def up2(u) = u + 100
  def up3(u) = u + 100
end
class Sub1 < Base1
  def initialize(b)
    super(HUGE)
    @s = b
  end
  def up(u) = super(HUGE)
  def up2(u) = super
  def up3(u)
    u = HUGE if u == 2
    super
  end
end
check("super(...) of initialize") { Base1.new(1); Sub1.new(2).sum1 }
check("super(...)") { Base1.new(1).up(1); Sub1.new(1).up(2) }
check("super") { Base1.new(1).up2(1); Sub1.new(1).up2(HUGE) }
check("super after a write") { Base1.new(1).up3(1); Sub1.new(1).up3(2) }
class Above; end
module Adder
  def added(q) = q + 100
end
class Below < Above
  include Adder
  def added(q) = super(HUGE)
end
check("super into a module") { Below.new.added(1) }
class Made
  def initialize(m) = @m1 = m
  def sum2 = @m1 + 100
end
check("a class in a variable") { Made.new(1); [Made].each { |k| $made = k.new(HUGE).sum2 }; $made }
class Fail1 < StandardError
  def initialize(f)
    super("f")
    @f1 = f
  end
  def sum3 = @f1 + 100
end
check("raise with a value") do
  Fail1.new(1)
  begin
    raise Fail1, HUGE
  rescue Fail1 => e
    e.sum3
  end
end

# what a statement or an expression answers
def early(n)
  return HUGE if n > 1
  1
end
def from_block(l)
  l.each { |v| return v if v > 5 }
  1
end
def rescued
  Integer("x")
  1
rescue ArgumentError
  HUGE
end
def modifier(n)
  v = (Integer("x") rescue n)
  v + 100
end
def assigned(n)
  v = if n == 0 then 1 else (w = n) end
  v + 100
end
def anded(n)
  v = n && HUGE
  v = 1 if n == 5
  v + 100
end
check("return") { early(1); early(2) + 100 }
check("return in a block") { from_block([1, HUGE]) + 100 }
check("rescue") { rescued + 100 }
check("rescue modifier") { modifier(HUGE) }
class Low
  def limit=(v)
    @limit = v & 15
  end
  def set(v) = self.limit = v
end
check("an attribute assignment's value") { x = (Low.new.limit = HUGE); x + 100 }
check("an attribute assignment as a method's value") { Low.new.set(HUGE) + 100 }
check("a write's value") { assigned(HUGE) }
check("&&") { anded(1) }

# targets
def lists(n)
  a = b = 1
  a, b = b, n
  b + 100
end
def swapped(n)
  a = 1
  b = n
  3.times { a, b = b, a }
  a + 100
end
def for_target(l)
  t = 1
  for t in l do end
  t + 100
end
class Targets
  def initialize = @t1 = @t2 = @t3 = 1
  def each_one(l)
    for @t1 in l do end
    @t1 + 100
  end
  def splatted(l)
    @t2, *@l = l
    @t2 + 100
  end
  def nested(l)
    (@t3, _), _ = l
    @t3 + 100
  end
end
def pattern(l)
  case l
  in [Integer => p, 1] then p + 100
  end
end
def lambda_default(n)
  f = ->(x, d = 1) { x + d }
  f.call(1)
  f.call(100, n)
end
def closure(n)
  c = 1
  g = -> { c = n }
  g.call
  c + 100
end
def thrown(n)
  t = catch(:done) { throw :done, n; 1 }
  t + 100
end
check("a list") { lists(HUGE) }
check("a swap") { swapped(HUGE) }
check("for") { for_target([1, HUGE]) }
check("for of an instance variable") { Targets.new.each_one([1, HUGE]) }
check("a list with a splat") { Targets.new.splatted([HUGE, 1]) }
check("a nested list") { Targets.new.nested([[HUGE, 1], 1]) }
check("pattern") { pattern([HUGE, 1]) }
check("a lambda's default") { lambda_default(HUGE) }
check("a closure's write") { closure(HUGE) }
check("throw") { thrown(HUGE) }

# a local a define_method holds
class Holds
  n = 1
  define_method(:put) { |v| n = v }
  define_method(:sum) { n + 100 }
end
check("a define_method's write") { h = Holds.new; h.put(HUGE); h.sum }

# constants
class ConstA
  LIMIT = 1
  def self.sum = LIMIT + 100
end
class ConstB
  LIMIT = 2
end
ConstC = Class.new
ConstC::LIMIT3 = HUGE
class ConstD
  LIMIT3 = 1
end
class ConstC
  def self.sum = LIMIT3 + 100
end
check("a constant") { ConstA.sum }
check("a constant by its path") { ConstC.sum }

# a Struct's member and an attribute of one name
Pair = Struct.new(:width, :height) do
  def area = width * 2
end
class Box1
  attr_reader :width
  def initialize = @width = 1
  def area = width * 2
end
check("a Struct's member") { Box1.new.area; Pair.new(HUGE, 1).area }
