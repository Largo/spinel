# TracePoint, refinements, method objects and changes of the class tree while
# compiled code runs.
def hot = 45.times { yield }

class Box
  attr_accessor :v
  def initialize(v) = @v = v
  def twice = @v * 2
  def add(o) = Box.new(@v + o.v)
  def each = yield(@v)
  def tiny = nil
end
def use(a, b)
  c = a.add(b)
  a.tiny
  c.each { |x| x + 1 }
  c.twice
end
a = Box.new(1)
b = Box.new(2)
hot { use(a, b) }
seen = []
tp = TracePoint.new(:call, :return) { |t| seen << [t.event, t.method_id, t.event == :return ? t.return_value.class : nil] }
p tp.enable { use(a, b) }
p seen
seen.clear
use(a, b)
p seen
log = []
tp = TracePoint.new(:call) { |t| log << t.method_id }
self.class.send(:define_method, :starts) { |n| tp.enable if n == 1 }
self.class.send(:define_method, :stops) { tp.disable }
def around(n, a)
  starts(n)
  a.twice
  a.tiny
  r = a.v + 1
  stops
  a.twice
  r
end
hot { around(0, a) }
p around(1, a), log - [:disable]
c_calls = []
tp = TracePoint.new(:c_call) { |t| c_calls << t.method_id }
def core(s) = [s.size, s.upcase, s.reverse]
hot { core("ab") }
tp.enable { core("ab") }
p c_calls.include?(:upcase), c_calls.include?(:reverse)

# a refinement counts in its file or module only
module Louder
  refine String do
    def shout = upcase + "!"
    def size = :refined
  end
  refine Integer do
    def +(o) = "#{self} and #{o}"
  end
end
class String; def shout = "plain"; end
def outside(s, n) = [s.shout, s.size, n + 1]
hot { outside("a", 1) }
module Inside
  using Louder
  def self.inside(s, n) = [s.shout, s.size, n + 1]
end
hot { Inside.inside("a", 1) }
p outside("a", 1), Inside.inside("a", 1), outside("b", 2.5), Inside.inside("b", 2.5)

# include, prepend and extend after the call was compiled
module Loud; def twice = "loud #{super}"; end
module Quiet; def tiny = "quiet"; def twice = "never"; end
def t(x) = [x.twice, x.tiny]
hot { t(a) }
p t(a)
Box.include(Quiet)
p t(a)
class Box; remove_method :tiny; end
p t(a)
a.extend(Loud)
p t(a), t(b)
Box.prepend(Loud)
p t(a), t(b)
hot { t(b) }
class Sub < Box; def twice = super.to_s + "sub"; end
s = Sub.new(4)
hot { t(s) }
p t(s), t(b)
class Box; def twice = :new; end
p t(s), t(b)
class Sub; alias twice tiny; end
p t(s)

# Method and UnboundMethod objects, public_send, respond_to?, to_proc
m = b.method(:v)
um = Box.instance_method(:v)
def objects(m, um, x) = [m.call, um.bind(x).call, um.bind_call(x), x.public_send(:v), x.respond_to?(:v), [x].map(&:v)]
hot { objects(m, um, b) }
p objects(m, um, b)
class Box; def v = "later"; end
p objects(m, um, b)
class Box; private :v; end
p((objects(m, um, b) rescue $!.class), b.respond_to?(:v))

# class variables, globals and class methods
class Count
  @@n = 0
  LIMIT = 3
  def self.up = @@n += 1
  def self.n = @@n
  def self.limit = LIMIT
  class << self
    attr_accessor :kept
    def both = [n, limit, kept]
  end
end
class Count2 < Count; def self.limit = super + 1; end
def counts(k) = (k.up; k.both)
hot { counts(Count); counts(Count2) }
Count.kept = 1.5
p counts(Count), counts(Count2)
def Count2.up = 0
Count.class_variable_set(:@@n, "n")
p counts(Count2)
$g = 1
def g = $g
hot { g }
$g = "s"
p g
alias $gg $g
p $gg

# freeze, dup and clone
def change(x) = x.v = 5
class Box; public :v; def v = @v; attr_writer :v; end
hot { change(b) }
p change(b), b.v
z = Box.new(1).freeze
p((change(z) rescue $!.class), z.v, change(z.dup), (change(z.clone) rescue $!.class))
