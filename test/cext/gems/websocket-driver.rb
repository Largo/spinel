# gem: websocket-driver 0.9.2
# gem: websocket-extensions 0.3.0
# gem: base64 0.3.0
# websocket-driver's mask function in C and the driver itself: the handshakes of both sides, the frames that arrive,
# the drafts and errors. Not here: a frame Hybi sends (a text, a ping, the answer to one, a close and every error after
# the handshake), whose send_frame appends to a String literal, which is frozen in a compiled program.
require "websocket/driver"

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

puts "-- the mask"
key = [1, 2, 3, 4].pack("C*")
masked = WebSocket::Mask.mask("Hello".b, key)
p masked, masked.encoding, WebSocket::Mask.mask(masked, key)
p WebSocket::Mask.mask("", key), WebSocket::Mask.mask("as it is", nil), WebSocket::Mask.mask("three", "abc")
[0, 1, 3, 4, 5, 7, 8, 125, 126, 65_535, 65_536, 200_001].each do |size|
  data = Array.new(size) { |i| (i * 31) & 255 }.pack("C*")
  twice = WebSocket::Mask.mask(WebSocket::Mask.mask(data, "\xF0\x0F\xAA\x55".b), "\xF0\x0F\xAA\x55".b)
  print twice == data, " "
end
puts
p WebSocket::Mask.respond_to?(:mask)

# What the driver writes goes to `sent`.
class Wire
  attr_reader :url, :sent

  def initialize(url = nil)
    @url = url
    @sent = []
  end

  def write(data)
    @sent << data.dup
  end

  def take
    all = @sent.map(&:b).join
    @sent.clear
    all
  end
end

class RackWire < Wire
  attr_reader :env

  def initialize(url, env)
    super(url)
    @env = env
  end
end

def listen(driver, log)
  driver.on(:connect) { |_event| log << :connect }
  driver.on(:open) { |_event| log << [:open, driver.protocol, driver.version] }
  driver.on(:message) { |event| log << [:message, event.data] }
  driver.on(:ping) { |event| log << [:ping, event.data] }
  driver.on(:pong) { |event| log << [:pong, event.data] }
  driver.on(:error) { |error| log << [error.class, error.message] }
  driver.on(:close) { |event| log << [:close, event.code, event.reason] }
  driver
end

REQUEST = {
  "REQUEST_METHOD" => "GET", "HTTP_CONNECTION" => "keep-alive, Upgrade", "HTTP_UPGRADE" => "websocket",
  "HTTP_HOST" => "example.com", "HTTP_ORIGIN" => "http://example.com",
  "HTTP_SEC_WEBSOCKET_KEY" => "dGhlIHNhbXBsZSBub25jZQ==", "HTTP_SEC_WEBSOCKET_VERSION" => "13"
}.freeze

def rack(changes = {}, options = {}, log = [])
  env = REQUEST.merge(changes).compact
  wire = RackWire.new("ws://example.com/chat", env)
  driver = listen(WebSocket::Driver.rack(wire, options), log)
  [driver, wire, log]
end

def client_frame(first, payload, mask = "\x11\x22\x33\x44".b)
  size = payload.bytesize
  head = if size <= 125 then [first, 0x80 | size].pack("CC")
         elsif size <= 65_535 then [first, 0x80 | 126, size].pack("CCS>")
         else [first, 0x80 | 127, size].pack("CCQ>")
         end
  head + mask + WebSocket::Mask.mask(payload.b, mask)
end

puts "-- a handshake from a Rack env"
driver, wire, log = rack
p driver.class, driver.version, driver.state, driver.ready_state
p WebSocket::Driver.websocket?(wire.env), WebSocket::Driver::Hybi.generate_accept("dGhlIHNhbXBsZSBub25jZQ==")
p driver.set_header("X-Extra", " yes ")
p driver.start, driver.state, driver.start
puts wire.sent.first
p wire.sent.size, log
p driver.set_header("X-Late", "no")
wire.take

puts "-- frames to the server"
driver.parse(client_frame(0x81, "héllo"))
p log.last, log.last[1].encoding
driver.parse(client_frame(0x82, "\x00\xFF\x7F".b))
p log.last, log.last[1].encoding
driver.parse(client_frame(0x81, ""))
p log.last
driver.parse(client_frame(0x01, "one "))
driver.parse(client_frame(0x8A, "pong in between"))
driver.parse(client_frame(0x00, "two "))
driver.parse(client_frame(0x80, "three"))
p log.last(2), wire.take
[126, 200, 65_535, 65_536, 70_000].each do |size|
  driver.parse(client_frame(0x82, "z" * size))
  p [size, log.last[1].bytesize, log.last[1].count("z")]
