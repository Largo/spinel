# eval, binding, define_method and the like see the frame of a compiled
# method, and change it.
def hot = 45.times { yield }

def read(a, b)
  c = a + b
  eval("a + b + c")
end
hot { read(1, 2) }
p read(1, 2), read("x", "y")

def write(a)
  b = a * 2
  eval("a = 'changed'; b = 1.5") if a == 3
  [a, b, a.class, b.class]
end
hot { write(1) }
p write(1), write(3), write(2)

def through_binding(a)
  bi = binding
  bi.local_variable_set(:a, "set") if a == 3
  a = a + a
  bi.local_variable_get(:a)
end
hot { through_binding(1) }
p through_binding(3), through_binding(4)

def in_loop(n)
  t = 0
  i = 0
  while i < n
    t = t + i
    eval("t = t.to_s; n = 5") if i == 3 && n == 100
    i += 1
    t = t.to_i
  end
  [t, n]
end
hot { in_loop(10) }
p in_loop(10), in_loop(100)

def new_local
  eval("zz = 3; binding").local_variables.include?(:zz)
end
hot { new_local }
p new_local

def the_block(&b) = b
def by_block(a)
  b = the_block { a += 1 }
  b.call
  c = a * 2
  b.call
  [a, c]
end
hot { by_block(1) }
p by_block(1), by_block(1.5), by_block(2**62)

def by_block_binding(a, b)
  s = the_block { }
  s.binding.local_variable_set(:a, :other) if b
  a
end
hot { by_block_binding(1, false) }
p by_block_binding(1, false), by_block_binding(1, true)

class Calc; def initialize(x) = @x = x; def one = 1; end
def ask(o) = o.one
c = Calc.new(5)
hot { ask(c) }
p ask(c)
Calc.class_eval("def one = @x")
p ask(c)
Calc.define_method(:one) { @x * 2 }
p ask(c)
hot { ask(c) }
p ask(c)
c.instance_eval { def one = :singleton }
p ask(c), ask(Calc.new(1))
Calc.send(:remove_method, :one)
p ask(c), (ask(Calc.new(1)) rescue $!.class)
class Calc; def method_missing(n, *a) = "missing #{n}"; def respond_to_missing?(*) = true; end
p ask(Calc.new(1))
hot { ask(Calc.new(1)) }
p ask(Calc.new(1))
module Pre; def one = "pre #{super}"; end
Calc.prepend(Pre)
p ask(Calc.new(1))
hot { ask(Calc.new(1)) }
class Calc; def one = 1.5; end
p ask(Calc.new(1))
Calc.class_eval { private def one = 9 }
p ask(Calc.new(1))
class Calc; remove_method :method_missing, :respond_to_missing?; end
module Pre; remove_method :one; end
p((ask(Calc.new(1)) rescue $!.message[/private method/]))

# a method that takes itself away, or gives itself a new body, while it runs
def once(n)
  if n == 7
    self.class.send(:define_method, :once) { |x| "new #{x}" }
    return once(n)
  end
  n + 1
end
self.class.send(:public, :once)
hot { once(1) }
p once(1), once(7), once(1)

def recursive(n)
  return 0 if n == 0
  eval("def recursive(n) = 1000") if n == 5
  recursive(n - 1) + n
end
hot { recursive(3) }
p recursive(8), recursive(8)

# constants
K = 1
module Scope; K = 2; def self.k = K; def self.path = Scope::K; end
def k = K
hot { k; Scope.k; Scope.path }
p k, Scope.k, Scope.path
Object.send(:remove_const, :K)
K = "new"
Scope.send(:remove_const, :K)
p k, Scope.k, Scope.path rescue p $!.class
Scope::K = 3.5
p Scope.k, Scope.path

# instance variables that come and go
class Vars
  def initialize(n) = n.times { |i| instance_variable_set("@v#{i}", i) }
  def a = @v0
  def b = @v1
  def set(x) = @v1 = x
  def drop = remove_instance_variable(:@v1)
end
v = Vars.new(2)
hot { v.a; v.b; v.set(1) }
p v.a, v.b, v.set(5), v.b, v.drop, v.b, v.instance_variables, v.set("x"), v.b, v.instance_variables
w = Vars.new(0)
p w.a, w.b, w.set(3), w.b, w.instance_variables
v.freeze
p((v.set(1) rescue $!.class), v.b)
