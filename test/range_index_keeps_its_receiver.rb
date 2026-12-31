# The receiver of an index is read before the Range's ends are converted, and stays the one that is
# indexed where a to_int, or an end that is evaluated, gives its variable another object.
class I
  def initialize(i, &b) = (@i = i; @b = b)
  def to_int = (puts "to_int"; @b&.call; @i)
  def <=>(o) = 0
end

a = [1, 2, 3]
r = I.new(0) { a = [9] }..I.new(1)
p a[r], a
a = b = [1, 2, 3]
a[r] = [0]
p a, b
a = b = [1, 2, 3]
p a.slice!(r), a, b
a = b = [1, 2, 3]
p a.values_at(r), a, b

s = "abc"
q = I.new(0) { s = +"hello" }..I.new(1)
p s[q], s
s = t = +"abc"
s[q] = "XYZ"
p s, t
s = t = +"abc"
p s.slice!(q), s, t
s = t = +"abc"
p s.byteslice(q), s, t

class Held
  def initialize = @a = [1, 2, 3]
  def read = (z = I.new(0) { @a = [5] }..I.new(1); [@a[z], @a])
  def store = (z = I.new(0) { @a = [5] }..I.new(1); o = @a; @a[z] = [4]; [@a, o])
end
p Held.new.read, Held.new.store
$g = "abc"
z = I.new(0) { $g = "zz" }..I.new(1)
p $g[z], $g

# a Range of Floats, whose ends are evaluated after the receiver
a = [1, 2, 3]
p a[(a = [9]; 1.0)..2.0], a
f = [1.5, 2.5, 3.5]
p f[((f = [9.5]; 1.0)..2.0)], f
w = %w[a b c]
p w.values_at((w = ["z"]; 1.0)..2.0), w
w = %w[a b c]
p w.slice!((w = ["z"]; 1.0)..2.0), w
s = "abc"
p s[(s = "z"; 1.0)..2.0], s
y = :abc
p y[(y = :z; 1.0)..2.0], y

# slice! of a frozen receiver raises ahead of the conversions, a store in a String after them
q = I.new(0)..I.new(1)
s = "abc".freeze
begin; s.slice!(q); rescue => e; puts e.message; end
begin; s[q] = "x"; rescue => e; puts e.message; end
a = [1, 2].freeze
begin; a.slice!(q); rescue => e; puts e.message; end
begin; a[q] = [1]; rescue => e; puts e.message; end

# a boxed Range of objects selects groups of a MatchData, too
md = /(a)(b)(c)/.match("abc")
p md[q], [md, 1][0][q], md[[q, 1][0]], [md, 1][0][1.0..2.0]

# a Range of Floats beside one of objects, in both orders
def mixed(a, r) = [a.values_at(0.5..1.5, r), a.values_at(r, 0.5..1.5)]
p mixed([1, 2, 3], I.new(0)..I.new(1))
