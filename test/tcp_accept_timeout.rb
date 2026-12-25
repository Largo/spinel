# IO#timeout of a server bounds each accept, also of one that another
# acceptor took the connection from.
require "socket"
server = TCPServer.new("127.0.0.1", 0)
server.timeout = 0.3
begin
  server.accept
rescue IO::TimeoutError => e
  p e.message
end
seen = Queue.new
threads = 3.times.map do
  Thread.new do
    begin
      s = server.accept
      seen << "accepted"
      s.close
    rescue IO::TimeoutError
      seen << "timeout"
    end
  end
end
sleep 0.05
c = TCPSocket.new("127.0.0.1", server.addr[1])
threads.each(&:join)
p 3.times.map { seen.pop }.sort
c.close
# and none waits on
server.timeout = nil
t = Thread.new { s = server.accept; s.puts "late"; s.close }
sleep 0.05
c = TCPSocket.new("127.0.0.1", server.addr[1])
p c.gets
c.close
t.join
server.close
