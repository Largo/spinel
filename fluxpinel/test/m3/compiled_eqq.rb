# Compiled code: k === x and case/when with classes, also after a program gives a class or Module an === of its own.

def show(*a) = puts(a.map { |x| x.inspect }.join(" "))
class Foo; end
class Bar < Foo; end
class Ss < String; end
module Mo; end
class Baz; include Mo; end
o = Object.new; def o.x = 1
os = "x".dup; def os.y = 1
V = [1, 2**70, 1.5, nil, true, false, :a, "s", Ss.new("t"), [1], { a: 1 }, 1..2, Foo.new, Bar.new, Baz.new, o, os, String, Mo, Time.at(0), /a/, proc { }, BasicObject.new, Class.new(Array).new, StandardError.new("x")]
K = [Integer, Float, String, Symbol, NilClass, Object, Foo, Bar, Mo, Ss, Array, Hash, Class, Module, Comparable, Kernel, Range, Exception, Proc]
def eqq(k, x) = k === x
def str?(x) = String === x
def foo?(x) = Foo === x
def mo?(x) = Mo === x
def wh(x)
  case x
  when String then 1
  when Integer then 2
  when Foo then 3
  when Mo then 4
  else 5
  end
end
def all = V.map { |x| [str?(x), foo?(x), mo?(x), wh(x)] } + K.map { |k| V.map { |x| eqq(k, x) ? 1 : 0 }.join }
100.times { |i| show(*all) if i % 99 == 0; all }
def String.===(o) = :mine
100.times { |i| show str?(1), wh(2) if i % 99 == 0; str?(1) }
class << String; remove_method :===; end
100.times { |i| show str?(1), str?("a"), wh(2) if i % 99 == 0; str?(1) }
class Baz2; end
p foo?(Baz2.new); 50.times { mo?(Baz2.new) }
class Baz2; include Mo; end
p mo?(Baz2.new), wh(Baz2.new)
class Module; alias oe ===; def ===(x) = x == 77 ? :seven : oe(x); end
100.times { |i| show str?(77), foo?(77), str?(1), wh(77) if i % 99 == 0; foo?(77) }
class Module; def ===(x) = oe(x); end
show str?(77), foo?(Foo.new), str?("1")
begin; String.===; rescue ArgumentError => e; puts e.message; end
