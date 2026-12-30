# dig, eql?, the order of Strings, and the methods that change a String: the
# answers that a call keeps, and where the program has a method of its own.
def t
  yield
rescue => e
  puts "#{e.class}: #{e.message.lines.first.chomp}"
end

def dig1(x, a) = x.dig(a)
def dig2(x, a, b) = x.dig(a, b)
def dig3(x, a, b, c) = x.dig(a, b, c)
def eql(a, b) = a.eql?(b)
def order(a, b) = [a < b, a <= b, a > b, a >= b]
def change(s)
  [s.concat("c"), s.prepend("p"), s.insert(1, "i"), (s[0] = "zz"), s, s.replace("new"), s.insert(-1, "end")].map(&:to_s)
end

tree = { a: { "b" => [1, [2, { 3 => :x }]] }, n: nil, s: "str", i: 5 }
made = Hash.new { |_, k| "made #{k}" }
zero = Hash.new(0)
3.times do
  p dig2(tree, :a, "b").size, dig3(tree, :a, "b", 0), dig3(tree, :n, 1, 2), dig2(tree, :zz, 1), dig3(tree, :a, "c", 3)
  p dig3([tree, 1], 0, :a, "b").size, dig2([tree], -1, :s), dig3([[1, [2, 3]]], 0, 1, -1), dig2([1], 4, 5)
  p dig1(made, :q), dig1(zero, :q), dig2({ f: made }, :f, 1), dig2([zero], 0, 1), made.size
  t { dig2(tree, :s, 1) }
  t { dig2(tree, :i, 1) }
  t { dig1([1], "a") }
  p eql("a", "a"), eql("a", "b"), eql("a", :a), eql(1, 1), eql(1, 1.0), eql(1.5, 1.5), eql(:a, :a), eql(nil, nil), eql(nil, false),
    eql("a", nil), eql(true, true), eql(0.0, -0.0)
  p order("a", "b"), order("b", "a"), order("a", "a"), order("a", "ab"), order("é", "z")
  t { "a" < 1 }
  t { "a" >= nil }
  p change(+"x")
  t { change("x".freeze) }
  t { (+"abc").insert(7, "x") }
  t { (+"abc")[7] = "x" }
  t { (+"abc")[0] = 1 }
  t { (+"abc").insert(0, nil) }
  t { (+"abc").concat(nil) }
  t { (+"abc").replace(3) }
  begin; (+"é").concat("\xff".b); rescue Encoding::CompatibilityError => e; p e.class; end
  s = +"ab"
  p s.concat(s), s.prepend(s), s.replace(s), s.insert(0, s), s.equal?(s.concat("x"))
  p (+"abc").insert(-2, "é"), (+"é").insert(1, "a").encoding.name, nil.to_s, true.to_s, false.to_s, nil.to_s.frozen?
end

# an element that has its own dig
Pair = Struct.new(:u)
p dig3([Pair.new([4, 5])], 0, :u, 1), dig2({ s: Pair.new(3) }, :s, :u)
class Digs
  def dig(*a) = "digs #{a.inspect}"
end
p dig3([Digs.new], 0, :u, 1), dig2({ s: Digs.new }, :s, :u)
class SubHash < Hash
  def dig(*) = :sub
end
sub = SubHash.new
sub[1] = 2
p dig2([sub], 0, 1), dig2({ k: sub }, :k, 1), dig1(sub, 1)
one = [1, 2]
def one.dig(*) = :single
p dig2([one], 0, 1), dig1(one, 0), dig2([[9]], 0, 0)

# instances of a subclass of String, and singleton methods
class SubStr < String
  def <=>(o) = -super
  def concat(*) = :sub
  def eql?(*) = :sub
end
p order(SubStr.new("a"), "b"), SubStr.new("a").concat("b"), eql(SubStr.new("a"), "a"), eql("a", SubStr.new("a"))
s = +"a"
def s.replace(*) = :single
def s.<=>(_) = 0
p s.replace("b"), order(s, "b"), order(+"a", "b")

# a number asks the == of any other argument: one of a singleton class too, after a plain value of the same class
def same(a, b) = [a == b, a != b, a === b]
yes = [+"x", [1], { a: 1 }].each { |x| def x.==(_) = true }
3.times do
  p same(1, "x"), same(1.5, [1]), same(1, { a: 1 }), same(1, nil), same("x", yes[0]), same("y", yes[0])
  yes.each { |x| p same(1, x), same(1.5, x) }
end

# a builtin class with a method of the program, after the calls above are warm
class Array
  alias dig_of_ruby dig
  def dig(*a) = "mine #{a.inspect}"
end
p dig2({ a: [1, 2] }, :a, 0), dig1([1], 0), dig1({ a: [1] }, :a)
class Array
  alias dig dig_of_ruby
end
p dig2({ a: [1, 2] }, :a, 0), dig1([1], 0)

class String
  alias order_of_ruby <=>
  def <=>(o) = -order_of_ruby(o)
end
p order("a", "b"), order("b", "a")
class String
  alias <=> order_of_ruby
end
p order("a", "b")

module Loud
  def concat(*a) = super(*a).upcase
  def eql?(o) = "#{super(o)}!"
  def dig(*a) = [:loud, super]
end
class String
  prepend Loud
end
class Hash
  prepend Loud
end
p (+"a").concat("b"), eql("a", "a"), eql(1, 1), dig1({ a: 1 }, :a), dig2([{ a: 1 }], 0, :a), dig2({ a: [1] }, :a, 0)
