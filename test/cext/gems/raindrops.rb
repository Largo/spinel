# gem: raindrops 0.20.1
# Raindrops' counters in shared memory, on their own, over a file and between processes, TCP_Info of real connections,
# and the listener statistics Raindrops::Linux reads. Not here: Raindrops::Struct and what uses it (Middleware), which
# class_eval a string made at run time, and tcp_listener_stats with a socket of its own (Raindrops::InetDiagSocket, a
# C extension's subclass of Socket).
require "raindrops"
require "socket"
require "tempfile"
require "tmpdir"
require "etc"

def attempt(what)
  puts "#{what}: #{yield.inspect}"
rescue StandardError => e
  puts "#{what}: #{e.class}: #{e.message}"
end

# The constants of the machine, which the extension's Init asked for.
p Raindrops::MAX
p Raindrops::PAGE_SIZE == Etc.sysconf(Etc::SC_PAGESIZE), Raindrops::PAGE_SIZE % Raindrops::SIZE
p Raindrops::SIZE.positive?, Raindrops::SIZE < Raindrops::PAGE_SIZE

rd = Raindrops.new(4)
p rd.class, rd.size, rd.capa >= rd.size, rd.capa == Raindrops::PAGE_SIZE / Raindrops::SIZE
p rd.to_ary, rd.to_io
p rd.incr(0), rd.incr(0), rd.incr(3, 6), rd.decr(3), rd.decr(3, 2), rd.to_ary
p((rd[1] = 456), rd[1], rd.to_ary)
rd[2] = Raindrops::MAX
p rd[2], rd.incr(2), rd.decr(2)
a, b, c, d = rd
p a, b, c, d

attempt("incr past the end") { rd.incr(4) }
attempt("incr of -1") { rd.incr(-1) }
attempt("[] past the end") { rd[1 << 20] }
attempt("[]= past the end") { rd[4] = 1 }
attempt("no arguments") { rd.incr }
attempt("three arguments") { rd.decr(1, 2, 3) }
attempt("a String") { rd[0] = "1" }
attempt("a String's step") { rd.incr(0, "x") }
attempt("size of 0") { Raindrops.new(0) }
attempt("size of nil") { Raindrops.new(nil) }
attempt("again") { rd.send(:initialize, 5); :done }

# A copy is a snapshot in memory of its own.
copy = rd.dup
p copy.incr(0), rd[0], copy.size == rd.size, copy.to_ary.last(3) == rd.to_ary.last(3)
copy = rd.clone
p copy.decr(0), rd[0]

# Sizes: within the page, and past it.
p((rd.size = rd.capa), rd.to_ary.size == rd.capa, rd[rd.capa - 1], rd.incr(rd.capa - 1))
attempt("the capacity") { rd[rd.capa] }
rd.size = 2
p rd.to_ary, rd.size
attempt("[] past a smaller size") { rd[2] }
begin
  was = rd.capa
  rd.size = was + 1
  p rd.capa == was * 2, rd.size == was + 1, rd.to_ary.first(2)
rescue RangeError => e
  p e.message.include?("mremap")
end

big = Raindrops.new(256)
256.times { |i| big[i] = i * i }
p big.to_ary == (0...256).map { |i| i * i }, big.to_ary.sum

p big.evaporate!
attempt("evaporated") { big[0] }
attempt("evaporated twice") { big.evaporate! }

# The counters of a file.
file = Tempfile.new("raindrops")
fd = Raindrops.new(4, io: file, zero: true)
fd[0] = 123
fd[1] = 456
p fd.to_io.equal?(file), fd.to_ary
fd.evaporate!
file.rewind
data = file.read
p data.bytesize == Raindrops::PAGE_SIZE, data.unpack1("L!"), data.byteslice(Raindrops::SIZE, 8).unpack1("L!")
fd = Raindrops.new(4, io: file)
p fd.to_ary
fd = Raindrops.new(4, io: file, zero: true)
p fd.to_ary
file.close!
attempt("an io that is none") { Raindrops.new(1, io: 5) }

# Between processes.
shared = Raindrops.new(2)
5.times do
  pid = fork { shared.incr(1); exit!(0) }
  Process.wait(pid)
end
p shared.to_ary, $?.success?
pid = fork do
  shared.incr(0, 7)
  exit!(shared.evaporate!.nil? ? 0 : 1)
end
Process.wait(pid)
p $?.exitstatus, shared.to_ary

# A connection's state as the kernel has it.
server = TCPServer.new("127.0.0.1", 0)
client = TCPSocket.new("127.0.0.1", server.addr[1])
peer = server.accept
p defined?(Raindrops::TCP)   # (only where the C library's header names every state)
info = Raindrops::TCP_Info.new(client)
p info.class, info.state, Raindrops::TCP_Info.new(server).state
p info.snd_mss.positive?, info.unacked, info.lost, info.retrans, info.total_retrans, info.rto.positive?
client.write("hello")
p peer.readpartial(10)
sleep 0.05
p info.last_data_recv.is_a?(Integer), info.get!(peer).nil? || info.state, info.last_data_recv >= 0, info.rcv_space.positive?
peer.close
sleep 0.05
p Raindrops::TCP_Info.new(client).state
client.close
attempt("a closed socket") { Raindrops::TCP_Info.new(client) }
pair = UNIXSocket.pair
attempt("a UNIX socket") { Raindrops::TCP_Info.new(pair[0]) }
attempt("no socket") { Raindrops::TCP_Info.new(nil) }
pair.each(&:close)

# The listeners of UNIX sockets: a connection not accepted yet is queued.
stats = Raindrops::ListenStats.new(3, 4)
p stats.active, stats.queued, stats.total, stats == Raindrops::ListenStats.new(3, 4)
Dir.mktmpdir("raindrops") do |dir|
  path = File.join(dir, "a.sock")
  unix = UNIXServer.new(path)
  before = Raindrops::Linux.unix_listener_stats([path])
  p before.size, before[path].to_a
  one = UNIXSocket.new(path)
  two = UNIXSocket.new(path)
  p Raindrops::Linux.unix_listener_stats([path])[path].to_a
  one_peer = unix.accept
  now = Raindrops::Linux.unix_listener_stats([path])[path]
  p now.active, now.queued, now.total
  link = File.join(dir, "link.sock")
  File.symlink(path, link)
  both = Raindrops::Linux.unix_listener_stats([link])
  p both.keys.map { |k| File.basename(k) }.sort, both[link].to_a, both[path].to_a
  all = Raindrops::Linux.unix_listener_stats
  p all.key?(path), all[path].total
  [one, two, one_peer, unix].each(&:close)
end
p Raindrops::InetDiagSocket.superclass, Raindrops::InetDiagSocket.ancestors.include?(IO)
attempt("addresses of no kind") { Raindrops::Linux.tcp_listener_stats(5, server) }
attempt("no port") { Raindrops::Linux.tcp_listener_stats("127.0.0.1", server) }
server.close
