# <, >, == and their kin are Comparable's, which ask the <=> a program gives
# Time or String.
class Time; def <=>(o) = 1; end
class String
  def <=>(o) = o.is_a?(String) ? size - o.size : nil
end
class Other; def <=>(o) = 1; end
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end
a = Time.at(0)
b = Time.at(1)
t("Time operators") { [a < b, a > b, a <= b, a >= b, a == b, a != b, a === b] }
t("Time and another") { o = Other.new; [a < o, a > o, a <= o, a >= o, a == o] }
t("Time and itself") { [a == a, a == a.dup, a.eql?(a.dup)] }
t("Time between?") { [a.between?(b, b), b.between?(a, a)] }
t("Time clamp") { a.clamp(b, b) == b }
t("Time max") { [a, b].max.to_i }
t("boxed Time") { x = [a, 1][0]; [x < b, x > b, b < x, b > x] }

s = "bbb"
u = "z"
t("String operators") { [s < u, s > u, s <= u, s >= u] }
t("String ==") { [s == "aaa", s == "bbb", s != "aaa", s.eql?("bbb")] }
t("String between?") { [s.between?("q", "zzzz"), s.between?("q", "r")] }
t("String clamp") { [s.clamp("q", "rr"), s.clamp("aaaa", "bbbbb"), "x".clamp("q", "rr")] }
t("String and an object") { s < Other.new }
t("String and an Integer") { s < 1 }
t("String sort block") { ["ccc", "b", "aa"].sort { |x, y| x <=> y } }
t("boxed String") { x = [s, 1][0]; [x < u, x > u, u < x] }
class Holder
  attr_accessor :v
  def initialize(v) = @v = v
  def before?(o) = @v < o
end
t("ivar") { [Holder.new(s).before?(u), Holder.new(u).before?(s)] }
Pair = Struct.new(:a, :b)
t("Struct members") { q = Pair.new(s, u); q.a > q.b }
t("without a value") { s < u; s > u; 1 }
