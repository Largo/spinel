# respond_to? of an instance of a subclass of Enumerator or OpenStruct finds the methods of the subclass
require "ostruct"
class Sub < Enumerator; def extra = 1; def respond_to_missing?(m, p = false) = m == :foo || super; private def hid = 2; end
s = Sub.new { |y| y << 1 }
%i[extra foo each hid nope with_index next to_a map].each { |m| print m, " ", s.respond_to?(m), " ", s.respond_to?(m, true), "\n" }
p s.method(:extra).call, s.public_send(:extra), s.singleton_class.instance_methods(false)
def s.one = 5
p s.respond_to?(:one), s.one, s.methods.include?(:extra)
e = [1].each
def e.two = 6
p e.respond_to?(:two), e.two
class Rec < OpenStruct
  def extra = 1
  private def hid = 2
end
r = Rec.new(a: 1)
%i[a a= b extra hid nope each_pair to_h].each { |m| print m, " ", r.respond_to?(m), " ", r.respond_to?(m, true), "\n" }
r.b = 2
p r.respond_to?(:b), r.respond_to?("extra")
class Sub2 < Enumerator
  def method_missing(m, *a, &b) = m == :foo ? [:mm, m] : super
  def respond_to_missing?(m, p = false) = m == :foo || super
  def to_a; [:own] + super; end
  def extra; size_hint; end
  def size_hint; count; end
end
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b); return enum_x(:each) unless b; @a.each(&b); end
  def enum_x(m = :each, *args)
    this = self
    Sub2.new { |y| this.send(m, *args) { |*x| y.yield(*x) } }
  end
end
e = Bag.new(1, 2, 3).enum_x
p e.class, e.is_a?(Sub2), e.is_a?(Enumerator), e.is_a?(Enumerable), e.is_a?(Array), Enumerator === e
p e.respond_to?(:each), e.respond_to?(:to_a), e.respond_to?(:to_ary), e.respond_to?(:foo), e.respond_to?(:extra)
p e.foo, e.to_a, e.extra, e.map { |x| x * 2 }
p e.next, e.peek
case e when Array then p :a when Enumerable then p :enumerable end
p [*e]
def f(*xs) = xs
p f(*e)
module Many; def hi = [:hi, count]; end
Sub2.include Many
p e.hi, Bag.new(4, 5).enum_x.hi, e.is_a?(Many)
p Bag.new(4,5).enum_for(:each).class
p e.each { |x| x }.class, e.size, e.first, e.first(2), e.lazy.map { |x| x + 1 }.first(1), e.with_index.to_a, e.respond_to?(:each_entry)
p [e].flatten.size, Array(e)
