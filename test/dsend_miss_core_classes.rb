# Sends of a run-time name where core classes have a method_missing of the
# program's: a value that lacks the name reaches its class's hook whatever
# the arguments, and one that has it, a subclass's own or a builtin method,
# does not.
# spinel: gc-stress
class String
  def method_missing(n, *a) = n.start_with?("x") ? [:string, n, a] : super
  def respond_to_missing?(n, p = false) = n.start_with?("x")
end
class Hash
  def method_missing(n, *a) = n.start_with?("x") ? [:hash, n, a] : super
  def respond_to_missing?(n, p = false) = n.start_with?("x")
end
class Symbol
  def method_missing(n, *a) = n.start_with?("x") ? [:symbol, n, a] : super
end
class Float
  def method_missing(n, *a) = n.start_with?("x") ? [:float, n, a] : super
end
class Range
  def method_missing(n, *a) = n.start_with?("x") ? [:range, n, a] : super
end
class NilClass
  def method_missing(n, *a) = n.start_with?("x") ? [:nil, n, a] : super
end
class Time
  def method_missing(n, *a) = n.start_with?("x") ? [:time, n, a] : super
end
class Text < String
  def x1 = :text_x1
end
class Table < Hash
  def x3(*a) = [:table_x3, a]
  def method_missing(n, *a) = [:table_mm, n, a]
end
class Plain
  def x1 = 1
  def x2 = 2
  def x3 = 3
  def x4 = 4
  def x5 = 5
  def y1 = 6
  def size = 7
end
def none(o, n) = o.__send__(n)
def one(o, n, a) = o.__send__(n, a)
def pub(o, n, *a) = o.public_send(n, *a)
def blk(o, n, *a, &b) = o.send(n, *a, &b)
def try
  yield
rescue NoMethodError => e
  [e.class, e.message, e.name]
rescue ArgumentError => e
  [e.class, e.message]
end
[+"s", Text.new("t"), [1], { a: 1 }, Table.new, :sym, 1.5, (1..2), nil, true, 3, Time.at(0), Plain.new, String].each do |o|
  p [o.class, try { none(o, :size) }, try { pub(o, :size) }] unless Integer === o   # (its size is the target's)
  %i[x1 x2 x3 x4 x5 y1].each do |n|
    p [o.class, n, try { none(o, n) }, try { pub(o, n) }, try { pub(o, n, 2) }, try { blk(o, n, 3) { 4 } }]
    p try { one(o, n, 1) } unless n == :x1
  end
end
