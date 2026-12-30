# The ends of a Range that indexes an Array, a String or a Symbol are read
# with their own to_int.
class I
  attr_reader :i
  def initialize(i) = @i = i
  def to_int = @i
  def <=>(o) = to_int <=> o.to_int
  def inspect = "I#{@i}"
end
class Loud < I
  def to_int
    puts "to_int #{@i}"
    super
  end
  def <=>(o) = @i <=> o.i
end
class NoInt; def <=>(o) = 0; end
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end
r = I.new(0)..I.new(1)
a = [1, 2, 3]
f = [1.5, 2.5, 3.5]
w = ["a", "b", "c"]
m = ["a", 1, :b]
o = [I.new(7), I.new(8), I.new(9)]
p [1, 2, 3][I.new(0)..I.new(1)]
t("[]") { [a[r], f[r], w[r], m[r], o[r]] }
t("slice") { [a.slice(r), f.slice(r), w.slice(r), m.slice(r), o.slice(r)] }
t("values_at") { [a.values_at(r), w.values_at(2, r), m.values_at(r, 2, r)] }
t("slice!") { [a, f, w, m].map { |x| y = x.dup; [y.slice!(r), y] } }
t("slice! typed") { b = a.dup; [b.slice!(r), b] }
t("[]= Array") { b = a.dup; b[r] = [7]; b }
t("[]= value") { b = a.dup; b[r] = 7; b }
t("[]= used") { b = w.dup; x = (b[r] = ["q", "r"]); [b, x] }
t("fill") { [a.dup.fill(9, r), w.dup.fill("-", r), m.dup.fill(nil, r)] }
t("fill block") { a.dup.fill(r) { |i| i * 10 } }
t("fill before the start") { a.dup.fill(9, I.new(-5)..I.new(1)) }
t("String") { s = "abc"; [s[r], s.slice(r), s.byteslice(r)] }
t("String []=") { s = +"abc"; s[r] = "z"; s }
t("String slice!") { s = +"abc"; [s.slice!(r), s] }
t("Symbol") { [:abc[r], :abc.slice(r)] }

# the kinds of Range
t("exclusive") { a[I.new(0)...I.new(1)] }
t("endless") { [a[I.new(1)..], "abc"[I.new(1)..]] }
t("beginless") { q = (..I.new(1)); [a[..I.new(1)], a[q]] }
t("negative") { q = I.new(-2)..I.new(-1); [a[q], "abc"[q]] }
t("outside") { q = I.new(5)..I.new(6); [a[q], "abc"[q], a.values_at(q)] }
t("past the end") { q = I.new(1)..I.new(9); [a[q], a.values_at(q)] }
t("no to_int") { q = NoInt.new..NoInt.new; a[q] }
t("no to_int, String") { q = NoInt.new..NoInt.new; "abc"[q] }
t("Strings") { q = "a".."b"; a[q] }
t("Floats") { q = 0.5..1.5; [a[q], a.slice(q), a.dup.slice!(q), "abc"[q], :abc[q]] }

# each end is asked once, the begin first, after every operand
def say(x) = (puts "value"; x)
q = Loud.new(0)..Loud.new(1)
t("asked once") { a[q] }
t("asked after the value") { b = a.dup; b[q] = say(5); b }
t("asked of a String") { "abc"[q] }
t("asked by values_at") { a.values_at(q, say(2)) }

# holders
class Holder
  attr_accessor :list, :r
  def initialize(list, r) = (@list, @r = list, r)
  def cut = @list[@r]
end
h = Holder.new([1, 2, 3], r)
t("ivars") { [h.cut, h.list[h.r], h.list.slice!(h.r), h.list] }
$r = r
RANGE = r
t("global and constant") { [a[$r], w[RANGE]] }
def part(x, y) = x[y]
t("parameters") { [part(a, r), part("abc", r), part(m, r)] }
t("safe navigation") { z = [a, nil]; [z[0]&.[](r), z[1]&.[](r)] }
t("condition") { n = 0; n += 1 while n < 3 && a[r].size > n; n }
t("boxed Range") { x = [r, 1][0]; [a[x], a.dup.fill(0, x)] }
t("frozen") { b = a.dup.freeze; b[r] = 1 }
