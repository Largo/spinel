# The frame stack of a freed fiber serves a new one: a Proc made in the old
# one finds that its method has ended, and memory stays level.

def from_fiber(how)
  Fiber.new do
    m = lambda { |k| k == :next ? proc { next 5 } : proc { |x| x * 2 } }
    m.call(how)
  end.resume
end

def returns
  Fiber.new { proc { return 1 } }.resume
end

def in_method = Enumerator.new { |y| y << proc { return 7 } }.next

def deep(n, &b) = n.zero? ? b.call : deep(n - 1, &b)

olds = 20.times.map { returns } + 20.times.map { in_method }
def fibers(n)
  n.times do |i|
    e = [i, i + 1].each
    raise "wrong" unless e.next == i && e.next == i + 1
    f = Fiber.new { deep(i % 40) { Fiber.yield i; :never } }   # one that never ends
    raise "wrong" unless f.resume == i
  end
end
3.times { fibers(200); GC.start }
errs = olds.map do |pr|
  pr.call
  :none
rescue LocalJumpError => e
  e.message
end
puts errs.uniq.inspect, from_fiber(:next).call, from_fiber(:x).call(4)

# in a fiber that runs on a stack that served others
r = Fiber.new do
  deep(600) { from_fiber(:x).call(21) }
end.resume
p r

# a backtrace in a fiber, and of a thread
f = Fiber.new do
  deep(2) { raise "in fiber" }
end
begin
  f.resume
rescue => e
  puts e.message, e.backtrace.grep(/deep/).size
end
t = Thread.new { deep(3) { Thread.stop } }
sleep 0.01 until t.stop?
3.times { fibers(50); GC.start }
puts t.backtrace.grep(/deep/).size
t.run
t.join

# level memory: fibers, singleton classes and exceptions with ivars
class Failed < StandardError
  def initialize(n) = (@n = "x" * n; super("failed"))
end
module Extra
  def extra = 1
end
def rss = File.exist?("/proc/self/statm") ? File.read("/proc/self/statm").split[1].to_i * 4096 : 0
def load_all(n)
  fibers(n)
  n.times do
    o = Object.new.extend(Extra)
    o.define_singleton_method(:me) { o }
    o.instance_variable_set(:@s, "y" * 5000)
    raise Failed, 5000
  rescue Failed
  end
  GC.start
end
2.times { load_all(1500) }
before = rss
4.times { load_all(1500) }
# (this interpreter's: the reference's own memory is not what is tested)
puts "level: #{RUBY_ENGINE == "ruby" || rss - before < 20_000_000}"
