# Compiled code: blocks that read $~ and are run by builtin methods, calls on self in the methods that a program gives to
# builtin classes, and the identity of a Fiber and a BasicObject.

def m1(a)
  r = a.map { |x| x =~ /(\d+)/ ? $1 : $~ }
  [r, $~ && $~[0], $1]
end
def own(a)
  "zz9" =~ /z(\d)/
  yield a.first
  [$~[0], $1]
end
def lit(a)
  "outer7" =~ /(\d)/
  x = own(a) { |v| v.sub(/(\w)(\w)/) { $2 + $1 } =~ /b(.)/; $1 }
  [x, $1, $~ && $~.pre_match]
end
def gs(s)
  s.gsub(/(\w+)-(\w+)/) { [$1, $2].map { |q| q.gsub(/a(.)/) { $1.upcase } + ($1 || "nil") }.join("+") + $2.to_s }
end
def fnd(a)
  y = a.each_with_index { |s, i| break s + i.to_s if s =~ /c(.)/ }
  [y, $1]
end
def raises(a)
  a.each { |s| s =~ /(b.)/ and raise ArgumentError, $1 }
rescue ArgumentError => e
  [e.message, $1]
end
def h(hh)
  t = hh.each_pair { |k, v| k.to_s =~ /(.)$/; v << $1 }
  [t, $1, hh.fetch(:nope) { |k| k.to_s[/o(.)/, 1] }, $1]
end
def cat
  catch(:done) { "q1" =~ /(\d)/; throw :done, $1 }.then { |z| [z, $1] }
end
def st(a)
  a.inject("") { |acc, s| s =~ /(.)$/; acc + $1 }
end
class String
  def blankish?; empty? || length < 2; end
  def callers; [size, first3, respond_to?(:upcase), upcase, is_a?(String), nil?, frozen?]; end
  def first3; self[0, 3]; end
  def ups(&b) = each_char.map { |c| block_given? ? yield(c) : c }
  def binds; [binding.local_variables, __method__, hash == dup.hash]; end
end
class Array
  def tails; [last, first, length, empty?, include?(3), sum { |q| q.to_i }]; end
end
class Object
  def poly; [nil?, respond_to?(:each), frozen?, (length if respond_to?(:length))]; end
end
class Integer; def tw; [succ, zero?, to_s, self + 1, -self, abs]; end; end
class Sub < String; def length; 99; end; end
class HS < Hash; def [](k); super(k.to_s); end; def fetch(k); super(k) { |z| "no #{z}" }; end; end
ObjX = Object.new
B0 = BasicObject.new
def basics(b, f)
  [b == b, b.equal?(b), b == 1, b != b, b.equal?(nil), f == f, f == nil, f.equal?(f), f.eql?(f), f == Fiber.current, Fiber.current == f, !b]
end
def tm(t); [t.year, t + 1 == t, t.month, t == t, (t - t), t.to_s, t < t + 1]; end
class Time; def quarter1; (month - 1) / 3 + 1; end; def plusd(x); self + x * 86400; end; end
class MyT < Time; def year; 7; end; end
def q(t); [t.quarter1, t.plusd(2).day, t.year]; end
out = nil
60.times do |i|
  out = [m1(%w[a1 b2 c]), lit(["abc"]), gs("abac-cad x-ya"), fnd(%w[aa bc cd]), raises(%w[ab ba]), h({ a: +"x", boo: +"y" }), cat, st(%w[ab cd]),
    "ab".blankish?, "".blankish?, "hello".callers, "hey".ups { |c| c * 2 }, "hey".ups, "x".binds, [1, 2, 3].tails, [].tails,
    "q".poly, [1].poly, ObjX.poly, nil.poly, :s.poly, 3.poly, { a: 1 }.poly, 5.tw, -3.tw, Sub.new("abcd").blankish?, Sub.new("abcd").callers, Sub.new("ab").poly,
    HS.new.tap { |z| z["1"] = 2 }.then { |z| [z[1], z.fetch("1"), z.fetch(:x)] },
    basics(B0, Fiber.new { }), tm(Time.at(0).utc), q(Time.at(8000000).utc), q(MyT.at(0).utc)]
end
out.each { |x| p x }
class String; def empty?; :mine; end; end
p "ab".blankish?, "".blankish?
class Fiber; def ==(o); :feq; end; end
p basics(B0, Fiber.new { })
def B0.==(o); :beq; end
p basics(B0, Fiber.new { })
class String; undef length; end
begin; x = +"a"; def x.empty?; false; end; p x.blankish?; rescue NameError => e; p e.class; end
