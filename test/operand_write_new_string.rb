# spinel: gc-stress
# A new String beside an operand that computes what it stores: the write
# builds an object too, and the String has a root while it does.
class T
  def initialize; @s = "ab"; @n = 3; end
  def a1(t) = "abc".tr((t += "b"), "#{@s}#{@n}") + t
  def a2(t) = "abc".tr((t = "b"), "#{@s}#{@n}") + t
  def a3(t) = "abc".tr((t ||= "b"), "#{@s}#{@n}") + t
  def a4(h) = "abc".tr((h[:k] += "c"), "#{@s}#{@n}") + h[:k]
  def a5(h) = "abc".tr((h[:z] ||= "c"), "#{@s}#{@n}") + h[:z]
  attr_accessor :s
  def a6 = "abc".tr((self.s += "c"), "#{@n}#{@n}x") + @s
  def a7 = "abc".tr((@s += "c"), "#{@n}#{@n}x") + @s
  def a8 = "abc".tr(($g = "c"), "#{@n}#{@n}x") + $g
  def a9 = ("#{@n}#{@n}x" + (@s = "q")) + @s
  def b1(t) = ["#{@n}#{@n}x", (t += "b")]
  def b2(t) = "#{@n}#{@n}x".sub("3", (t = "b"))
  def b3(t) = m2("#{@n}#{@n}x", (t += "b"))
  def m2(a, b) = a + b
  def b4(x) = [x, "#{@n}"].size + (x += [1]).size
  def b5(x) = [2, 3].push(*(x += [1]))
  def b6(n) = "#{@n}#{@n}x".ljust((n += 2), (@s += "z"))
end
t = T.new
p t.a1("a"), t.a2("c"), t.a3(nil), t.a3("ab"), t.a4({ k: "a" }), t.a5({ k: "a" }), t.a6, t.a7, t.a8, t.a9, t.b1("k"), t.b2("k"), t.b3("k"), t.b4([4]), t.b5([4]), t.b6(5)
class Big
  def initialize; @s = "ab" * 2000; @n = 3; end
  def sb = (@s = @s.upcase.downcase)
  def m1(t) = sb.sub((t += "b"), "#{@s}#{@n}")
  def m2(t) = "xabc".sub((t += "b"), "#{@s}#{@n}")
end
bad = 0
x = Big.new
keep = []
want = "ab" * 2000 + "3" + "ab" * 1999
lit = "x" + "ab" * 2000 + "3c"
30_000.times do |i|
  keep << "k#{i}" if i % 7 == 0
  keep = [] if i % 1000 == 0
  bad += 1 if x.m1("a") != want || x.m2("a") != lit
end
puts "bad #{bad}"
