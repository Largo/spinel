# Bodies that run often enough to become bytecode (src/bc.c): each result is the same at every run.
def many(n = 40)
  seen = nil
  n.times do |i|
    r = yield i
    seen = [r] if i == 0
    puts "run #{i} differs: #{r.inspect}, first #{seen[0].inspect}" if r != seen[0]
  end
  p seen[0]
end

class Node
  attr_accessor :v, :nxt
  LIMIT = 3
  module In; DEEP = :deep; end
  def initialize(v, nxt = nil) = (@v = v; @nxt = nxt)
  def limit = [LIMIT, In::DEEP, Node::In::DEEP]
  def memo = @memo ||= [v]
  def off = @memo &&= nil
  def self.make(*a) = new(*a)
  def self.twice(x) = make(make(x).v + x).v
  def nx = nxt&.nxt&.v
end

def kind(x)
  case x
  when Integer, Float then :num
  when "a".."c" then :letter
  when nil then :nil
  when :s, :t then :sym
  when /z/ then return :zed
  else x.class
  end
end

def bare(x)
  case
  when x < 1 then :less
  when x == 1 then :one
  end
end

def splat(x) = case x when *[1, 2] then :low when *[3], 4 then :mid end

def opts(a, b = 2, *r, k: 1, **o) = [a, b, r, k, o]
def pass(*a, **k, &b) = opts(*a, **k, &b)
def give(*a) = yield(*a)
def two = yield(1, k: 2)
def none = yield

def early(list)
  list.each { |x| return x if x > 1 }
  :none
end

def rescued(x)
  begin
    return :ret if x == 0
    raise ArgumentError, "one" if x == 1
    Integer("q") if x == 2
    x
  rescue ArgumentError => e
    e.message[0, 7]
  else
    :else
  ensure
    $log = x
  end
end

def again
  n = 0
  begin
    n += 1
    raise "x" if n < 3
    n
  rescue
    retry
  end
end

def loops
  out = []
  i = 0
  while (i += 1) < 10
    next if i.odd?
    r = while true do break i * 2 if i > 4; i += 1 end
    out << r
    break if out.size > 2
  end
  until i <= 0 do i -= 3 end
  out << i
  j = 0
  begin j += 1 end while j < 3
  out << j
end

def logic(a, b)
  x ||= a
  x &&= b
  h = { k: nil }
  h[:k] ||= x
  h[:k] &&= [h[:k], a || b, a && b, !a]
  h[:n] ||= 0
  h[:n] += 2
  y = y&.size
  z = [1, 2]
  z = z&.push(z.size)
  [x, h, y, z]
end

def order
  log = []
  t = ->(x) { log << x; x }
  (t[1] == t[2]) || t[3]
  [t[4], [t[5], t[6]]]
  [t[7]].push(t[8], &(t[9]; nil))
  nil&.foo(t[:never])
  a = 1
  b = a + (a = 5)
  c = [a, a = 6, a]
  log << b << c
end

def closures
  fs = []
  i = 0
  while i < 3
    x = i
    fs << -> { x += 1 }
    i += 1
  end
  y = 1
  add = proc { y += 1 }
  add.(); add.()
  [fs.map(&:call), y]
end

def lines
  [__LINE__,
   (nil.zap rescue $!.backtrace[0][/:(\d+):/, 1].to_i - __LINE__),
   (yield rescue $!.backtrace_locations.first.lineno)]
end

many { Node.new(1, Node.new(2, Node.new(3))).then { |a| [a.limit, a.memo, a.memo, a.off, a.off, a.nx, a.nxt.nx] } }
many { Node.twice(4) }
many { [1, 2.0, "b", nil, :t, "xz", [], "q"].map { kind(_1) } }
many { [0, 1, 2].map { |x| bare(x) } + [2, 3, 4, 5].map { splat(_1) } }
many { [opts(1), opts(1, 3, 4, k: 5, z: 6), pass(1, k: 2), pass(1, { "k" => 2 }), opts(*[1, 2, 3], **{ k: 9 })] }
many { [give(1, 2) { |a, b| [b, a] }, give([1, 2]) { |a, b| [b, a] }, two { |a, k:| [a, k] }, none { 5 }] }
many { [early([1, 2, 3]), early([])] }
many { (0..3).map { |x| [rescued(x), $log] } }
many { again }
many { loops }
many { [logic(1, 2), logic(nil, 2)] }
many { order }
many { closures }
many { lines { raise "x" } }
many { [3, 1, 2].sort_by { |x| -x }.each_with_index.map { |x, i| x * i }.inject { |a, b| a + b } }
many { [1, 2, 3].each { |x| break x * 10 if x == 2 } }
many { catch(:done) { 5.times { |i| throw :done, i if i == 3 }; :never } }
begin
  none
rescue LocalJumpError => e
  puts e.message
end

puts "-- what an operand changes on the way"
module Outer; N = 2; end
class Swap
  attr_accessor :on, :v
  def initialize(v) = @v = v
  def [](i) = (@on&.call; @v)
  def []=(i, v); @v = v; @on&.call; end
end
def path_sum
  x = 5
  x - (x = Outer)::N
end
def index_target
  other = [100]
  s = a = Swap.new(10)
  s.on = -> { a = other }
  a[0] += 1
  [s.v, other, a.equal?(other)]
end
def index_value
  s = Swap.new(0)
  v = 1
  s.on = -> { v = 2 }
  r = (s[0] = v)
  [r, v, s.v]
end
def sink(&) = :sunk
def block_break(s = true)
  while true
    sink(&(break 7 if s))
  end
  :done
end
def path_break(s = true)
  r = while true do (break 7 if s)::N end
  [r, :done]
end
def block_next(s = true)
  n = 0
  while n < 3
    n += 1
    sink(&(next if s))
  end
  n
end
many { path_sum }
many { index_target }
many { index_value }
many { [block_break, path_break, block_next] }

puts "-- what changes while the bodies stay"
def add(a, b) = a + b
def neg(a) = !a
def get(a) = a[0]
def con = LATER
def who(o) = o.name
LATER = 1
Cat = Struct.new(:name)
class Dog; def name = :dog; end
p many { [add(1, 2), add("a", "b"), add(1.5, 1), neg(nil), get([7]), get("xy"), con, who(Cat.new(:c)), who(Dog.new)] }
class Integer; alias plus +; def +(o) = plus(o).plus(100); end
p add(1, 2)
class Integer; alias + plus; end
p add(1, 2)
Object.send(:remove_const, :LATER)
LATER = 2
p con
class Dog; def name = :wolf; end
d = Dog.new
p who(d)
def d.name = :own
p who(d), who(Dog.new)
class Dog; private def name = :hidden; end
begin; who(Dog.new); rescue NoMethodError => e; puts e.message[/private method .name/]; end
