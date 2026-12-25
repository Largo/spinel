require_relative 'copied'

class Copied
  def method_missing(name, *args) = [name, args]
  def respond_to_missing?(name, all = false) = name != :none
end
class Missing < Copied
  def method_missing(name, *args) = name == :none ? super : [:own, name]
end

c = Copied.new("a", 1)
p c.a, c.b, c.count(1, 2), c.other(3)
m = Missing.new("m", 2) { |v| v + 1 }
p m.a, m.b, m.count, m.other, m.none(4)
