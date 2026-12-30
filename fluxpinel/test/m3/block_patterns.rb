# Blocks with patterns, defaults, *rest and keywords, Symbol blocks, and the $~ of a block below a match.

def one(x) = yield(x)
def two(x, y) = yield(x, y)
def none = yield
def kws(x, **o) = yield(x, **o)

class Conv
  def initialize(a) = @a = a
  def to_ary = @a
end
class Sub < Array; end

3.times do |i|
  p one([[1, 2], 3]) { |(a, b), c| [a, b, c] }, one([[1], 3]) { |(a, b), c| [a, b, c] }, one([[1, 2, 3], 4]) { |(a, b), c| [a, b, c] }
  p one([5, 6]) { |(a, b), c| [a, b, c] }, one([nil, 6]) { |(a, b), c| [a, b, c] }, one(["s", 6]) { |(a, b), c| [a, b, c] }, one(7) { |(a, b), c| [a, b, c] }
  p two([1, i], 2) { |(a, b), c| [a, b, c] }, two(1, [2, 3]) { |a, (b, c)| [a, b, c] }, two([1, 2], [3, 4]) { |(a, b), (c, d)| [a, b, c, d] }
  p one([1, 2]) { |(a, b)| [a, b] }, one([[1, 2], 3]) { |(a, b)| [a, b] }, one([1, [2, [3, i]]]) { |a, (b, (c, d))| [a, b, c, d] }
  p one([1, 2, 3]) { |(a, *b)| [a, b] }, two([1, 2, 3], 4) { |(a, *b), c| [a, b, c] }, two([1, 2, 3], 4) { |(*a, b), c| [a, b, c] }, two([1, 2, 3], 4) { |(a, *, b), c| [a, b, c] }
  p two(Conv.new([1, 2]), 3) { |(a, b), c| [a, b, c] }, one(Conv.new([[1, 2], 3])) { |(a, b), c| [a, b, c] }, two(Sub.new([1, 2]), 3) { |(a, b), c| [a, b, c] }, one(Sub.new([1, 2])) { |a, b| [a, b] }
  p two({ a: 1 }, 2) { |(a, b), c| [a.class, b, c] }, one([1, 2, 3]) { |a, b = 9, *c, d| [a, b, c, d] }, one([1, 2]) { |a, b = 9, *c, d| [a, b, c, d] }, one([1]) { |a, b = 9, *c, d| [a, b, c, d] }
  p one([1, 2, 3]) { |a, | a }, one([1, 2]) { |*a| a }, one([1, 2]) { |a, *b| [a, b] }, one([1, 2]) { |a = 5, b = 6, c = 7| [a, b, c] }, one(1) { |a, b = 6| [a, b] }, none { |a, b = 6| [a, b] }
  p one([1, 2]) { |a = 5| a }, one([1, 2]) { |a; b| [a, b] }, one([[1, 2]]) { |a, k: 1| [a, k] }, one([1, 2]) { |a, b, k: 1| [a, b, k] }
  p kws(1, k: 2) { |a, k: 0| [a, k] }, kws([1, 2], k: 2) { |a, b, k: 0, **o| [a, b, k, o] }, kws(1, k: 2, l: 3) { |a, **o| [a, o.to_a] }, kws(1, k: 2) { |a, h| [a, h.to_a] }
  p one((1..40).to_a) { |a, b, *c| [a, b, c.size] }, one((1..40).to_a) { |a, b| [a, b] }, one([]) { |a, (b, c), d| [a, b, c, d] }
  p({ a: 1, b: [2, 3] }.map { |k, v| [k, v] }, { a: 1 }.each_with_index.map { |(k, v), j| [k, v, j] }, { a: [2, 3] }.map { |k, (v, w)| [k, v, w] }, { a: 1 }.each_with_object([]) { |(k, v), m| m << k << v })
  p [[1, [2, 3]]].each { |a, (b, c)| print a, b, c, " " }.size, [[1, 2], [3, 4]].inject(0) { |s, (a, b)| s + a * b }, [3, 4].each_with_index.to_a.map { |x, j| x * j }
end

# the names of a pattern belong to the block, also in a Proc that lives on
ps = [[1, 2], [3, 4]].each_with_index.map { |(a, b), j| -> { [a, b += 1, j] } }
p ps.map(&:call), ps.map(&:call)
r = proc { |(a, b), c = 7| [a, b, c] }
p r.call([1, 2]), r.call([[1, 2]]), r.call([[1, 2], 5]), r.([3, 4], 5), r.yield([3, 4], 5)
s = lambda { |(a, b), c| [a, b, c] }
p s.call([1, 2], 3), [[[1, 2], 3]].map(&:itself), two([1, 2], 3, &s)
begin
  s.call([1, 2])
rescue ArgumentError => e
  puts e.message
end
n = 0
p one([[1, 2], 3]) { |(a, b), c| n += 1; a = 10; redo if n < 3; [a, b, c, n] }
class DM
  define_method(:dm) { |(a, b), c = 3, *r, k: 4, &q| [a, b, c, r, k, q&.call] }
end
2.times { p DM.new.dm([1, 2]), DM.new.dm([1, 2], 5, 6, k: 7) { 8 }, DM.new.dm(1) }

# a Symbol as the block
2.times do
  p [1, 2].map(&:to_s), %w[a b].map(&:upcase), [[1, 2], [3]].map(&:size), [3, 1].inject(&:+), [nil, 1].map(&:nil?), [1.5].map(&:to_i), two(5, 3, &:-), one("ab", &:length)
  p [DM.new].map(&:class), [Integer].map(&:name), [[1, 2]].each(&:freeze).map(&:frozen?), two([3, 4], 1, &:first), :upcase.to_proc.call("a")
end
def lines(e) = e.backtrace.map { |l| l[/patterns.rb:(\d+)/, 1] }.compact.join(" ")
[-> { [1, -5].map(&:chr) }, -> { [nil].map(&:upcase) }, -> { [1].each(&:puts) }, -> { :upcase.to_proc.call }].each do |f|
  f.call
rescue StandardError => e
  puts e.class, lines(e)
end
class String
  alias old_upcase upcase
  def upcase = "mine"
end
p %w[a b].map(&:upcase)
class String
  alias upcase old_upcase
end
p %w[a b].map(&:upcase)
x = +"q"
def x.upcase = "single"
p [x, "z"].map(&:upcase)
class Mis
  def method_missing(n, *a) = [n, a]
  def respond_to_missing?(*) = true
end
p [Mis.new].map(&:any), two(Mis.new, 4, &:any)
# $~ belongs to the scope of the block
def other(x) = (x =~ /z(.)/; yield(x); $1)
class Calls
  def to_ary = ("inner" =~ /(n+)/; [1, 2])
end
"start" =~ /(t.)/
other("zq") { |v| v }
p $1
other("zq") { |v| v =~ /(q)/ }
p $1
other(["zq"].first) { |(v, w)| w }
p $1
p other("zq") { |v, k: 1| $1 }, $1
p other("zq") { |v = 3, *r| "zz" =~ /(z+)/ }, $1
two(Calls.new, 1) { |(a, b), c| p [a, b, c] }
p $1
