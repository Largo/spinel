# An Array or a Hash handed to an attribute writer, `box.v = [1, 2]`, takes what the class's methods, and calls through
# the reader, store into the variable afterwards, whatever kind the literal was.
class Box
  attr_accessor :v
  def go(how)
    case how
    when :push then @v.push("x")
    when :shovel then @v << nil
    when :insert then @v.insert(1, "x")
    when :unshift then @v.unshift(:s)
    when :concat then @v.concat(["x", nil])
    when :map then @v.map! { |x| x.to_s }
    when :fill then @v.fill("z")
    when :tap then @v.tap { |a| a << "t" }
    end
    @v
  end
end

[:push, :shovel, :insert, :unshift, :concat, :map, :fill, :tap].each do |how|
  b = Box.new
  b.v = [1, 2]
  p [how, b.go(how)]
end

# (with an empty Array of its own first)
class Started
  attr_accessor :v
  def initialize = @v = []
  def add(x) = @v << x
end
s = Started.new
s.v = [1.5]
s.add(1)
p s.v
s.v = ["a"]
s.add(2)
p s.v

# a Float Array keeps an Integer an Integer
class Floats
  attr_writer :v
  def add = @v << 1
end
f = Floats.new
f.v = [1.5]
p f.add

# through the reader
class Out
  attr_accessor :v
end
o = Out.new
o.v = [1, 2]
o.v.map! { |x| x.to_s }
p o.v
o.v.fill(:f)
p o.v
o.v.push(3.5)
p o.v

class Table
  attr_accessor :h
  def merge = @h.merge!({ b: 2 })
  def update = @h.update("b" => "x")
  def put(k, v) = @h.store(k, v)
end
t = Table.new
t.h = { "a" => 1 }
p t.merge
p t.update
p t.put(3, nil)
t.h.store(:d, [4])
p t.h
p t.h["a"], t.h[:b], t.h[3]

# by send and instance_variable_set
i = Box.new
i.send(:v=, [1])
p i.go(:push)
i.instance_variable_set(:@v, [2])
p i.go(:unshift)
