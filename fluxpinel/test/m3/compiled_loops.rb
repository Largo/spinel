# Compiled code: sum, count and Array.new with a block, and an each of nothing.

def show(*a) = puts(a.map { |x| x.inspect }.join(" "))
def t; yield; rescue => e; puts e.class, e.message, e.backtrace[0][/\d+(?=:in)/]; end
def su(a) = a.sum { |x| x }
def su2(a) = a.sum { |x, y| y.to_i }
def co(a) = a.count { |x| x }
def co2(a) = a.count { |x, y| y }
def an(n) = Array.new(n) { |i| i * i }
def an2(n) = Array.new(n) { |i, j| [i, j] }
def an3(n) = Array.new(n) { _1.to_s }
def ab(n) = Array.new(n) { |i| break i if i == 3; next 0 if i == 1; i }
def ar(n) = Array.new(n) { |i| return [:r, i] if i == 3; -> { i } }
def ea(a) = a.each { |x| p x }
def ei(a) = a.each_with_index { |x, i| p [x, i] }
A = [[1, 2, 3], [], [1, 2.5, 3], [0.1, 0.2, 0.3], [1, 2, 0.1, 0.2, 0.3, 3], [-0.0], [0, -0.0], [2**62, 2**62, 1], [2**70, 1, 0.5], [1r, 2, 0.5], [1, 2i], [1e100, 1, -1e100], [Float::INFINITY, 1], [Float::NAN]]
100.times do |i|
  r = A.map { |a| su(a) }
  q = [su2([[1, 2], [3, 4], 5]), co([1, nil, false, 3]), co([]), co2([[1, 2], [3], [1, nil]]), an(5), an(0), an2(2), an3(3), ab(3), ab(5), ar(5), ar(3).map(&:call)]
  show(*r, *q) if i % 99 == 0
  x = ea([]); y = ei([])
  show x, y, x.equal?(y) if i % 99 == 0
end
ea([1]); ei([1])
t { su([1, "a"]) }
t { su(["a", "b"]) }
t { su([1, 2, nil]) }
t { an(-1) }
t { an(nil) }

t { Array.new(3) { |i| raise "x#{i}" if i == 1 } }
t { [1, 2].sum { |i| raise "s" if i == 2; 1 } }
t { [1, 2].count { |i| raise "c" if i == 2 } }
class Vec; attr_reader :a; def initialize(a) = @a = a; def +(o) = Vec.new(@a + (o.is_a?(Vec) ? o.a : o)); def coerce(o) = [Vec.new(o), self]; end
100.times { |i| r = su([Vec.new(1), Vec.new(2), 3]).a; show r if i % 99 == 0 }
def big(n) = (s = 0; Array.new(n) { |i| s += i }; s)
show big(100_000), an(1000).sum, an(1000).size
$procs = []
def cap(a) = a.sum { |x| $procs << -> { x }; x }
40.times { cap([1, 2, 3]) }
show $procs.map(&:call).sum, $procs.size
def fl(a) = a.sum { |x| x * 0.1 }
100.times { |i| show fl([1, 2, 3, 4]) if i % 99 == 0; fl([1, 2]) }
class Array; alias os sum; def sum(*a) = block_given? ? :mine : os(*a); end
show su([1, 2])
class Array; remove_method :sum; end
show su([1, 2]) rescue show $!.class
class Array; alias sum os; end
show su([1, 2])
class << Array; def new(n) = [:own, n]; end
show an(3)
class << Array; remove_method :new; end
show an(3)
class Class; alias on new; def new(*a, &b) = self == Array ? [:cls] : on(*a, &b); end
show an(3)
class Class; remove_method :new; alias new on; end
show an(3)
class Sub < Array; end
def sn(k) = k.new(2) { |i| i + 1 }
show sn(Array), sn(Sub), sn(Sub).class
50.times { sn(Array); sn(Sub) }
show sn(Array), sn(Sub), sn(Sub).class
x = Array.new(3) { |i| Array.new(i) { |j| i * j } }
show x
def thr = catch(:a) { Array.new(3) { |i| throw :a, i if i == 2 } }
100.times { |i| show thr if i % 99 == 0; thr }
