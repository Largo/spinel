# b.call in a method that a child's super hands its own block to: the blocks answer different kinds.
class A
  attr_reader :r
  def initialize(*r, &b) = (@r = r; @r << b.call if b)
end
class B < A
  def initialize(...) = super(...)
end
class C < A
  def initialize(*a, &b) = super(*a, &b)
end
class D < A
end
p A.new(1) { [5] }.r, B.new(1) { 6 }.r, C.new(2) { "x" }.r, D.new { 1.5 }.r, B.new(3).r

class M
  def m(n, &b)
    v = b.call(n)
    [v, v.class]
  end
end
class N < M
  def m(...) = super(...)
end
class O < N
  def m(n) = super(n) { |x| x.to_s * 2 }
end
p M.new.m(1) { |x| x + 1 }, N.new.m(2) { |x| x * 1.5 }, N.new.m(3) { nil }, O.new.m(4)

# the same kind everywhere stays the plain value
class Plain
  def sum(&b) = b.call(1) + b.call(2)
end
class Child < Plain
  def sum(&b) = super(&b) + 1
end
p Plain.new.sum { |x| x }, Child.new.sum { |x| x * 10 }
