# gem: nio4r 2.8.1
# The extension's Selector, Monitor and ByteBuffer on pipes and socket pairs.
require "socket"
require "nio"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
# an operation whose error CRuby words with an object's address
def try_class(name)
  yield
  puts "#{name}: nothing raised"
rescue StandardError => e
  puts "#{name}: #{e.class}"
end

p NIO.engine, NIO::ENGINE, NIO.pure?, NIO::VERSION

# ---- selectors ----
p NIO::Selector.backends.include?(:select), NIO::Selector.backends.all?(Symbol)
try("unknown backend") { NIO::Selector.new(:unknown) }
try("backend of another type") { NIO::Selector.new("select") }
selector = NIO::Selector.new
p selector.class, NIO::Selector.backends.include?(selector.backend), selector.closed?, selector.empty?
p selector.select(0), selector.select(0.01)
try("negative timeout") { selector.select(-1) }
try("timeout of another type") { selector.select("soon") }

r, w = IO.pipe
monitor = selector.register(r, :r)
p monitor.class, monitor.io.equal?(r), monitor.interests, monitor.closed?, monitor.selector.equal?(selector)
p selector.empty?, selector.registered?(r), selector.registered?(w)
p monitor.readiness, monitor.readable?, monitor.writable?, monitor.writeable?
try("twice") { selector.register(r, :r) }
try("bad interest") { selector.register(w, :x) }
try("interest of another type") { selector.register(w, 1) }
try("not an IO") { selector.register(Object.new, :r) }
p selector.select(0)
w << "ping"
ready = selector.select(1)
p ready.length, ready[0].equal?(monitor), monitor.readiness, monitor.readable?, monitor.writable?
p r.read_nonblock(4), selector.select(0)
p monitor.value
monitor.value = { "conn" => 1 }
p monitor.value

# several descriptors, both ways
a, b = UNIXSocket.pair
writer = selector.register(w, :w)
both = selector.register(a, :rw)
p selector.select.map(&:readiness).sort, both.readiness, writer.readiness
b << "hello"
w << "more"
seen = selector.select(1).map { |m| [m.io.fileno == r.fileno ? "r" : m.io.fileno == w.fileno ? "w" : "a", m.readiness] }
p seen.sort
order = []
count = selector.select(1) { |m| order << [m.readable?, m.writable?] }
p count, order.length, order.count([true, true]), order.count([false, true]), order.count([true, false])
p selector.select(0) { |m| m }.class

# interests
p both.interests, both.remove_interest(:w), both.interests, both.add_interest(:w), both.remove_interest(:rw), both.interests
p selector.select(0).length
p (both.interests = :r), both.interests
p (both.interests = nil), both.interests
both.interests = :r
try("bad interests=") { both.interests = :rx }
try("bad add_interest") { both.add_interest(:q) }
p a.readpartial(16)

# closing
p monitor.close, monitor.closed?, selector.registered?(r), monitor.selector, monitor.io.equal?(r)
p monitor.close
try("interests of a closed monitor") { monitor.interests = :r }
p selector.deregister(w).equal?(writer), writer.closed?, selector.registered?(w), selector.deregister(w)
p both.close(false), both.closed?, selector.registered?(a)
p selector.deregister(a).equal?(both), selector.empty?

# wakeup: from the same thread, and from another one while select waits
selector.wakeup
p selector.select(1)
r2, w2 = IO.pipe
selector.register(r2, :r)
waker = Thread.new { sleep 0.05; selector.wakeup; :woken }
p selector.select(5), waker.value
feeder = Thread.new { sleep 0.05; w2 << "x"; w2.flush; :fed }
p selector.select(5).map(&:readiness), feeder.value
p r2.read_nonblock(1)
# work goes on in another thread while select waits
steps = 0
worker = Thread.new { 5.times { steps += 1; sleep 0.005 } }
selector.select(0.2)
worker.join
p steps

# an IO of the program's own class
class Wrapped
  def initialize(io) = @io = io
  def to_io = @io
end
wrapped = Wrapped.new(r)
m = selector.register(wrapped, :r)
p m.io.equal?(wrapped), selector.registered?(wrapped)
p selector.select(1).map { |x| x.io.class }.uniq
m.close

# a peer that goes away makes its end readable
c, d = UNIXSocket.pair
m = selector.register(c, :r)
d.close
p selector.select(1).map(&:readiness), c.read
m.close

# registered from a block of select, and closed there
e, f = UNIXSocket.pair
m = selector.register(e, :r)
f << "1"
n = selector.select(1) do |ready_one|
  ready_one.io.readpartial(1)
  ready_one.value = :done
end
p n, m.value
selector.select(0) { |x| p x }
f << "2"
p selector.select(1) { |x| selector.close }
p selector.closed?
try("select when closed") { selector.select(0) }
try("register when closed") { selector.register(e, :r) }
try("wakeup when closed") { selector.wakeup }
try("backend when closed") { selector.backend }
p selector.close

