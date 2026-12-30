# The index of a store into an Array converts by its to_int where the Array
# is boxed as it does where it is typed: a store, a compound assignment, a
# multiple assignment, through a local, an attribute, an ivar or a global.
class Idx
  def initialize(v) = @v = v
  def to_int = @v
end
class Bad
  def to_int = "x"
end
class None; end

def try(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end

class H
  attr_accessor :a
  def put(i, v) = @a[i] = v
end
h = H.new
h.a = 1
h.a = [1, "x", nil]
h.a[Idx.new(1)] = 5
p h.a
h.a[Idx.new(0)] += 5
p h.a
h.a[Idx.new(2)] ||= :new
p h.a
h.a[Idx.new(2)] &&= :newer
p h.a
h.a[Idx.new(-1)] = 0
p h.a
h.put(Idx.new(4), 9)
p h.a
h.a[Idx.new(0)], z = 7, 8
p h.a, z
try("used") { h.a[Idx.new(0)] = 6 }
try("too small") { h.a[Idx.new(-9)] = 6 }
try("bad") { h.a[Bad.new] = 1 }
try("none") { h.a[None.new] = 1 }
try("string") { h.a["x"] = 1 }
try("nil") { h.a[nil] = 1 }
try("float") { h.a[1.9] = 1 }
p h.a

l = [[1, 2], 3][0]
l[Idx.new(1)] = 5
p l
l[Idx.new(1)] += 5
p l
$g = 1
$g = ["a", nil]
$g[Idx.new(1)] = "b"
p $g
nested = [[1, "x"], [2, "y"]]
nested[0][Idx.new(0)] = 3
nested[Idx.new(1)] = 4
p nested
nested[0][Idx.new(1)] *= 2
p nested
hash = [{ 1 => 2 }, 1][0]
hash[1] = 3
p hash
