# A slice past the end of a typed Array is nil. Handed to a method that takes
# an Array it raises the TypeError nil raises there, and leaves the receiver
# as it was; it is no empty Array.
def t(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue TypeError, NoMethodError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

def ints
  a = [1, 2, 3]
  n = a[7..]
  t("replace") { a.replace(n) }
  t("replace slice") { a.replace(a[9, 1]) }
  t("+") { a + n }
  t("-") { a - n }
  t("&") { a & n }
  t("|") { a | n }
  t("union") { a.union(n) }
  t("union two") { a.union(a, n) }
  t("union none") { [3, 3, 1].union }
  t("intersection") { a.intersection(n) }
  t("difference") { a.difference(n) }
  t("intersect?") { a.intersect?(n) }
  t("concat") { a.concat(n) }
  t("zip") { a.zip(n) }
  t("zip two") { a.zip(a, n) }
  t("zip block") { a.zip(n) { |x, y| p [x, y] } }
  t("zip row") { a.zip(n) { |r| p r } }
  t("product") { a.product(n) }
  t("Array.new") { Array.new(n) }
  t("<=>") { a <=> n }
  t("==") { a == n }
  t("push splat") { a.push(*n) }
  t("push") { a.dup.push(n) }
  p a
  e = [1].first(0)
  t("empty") { e.replace(e[1..]) }
  p e
  t("empty +") { e + e[1..] }
  t("frozen") { a.dup.freeze + n }
end
ints

def others(k)
  f = [1.5, 2.5]
  t("Float replace") { f.replace(f[k..]) }
  t("Float +") { f + f[k..] }
  t("Float &") { f & f[k..] }
  t("Float |") { f | f[k..] }
  t("Float zip") { f.zip(f[k..]) }
  t("Float intersect?") { f.intersect?(f[k..]) }
  t("Float zip block") { f.zip(f[k..]) { |x, y| p [x, y] } }
  s = %w[a b]
  t("String replace") { s.replace(s[k..]) }
  t("String +") { s + s[k..] }
  t("String &") { s & s[k..] }
  t("String |") { s | s[k..] }
  t("String zip") { s.zip(s[k..]) }
  t("String intersect?") { s.intersect?(s[k..]) }
  t("String new") { Array.new(s[k..]) }
  m = [1, "b", :c]
  t("mixed replace") { m.replace(m[k..]) }
  t("mixed +") { m + m[k..] }
  t("mixed &") { m & m[k..] }
  t("mixed |") { m | m[k..] }
  t("mixed zip") { m.zip(m[k..]) }
  t("mixed intersect?") { m.intersect?(m[k..]) }
  t("mixed product") { m.product(m[k..]) }
  o = [[1, 2], [3]]
  t("nested replace") { o.replace(o[k..]) }
  t("nested +") { o + o[k..] }
  t("nested |") { o | o[k..] }
  t("nested zip") { o.zip(o[k..]) }
  p f, s, m, o
end
others(1)
others(9)

# (the same through an ivar, an accessor, a global and an op-assignment)
class Holder
  attr_accessor :list
  def initialize(list)
    @list = list
  end

  def tail(k)
    @list[k..]
  end

  def take(k)
    @list.replace(tail(k))
  end

  def add(k)
    @list += tail(k)
  end

  def merge(k)
    @list |= tail(k)
  end

  def keep(k)
    @list &= tail(k)
  end
end
h = Holder.new([4, 5, 6])
t("ivar") { h.take(8) }
t("ivar +=") { h.add(8) }
t("ivar |=") { h.merge(8) }
t("ivar &=") { h.keep(8) }
t("ivar kept") { h.list }
t("ivar in range") { h.take(1) }
t("accessor") { h.list.replace(h.tail(5)) }
$g = [7, 8]
t("global") { $g.replace($g[5..]) }
t("global +") { $g + $g[5..] }
x = [1, 2]
x += []
x += [3]
p x
y = [1.5]
y += []
p y
z = []
z += x
z |= []
p z
