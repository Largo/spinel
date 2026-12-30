# A table computed with a core method the program has undefined, or made
# private, raises where it is assigned.
class Array
  undef compact
  undef_method :rotate
end
class Integer
  undef pred, succ
  protected :abs
end
Array.send(:private, :take)
class Array
  private(*[:transpose, :zip])
  private_class_method :new
end
Array.class_eval { private :flatten }
module Hiding
  def self.included(base)
    base.send(:private, :last)
  end
end
class Array
  include Hiding
end
begin
  COMPACTED = [[7, 8]].map { |r| r.compact }
  p COMPACTED
rescue NoMethodError => e
  puts "compact: #{e.class}"
end
begin
  ROTATED = [[7, 8]].map { |r| r.rotate(1) }
  p ROTATED
rescue NoMethodError => e
  puts "rotate: #{e.class}"
end
begin
  NEXTS = [7, 8].map { |r| r.succ }
  p NEXTS
rescue NoMethodError => e
  puts "succ: #{e.class}"
end
REVERSED = [[7, 8]].map { |r| r.reverse }
p REVERSED
begin
  ABS = [-7, 8].map { |r| r.abs }
  p ABS
rescue NoMethodError => e
  puts "abs: #{e.class}"
end
begin
  TAKEN = [7, 8].take(1)
  p TAKEN
rescue NoMethodError => e
  puts "take: #{e.class}"
end
begin
  TURNED = [[[7, 8], [9, 10]]].map { |r| r.transpose }
  p TURNED
rescue NoMethodError => e
  puts "transpose: #{e.class}"
end
begin
  MADE = Array.new(3, 0)
  p MADE
rescue NoMethodError => e
  puts "new: #{e.class}"
end
begin
  FLAT = [[7, 8], [9]].map { |r| r }.flatten
  p FLAT
rescue NoMethodError => e
  puts "flatten: #{e.class}"
end
begin
  LASTS = [7, 8, 9].last(2)
  p LASTS
rescue NoMethodError => e
  puts "last: #{e.class}"
end
