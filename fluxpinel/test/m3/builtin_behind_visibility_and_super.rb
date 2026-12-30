# A builtin method of Object that the program has made private or public again, or that a method of the program
# calls with super, also with a block.
def try
  yield
rescue NoMethodError => e
  e.message.tr("`", "'").sub(/#<.*>/, "it")
end
class Hidden
  def initialize = @a = 1
  private :hash, :tap, :then, :instance_eval, :instance_exec, :singleton_class, :to_enum, :<=>, :singleton_methods, :define_singleton_method
  def inside
    [hash.class, self.hash == hash, tap { |x| x.class }.equal?(self), self.then { 2 }, instance_eval { @a }, instance_eval("@a + 1"), instance_exec(3) { |x| x + @a },
     singleton_class.instance_of?(Class), to_enum.class, self.<=>(self), self.<=>(1), singleton_methods, define_singleton_method(:one) { 1 }, one]
  end
end
3.times { p Hidden.new.inside }
h = Hidden.new
p try { h.hash }, try { h.tap { } }, try { h.instance_eval { 1 } }, try { h <=> h }
p h.send(:tap) { }.equal?(h), h.send(:then) { 4 }, h.send(:hash) == h.send(:hash), { h => 1 }[h]
class Hidden; public :hash, :tap, :then, :instance_eval, :<=>; end
p h.hash == h.hash, h.tap { }.equal?(h), h.then { 5 }, h.instance_eval { @a }, h.instance_eval("@a"), h <=> h, { h => 2 }[h]

class Err < StandardError
  private :instance_eval, :tap, :then
  def inside = [instance_eval { message }, instance_eval("message"), tap { }.equal?(self), self.then { 1 }]
end
p Err.new("m").inside, try { Err.new("m").tap { } }
class Err; public :instance_eval; end
p Err.new("n").instance_eval("message"), Err.new("n").instance_eval { message }

module More
  def more = :more
end
class Over
  include Comparable
  def <=>(o) = 1
  def extend(*m) = [:extend, super.equal?(self), more]
  def singleton_class = [:singleton, super.instance_methods(false)]
  def singleton_methods(*) = [:methods, super]
  def define_singleton_method(n, &b) = [:define, super]
  def hash = [:hash, super.class]
  def tap = [:tap, super.equal?(self)]
  def then(&b) = [:then, super(&b)]
  def to_enum(*) = [:enum, super.class]
  def <(o) = [:<, super]
  def >=(o) = [:>=, super]
  def between?(a, b) = [:between, super]
  def instance_exec(*a, &b) = [:exec, super]
end
2.times do
  o = Over.new
  p o.extend(More), o.define_singleton_method(:s) { 1 }, o.singleton_methods.flatten.include?(:s), o.singleton_class.flatten, o.hash, o.tap { }, o.then { 6 },
    o.to_enum, o < 1, o >= 1, o.between?(1, 2)[0], o.instance_exec(1) { |x| x + 1 }
end
class Gone
  undef_method :tap
  def go = tap { }
  def self.make = Class.new(self) { def tap = super }
end
p try { Gone.new.tap { } }, try { Gone.new.go }, try { Gone.make.new.tap { } }.sub(/for .*/, "")
