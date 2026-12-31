# NilClass has &, | and ^ of its own, true or false by the operand, so an
# op-write through a variable that holds an Array at other times makes it true
# or false where it holds nil. The other operators are none of nil's.
def try
  p yield
rescue NoMethodError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

class Held
  attr_reader :z
  def initialize = @z = nil
  def set = @z = [1, 2]
  def clear = @z = nil
  def union(v) = @z |= v
  def common(v) = @z &= v
  def either(v) = @z | v
  def both(v) = @z & v
  def one(v) = @z ^ v
  def size_of(v) = (@z | v).size
  def test(v) = (@z | v) ? "set" : "unset"
  def add(v) = @z += v
  def less(v) = @z -= v
  def push(v) = @z << v
end

h = Held.new
try { h.either([1]) }
try { h.both([1]) }
try { h.one([1]) }
try { h.test([1]) }
try { h.common([1]) }
try { h.z }
h.clear
try { h.union([2, 3]) }
try { h.z }
h.clear
try { h.add([1]) }
h.clear
try { h.less([1]) }
h.clear
try { h.push(1) }
h.set
try { h.either([2, 3]) }
try { h.both([2, 3]) }
try { h.size_of([2, 3]) }
try { h.test([2, 3]) }
try { h.union([2, 3]) }
try { h.common([2, 3]) }
try { h.add([4]) }
try { h.less([2]) }
try { h.push(9) }
try { h.z }

# other element types
class Words
  def initialize = @w = nil
  def set = @w = %w[a b]
  def go(v) = @w |= v
  def cut(v) = @w &= v
end
w = Words.new
p w.go(["c"])
w = Words.new
p w.cut(["c"])
w = Words.new
w.set
p w.go(%w[b c]), w.cut(["c"])

class Mixed
  def initialize = @m = nil
  def set = @m = [1, :a, nil]
  def go(v) = @m |= v
end
m = Mixed.new
p m.go([:b])
m = Mixed.new
m.set
p m.go([:b, 1])

class Rows
  def initialize = @r = nil
  def set = @r = [[1], [2]]
  def go(v) = @r |= v
end
r = Rows.new
p r.go([[3]])
r = Rows.new
r.set
p r.go([[3], [1]])

# an attribute, a global, a class variable and locals
class Slot
  attr_accessor :a
  def initialize = @a = nil
end
s = Slot.new
p s.a | [1]
s.a |= [1]
p s.a
s.a = [1, 2]
s.a |= [3]
p s.a, s.a & [3, 4]
s.a &= [3, 4]
p s.a

class Cleared
  attr_accessor :a
end
cl = Cleared.new
p cl.a | [1]
cl.a = [1, 1]
p cl.a | [2]
cl.a = nil
cl.a |= [2]
p cl.a

$list = nil
$list |= [1]
p $list
$list = [1]
$list |= [2]
p $list

class Shared
  @@v = nil
  def self.set = @@v = [5]
  def self.go(v) = @@v |= v
end
p Shared.go([1])
Shared.set
p Shared.go([1])

def with_default(list = nil)
  list |= [7]
  list
end
p with_default, with_default([1])

v = nil
v = [1, 2] if ARGV.any?
v |= [3]
p v

# a variable the code just ahead gave an Array keeps the Array's operators
class Lazy
  def initialize = @seen = nil
  def add(v)
    @seen ||= []
    @seen |= v
    @seen.size
  end
  def common(v)
    return 0 unless @seen
    @seen &= v
    @seen.sum
  end
end
l = Lazy.new
p l.common([1]), l.add([1, 2]), l.add([2, 3]), l.common([3, 1])

# `&&=` leaves the nil
$kept = [1]
$kept = nil if l.common([1])
$kept &&= [3]
p($kept | [2])
class Kept
  def initialize(n) = @a = (n > 0 ? [1] : nil)
  def run
    @a &&= [5]
    @a | [2]
  end
end
p Kept.new(0).run, Kept.new(1).run

# a guard says nothing any more once a method that clears the variable has run
class Cleared
  def initialize = @a = [1]
  def clear = @a = nil
  def look = 1
  def run
    if @a
      clear
      @a | [2]
    end
  end
  def kept
    return unless @a
    look
    @a | [2]
  end
end
p Cleared.new.run, Cleared.new.kept