end
log.clear
(client_frame(0x81, "a byte") + client_frame(0x8A, "at a") + client_frame(0x82, "time")).each_char { |byte| driver.parse(byte) }
p log, wire.take

puts "-- handshakes that are refused"
{ "method" => { "REQUEST_METHOD" => "POST" }, "upgrade" => { "HTTP_UPGRADE" => nil }, "connection" => { "HTTP_CONNECTION" => "close" },
  "version" => { "HTTP_SEC_WEBSOCKET_VERSION" => "12" }, "key" => { "HTTP_SEC_WEBSOCKET_KEY" => nil } }.each do |name, change|
  one, out, seen = rack(change)
  p [name, one.start, out.take, seen, one.state]
end
try("unknown option") { rack({}, { no_such: 1 }) }
try("binary format") { rack({}, { binary_data_format: :hex }) }

puts "-- protocols and formats"
one, out, seen = rack({ "HTTP_SEC_WEBSOCKET_PROTOCOL" => "foo, bar, xmpp" }, { protocols: %w[xmpp bar], binary_data_format: :array })
one.start
p one.protocol, out.take.lines.grep(/Protocol:/)
one.parse(client_frame(0x82, "\x01\x02\xFF".b))
p seen.last
one, = rack({ "HTTP_SEC_WEBSOCKET_PROTOCOL" => "foo" }, { protocols: "bar , foo" })
p one.protocol

puts "-- a client and a server"
class Pair
  attr_reader :client, :server, :log, :far, :near

  def initialize(url, client_options = {}, server_options = {})
    @log = []
    @near = Wire.new(url)
    @far = Wire.new
    @client = listen(WebSocket::Driver.client(@near, client_options), @log)
    @server = listen(WebSocket::Driver.server(@far, server_options), @log)
  end

  def run
    loop do
      up = @near.take
      down = @far.take
      break if up.empty? && down.empty?
      @server.parse(up) unless up.empty?
      @client.parse(down) unless down.empty?
    end
  end

  def flush
    seen = @log.dup
    @log.clear
    seen
  end
end

pair = Pair.new("ws://user:pass@localhost:8080/path?q=1", { protocols: ["chat"] }, { protocols: ["chat"] })
pair.server.on(:connect) do |_event|
  p pair.server.env.reject { |name, _| name =~ /KEY|rack/ }, pair.server.url
  pair.server.start if WebSocket::Driver.websocket?(pair.server.env)
end
p pair.client.state, pair.client.set_header("X-Client", "1"), pair.client.start, pair.client.state, pair.client.start
p pair.near.sent.first.sub(/Key: .*/, "Key: ?")
pair.run
p pair.client.status, pair.client.headers["upgrade"], pair.client.headers.to_h.keys, pair.client.state, pair.server.state
p pair.flush
pair.client.parse("\x81\x05hello".b + "\x02\x02\x01\x02\x80\x01\x03".b + "\x82\x7E\x01\x00".b + "b".b * 256)
p pair.flush.map { |event| [event[0], event[1].bytesize, event[1][0, 5]] }
100.times { |i| pair.client.parse([0x81, 126, i * 3].pack("CCS>") + "m#{i % 10}." * i) }
sizes = pair.flush.map { |event| event[1].size }
p sizes.size, sizes.sum

