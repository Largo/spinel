# const_get and const_defined? of a name and a class that only the run gives
module Kernel
  IN_KERNEL = :kernel
end
TOP = "top"
LIST = [1, 2, 3]
FLOATS = [1.5, 2.5]
TABLE = { "a" => 1 }
NOTHING = nil
YES = true
BIG = 2**70
RANGE = (1..4)
SAME = :object
module Shapes
  SIDES = 4
  SAME = :shapes
  class Square
    SIDES = 5
    NAME = "square"
    class Corner; ANGLE = 90; end
  end
  class Tall < Square
    HEIGHT = 9.5
  end
  module Round; PI2 = 6.28; end
  POINT = Struct.new(:x, :y)
  SECRET = 42
  private_constant :SECRET
end
module Mixed
  FROM_MIXED = "mixed"
  SAME = :mixed
end
class Base
  SAME = :base
  ONLY_BASE = [:b]
end
class Derived < Base
  include Mixed
  include Comparable
end
class Early
  prepend Mixed
  SAME = :early
end
class Bare < BasicObject
  IN_BARE = 1
end
class String
  EXTRA = "string extra"
end
module Comparable
  IN_COMPARABLE = 77
end
Outside = Shapes::Square

def look(mod, name)
  v = mod.const_get(name)
  v.is_a?(Module) ? "#{v.class} #{v}" : v.inspect
rescue NameError => e
  "#{e.class}: #{e.message} | #{e.name} | #{e.receiver.inspect}"
rescue TypeError, ArgumentError => e
  "#{e.class}: #{e.message}"
end

def there(mod, name)
  mod.const_defined?(name).inspect
rescue NameError, TypeError => e
  "#{e.class}: #{e.message}"
end

mods = [Object, Shapes, Shapes::Square, Shapes::Tall, Shapes::Square::Corner, Shapes::Round, Derived, Early, Mixed, Bare,
        String, Comparable, Kernel, Integer, Shapes::POINT, Outside]
names = %w[TOP LIST FLOATS TABLE NOTHING YES BIG RANGE SAME SIDES NAME HEIGHT ANGLE PI2 POINT SECRET FROM_MIXED ONLY_BASE IN_BARE
           IN_KERNEL EXTRA IN_COMPARABLE Shapes Square Corner Round Tall Base Derived Bare String Integer Comparable Kernel
           Outside Missing]
mods.each do |m|
  names.each { |n| puts "#{m}.#{n} #{look(m, n)} #{there(m, n)}" }
end
puts "-- symbols"
mods.each { |m| names.first(12).each { |n| puts "#{m}.#{n} #{look(m, n.to_sym)} #{there(m, n.to_sym)}" } }

puts "-- paths and wrong names"
["Shapes::Square", "Shapes::Square::Corner::ANGLE", "::Shapes::SIDES", "::TOP", "Square::NAME", "Shapes::SECRET", "Shapes::TOP",
 "Shapes::Tall::SIDES", "Shapes::Missing", "Shapes::Missing::Deep", "Missing::Deep", "TOP::X", "Shapes::SIDES::Z", "", "::", "Shapes::",
 "::Shapes::", "Shapes:Square", "Shapes:::Square", "shapes", "Shapes::square", "1A", "A B", "A-B", "@a", "Shapes::A?", "Derived::SAME",
 "Derived::FROM_MIXED", "Shapes::String", "Derived::TOP", "Outside::NAME"].each do |n|
  [Object, Shapes, Derived, Shapes::Square].each { |m| puts "#{m} #{n.inspect} #{look(m, n)} #{there(m, n)}" }
end
[:"Shapes::Square", :shapes, :"", :"A B"].each { |n| puts "#{n.inspect} #{look(Object, n)} #{there(Object, n)}" }

puts "-- inherit"
def own(mod, name, inherit)
  a = begin
    v = mod.const_get(name, inherit)
    v.is_a?(Module) ? v.to_s : v.inspect
  rescue NameError => e
    e.message
  end
  "#{a} #{mod.const_defined?(name, inherit)}"
end
[Object, Shapes, Shapes::Tall, Derived, Early, String, Bare].each do |m|
  %w[TOP SAME SIDES HEIGHT FROM_MIXED ONLY_BASE IN_KERNEL EXTRA String Shapes Shapes::SIDES Square::SIDES].each do |n|
    [true, false, nil, 1].each { |i| puts "#{m} #{n} #{i.inspect} #{own(m, n, i)}" }
  end
end

puts "-- receivers and names that are none"
[nil, 5, "Shapes", :Shapes, [Shapes], Object.new].each do |r|
  begin
    r.const_get("TOP".dup)
  rescue NoMethodError => e
    puts e.message.sub(/0x\h+/, "XX")
  end
  begin
    r.const_defined?("TOP".dup)
  rescue NoMethodError => e
    puts e.message.sub(/0x\h+/, "XX")
  end
end
[nil, 5, 1.5, [:TOP], Shapes].each { |n| puts look(Shapes, n), there(Shapes, n) }

puts "-- identity"
[Object].each { |m| m.const_get("LIST").push(4) }
p LIST
t = [Object].map { |m| m.const_get(:TOP) }.first
p t.equal?(TOP)
p [Shapes].first.const_get("POINT").new(1, 2)
p [Shapes].first.const_get("Square").new.class
p [Shapes::Tall.new].map { |o| o.class.const_get("SIDES") }
