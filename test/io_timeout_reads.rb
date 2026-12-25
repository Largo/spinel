# IO#timeout bounds every read that waits, of a character, a line or to the
# end, with an encoding and without; what was read before stays readable.
def show(label)
  r = begin
    yield
  rescue Exception => e
    [e.class, e.message]
  end
  puts "#{label}: #{r.inspect}"
end
def pipe(enc)
  r, w = IO.pipe
  r.set_encoding(*enc) if enc
  r.timeout = 0.05
  w.write "a"
  yield r, w
  w.close
  r.close
end
[nil, ["ISO-8859-1", "UTF-8"], ["ISO-8859-1"]].each do |enc|
  p enc
  pipe(enc) { |r, w| show("read") { r.read }; w.write "q"; show("after") { r.getc } }
  pipe(enc) { |r, w| show("gets") { r.gets }; w.write "q\n"; show("after") { r.gets } }
  pipe(enc) { |r, w| show("getc") { r.getc }; show("getc") { r.getc } }
  pipe(enc) { |r, w| show("getbyte") { r.getbyte }; show("getbyte") { r.getbyte } }
  pipe(enc) { |r, w| show("read n") { r.read(3) }; w.write "q"; show("after") { r.getc } }
  pipe(enc) { |r, w| r.getc; show("eof?") { r.eof? } }
  pipe(enc) { |r, w| show("each_char") { r.each_char { |c| p c } } }
  pipe(enc) { |r, w| show("readlines") { r.readlines } }
  pipe(enc) { |r, w| show("gets limit") { r.gets(5) } }
end

# readpartial and sysread wait on past the timeout
%w[readpartial sysread].each do |m|
  r, w = IO.pipe
  r.timeout = 0.05
  late = Thread.new { sleep 0.2; w.write "late"; w.close }
  show(m) { r.public_send(m, 3) }
  late.join
  r.close
end

# an accept and a recv end at it, with words of their own
require "socket"
server = TCPServer.new("127.0.0.1", 0)
server.timeout = 0.05
show("accept") { server.accept }
client = TCPSocket.new("127.0.0.1", server.addr[1])
peer = server.accept
peer.timeout = 0.05
show("recv") { peer.recv(2) }
show("gets") { peer.gets }
client.write "hi"
client.close
sleep 0.05
show("recv") { peer.recv(5) }
peer.close
server.close
