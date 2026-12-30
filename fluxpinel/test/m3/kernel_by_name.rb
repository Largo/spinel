# The functions of Kernel that read the frame of their call, or that take a block for their own, called by send, as a
# Method, under an alias and by super: eval, binding, local_variables, block_given?, caller, lambda, catch, ...

class Foo; def inspect = "Foo!"; end
def t
  yield
rescue Exception
  p $!.class
end
y = 3
t { p Foo.new.send(:eval, "[self, y]") }
t { p Kernel.eval("self") }
t { p Kernel.send(:eval, "[self, y]") }
t { p Kernel.method(:eval).call("[self,y]") }
t { p Foo.new.send(:binding).receiver }
t { p Kernel.binding.receiver }
t { p Foo.new.send(:local_variables) }
def m1 = send(:__method__)
t { p m1 }
t { p m2 }
def m3 = send(:block_given?)
t { p m3 {}, m3 }
def m4 = method(:block_given?).call
t { p m4 {}, m4 }
def m5 = Kernel.send(:block_given?)
t { p m5 {}, m5 }
t { p send(:lambda) { 3 }.lambda? }
t { p send(:lambda) }
t { p send(:proc) }
t { p method(:lambda).call { 3 }.lambda? }
t { p method(:proc).call { 3 }.lambda? }
t { p method(:catch).call(:x) { throw :x, 4 } }
t { p send(:catch, :x) { throw :x, 4 } }
t { p send(:caller, 0).class }
t { p send(:caller, 0)[0] =~ /kernel_by_name.rb:\d+:in/ }
t { p method(:caller).call(0)[0] =~ /kernel_by_name.rb:\d+:in/ }
t { p send(:caller_locations, 0)[0].lineno }
t { p send(:__dir__) == __dir__ }
t { p send(:__callee__) }
t { p ["1+1", "2+3"].map(&method(:eval)) }
t { i = 0; send(:loop) { i += 1; break if i > 3 }; p i }
class Bar
  define_method(:zz) { q = 6; send(:eval, "[self.class, q]") }
  alias_method :my_eval, :eval
  def q(s) = my_eval(s)
  def r(s) = (z = 9; my_eval(s))
  def w(s) = (z = 9; self.my_eval(s))
  alias bindd binding
  public :bindd
  def vv = (z = 1; b = bindd; b.local_variable_set(:z, 5); z)
end
t { p Bar.new.zz }
t { p Bar.new.q("s") }
t { p Bar.new.r("z") }
t { p Bar.new.w("z = 11; z") }
t { p Bar.new.vv }
t { k = 4; p Bar.new.bindd.local_variables.include?(:k), Bar.new.bindd.receiver.class }
class Baz
  def eval(x) = "mine #{x}"
  def a = send(:eval, "1+1")
  def b = method(:eval).call("1+1")
  def binding = 7
  def c = send(:binding)
end
t { p Baz.new.a, Baz.new.b, Baz.new.c }
t { p Kernel.instance_method(:eval).bind(Foo.new).call("[self, y]") }
t { p Object.instance_method(:local_variables).bind_call(3).include?(:y) }
def lp
  x = 0
  50.times { |i| x = i; send(:eval, "x += 1") ; $g = x }
  x
end
t { p lp, $g }
alias evv eval
def lq
  x = 0
  r = []
  50.times { |i| x = i; evv("x += 1") ; r << x }
  [x, r.sum]
end
t { p lq }
def lr(i)
  x = i
  evv("x = x.to_s")
  x
end
t { p (0..60).map { |i| lr(i) }.last(3) }
t { p 5.send(:eval, "self + 1") }
t { p "s".send(:binding).receiver }
t { send(:eval, "raise 'q'", nil, "ff.rb", 7) }
t { p send(:eval) }
t { p send(:binding, 1) }
t { p send(:local_variables, 1) }
t { p send(:block_given?, 1) }
class Sup
  def eval(*a) = super
  def ev2(s) = (hh = 4; send(:eval, s))
  def loop(&b) = super
  def catch(*a, &b) = super
  def local_variables = super
  def lv = (q = 1; local_variables)
  def binding = super
