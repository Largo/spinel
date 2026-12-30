# A method that ends in `a[i, n] = []` answers the empty Array on the right,
# as it does for any other right side: its last statement, a `return`, an
# endless def, a branch, with the receiver a parameter or an instance
# variable.

def tail(arr)
  arr[1, 2] = []
end
def tail_range(arr)
  arr[1..2] = []
end
def tail_return(arr)
  return arr[0, 1] = []
end
def tail_end(arr) = (arr[0, 1] = [])
def tail_local(arr)
  r = arr[1, 2] = []
  r << arr.size
  r
end
def tail_paren(arr)
  arr[1, 2] = ([])
end
def tail_new(arr)
  arr[1, 2] = Array.new
end
def tail_branch(arr)
  if arr.size > 2
    arr[0, 2] = []
  else
    arr[0, 1] = []
  end
end
def tail_early(arr)
  return arr[0, 1] = [] if arr.size > 3
  arr[1..] = []
end
def tail_filled(arr)
  arr[0, 1] = [arr.size]
end

ints = [1, 2, 3, 4]
p tail(ints)
p ints
floats = [1.5, 2.5, 3.5]
p tail(floats)
p floats
strs = ["a", "b", "c"]
p tail(strs)
p strs
p tail_range([1, 2, 3, 4])
p tail_return([1, 2, 3])
p tail_end([1.5, 2.5])
p tail_local(["a", "b", "c", "d"])
p tail_paren([1, 2, 3, 4])
p tail_new([1, 2, 3, 4])
p tail_branch([1, 2, 3])
p tail_branch([1.5, 2.5])
p tail_early([1, 2, 3, 4])
p tail_early(["a", "b"])
p tail_filled([7, 8])

# the answered Array is the caller's own
got = tail([5, 6, 7, 8])
got << "own" << 1.5 << nil
p got
p tail([5, 6, 7]).size
p tail([5.5]).empty?
puts "none" if tail(["s"]).empty?
x = tail_range([1, 2, 3])
y = tail_range([1, 2, 3])
x << :x
p x, y

# an instance method over an instance variable, and a class method
class Box
  attr_reader :items
  def initialize
    @items = [1, 2, 3, 4]
    @names = ["a", "b", "c"]
  end
  def cut
    @items[0, 1] = []
  end
  def cut_names = (@names[1..] = [])
  def names = @names
  def self.cut(arr)
    arr[0, 2] = []
  end
end
box = Box.new
p box.cut
p box.cut
p box.items
p box.cut_names
p box.names
p Box.cut([1.5, 2.5, 3.5])

# a lambda's and a block's value
cut = ->(arr) { arr[0, 1] = [] }
p cut.call([1, 2, 3])
p [[1, 2], [3, 4]].map { |row| row[0, 1] = [] }
rows = [["a", "b"], ["c"]]
p rows.map { |row| row[0..] = [] }
p rows
