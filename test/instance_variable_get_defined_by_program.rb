# instance_variable_get of the program's own answers what it answers, not the variable it was asked for.
class Box
  attr_reader :items, :other
  def initialize = (@items = [1]; @other = [2])
  def instance_variable_get(name) = @other
end
b = Box.new
x = b.instance_variable_get(:@items)
x << "s"
p b.items, b.other, x