puts "-- answers a client refuses"
def answer(changes, options = {})
  wire = Wire.new("ws://localhost/")
  log = []
  client = listen(WebSocket::Driver.client(wire, options), log)
  client.start
  key = wire.take[/Key: (.*)\r/, 1]
  headers = { "Upgrade" => "websocket", "Connection" => "Upgrade", "Sec-WebSocket-Accept" => WebSocket::Driver::Hybi.generate_accept(key) }.merge(changes)
  status = headers.delete("status") || "HTTP/1.1 101 Switching Protocols"
  client.parse("#{status}\r\n#{headers.compact.map { |name, value| "#{name}: #{value}\r\n" }.join}\r\n")
  p [log, client.state, client.status]
end
answer({})
answer({ "status" => "HTTP/1.1 404 Not Found" })
answer({ "status" => "nonsense" })
answer({ "Upgrade" => nil })
answer({ "Upgrade" => "h2c" })
answer({ "Connection" => nil })
answer({ "Connection" => "close" })
answer({ "Sec-WebSocket-Accept" => "wrong" })
answer({ "Sec-WebSocket-Protocol" => "other" }, { protocols: ["mine"] })
answer({ "Sec-WebSocket-Protocol" => "mine" }, { protocols: ["mine"] })
try("scheme") { WebSocket::Driver.client(Wire.new("http://localhost/")) }

puts "-- through a proxy"
wire = Wire.new("wss://example.com/socket")
client = WebSocket::Driver.client(wire)
proxy = client.proxy("http://me:secret@proxy.example.com")
log = []
proxy.on(:connect) { |_event| log << :connect }
proxy.on(:error) { |error| log << error.message }
p proxy.set_header("User-Agent", "Chrome"), proxy.start, proxy.start, proxy.set_header("Late", "x")
puts wire.take
proxy.parse("HTTP/1.1 200 OK\r\nX-Proxy: 1\r\n\r\n")
p log, proxy.status, proxy.headers["x-proxy"]
proxy = client.proxy("http://proxy.example.com")
proxy.on(:error) { |error| log << error.message }
proxy.start
proxy.parse("HTTP/1.1 403 Forbidden\r\n\r\n")
p log.last

puts "-- the drafts"
draft = { "HTTP_SEC_WEBSOCKET_KEY" => nil, "HTTP_SEC_WEBSOCKET_VERSION" => nil }
one, out, seen = rack(draft, { allow_drafts: true })
p one.class, one.version, one.start, out.take
one.parse("\x00Hel".b)
one.parse("lo\xFF\x00\xC3\xA9\xFF".b)
one.parse("\x80\x05abcde\x00after\xFF".b)
p seen, one.text("fünf"), out.take, one.close, one.state, one.close
keys = { "HTTP_SEC_WEBSOCKET_KEY1" => "1   38 wZ3f9 23O0 3l 0r", "HTTP_SEC_WEBSOCKET_KEY2" => "27   0E 6 2  1665:< ;U 1H",
         "rack.input" => StringIO.new("\x01\x02\x03\x04\x05\x06\x07\x08".b) }
one, out, seen = rack(draft.merge(keys), { allow_drafts: true })
p one.class, one.version, one.start, out.take, seen
one.parse("\x00x\xFF".b)
one.parse("\xFF\x00".b)
p seen, out.take, one.state
one, out, = rack(draft.merge(keys, "HTTP_SEC_WEBSOCKET_KEY1" => "2 L785 8o% s9Sy9@V. 4<1P5"), { allow_drafts: true })
p one.start, out.take

puts "-- listeners"
one = WebSocket::Driver.server(Wire.new)
calls = []
first = one.on(:message) { |event| calls << [1, event] }
second = one.on("message", proc { |event| calls << [2, event] })
p one.listener_count(:message), one.listener_count(:nothing)
one.emit(:message, :a)
one.remove_listener(:message, second)
one.emit(:message, :b)
p calls, first.class
one.remove_all_listeners(:message)
p one.listener_count(:message)

# An extension that reverses the messages and marks them with RSV1.
class Reverse
  def name = "x-reverse"
  def type = "permessage"
  def rsv1 = true
  def rsv2 = false
  def rsv3 = false
  def create_client_session = Session.new
  def create_server_session(_offers) = Session.new

  class Session
    def generate_offer = { "by" => 1 }
    def activate(_params) = true
    def generate_response = { "ok" => true }

    def process_outgoing_message(message)
      message.rsv1 = true
      message.data = message.data.reverse
      message
    end

    def process_incoming_message(message)
      message.data = message.data.reverse if message.rsv1
      message
    end

    def close = nil
  end
end

puts "-- an extension"
pair = Pair.new("ws://localhost/")
p pair.client.add_extension(Reverse.new)
pair.server.add_extension(Reverse.new)
pair.server.on(:connect) { |_event| pair.server.start }
pair.client.start
p pair.near.sent.first[/Extensions: .*/]
request = pair.near.take
pair.server.parse(request)
p pair.far.sent.first[/Extensions: .*/]
pair.client.parse(pair.far.take)
pair.client.parse("\xC1\x03cba".b + "\x81\x03plain"[0, 5].b)
pair.server.parse(client_frame(0xC1, "zyx"))
p pair.flush