# a raise from the block passes through, and the selector goes on
s = NIO::Selector.new
g, h = UNIXSocket.pair
s.register(g, :rw)
try("raise in select") { s.select(1) { raise ArgumentError, "from the block" } }
p s.select(1).length
p [s].each { |x| break x.select(1) { |y| break y.readiness } }
NIO::Selector.backends.each do |name|
  one = begin
    NIO::Selector.new(name)
  rescue IOError
    next
  end
  one.register(g, :w)
  x = one.select(1).map(&:readiness)
  puts "#{name}: #{x}" if name == :select || name == :poll || name == :epoll
  one.close
end
s.close

# many descriptors
pairs = Array.new(40) { UNIXSocket.pair }
s = NIO::Selector.new
monitors = pairs.map.with_index { |(x, _), i| s.register(x, :r).tap { |y| y.value = i } }
pairs.each_with_index { |(_, y), i| y << "n#{i}" if i.even? }
got = []
got.concat(s.select(1).map(&:value)) while got.uniq.length < 20
p got.uniq.sort == (0...40).select(&:even?), monitors.length
p s.select(1).map { |y| y.io.readpartial(8) }.sort.first(3)
p s.select(0)
s.close
pairs.flatten.each(&:close)

# TCP: accept and answer, as a server's loop does
server = TCPServer.new("127.0.0.1", 0)
s = NIO::Selector.new
s.register(server, :r)
client = TCPSocket.new("127.0.0.1", server.addr[1])
client << "GET\n"
log = []
until log.length == 3
  s.select(2) do |y|
    if y.io.equal?(server)
      conn = server.accept
      log << :accepted
      s.register(conn, :r)
    else
      line = y.io.gets
      if line
        log << line
        y.io << "OK #{line}"
        client.close_write
      else
        log << :eof
        y.close
        y.io.close
      end
    end
  end
end
p log, client.read
s.close
server.close

# ---- byte buffers ----
B = NIO::ByteBuffer
buf = B.new(16)
p buf.capacity, buf.size, buf.position, buf.limit, buf.remaining, buf.full?
p (buf << "Hello").equal?(buf), buf.position, buf.remaining
buf << "\xff\x00".b
p buf.position, buf[0], buf[5], buf[6], buf[15]
p buf.flip.equal?(buf), buf.position, buf.limit, buf.remaining
p buf.get(2), buf.position, buf.get, buf.get(0), buf.remaining, buf.full?
try("get past the end") { buf.get(1) }
p buf.rewind.position, buf.get(5).encoding
try("negative get") { buf.get(-1) }
buf.rewind
buf.get(1)
p buf.mark.equal?(buf), buf.get(2), buf.reset.position, buf.get(3)
buf.compact
p buf.position, buf.limit
try("reset after compact") { buf.reset.position }
buf.clear
try("mark unset") { buf.reset }
p buf.position, buf.limit, buf[0]
buf.position = 4
p buf.position
buf.limit = 10
p buf.limit, buf.remaining
try("position over the limit") { buf.position = 11 }
try("negative position") { buf.position = -1 }
try("limit over the capacity") { buf.limit = 17 }
try("negative limit") { buf.limit = -1 }
buf.limit = 2
p buf.position, buf.limit
buf.clear
try("too much") { buf << "x" * 17 }
try("not a string") { buf << 5 }
try("index over the limit") { buf[16] }
try("negative index") { buf[-1] }
try("negative capacity") { B.new(-1) }
try("capacity of another type") { B.new("9") }
buf << "abc"
buf.flip
seen = []
p buf.each { |x| seen << x }.equal?(buf), seen, buf.map { |x| x + 1 }, buf.to_a, buf.include?(97), buf.first(2)
try("each without a block") { buf.each }
puts buf.inspect.sub(/0x\h+/, "0x")
p B.ancestors.include?(Enumerable), B::OverflowError.superclass, B::UnderflowError.superclass, B::MarkUnsetError.superclass

# from and to descriptors
r3, w3 = IO.pipe
buf = B.new(8)
p buf.read_from(r3)
w3 << "0123456789"
w3.flush
p buf.read_from(r3), buf.full?
try("read into a full buffer") { buf.read_from(r3) }
buf.flip
p buf.get, buf.clear.read_from(r3), buf.flip.get
x, y = UNIXSocket.pair
buf.clear
buf << "to y"
p buf.flip.write_to(Wrapped.new(x)), buf.remaining, y.readpartial(10)
try("nothing to write") { buf.write_to(x) }
try("read from no IO") { buf.clear.read_from(3) }
y.close
buf.clear
buf << "z"
buf.flip
try_class("write to a closed peer") { buf.write_to(x) }
p buf.clear.read_from(x)
x.close
try("closed IO") { buf.read_from(x) }

# buffers and selectors made and dropped
200.times { |i| b1 = B.new(100 + i); b1 << "x" * i; b1.flip; raise "wrong" unless b1.get.length == i }
20.times { NIO::Selector.new.close }
GC.start
p :done
