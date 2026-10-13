# An append through an attribute reader on a boxed receiver (`last =
# tree.children.last; last.value << s`) reaches the String the ivar holds: the
# rule that makes an `@value = v` store share v where the program appends to
# @value saw a reader only on a receiver of a known class, so the append grew a
# copy (kramdown's Parser::Base#add_text).
# spinel: share
class El
  attr_accessor :type, :value, :children
  def initialize(type, value = nil) = (@type = type; @value = value; @children = [])
end
class Defn
  attr_accessor :type, :value
  def initialize = (@type = :defn; @value = 1)
end
def add_text(tree, text)
  last = tree.children.last
  if last && last.type == :text
    last.value << text
  else
    tree.children << El.new(:text, text)
  end
end
root = El.new(:root)
add_text(root, +"ab")
add_text(root, "cd")
add_text(root, "ef")
root.children << El.new(:sym, :x)
x = [root, Defn.new].first
p x.children.map(&:value), Defn.new.value
