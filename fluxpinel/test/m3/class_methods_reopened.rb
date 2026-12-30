# methods that the program gives to Class and Module over the builtin ones
class P; def initialize(v = 0) = @v = v; attr_reader :v; end
def many(k) = 100.times.map { |i| k.new(i) }
p many(P).map(&:v).sum
def kind(k, x) = k === x
50.times { kind(P, 1) }
class Class
  def hello = "hello"
  def allocate = :al
  def superclass = :su
end
class Module
  def name = "nm"
  def to_s = "ts"
  def instance_methods(*) = :im
  def ===(x) = :eqq
end
p P.hello, P.allocate, P.superclass, P.name, P.to_s, P.instance_methods(false), P === 1, kind(P, 1), String.name, String === 1
module Counted
  def new(*)
    $made = $made.to_i + 1
    super
  end
end
Class.prepend Counted
p many(P).map(&:v).sum, $made
p P.new(3).v, P.send(:new, 4).v, P.method(:new).owner.equal?(Counted), $made
class Q < P; def self.make(x) = new(x).v; end
p Q.make(9), $made
class Module; remove_method :===; end
class Class
  prepend(Module.new { def new(*a) = [:made, *a] })
end
p P.new(1), P.send(:new, 1), many(P).uniq.size, Q.new
# a method of Module comes after the one that Class has itself
class Module
  def new(*) = :module_new
  def superclass = :module_superclass
  def name = "module's"
end
class Own
  def self.y = superclass
  p new.class, superclass, name
end
p Own.send(:new).class, Own.send(:superclass), Own.public_send(:superclass), Own.y, Own.send(:name)
class Class
  def superclass = :class_superclass
end
p Own.superclass, Own.send(:superclass), Own.y
