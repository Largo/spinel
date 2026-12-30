# Calls on builtin values whose answer fx_kept_call keeps (src/kept.c): each
# site runs first with the builtin method, and again after the program has
# changed who answers.

def probe(v, m, *a, &b)
  v.public_send(m, *a, &b)
rescue NoMethodError => e
  "#{e.class} #{e.name}"
rescue => e
  "#{e.class}: #{e.message}"
end

# a method of the program after the site is warm
def sizes(s, a, h) = [s.size, s.empty?, a.empty?, a.first, h.size, h.empty?, h.key?(:a), s.strip, a.reverse, h.keys]
3.times { sizes("ab ", [1, 2], { a: 1 }) }
p sizes("ab ", [1, 2], { a: 1 })
class String
  alias old_strip strip
  def strip = "my strip of #{size}"
end
class Array
  alias old_first first
  def first = "my first"
end
class Hash
  alias old_key? key?
  def key?(k) = "my key? #{k.inspect}"
end
p sizes("ab ", [1, 2], { a: 1 })
class String; alias strip old_strip; end
class Array; alias first old_first; end
class Hash; alias key? old_key?; end
p sizes("ab ", [1, 2], { a: 1 })

# undef and remove, prepend and include
def chops(s) = s.chop
3.times { chops("abc") }
module Loud
  def chop = super.upcase + "!"
end
String.prepend(Loud)
p chops("abc")
module Quiet
  def lonely = "Quiet"
  def reverse = "never: Array has its own"
end
def rev(a) = a.reverse
3.times { rev([1, 2]) }
Array.include(Quiet)
p rev([1, 2]), [].lonely
class Undone < Array; undef_method :rotate; end
def rot(a) = a.rotate
2.times { rot([1, 2, 3]) }
p rot([1, 2, 3]), (rot(Undone.new([1, 2])) rescue $!.class)

class Float
  alias old_floor floor
  def floor(*) = "my floor"
end
def fl(x) = x.floor
p fl(1.5)
class Float; alias floor old_floor; end
p fl(1.5)
def pr(x) = x.pred
2.times { pr(3) }
class Integer; undef_method :pred; end
p((pr(3) rescue [$!.class, $!.name]))

# a method of Kernel or of Object: the builtin method of the class comes first
def shuffled(a) = a.minmax
2.times { shuffled([2, 1]) }
def minmax = "of Object"
p shuffled([2, 1])
class Object; def then_some = "Object"; end
p 1.then_some, "".then_some, nil.then_some

# a singleton method, and a module that extends one value
def up(s) = s.upcase
a = +"x"; b = +"y"
3.times { up(a) }
def b.upcase = "singleton"
p up(a), up(b), up(a)
module Shout; def downcase = "shout"; end
def down(s) = s.downcase
2.times { down(+"Q") }
c = (+"Q").extend(Shout)
p down(c), down(+"Q")

# an instance of a subclass, with a method of its own or none
class MyStr < String
  def swapcase = "mine"
  def ==(o) = "eq"
end
class MyArr < Array; def last = "my last"; end
class MyHash < Hash; def fetch(*) = "my fetch"; end
def subs(s, a, h) = [s.swapcase, s == "a", s.dup.class, a.last, a.first, a.dup.class, a.reverse.class, h.fetch(1), h.size, h.dup.class]
2.times { subs("a", [1], { 1 => 2 }) }
p subs("a", [1], { 1 => 2 })
p subs(MyStr.new("a"), MyArr.new([1]), MyHash.new)
p "a" == MyStr.new("a"), "ab".start_with?(MyStr.new("a")), ["a"].include?(MyStr.new("a"))

# a private method, and one made public again
def srt(a) = a.sort
2.times { srt([2, 1]) }
class Array; private :sort; end
p((srt([2, 1]) rescue [$!.class, $!.name]))
class Array; public :sort; end
p srt([2, 1])

# frozen receivers raise, the call after them does not
def add(s, x) = s << x
def pops(a) = a.pop
2.times { add(+"a", "b"); pops([1]) }
[-> { add("lit".dup.freeze, "x") }, -> { pops([1].freeze) }, -> { { a: 1 }.freeze.delete(:a) }].each do |l|
  l.call
rescue => e
  puts e.class, e.message.sub(/Hash:.*/, "Hash")
