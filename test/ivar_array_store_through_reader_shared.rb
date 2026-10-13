# A String pushed into an ivar's Array through its reader (`it.value << s`)
# is the Array's element, so an append through an element read (`it.value.last
# << x`) changes the String the Array holds. The walk over what the ivar's
# Array holds saw only the class's own `@value << s`, so the append grew a
# copy and was lost (kramdown's list parser: `item.value.last << result`).
# spinel: share
class Item
  attr_reader :value
  def initialize = @value = []
  def tail = value.last
end
it = Item.new
it.value << +"x"
it.value.last << "y"
it.value.push(+"p")
it.value[1] << "q"
it.tail << "t"
p it.value
it.value[2] = +"i"
it.value[2] << "j"
v = it.value
v.first << "z"
p it.value
class Other
  attr_reader :value
  def initialize = @value = []
end
o = Other.new
o.value << 1 << 2
p o.value.sum
# an ivar that holds a String, an Array or a Symbol, its Array written through
# the attribute writer (kramdown's list items: `item.value = [item.value]`)
class El
  attr_accessor :value
  def initialize(value = nil) = @value = value
end
item = El.new
item.value = +"first"
item.value = [item.value]
item.value << +""
item.value.last << "second"
item.value.last << "third"
p item.value
p El.new(:sym).value
