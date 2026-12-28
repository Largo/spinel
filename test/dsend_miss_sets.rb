# Sends of a run-time name where many classes have a method_missing, each
# lacking other names: the hook that runs, its arguments and block, and the
# error where no hook takes the name.
# spinel: gc-stress
class Red
  attr_accessor :tone
  def r1 = :r1
  def rg(a) = [:red_rg, a]
  def rb(a, b = 2) = [:red_rb, a, b]
  def rgb = yield(:red)
  def method_missing(n, *a, &b) = [:red_mm, n, a, b&.call(1)]
  def respond_to_missing?(n, p = false) = true
end
class Green
  def g1(*a) = [:g1, a]
  def rg(a) = [:green_rg, a]
  def gb = :gb
  def rgb = yield(:green)
  def method_missing(n, *a)
    return super unless n.to_s.start_with?("r")
    [:green_mm, n, a]
  end
  def respond_to_missing?(n, p = false) = n.to_s.start_with?("r")
end
class Blue
  def b1(k: 1) = [:b1, k]
  def rb(a) = [:blue_rb, a]
  def gb = :blue_gb
  def rgb = yield(:blue)
  def method_missing(n, *a, **k) = [:blue_mm, n, a, k]
  def respond_to_missing?(n, p = false) = false
  private
  def b2 = :private_b2
end
class Navy < Blue
  def r1 = :navy_r1
end
class Plain
  def g1 = :plain_g1
  def rgb = yield(:plain)
end
class Bag < Hash
  def b1 = :bag_b1
  def method_missing(n, *a) = has_key?(n) ? fetch(n) : [:bag_mm, n, a]
  def respond_to_missing?(n, p = false) = true
end
class String
  def method_missing(n, *a) = n == :r1 ? [:str_mm, self, a] : super
  def respond_to_missing?(n, p = false) = n == :r1 || super
end
class NilClass
  def method_missing(n, *a) = n.to_s.start_with?("g") ? [:nil_mm, n, a] : super
  def respond_to_missing?(n, p = false) = n.to_s.start_with?("g")
end
class Integer
  def g1(a = 0) = self + a
  def method_missing(n, *a) = n.end_with?("b") ? [:int_mm, self, n, a] : super
  def respond_to_missing?(n, p = false) = n.end_with?("b")
end
def none(o, n) = o.__send__(n)
def one(o, n, a) = o.__send__(n, a)
def pub(o, n, a) = o.public_send(n, *a)
def blk(o, n, a, &b) = o.__send__(n, *a, &b)
def made(o, n, a) = o.__send__(:"#{n}", *a)
def try
  yield
rescue NoMethodError => e
  [e.class, e.message, e.name, e.receiver.class]
rescue ArgumentError, LocalJumpError => e
  [e.class, e.message]
end
def all(o)
  puts o.class
  [:r1, :g1, :b1, :rg, :rb, :gb, :b2, :tone, :zero].each do |n|
    p [n, try { none(o, n) }, try { one(o, n, 5) }, try { pub(o, n, [7]) }]
    p [n, try { blk(o, n, []) { |x| [:blk, x] } }, try { made(o, n, [9]) }]
  end
  p try { blk(o, :rgb, []) { |x| [:blk, x] } }
  p try { pub(o, :tone=, [3]) }, try { pub(o, :tone, []) }
end
bag = Bag.new
bag[:g1] = :kept
[Red.new, Green.new, Blue.new, Navy.new, Plain.new, bag, "text", nil, 7, :sym, 1.5].each { |o| all(o) }
