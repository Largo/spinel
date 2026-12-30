# spinel: gc-stress
# `a[i, n] = v` and `a[range] = v` make v, then read the indices, then store
# v and answer it. An index that allocates there (its to_int, or a call) can
# run the collector, and a new v that nothing held was freed under the store:
# the empty Array of `a[i, n] = []`, an `Array.new`, a String just built, the
# Array a to_ary answered.

class Index
  def initialize(value)
    @value = value
  end

  def to_int
    Array.new(30) { |k| "index#{k}" * 3 }
    @value
  end
end

class Pair
  def initialize(name)
    @name = name
  end

  def to_ary
    [@name * 2, @name * 3]
  end

  def inspect
    "#<Pair #{@name}>"
  end
end

def busy(value)
  Array.new(30) { |k| "busy#{k}" * 3 }
  value
end

def words
  ["w" * 3, "v" * 4]
end

# the empty Array, answered by a method
def cut(a) = a[Index.new(0), Index.new(1)] = []
def cut_range(a) = a[busy(0)..busy(0)] = []
def cut_open(a) = a[busy(1)..] = []
def cut_new(a) = a[Index.new(0), Index.new(1)] = Array.new
def cut_parens(a) = a[Index.new(0), Index.new(1)] = ([])
[[1, 2, 3, 4, 5, 6], [1.5, 2.5, 3.5, 4.5, 5.5, 6.5], %w[a b c d e f],
 [:a, :b, :c, :d, :e, :f], [1, "x", nil, 2.5, :s, [3]]].each do |a|
  answers = [cut(a), cut_range(a), cut_new(a), cut_parens(a), cut_open(a)]
  answers.each_with_index { |r, i| r << "r#{i}" * 2 }
  p answers, a
end

# in the slot of a typed Array's own store
ints = [1, 2, 3, 4]
x = (ints[Index.new(0), Index.new(1)] = [])
x << "s" * 3 << [1]
p x, ints
y = ints[busy(0)..busy(0)] = []
y << "t" * 3
p y, ints
floats = [1.5, 2.5, 3.5]
z = (floats[busy(1)..] = [])
z << "u" * 3
p z, floats
strs = ["a", "b", "c"]
w = (strs[Index.new(0), Index.new(1)] = [])
w << 1
p w, strs

# a String just built, into a String Array and into a mixed one
def put(a, s) = a[Index.new(0), Index.new(1)] = "#{s}-#{s}"
def put_range(a, s) = a[busy(1)..busy(1)] = "#{s}+#{s}"
strs = ["a", "b", "c"]
p put(strs, "k"), put_range(strs, "m"), strs
mixed = [1, "b", nil]
p put(mixed, "k"), put_range(mixed, "m"), mixed

# a new Array, and an object's to_ary
def fill(a) = a[Index.new(0), Index.new(1)] = words
def spread(a) = a[Index.new(0), Index.new(1)] = Pair.new("p")
strs = ["a", "b", "c"]
p fill(strs), spread(strs), strs
mixed = [1, "b", nil]
p fill(mixed), spread(mixed), mixed

# the value not read
strs = ["a", "b", "c"]
s = "n"
strs[Index.new(0), Index.new(1)] = "#{s}#{s}"
strs[busy(1)..busy(1)] = "#{s}:#{s}"
strs[Index.new(2), Index.new(1)] = []
strs[Index.new(2), Index.new(0)] = words
p strs
mixed = [1, "b", nil]
mixed[Index.new(0), Index.new(1)] = "#{s}#{s}"
mixed[Index.new(1), Index.new(1)] = Pair.new("q")
mixed[busy(3)..] = Array.new
p mixed