end
p add(+"a", "b"), pops([1])
s = "abc".dup.freeze
p s.dup.frozen?, s.clone.frozen?, (+s).frozen?, (+s).equal?(s), s.frozen?, [1].freeze.clone.frozen?, [1].freeze.dup.frozen?

# counts and kinds of arguments
p probe("a", :start_with?, 1), probe([1], :reverse, 1)
p probe("abc", :[], nil), probe([3, 1], :fetch, 9), probe({ a: 1 }, :fetch, :b), probe({ a: 1 }, :fetch, :b, 7)
p probe("a", :+, 1), probe([1], :+, 1), probe(1, :+, "a"), probe(+"a", :<<, nil), probe("abc", :index, 3)
p "a,b".split(","), "a b  c".split(" "), " a ".split(" "), "abc".split(""), "a,b,,".split(","), "".split(",")
p 65.chr, (300.chr rescue $!.message), ((1 << 70).chr rescue $!.message), ((1 << 62).chr rescue $!.message)

# an object of the program as an argument converts, or is asked
class Conv
  def to_str = "b"
  def to_int = 1
  def to_ary = [1, 2]
  def ==(o) = o == "abc" || o == [1, 2] || o == 5
  def to_s = "conv"
end
o = Conv.new
p "abc" == o, "abc" != o, [1, 2] == o, 5 == o, 5 != o, nil == o, :a == o, "abc".include?(o), "abc"[o], "abc".index(o)
p "a" + o, [1, 2] + o, [0, 5].include?(o), [5, 6, 7][o], "abcb".split(o), [1, 2].join(o), "abc".start_with?(o)
p({ o => 1 }.key?(o), { o => 1 }.fetch(o), { o => 1 }.fetch(Conv.new, :none), { a: 1 }.fetch(:b, o).to_s)

# != and === follow an == of the program
def ne(x, y) = x != y
def eqq(x, y) = x === y
def nes = [ne("a", "b"), ne("b", "c"), ne(:a, :b), ne(nil, 1), ne([1], [2]), ne(1.5, 2), ne(1, :a), ne(true, nil)]
def eqqs = [eqq(nil, 1), eqq("a", "b"), eqq([1], [2]), eqq(:a, 1), eqq(1, :a)]
3.times { nes; eqqs }
p nes, eqqs
[String, Symbol, NilClass, Array, Float].each do |k|
  k.class_eval do
    alias_method :old_eq, :==
    k == String ? define_method(:==) { |o| old_eq("a") || old_eq(o) } : define_method(:==) { |o| true }
  end
end
r = [nes, eqqs]
[String, Symbol, NilClass, Array, Float].each { |k| k.alias_method :==, :old_eq }
p r, nes, eqqs

# hooks of a copy
class MyArr; def initialize_copy(o) = super.push(:copied); end
p MyArr.new([1]).dup, MyArr.new([1]).clone, [1].dup
class Array
  def initialize_dup(o) = super.push(:dup)
end
p [1].dup, [1].clone

# refinements
module Ref
  refine(String) { def squeeze = "refined" }
  refine(Integer) { def succ = "refined" }
end
def plain(s) = s.squeeze
p plain("aa")
using Ref
def refined(s, i) = [s.squeeze, i.succ, s.b]
p refined("aa", 1), plain("aa")

# blocks
p [1, 2, 3].map { |x| x + 1 }, { a: 1 }.map { |k, v| [k, v] }, (1..3).map { |x| x * 2 }, [3, 1].sort_by { |x| x }
p({ a: 1 }.fetch(:b) { |k| "no #{k}" }, { a: 1 }.fetch(:a) { raise }, { a: 1 }.merge({ a: 2, b: 3 }) { |k, x, y| [k, x, y] }.to_a)
def early(a) = a.each { |x| return x if x > 1 }
p early([1, 2, 3]), [1, 2].each { break 9 }, "ab".each_char.to_a, "ab".each_byte { |b| break b }
p [[1, 2], [3]].sum([]), ["a", "b"].inject(:+), [1, 2, 3].inject(:*), [1, 2.5].inject(2, :+), (1..4).inject(:+), %w[b a].map(&:to_sym)
class Integer; def *(o) = "times"; end
p [1, 2].inject(:*), [2].map(&:-@)

# the groups of a match by a Range, which can start past the last one
md = /b(.)/.match("abc")
2.times { p md[0..1], md[1..], md[2..9], md[3..9], md[-1..1], md[3..9].nil?, md[3..9] == nil }
