# An index by a Range of objects: its RangeError names the Range as it is, and
# a to_int that changes the receiver does not move the ends, which stand for
# offsets into the length the receiver had before.
class I
  def initialize(i, &b) = (@i = i; @b = b)
  def to_int = (@b&.call; @i)
  def <=>(o) = 0
  def inspect = "I#{@i}"
end
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
r = I.new(-5)..I.new(1)
q = I.new(9)...I.new(12)
t("Array store") { a = [1, 2, 3]; a[r] = 7; a }
t("Array store past the end") { a = [1]; a[q] = 3; a.size }
t("frozen Array store") { a = [1, 2].freeze; a[r] = 3; a }
t("String store") { s = +"abc"; s[r] = "x"; s }
t("String store past the end") { s = +"abc"; s[q] = "x"; s }
t("values_at") { [1, 2, 3].values_at(r) }
t("MatchData#values_at") { /(a)(b)/.match("ab").values_at(r) }
t("reads") { [[1, 2][r], "ab"[r], [1, 2].slice!(r), (+"ab").slice!(r), "ab".byteslice(r), :ab[r]] }

t("grown Array") { a = [1, 2, 3]; [a[I.new(1) { a << 9 }..I.new(-1) { a << 9 }], a] }
t("grown Array, no end") { a = [1, 2, 3]; [a[I.new(-1) { a << 9 }..], a] }
t("grown Array, end past it") { a = [1, 2, 3]; [a[I.new(0) { a << 9 }..I.new(9)], a] }
t("grown Array, begin past it") { a = [1, 2, 3]; [a[I.new(4) { a << 9 }..I.new(9)], a] }
t("grown Array, begin ahead of it") { a = [1, 2, 3]; [a[I.new(-4) { a << 9 }..I.new(1)], a] }
t("grown Array store") { a = [1, 2, 3]; a[I.new(1) { a << 9 }..I.new(-1) { a << 9 }] = 7; a }
t("grown Array slice!") { a = [1, 2, 3]; [a.slice!(I.new(1) { a << 9 }...I.new(-1) { a << 9 }), a] }
t("shrunk Array") { a = [1, 2, 3]; [a[I.new(0) { a.pop }..I.new(-1)], a] }
t("grown String") { s = +"éàb"; [s[I.new(1) { s << "!" }..I.new(-1) { s << "!" }], s] }
t("grown String store") { s = +"éàb"; s[I.new(1) { s << "!" }..I.new(-1)] = "_"; s }
t("grown String slice!") { s = +"éàb"; [s.slice!(I.new(-1) { s << "!" }..), s] }

# slice! of a String by a Range no type tells
b = [1, I.new(0)..I.new(1), 0.5..1.5, "a".."b"]
t("boxed objects") { s = +"abcd"; [s.slice!(b[1]), s] }
t("boxed Floats") { s = +"abcd"; [s.slice!(b[2]), s] }
t("boxed Strings") { s = +"abcd"; [s.slice!(b[3]), s] }
t("boxed, frozen") { s = "abcd"; [s.slice!(b[1]), s] }

# each operand is made and each end converted once, in order, also where a literal
# is read by its ends
class Loud < I
  def initialize(i) = (puts "make #{i}"; super)
  def to_int = (puts "to_int #{@i}"; @i)
end
def l(i) = Loud.new(i)
t("Integers") { [1, 2, 3][l(0)..l(1)] }
t("boxed elements") { ["a", 1, :c][l(1)..] }
t("nested") { [[1, 2, 3][l(0)...l(-1)], 1] }
t("String") { "abcd"[l(1)..l(2)] }
t("Symbol") { :abcd[l(1)...l(2)] }
t("MatchData") { /(a)(b)/.match("ab")[l(1)..l(2)] }
t("String#slice!") { s = +"abcd"; [s.slice!(l(1)..l(2)), s] }
t("[]= used") { a = [1, 2, 3]; x = (a[l(0)..l(1)] = [9, 8, 7]); [x, a] }
t("fill") { [1, 2, 3].fill(0, l(0)..l(1)) }
t("&.") { [1, 2, 3]&.slice(l(0)..l(1)) }
t("values_at offsets") { [1, 2, 3].values_at(l(2), l(0)..l(1), l(1)) }
