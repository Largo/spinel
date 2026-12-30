# A store with a Range as its key evaluates the receiver ahead of the ends of
# the Range, whatever the receiver is and whether the store's value is used.
def lg(name, v) = (puts name; v)

lg("mixed", ["a", 1])[lg("i", 0)..lg("n", 1)] = ["c"]
lg("strings", ["a", "b"])[lg("i", 0)..lg("n", 1)] = ["c"]
lg("numbers", [1, 2])[lg("i", 0)..lg("n", 1)] = [3]
lg("endless", ["a", 1])[lg("i", 0)..] = [3]
lg("beginless", ["a", 1])[..lg("n", 1)] = [3]
lg("open", ["a", 1])[lg("i", 0)...lg("n", 1)] = lg("v", "x")
lg("parens", ["a", 1])[(lg("i", 0)..lg("n", 1))] = ["c"]
lg("string", +"abcd")[lg("i", 0)..lg("n", 1)] = "z"
lg("hash", { a: 1 })[lg("k", :b)] = lg("v", 2)
x = (lg("used", ["a", 1])[lg("i", 0)..lg("n", 1)] = lg("v", [5]))
p x
r = lg("i", 0)..lg("n", 1)
lg("held", ["a", 1])[r] = []

class C
  attr_accessor :a
  def initialize = @a = ["a", 1]
  def me = (puts "me"; self)
  def through_reader = me.a[lg("i", 0)..lg("n", 1)] = ["c"]
  def through_ivar = (puts "ivar"; @a)[lg("i", 0)..lg("n", 1)] = "q"
end
c = C.new
c.through_reader
p c.a
c.through_ivar
p c.a

def give = yield(["a", 1])
give { |q| lg("block", q)[lg("i", 0)..lg("n", 1)] = ["c"]; p q }
give { |q| p(lg("block used", q)[lg("i", 0)..lg("n", 1)] = ["c"]); p q }
give { |q| lg("op", q)[lg("i", 0)..lg("n", 1)] += ["c"]; p q }
give { |q| lg("masgn", q)[lg("i", 0)..lg("n", 1)], k = ["c"], 1; p q, k }

# the receiver of the receiver runs once
def rows = (puts "rows"; [["a", 1], 2])
rows[lg("j", 0)][lg("i", 0)..lg("n", 1)] = ["c"]
