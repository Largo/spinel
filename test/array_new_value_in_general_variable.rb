# A new Array or Hash written to a variable that another store makes general
# is the variable's own, so nothing is shared and the program is no error,
# whatever call made it.
class Box; attr_accessor :v; end
def built
  r = [3, 1]
  r << 2
  3.times { |i| r.push(i) }
  return r if r.empty?
  r
end
def filled(n)
  out = []
  i = 0
  while i < n
    out << i
    i += 1
  end
  out
end
def counted(words)
  h = {}
  words.each { |w| h[w] = w.size }
  h
end
def split_ints(s) = s.split(",").map(&:to_i)

$a = built
$a << "x"
p $a
@b = filled(3)
@b << :k
p @b
$c = split_ints("4,5")
$c << nil << "y"
p $c
a = [3, 1, 2]
$d = a.then { |q| q.dup }
$d << "x"
p a, $d
$e = a.sort.each { }
$e << "x"
p a, $e
$f = loop { break a.map { |x| x + 1 } }
$f << "x"
p a, $f
$g = [a].map { |x| x.dup }[0]
$g << "x"
p a, $g
$h = counted(%w[a bb])
$h[:k] = 2
p $h
box = Box.new
box.v = a.first(2)
box.v << "x"
p a, box.v
$i = a.reject { |x| x > 2 }
$i[0] = "z"
p a, $i

# a store that no other name can see, or that runs before the write
b = [3, 1]
b << 4
$j = b
p $j
$j = ["s", 1]
$j << nil
p $j, b

# a part of another Array, or one put together from it
ROWS = [7, 5, 6].freeze
class Rows
  attr_reader :all
  def initialize = @all = [1, 2, 3]
  def head = @all[0, 2]
  def each_new = yield_self { @all.map { |x| x } }
end
def given = yield
c = [3, 1, 2]
$k = c[1..]
$k << "x"
$l = c[0, 2]
$l << "x"
$m = [*c]
$m << "x"
$n = [0, *c, *ROWS]
$n[0] = :z
$o = ROWS.sort
$o << "x"
$p = c.first(2)
$p.push(nil, "y")
@q = c.dup.slice!(0, 2)
@q << "x"
@r = c.inject([]) { |m, x| m << x + 1 }
@r << "x"
@s = c.map.with_index { |x, i| x * i }
@s << "x"
@t = c.values_at(0, 2)
@t << "x"
@u = "k=v".partition("=")
@u << 1
@v = 5.then { |x| [x, x] }
@v << "x"
rows = Rows.new
w = rows.head
w << "x"
x = rows.each_new
x << "x"
y = given { c.map { |e| e } }
y << "x"
z = Array(1..3)
z << "x"
p $k, $l, $m, $n, $o, $p, @q, @r, @s, @t, @u, @v, w, x, y, z, c, ROWS, rows.all
aa = Hash[[["a", 1]]]
aa[:k] = "v"
aa[9] = nil
p aa

# the other name is never looked at again
class Pot; end
d = [3, 1, 2]
$ab = Pot.new.instance_eval { @v = d; @v }
$ab << "x"
p $ab
def last_of(list)
  while true
    return list
  end
end
e = [3, 1, 2]
$ac = last_of(e)
$ac << "x"
p $ac

# an attribute of the same name in another class is another slot
class Tray
  attr_reader :list
  def initialize(list) = @list = list
end
class Crate
  def initialize(list) = @list = list
  def reset = @list = [1, "s"]
  def set(list)
    @list = list
    list
  end
  def show = @list
end
tray = Tray.new([1, 2])
tray.list << 3
p tray.list
#: (Array[Integer]) -> bool
def refill(list)
  crate = Crate.new(list)
  crate.set(list)
  crate.reset
  p crate.show
  true
end
p refill([1, 2])
