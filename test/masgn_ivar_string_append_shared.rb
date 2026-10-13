# An instance variable a multiple assignment binds to a String local is another
# name for that String, as `@s = x` is: an append through either name changes
# the one String (kramdown's Element#initialize, then add_text's `<<`).
# spinel: share
class El
  attr_reader :value, :n
  def initialize(v) = (@value, @n = v, 0)
end
e = El.new(+"ab")
El.new(:sym)
e.value << "c"
p e.value
class Two
  attr_reader :a, :b
  def initialize(x, y)
    @a, @b = x, y
    @tag = 1
  end
  def grow = (@b << "!"; self)
end
s = +"q"
t = Two.new(1, s)
Two.new(:k, 2)
t.grow
p t.b, s
