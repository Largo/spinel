# Socket.tcp with its limits, and the block form, which closes the socket.
require "socket"
server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]
socket = Socket.tcp("127.0.0.1", port, connect_timeout: 2, resolv_timeout: 1)
peer = server.accept
peer.write "hi"
peer.close
p socket.class, socket.read
socket.close
kept = nil
p Socket.tcp("127.0.0.1", port, connect_timeout: nil) { |s| kept = s; s.closed? }, kept.closed?
server.close
begin
  Socket.tcp("127.0.0.1", port, connect_timeout: 1)
rescue SystemCallError => e
  p e.class
end