end
t { p Sup.new.ev2("hh") }
t { p Sup.new.ev2("a") }
t { p Sup.new.lv }
t { i = 0; Sup.new.loop { i += 1; break if i == 4 }; p i }
t { p Sup.new.catch(:z) { throw :z, 1 } }
t { p Sup.new.binding.local_variables }
def big(i)
  x = i
  y = [i]
  send(:eval, "x = x.to_s; y = 3.5")
  [x, y]
end
t { p (0..60).map { |i| big(i) }.last(2) }
def big2(i)
  x = i
  y = 1
  while y < 5
    y += 1
    method(:eval).call("x = x + 0.5") if y == 3
    x = x + 1
  end
  x
end
t { p (0..60).map { |i| big2(i) }.last(2) }
def big3(i)
  s = 0
  [1, 2, 3].each { |e| s += e; send(:binding).local_variable_set(:s, s * 2) }
  s + i
end
t { p (0..60).map { |i| big3(i) }.last(2) }
fi = Fiber.new { z = 5; [send(:eval, "z"), z] }
t { p fi.resume }
t { p Thread.new { z = 6; send(:eval, "z") }.value }

# more names, by alias in modules, refinements, public
module Tools
  alias_method :run_text, :eval
  module_function :run_text rescue p $!.class
end
class U
  include Kernel
  alias __b binding
  alias __l lambda
  alias __p proc
  alias __c caller
  alias __at at_exit
  def a = __b.local_variables
  def l(&k) = __l(&k)
  def l2 = __l { |x| x }
  def pp1 = __p { |x| x }
  def c = __c.size.class
end
p U.new.a
begin; U.new.l { }; rescue ArgumentError; p $!.message; end
p U.new.l2.lambda?, U.new.pp1.lambda?, U.new.c
p U.new.l2.arity
def outer(n)
  r = [n].map { |v| w = v; send(:eval, "[v, w, n]") }
  r << eval("n")
  r
end
p outer(3)
def nest(n)
  send(:eval, "send(:eval, 'n + 1')")
end
p nest(4)
def defaults(a, b = send(:eval, "a * 2")) = [a, b]
p defaults(4)
def kw(a:, b: send(:eval, "a + 2")) = [a, b]
p kw(a: 4)
p [1, 2].each_with_object([]).each { |i, acc| acc << send(:eval, "i") }
z = 10
p %w[z z+1].map(&method(:eval))
p send(:eval, "__method__").inspect
def mm = send(:eval, "__method__")
p mm
def ln = send(:eval, "[__FILE__ =~ /eval at/, __LINE__]")
p ln
def ln2 = send(:eval, "[__FILE__, __LINE__]", nil, "qq", 9)
p ln2
def dm(n) = (send(:eval, "def zork = 5"); zork + n)
p dm(1)
def ret(n) = (x = send(:eval, "n * 3"); x + 1)
p ret(5)
begin
  send(:eval, "1 +")
rescue SyntaxError
  p :syntax
end
def cc(n) = send(:catch, :t) { |t| n.times { |i| throw t, i if i == 3 }; :none }
p cc(2), cc(9)
def lp(n) = (i = 0; send(:loop) { i += 1; return i if i > n })
p lp(4)
def lb = (b = send(:binding); b.local_variable_set(:nn, 3); b.local_variable_get(:nn))
p lb
def many(i)
  x = i; y = x + 1
  b = send(:binding)
  y = y + 1
  [b.local_variable_get(:y), b.eval("x + y")]
end
p (1..50).map { |i| many(i) }.last
def setter(i)
  x = i
  send(:binding).local_variable_set(:x, "s")
  x * 2
end
p (1..50).map { |i| setter(i) }.last
class V
  def method_missing(n, *a) = [n, a]
  def respond_to_missing?(*) = true
end
p V.new.send(:evalx, 1), V.new.send(:eval, "1 + 2")
class W; undef_method :binding rescue p $!.class; def t = send(:binding); end
begin; W.new.t; rescue NameError; p $!.class; end
W2 = Class.new { private def eval(s) = "own #{s}" }
p W2.new.send(:eval, "x")
begin; W2.new.public_send(:eval, "x"); rescue NoMethodError; p :private; end
