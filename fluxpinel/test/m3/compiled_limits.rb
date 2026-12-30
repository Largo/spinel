# Compiled code and what is long or has many parts, and the defaults of
# parameters that compiled code binds.
def hot = 45.times { yield }

# a default reads *rest, raises, or leaves the method
def rest(*r, k: r) = k
def rests(a, *r, b, k: r, l: b) = [a, r, b, k, l]
def ask_rest = [rest(1, 2), rests(1, 2, 3, 4), rests(1, 2, k: 5)]
hot { ask_rest }
p ask_rest
def missing(a = NOPE) = 1
def ask_missing
  missing
rescue NameError => e
  e.message
end
hot { ask_missing }
p ask_missing
NOPE = 3
hot { ask_missing }
p ask_missing
Object.send(:remove_const, :NOPE)
p ask_missing
class Leaves
  attr_accessor :x
  def f(k, a = (return 5 if k; 6), b = (@seen = 1))
    @x = a
    [a, @seen]
  end
  def g(k:, a: (return 5 if k; 6)) = @x = a
  def ask(k) = [f(k), g(k: k)]
end
l = Leaves.new
hot { l.ask(false) }
p l.ask(false)
l.x = 0
p l.ask(true), l.x

# many parameters, and few of them given
eval "def opt(#{(0...44).map { |i| "a#{i} = 's#{i}'" }.join(", ")}) = [a0, a1, a2, a43]"
eval "def keys(#{(0...40).map { |i| "k#{i}: #{i}" }.join(", ")}) = [k1, k3, k32, k33, k35, k39]"
def ask_many(x) = [opt, opt(x, 2), keys(k33: x, k35: 2), keys(k1: x, k3: 4)]
hot { ask_many(0) }
p ask_many(5)

# a long body with no jump, and one that calls many methods for the first time
class Long
  eval "def fill\n#{(0...600).map { |i| "  @v#{i % 40} = #{i}\n" }.join}  self\nend"
  eval "def sum = #{(0...40).map { |i| "@v#{i}" }.join(" + ")}"
end
hot { Long.new.fill.sum }
p Long.new.fill.sum
80.times { |i| eval "def m#{i}(a, b, c = #{i}, d = 2) = a + c" }
eval "def calls = #{(0...80).map { |i| "m#{i}(1, 2)" }.join(" + ")}"
hot { calls }
p calls
eval "def nested(a) = #{"(" * 60}a#{" + 1)" * 60}"
hot { nested(1) }
p nested(1), nested(2.5), nested(2**62)
eval "def locals(a)\n#{(0...70).map { |i| "  l#{i} = a + #{i}\n" }.join}  [#{(0...70).map { |i| "l#{i}" }.join(", ")}].sum\nend"
hot { locals(1) }
p locals(1), locals(0.5)

# arguments of a yield run before the block is missed
def yields(x) = yield(puts("argument #{x}"))
[1, 2].each { |x| yields(x) rescue puts $!.message }
