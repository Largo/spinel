# map!.with_index on a String Array in an instance variable whose block yields an
# Integer: refused at compile time before, the Array takes the Integers now.
puts "before"
@s = ["a"]
@s.map!.with_index { |x, i| 1 }
p @s
class A
  attr_reader :s
  def initialize = @s = ["a", "b"]
  def number = @s.map!.with_index { |x, i| i }
end
a = A.new
p a.number, a.s
