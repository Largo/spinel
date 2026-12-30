# A block keeps the way its arguments go to its parameters, whether the call
# comes from a method with a match of its own ($~) or not, and its own $~.
def plain(b, *a) = b.call(*a)
def matching(b, *a)
  "xay" =~ /a/
  r = b.call(*a)
  [r, $~ && $~[0]]
end

opt = proc { |a, b = 5| [a, b] }
p matching(opt, 1), plain(opt, 1), plain(opt, 1, 2)
des = proc { |a, (b, c)| [a, b, c] }
p matching(des, 1, [2, 3]), plain(des, 1, [2, 3])
two = proc { |a, b| [a, b] }
p plain(two, [1, 2]), matching(two, [1, 2]), plain(two, 1), matching(two, 1)

def each_with_match(list)
  "xay" =~ /a/
  list.each { |x| yield x }
  $~[0]
end

def scan_all(list)
  out = []
  r = each_with_match(list) { |x| x =~ /\d+/; out << ($~ && $~[0]) }
  [r, out, $~ && $~[0]]
end
p scan_all(%w[a1 b22 c])

def redo_once(list)
  "xay" =~ /a/
  seen = []
  list.each { |x| seen << x; (x += 10; redo) if x < 10; }
  [seen, $~[0]]
end
p redo_once([1, 2])

def leave(list)
  "xay" =~ /a/
  list.each { |x| "q#{x}" =~ /q./; return [$~[0], x] if x == 2 }
end
p leave([1, 2, 3])
p [1, 2, 3].each { |x| "q#{x}" =~ /q./; break $~[0] if x == 2 }

# a body that runs often is translated: the same answers
r = nil
40.times { |i| r = matching(proc { |a, b = i| a + b }, i) }
p r
sum = 0
add = ->(x, y = 1) { sum += x * y }
100.times { |i| add.call(i); add.(i, 2) }
p sum
class Adder
  define_method(:plus) { |x, y = 2| x + y + @z.to_i }
  def initialize(z) = @z = z
end
p (1..50).sum { |i| Adder.new(i).plus(i) }
p (1..50).map { |i| Adder.new(i).instance_exec(i) { |x| @z * x } }.sum
begin
  30.times { |i| matching(proc { |x| raise "at #{x}" if x == 25 }, i) }
rescue => e
  p e.message, $~
end

# the same block by yield, first from a method with a match
def give(*a) = yield(*a)
def give1 = yield(1)
def give_match1
  "xay" =~ /a/
  yield 1
end
def both(&b) = [give_match1(&b), give1(&b)]
p both { |a, b = 5| [a, b] }
p both { |a, *b| [a, b] }
p both { |a, k: 3| [a, k] }
