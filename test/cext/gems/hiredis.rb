# gem: hiredis 0.6.3
# hiredis: the reader fed by hand, and a connection to a server in a thread of
# this program that answers what the commands ask for.
require "hiredis"
require "hiredis/reader"
require "socket"
require "tmpdir"

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue StandardError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

puts "-- the reader"
p Hiredis::Reader, Hiredis::Connection, Hiredis::VERSION
def replies(text, size = text.bytesize)
  reader = Hiredis::Reader.new
  got = []
  text.b.bytes.each_slice([size, 1].max) do |bytes|
    reader.feed(bytes.pack("C*"))
    while (reply = reader.gets)
      got << reply
    end
  end
  got
end
all = "+OK\r\n:42\r\n:-7\r\n$5\r\nhello\r\n$0\r\n\r\n$6\r\ntw\r\no\n\r\n*3\r\n:1\r\n$1\r\na\r\n*2\r\n+x\r\n:9223372036854775807\r\n*0\r\n"
p replies(all)
[1, 2, 3, 7, 16].each { |size| p replies(all, size) == replies(all) }
reader = Hiredis::Reader.new
p reader.gets, reader.feed("$-1\r\n"), reader.gets, reader.gets
reader.feed("*2\r\n$-1\r\n+a\r\n*-1\r\n")
p reader.gets, reader.gets
reader.feed("-ERR wrong\r\n*2\r\n-ERR inside\r\n+after\r\n")
e = reader.gets
p e.class, e.message
nested = reader.gets
p nested.map(&:class), nested[0].message
reader.feed("+h\u00e9\r\n$3\r\n\u20ac\r\n$2\r\n\xFF\xFE\r\n".b)
3.times { r = reader.gets; p [r, r.encoding, r.valid_encoding?] }
try("not a String") { reader.feed(1) }
broken = Hiredis::Reader.new
broken.feed("nonsense\r\n")
try("a protocol error") { broken.gets }
deep = "*1\r\n" * 6 + ":1\r\n"
p replies(deep)
try("too deep") { replies("*1\r\n" * 9 + ":1\r\n") }
many = Hiredis::Reader.new
many.feed("*1000\r\n" + (0...1000).map { |i| "$#{i.to_s.size}\r\n#{i}\r\n" }.join)
list = many.gets
p list.size, list.sum(&:to_i), list.last
big = "b" * 300_000
half = Hiredis::Reader.new
half.feed("$300000\r\n" + big[0, 100_000])
GC.start
p half.gets
half.feed(big[100_000..] + "\r\n")
p half.gets == big

# A server that knows enough commands of Redis for what is tested.
class Mini
  attr_reader :port, :path

  def initialize(dir)
    @path = File.join(dir, "mini.sock")
    @tcp = TCPServer.new("127.0.0.1", 0)
    @unix = UNIXServer.new(@path)
    @port = @tcp.addr[1]
    @store = {}
    @threads = [@tcp, @unix].map { |server| Thread.new { serve(server) } }
  end

  def serve(server)
    loop { talk(server.accept) }
  rescue IOError, SystemCallError
    nil
  end

  def read_command(io)
    head = io.gets or return
    Array.new(head[1..].to_i) do
      size = io.gets[1..].to_i
      io.read(size + 2)[0, size]
    end
  end

  def bulk(text) = text ? "$#{text.bytesize}\r\n#{text}\r\n" : "$-1\r\n"

  def talk(io)
    while (command = read_command(io))
      name, *args = command
      case name.downcase
      when "ping" then io.write("+PONG\r\n")
      when "set" then @store[args[0]] = args[1]; io.write("+OK\r\n")
      when "get" then io.write(bulk(@store[args[0]]))
      when "echo" then io.write(bulk(args[0]))
      when "count" then io.write(":#{args.sum(&:bytesize)}\r\n")
      when "list" then io.write("*#{args.size}\r\n" + args.map { |a| bulk(a) }.join)
      when "slow" then io.write("$4\r\nsl"); io.flush; sleep 0.05; io.write("ow\r\n")
      when "wait" then sleep 0.3
      when "bye" then break
      when "junk" then io.write("?what\r\n")
      else io.write("-ERR unknown command '#{name}'\r\n")
      end
    end
  ensure
    io.close
  end

  def close
    [@tcp, @unix].each(&:close)
    @threads.each(&:join)
  end
end

Dir.mktmpdir do |dir|
  mini = Mini.new(dir)

  puts "-- not connected"
  c = Hiredis::Connection.new
  p c.connected?
  try("read") { c.read }
  try("write") { c.write(["PING"]) }
  try("flush") { c.flush }
  try("fileno") { c.fileno }
  try("disconnect") { c.disconnect }
  try("no arguments") { c.connect }
  try("a timeout of 0") { c.connect("127.0.0.1", mini.port, 0) }
  try("a negative timeout") { c.timeout = -1 }
  try("not a port") { c.connect("127.0.0.1", "x") }
  try("refused") { c.connect("127.0.0.1", 1) }
  try("no such socket") { c.connect_unix(File.join(dir, "none")) }
  p c.connected?

  puts "-- connected"
  { "TCP" => proc { c.connect("127.0.0.1", mini.port) }, "UNIX" => proc { c.connect_unix(mini.path, 500_000) } }.each do |name, connect|
    puts name
    p connect.call, c.connected?, c.fileno.class
    c.write(["PING"])
    p c.read
    c.write([:set, "key", 12.5])
    c.write(["get", "key"])
    c.write(["get", "nothing"])
    c.write(["count", "a", "bc", "def"])
    p c.flush
    p Array.new(4) { c.read }
    command = ["list", 1, :two, nil, "th\0ree", "f\u00fcnf"]
    c.write(command)
    p command, c.read
    c.write(["bogus"])
    e = c.read
    p e.class, e.message
    c.write(["slow"])
    p c.read
    large = "x" * 1_000_000
    c.write(["echo", large])
    p c.read == large
    try("not an Array") { c.write("PING") }
    p c.sock.class, c.sock.equal?(c.sock)
    # disconnect closes the descriptor that this Socket owns too: collected later,
    # it closed the next connection's, under CRuby as well.
    c.sock.autoclose = false
    p c.sock.autoclose?
    p c.disconnect, c.connected?
  end

  puts "-- many commands at once"
  c.connect("127.0.0.1", mini.port)
  500.times { |i| c.write(["echo", "n#{i}"]) }
  p Array.new(500) { c.read }.last(2)

  puts "-- timeouts and lost connections"
  c.timeout = 20_000
  c.write(["wait"])
  try("nothing comes") { c.read }
  p c.connected?
  c.disconnect
  c.timeout = 0
  c.connect("127.0.0.1", mini.port)
  c.write(["bye"])
  try("closed") { c.read }
  p c.connected?
  c.connect("127.0.0.1", mini.port)
  c.write(["junk"])
  try("a protocol error") { c.read }
  p c.connected?

  puts "-- a thread that reads while others work"
  c.connect("127.0.0.1", mini.port)
  c.write(["slow"])
  worked = 0
  worker = Thread.new { 100.times { worked += 1; Thread.pass } }
  p c.read
  worker.join
  p worked
  c.disconnect
  mini.close
end
