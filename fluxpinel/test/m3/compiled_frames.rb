# The frames that a raise, a throw, a break or a return leaves: what a
# backtrace, caller and ensure say of them, and the frames that go on.

def lines(e) = e.backtrace.map { |l| l[/\d+:in .*/] }
def show(w)
  yield
rescue Exception => e
  puts "#{w}: #{e.class}: #{e.message}", lines(e)
end

class Tower
  def initialize(n) = @n = n
  def down(k) = k.zero? ? top : down(k - 1)
  def top = raise(ArgumentError, "at the top")
  def each_down(k)
    [k].each { |x| x.zero? ? top : each_down(x - 1) }
  end
  def mapped(k) = (1..2).map { |x| x == 2 ? down(k) : x }
  def self.build(k) = new(k).down(k)
  def guarded(k)
    down(k)
  ensure
    @seen = caller(0).map { |l| l[/\d+:in .*/] }
  end
  def rescued(k)
    down(k)
  rescue ArgumentError => e
    [lines_of(e), caller(0)[0][/\d+:in .*/]]
  end
  def lines_of(e) = e.backtrace.size
  def again(k)
    down(k)
  rescue ArgumentError
    raise TypeError, "again"
  end
  attr_reader :seen
end

3.times do |i|
  t = Tower.new(i)
  show("down") { t.down(2) }
  show("each") { t.each_down(1) }
  show("map") { t.mapped(1) }
  show("self") { Tower.build(1) }
  show("ensure") { t.guarded(1) }
  puts t.seen
  p t.rescued(3)
  show("again") { t.again(1) }
end

# a raise in a builtin method that a block of the program is in
def convert(x) = Integer(x)
def converts(a) = a.map { |x| convert(x) }
3.times do
  show("Integer") { converts(%w[1 2 x]) }
  show("fetch") { { a: 1 }.fetch(:b) }
  show("fetch in a method") { [1].each { |x| { a: x }.fetch(:b) } }
  show("sort") { [3, 1, 2].sort_by { |x| x == 1 ? convert("q") : x } }
  show("inject") { [3, 1, 2].inject { |a, x| convert("q#{a}#{x}") } }
end

# the frames below go on after a throw, a break, a next and a return
def thrower(k) = k.zero? ? throw(:out, caller(0).size) : thrower(k - 1)
def catcher(k)
  got = catch(:out) { thrower(k); :no }
  [got, caller(0).size, __method__]
end
def breaker(a) = a.each { |x| [1, 2].each { |y| return [x, y] if y == 2 } }
def breaks(a)
  r = a.each { |x| break x * 2 if x > 1 }
  [r, caller(0)[0][/\d+:in .*/]]
end
5.times do
  p catcher(4), breaker([5, 6]), breaks([1, 2, 3])
  show("after") { catcher(3); breaker([1]); raise "after" }
end

# a raise that a builtin method takes, and what the frame does then
class Quiet
  def respond_to_missing?(n, all) = raise(NameError, "missing")
  def ==(o) = raise("compared")
  def to_str = raise(TypeError, "no String")
end
def quiet(q)
  a = (Integer("z") rescue 1)
  b = (q == 1 rescue 2)
  c = (Float("z", exception: false))
  d = (File.join("a", q) rescue 3)
  [a, b, c, d, caller(0)[0][/\d+:in .*/]]
end
4.times { p quiet(Quiet.new) }

# caller_locations and binding from a frame whose callees raised
def places(n)
  begin
    Tower.new(1).down(n)
  rescue ArgumentError
    here = caller_locations(0, 2)
  end
  here.map { |l| [l.lineno, l.label, l.base_label] } << binding.local_variables
end
3.times { p places(2) }

# fibers and threads have frames of their own
def yields(k) = k.zero? ? Fiber.yield(caller(0).size) : yields(k - 1)
f = Fiber.new { 3.times { |i| yields(i) }; Tower.new(0).down(1) }
p f.resume, f.resume, f.resume
show("fiber") { f.resume }
e = Enumerator.new { |y| y << 1; Tower.new(0).down(1) }
p e.next
begin
  e.next
rescue ArgumentError => x
  puts lines(x).first(3)
end
th = Thread.new { Thread.current.report_on_exception = false; Tower.new(0).down(2) }
show("thread") { th.join }

# TracePoint sees the raise, and the frame goes on
seen = []
tp = TracePoint.new(:raise) { |x| seen << [x.lineno, x.method_id, x.raised_exception.message] }
tp.enable { 2.times { Tower.new(0).rescued(1) } }
p seen
p Tower.new(0).rescued(1)

# a Proc keeps a frame that a raise left
def kept(n)
  x = n
  pr = -> { x += 1 }
  $kept = pr
  Tower.new(0).down(n)
end
3.times { |i| (kept(i) rescue p($!.message)); p $kept.call, $kept.call }

# eval and define_method in between
class Tower
  define_method(:defined) { |k| down(k) }
  class_eval "def texted(k)\n  defined(k)\nend", "text.rb", 10
end
3.times do
  show("defined") { Tower.new(1).defined(1) }
  begin
    Tower.new(1).texted(1)
  rescue => e
    puts e.backtrace.map { |l| l.sub(/.*\//, "") }
  end
  begin
    eval("Tower.new(1).down(0)", binding, "text2.rb", 7)
  rescue => e
    puts lines(e).first(2), e.backtrace[2][/\w+\.rb:\d+/]
  end
end
