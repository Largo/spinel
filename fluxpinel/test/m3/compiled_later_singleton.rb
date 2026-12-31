# A value gets a singleton class after a call of a builtin method was compiled for plain values of its class.
def split(s) = s.split(",")
def merge(h) = h.merge({ b: 2 })
def utc(t) = t.utc?
def rev(s) = s.reverse
def has(s) = s.include?("a")
def key(h) = h.key?(:a)
def group(m) = m[1]
def last(a) = a.last
def plain
  split(+"a,b")
  merge({ a: 1 })
  utc(Time.at(0))
  rev(+"ab")
  has(+"ab")
  key({ a: 1 })
  group("ab".match(/(.)/))
  last([1, 2])
end
100.times { plain }

module Own
  def reverse = :own_reverse
  def include?(x) = :own_include
end
s = +"a,b"
h = { a: 1 }
t = Time.at(0)
m = "ab".match(/(.)/)
a = [1, 2]
def s.split(x) = :own_split
s.extend(Own)
def h.merge(x) = :own_merge
h.define_singleton_method(:key?) { |k| :own_key }
def t.utc? = :own_utc
def m.[](i) = :own_group
class << a
  undef_method :last
end
3.times do
  60.times { plain }
  p [split(s), rev(s), has(s), merge(h), key(h), utc(t), group(m), (last(a) rescue $!.class)]
end
p split("a,b"), merge({}), utc(Time.at(0)), rev("ab"), has("b"), key({}), group("xy".match(/.(.)/)), last([3])
