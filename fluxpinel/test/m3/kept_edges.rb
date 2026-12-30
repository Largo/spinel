# The edges of what a call keeps: many keywords through a bare super, == of true and false, a class of exceptions
# that a constant names after another one, and a text for eval that nothing else holds.

class Wide
  def go(a:, b:, c:, d:, e:, f:, g:, h:, i:, j:, k:, l:, m:, n:, o:, p:, q:, r:, s:, t:, u: 0, v: 1)
    [a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p, q, r, s, t, u, v]
  end
  def some(a:, b:, c:, d:, e:, f:, g:, h:, i:, j:, k:, l:, m:, n:, o:, p:, q:, r:, s:) = [a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p, q, r, s]
end
class Wider < Wide
  def go(a:, b:, c:, d:, e:, f:, g:, h:, i:, j:, k:, l:, m:, n:, o:, p:, q:, r:, s:, t:, u: 20, v: 21) = super
  def some(a:, b:, c:, d:, e:, f:, g:, h:, i:, j:, k:, l:, m:, n:, o:, p:, q:, r:, s:) = super
end
all = ("a".."t").map(&:to_sym).each_with_index.to_h
less = ("a".."s").map(&:to_sym).each_with_index.to_h
w = Wider.new
r = nil
50.times { r = [w.go(**all), w.go(**all, v: 5), w.some(**less)] }
p r

def same(a, b) = [a == b, a != b, a === b]
3.times { same(1, false); same(1, true); same(1.5, false) }
class TrueClass
  alias eq_of_ruby ==
  def ==(o) = o == 1 ? :yes : eq_of_ruby(o)
end
2.times { p same(1, false), same(1, true), same(2, true), same(1.0, true) }
class TrueClass
  alias == eq_of_ruby
end
p same(1, true)

def caught(k)
  raise k
rescue => e
  e
end
First = Class.new(StandardError) { def tag = :first }
held = First
a = caught(First)
p a.class.equal?(held), a.tag
Object.send(:remove_const, :First)
First = Class.new(StandardError) { def tag = :second }
b = caught(First)
p b.class.equal?(First), b.tag, a.class.equal?(held), a.tag, First === a, First === b, held === a

class Text
  def initialize(s) = @s = s
  def to_str = "#{@s} + #{@s.size}"
end
def own(s, &b)
  b.call(s) if s.nil?
  x = 5
  eval(Text.new(s), binding, "given.rb") + x
end
p 60.times.map { |i| own("x * #{i}") { |y| y } }.sum
p own("b.call(3)") { |y| y * 2 }
