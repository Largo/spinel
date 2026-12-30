# The variables of a new object, in the order of the slots of the class and in another one, and super after a change
# of the ancestors.
class A
  def initialize(n)
    @a = 1 if n != 1
    @b = 2 if n != 2
    @c = 3 if n != 3
    @d = 4
    freeze if n == 4
    @a = 5
  end
  def set = @e = 6
  def gone = remove_instance_variable(:@b)
  def back = @b = 7
  def last = remove_instance_variable(:@d)
  def again = @d = 8
end
def vars(o) = o.instance_variables.map { |v| [v, o.instance_variable_get(v)] }
3.times do
  p (0..3).map { |n| vars(A.new(n)) }
  begin
    A.new(4)
  rescue FrozenError => e
    p e.receiver.instance_variables
  end
  a = A.new(0)
  a.gone
  a.set
  a.back
  p vars(a)
  a = A.new(0)
  a.last
  p vars(a)
  a.set
  a.again
  p vars(a), vars(a.dup)
  b = A.allocate
  b.set
  p vars(b), vars(b.clone)
end
class B < A
  def initialize = (@z = 0; super(0); @y = 1)
end
2.times { p vars(B.new) }
o = Object.new
p 2.times.map { o.instance_variable_set(:@q, _1); o.instance_variable_get(:@q) }

class Top; def m(*) = [:top]; def k = :top_k; def self.s = [:top]; end
class Mid < Top; def m(*) = [:mid, *super]; def self.s = [:mid, *super]; end
class Low < Mid; def m(*) = [:low, *super]; alias other m; def self.s = [:low, *super]; end
module In; def m(*) = [:in, *super]; def s = [:in_s]; end
module Pre; def m(*) = [:pre, *super]; end
def all = [Low.new.m, Mid.new.m, Low.new.other, Low.s]
2.times { p all }
Mid.include In
2.times { p all }
Mid.prepend Pre
2.times { p all }
class Top; def m(*) = [:top_again]; end
2.times { p all }
class Mid; remove_method :m; end
2.times { p all }
Top.extend In
2.times { p all }
class Mid; def m(*) = [:mid_again, *super]; end
x = Low.new
def x.m(*) = [:single, *super]
2.times { p x.m, all }
x.extend(Module.new { def m(*) = [:ext, *super] })
p x.m
class Top; undef m; end
begin
  Low.new.m
rescue NoMethodError => e
  p e.name
end
class Low; define_method(:k) { [:dm, super()] }; end
2.times { p Low.new.k }
module Twice; def t = [:t, *(super rescue [:end])]; end
class T1; include Twice; end
class T2 < T1; end
p T2.new.t
class T2; prepend Twice; end
p T2.new.t, T1.new.t
