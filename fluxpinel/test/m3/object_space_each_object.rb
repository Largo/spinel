# ObjectSpace.each_object over the classes and modules.
class A; end
class B < A; end
module M; end

p ObjectSpace.each_object(Class).include?(B), ObjectSpace.each_object(Module).include?(M)
p ObjectSpace.each_object(Class).include?(M), ObjectSpace.each_object(Module).include?(B)
p ObjectSpace.each_object(Class).include?(String), ObjectSpace.each_object(Module).include?(Kernel)

# a singleton class: the class and its subclasses
p ObjectSpace.each_object(A.singleton_class).sort_by(&:name)

# the count, with a block; a break; an Enumerator with no block
n = 0
p ObjectSpace.each_object(Class) { n += 1 } == n
p ObjectSpace.each_object(Class) { break :left }
e = ObjectSpace.each_object(Module)
all = e.to_a
p e.class, e.size, all.uniq.size == all.size

# a class that the block makes
i = 0
ObjectSpace.each_object(Class) { Class.new if (i += 1) < 5 }
p i > 5

# an anonymous class, and a singleton class
k = Class.new(A)
p ObjectSpace.each_object(Class).any? { |c| c.equal?(k) }
p ObjectSpace.each_object(Class).include?(A.singleton_class)

class Special < Module; end
s = Special.new
p ObjectSpace.each_object(Special).to_a == [s]

p ObjectSpace.respond_to?(:each_object)
[["x"], [nil], [Class, 2]].each do |args|
  ObjectSpace.each_object(*args) {}
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

# the singleton class of a class is in the list when the class has class methods
class Plain; end
class Own; def self.x = 1; end
class Below < Own; end
class Hidden; private_class_method :new; end
module Fn; def self.z = 1; end
Late = Class.new
Late.define_singleton_method(:q) { 1 }
Pair = Struct.new(:a)
Point = Data.define(:x)
have = ObjectSpace.each_object(Class).to_a.map(&:inspect)
p [Own, Below, Hidden, Fn, Late, Pair, Point].map { |c| have.include?("#<Class:#{c}>") }
p ObjectSpace.each_object(Module).select { |c| c.instance_methods(false).include?(:x) }.map(&:inspect).sort
