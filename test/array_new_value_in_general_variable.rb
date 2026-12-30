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
