# The functions of Kernel on self, which a call node with no receiver runs
# directly, and those of them that the program defines or hides.

class K
  def bg = block_given?
  def bg_in = [1].map { block_given? }
  def me = __method__
  def me_in = [1].map { __method__ }
  def arr(x) = Array(x)
  def int(*a, **k) = Integer(*a, **k)
  def flt(x) = Float(x)
  def str(x) = String(x)
  def fmt(*a) = format(*a)
  def up = raise("up")
  def up_k(*a, **k) = raise(*a, **k)
  def catcher = catch(:t) { |t| throw t, [t, 1] }
  def loops = (n = 0; loop { n += 1; break n if n == 3 })
  def stops = loop { [1].each.tap { |e| e.next }.next }
  def procs = [proc { |a, b| [a, b] }.call([1, 2]), lambda { |a| a }.lambda?, proc { 1 }.lambda?]
  def where = caller_locations(1, 1).first.lineno
  def where_s = caller(1, 1).first[/\d+(?=:in)/].to_i
  alias other me
  def callee = __callee__
  alias callee2 callee
  define_method(:dm) { [__method__, block_given?] }
end
k = K.new
def try
  yield
rescue ArgumentError, NameError, TypeError, RuntimeError, UncaughtThrowError, LocalJumpError => e
  puts "#{e.class}: #{e.message.sub(/0x\h+/, "0x")}"
end
3.times do |i|
  r = [k.bg, k.bg { 1 }, k.bg_in { 1 }, k.bg_in, k.me, k.me_in, k.other, k.callee2, k.dm, k.dm { 1 }]
  r << k.arr(nil) << k.arr([1]) << k.arr(1..3) << k.arr({ a: 1 }) << k.arr("x")
  r << k.int(5) << k.int("0x1f") << k.int("11", 2) << k.int(3.9) << k.int("x", exception: false)
  r << k.flt(1.5) << k.flt("2.5") << k.flt(3) << k.str("s") << k.str(:s) << k.str(nil) << k.fmt("%03d|%s", 5, :a)
  r << k.catcher << k.loops << k.stops << k.procs << (k.where == __LINE__) << (k.where_s == __LINE__)
  p r if i == 2
end
a = [1]
p k.arr(a).equal?(a), k.str(a.to_s).frozen?
2.times do
  try { k.up }
  try { k.up_k(ArgumentError) }
  try { k.up_k(ArgumentError, "msg") }
  try { k.up_k(ArgumentError.new("obj")) }
  try { k.up_k(ArgumentError, "msg", ["a:1"]) }
  try { k.up_k(5) }
  try { k.up_k }
  begin
    k.up_k("with", cause: IOError.new("c"))
  rescue => e
    p e.cause
  end
  try { k.int("zz") }
  try { k.int(nil) }
  try { k.flt("x") }
  try { k.arr }
  try { throw :nowhere }
  try { k.raise("x") }
  try { k.format("x") }
end
p k.send(:raise, "x") rescue p $!
p k.send(:Array, 1), k.send(:format, "%d", 1), k.__send__(:Integer, "7")

puts "-- a class or a module as self"
module M
  def self.go(x) = [Array(x), block_given?, __method__, Integer("3"), catch { |t| throw t, 4 }]
  def self.fall = raise(ArgumentError, "mod")
end
2.times { p M.go(1), M.go([2]) { 1 }; try { M.fall } }

puts "-- a value as self"
class String
  def go(*a) = [block_given?, __method__, Array(self), Integer("4")]
  def fall = raise(ArgumentError, self)
end
class Integer; def go = [block_given?, Array(self), loop { break 5 }]; end
class NilClass; def fall = raise("nil"); end
2.times { p "a".go, "b".go { 1 }, 3.go; try { "x".fall }; try { nil.fall } }

puts "-- of the program"
class K
  def raise(*a) = [:mine, a]
  def Array(x) = [:arr, x]
  private def loop = :noloop
  def block_given? = :bg
end
p k.up, k.arr(1), k.loops, k.bg, k.bg_in
class K; remove_method :raise, :Array, :loop, :block_given?; end
p k.arr(1), k.loops, k.bg
try { k.up }
module Kernel; alias integer_of_ruby Integer; private def Integer(*) = :int; end
class L; def int = Integer("1"); end
p L.new.int
module Kernel; alias Integer integer_of_ruby; private :Integer; end
p L.new.int
def Array(x) = [:top, x]
p k.arr(9), Array(8), M.go(1).first
class Object; remove_method :Array; end
p k.arr(9)
class Un; undef_method :raise; def go = raise("x"); def method_missing(n, *a) = [n, a]; end
2.times { p Un.new.go }
module Fine
  refine(K) { def frozen? = :refined; def tap = :rtap }
end
kk = K.new
def cold(k) = [k.frozen?, k.tap { 1 }.class]
2.times { cold(kk) }
using Fine
def hot(k) = [k.frozen?, k.tap, k.send(:frozen?)]
2.times { p hot(kk), cold(kk) }

puts "-- backtraces"
# (CRuby 3.3 has more frames of the methods that it writes in Ruby)
def bt(e) = e.backtrace.filter_map { |l| l[/functions\.rb:(\d+)/, 1] }.map { |l| l.to_i - BASE }.chunk_while { |x, y| x == y }.map(&:first)
BASE = __LINE__
class T
  def a = raise("a")
  def b = Integer("b")
  def c = tap { a }
  def d = catch(:x) { b }
  def e = loop { a }
  def f(o) = o.then { a }
  def g(o) = o.instance_variable_get("g")
  def h(o) = o.dup
  def initialize_copy(o) = a
end
2.times do
  %i[a b c d e].each { |m| T.new.send(m) rescue p [m, bt($!)] }
  %i[f g h].each { |m| T.new.send(m, T.new) rescue p [m, bt($!)] }
end
