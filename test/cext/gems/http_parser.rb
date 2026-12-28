# gem: http_parser.rb 0.8.1
# http_parser.rb's extension and its own Ruby files: requests and responses in
# whole and in pieces, the callbacks as procs and as an object, the header value
# types, stopping, resetting, upgrades and errors.
require "http/parser"

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

def state(parser)
  [parser.http_method, parser.http_version, parser.status_code, parser.status, parser.request_url, parser.headers, parser.keep_alive?, parser.upgrade?]
end

GET = "GET /test?ok=1#frag HTTP/1.1\r\nUser-Agent: curl/7.18.0\r\nHost: 0.0.0.0=5000\r\nAccept: */*\r\n\r\n"
POST = "POST /upload HTTP/1.1\r\nHost: example.com\r\nContent-Length: 10\r\n\r\n0123456789"
CHUNKED = "POST /chunked HTTP/1.1\r\nTransfer-Encoding: chunked\r\nConnection: close\r\n\r\n5\r\nhello\r\n6;ext=1\r\n world\r\n0\r\nVary: *\r\n\r\n"
RESPONSE = "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\nContent-Length: 4\r\nConnection: close\r\n\r\ngone"
COOKIES = "HTTP/1.0 200 OK\r\nSet-Cookie: a=1\r\nSet-Cookie: b=2\r\nSet-Cookie: c=3\r\nX-One: 1\r\nContent-Length: 0\r\n\r\n"

puts "-- classes"
p Http.equal?(HTTP), HTTP::Parser.default_header_value_type
p HTTP::Parser::Error.ancestors.take(3), HTTP::RequestParser.superclass, HTTP::ResponseParser.superclass
p HTTP::Parser.strict? == true || HTTP::Parser.strict? == false
p HTTP::Parser.instance_methods(false).sort
try("no such type") { HTTP::Parser.default_header_value_type = :hash }

puts "-- a fresh parser"
parser = HTTP::Parser.new
p state(parser), parser.http_major, parser.http_minor, parser.upgrade_data, parser.header_value_type

puts "-- one request in one piece"
seen = []
parser.on_message_begin = proc { seen << :begin }
parser.on_headers_complete = proc { |headers| seen << [:headers, headers] }
parser.on_body = proc { |chunk| seen << [:body, chunk] }
parser.on_message_complete = proc { seen << :complete }
p parser << GET
p seen, state(parser), parser.http_major, parser.http_minor
seen.clear
p parser << POST
p seen, state(parser)
p seen.last.class, seen[2].last.encoding

puts "-- byte by byte"
[GET, POST, CHUNKED].each do |request|
  seen.clear
  one = HTTP::Parser.new
  one.on_message_begin = proc { seen << :begin }
  one.on_headers_complete = proc { |headers| seen << headers.dup }
  one.on_body = proc { |chunk| seen << chunk }
  one.on_message_complete = proc { seen << :complete }
  counts = request.each_char.map { |c| one << c }
  p counts.uniq, seen, state(one)
end

puts "-- pieces of every size"
[2, 3, 5, 7, 11, 50, 1000].each do |size|
  body = +""
  done = 0
  one = HTTP::RequestParser.new
  one.on_body = proc { |chunk| body << chunk }
  one.on_message_complete = proc { done += 1 }
  CHUNKED.each_char.each_slice(size) { |slice| one << slice.join }
  p [size, body, done, one.headers, one.request_url]
end

puts "-- several messages in one piece"
urls = []
pipeline = HTTP::Parser.new
pipeline.on_message_complete = proc { urls << [pipeline.http_method, pipeline.request_url, pipeline.headers.size] }
p pipeline << (GET + POST + CHUNKED.sub("Connection: close", "X: y") + GET)
p urls

puts "-- responses"
parser = HTTP::ResponseParser.new
body = +""
parser.on_body = proc { |chunk| body << chunk }
p parser << RESPONSE
p state(parser), body
parser = HTTP::Parser.new
completed = 0
parser.on_message_complete = proc { completed += 1 }
parser << "HTTP/1.1 200 OK\r\nServer: x\r\n\r\nuntil the end"
p completed, parser.keep_alive?
parser << ""
p completed, parser.status_code, parser.status
parser = HTTP::Parser.new
p parser << "HTTP/1.1 204\r\n\r\n", parser.status, parser.status_code

puts "-- header value types"
%i[mixed strings arrays].each do |type|
  one = HTTP::Parser.new(nil, type)
  one << COOKIES
  p [type, one.header_value_type, one.headers]
  two = HTTP::Parser.new(default_header_value_type: type)
  two << COOKIES
  p [two.header_value_type, two.headers == one.headers]
end
parser = HTTP::Parser.new
parser.header_value_type = :strings
parser << COOKIES
p parser.headers["Set-Cookie"], parser.headers.keys
try("bad type") { parser.header_value_type = "strings" }
try("unknown type") { parser.header_value_type = :string }
HTTP::Parser.default_header_value_type = :arrays
p HTTP::Parser.new.header_value_type, HTTP::RequestParser.new.header_value_type
HTTP::Parser.default_header_value_type = :mixed

puts "-- a callback object"
class Handler
  attr_reader :log

  def initialize = @log = []
  def on_message_begin = @log << "begin"
  def on_headers_complete(headers) = @log << headers
  def on_body(chunk) = @log << chunk
  def on_message_complete = @log << "complete"
end

# Only some of the callbacks: the others fall back to the procs.
class Partial
  attr_reader :bodies

  def initialize = @bodies = []

  def on_body(chunk)
    @bodies << chunk
  end
end

handler = Handler.new
parser = HTTP::Parser.new(handler)
parser << POST
p handler.log
partial = Partial.new
parser = HTTP::Parser.new(partial, :arrays)
finished = false
parser.on_message_complete = proc { finished = true }
parser << POST << "" rescue p $!.class
p partial.bodies, finished, parser.headers

puts "-- a subclass"
class Collector < HTTP::Parser
  attr_reader :requests

  def initialize
    super(self)
    @requests = []
    @body = +""
  end

  def on_message_begin
    @body = +""
  end

  def on_body(chunk)
    @body << chunk
  end

  def on_message_complete
    @requests << [http_method, request_url, headers, @body]
  end
end
collector = Collector.new
collector << POST + CHUNKED
p collector.requests, collector.header_value_type

puts "-- stop"
%i[on_message_begin on_headers_complete on_body on_message_complete].each do |callback|
  one = HTTP::Parser.new
  case callback
  when :on_message_begin then one.on_message_begin = proc { :stop }
  when :on_headers_complete then one.on_headers_complete = proc { |_headers| :stop }
  when :on_body then one.on_body = proc { |_chunk| :stop }
  else one.on_message_complete = proc { :stop }
  end
  try(callback) { [one << POST, POST.size, one.headers] }
end

puts "-- :reset after the headers skips the body"
parser = HTTP::Parser.new
bodies = []
parser.on_headers_complete = proc { :reset }
parser.on_body = proc { |chunk| bodies << chunk }
head = "HTTP/1.1 200 OK\r\nContent-Length: 1000\r\n\r\n"
p parser << head, bodies, parser.headers
p parser << head

puts "-- reset!"
parser = HTTP::Parser.new
parser << POST.byteslice(0, 40)
p parser.request_url, parser.headers
p parser.reset!, state(parser)
p parser << GET, parser.request_url

puts "-- upgrades"
parser = HTTP::Parser.new
upgrade = "GET /demo HTTP/1.1\r\nConnection: Upgrade\r\nUpgrade: WebSocket\r\n\r\n"
p parser << upgrade, parser.upgrade?, parser.upgrade_data
parser = HTTP::Parser.new
p parser << upgrade + "third key data", parser.upgrade_data
parser = HTTP::Parser.new
p parser << "CONNECT www.example.com:443 HTTP/1.0\r\nUser-Agent: x\r\n\r\nblarfcicle", parser.upgrade_data, parser.http_method, parser.request_url
parser = HTTP::Parser.new
parser.on_headers_complete = proc { :stop }
p parser << upgrade + "after the stop", parser.upgrade_data

puts "-- errors"
try("junk") { HTTP::Parser.new << "blah\r\n\r\n" }
try("a response for the request parser") { HTTP::RequestParser.new << RESPONSE }
try("a request for the response parser") { HTTP::ResponseParser.new << GET }
try("bad header") { HTTP::Parser.new << "GET / HTTP/1.1\r\nfoo\x01bar: x\r\n\r\n" }
try("bad length") { HTTP::Parser.new << "POST / HTTP/1.1\r\nContent-Length: x\r\n\r\n" }
try("not a String") { HTTP::Parser.new << 1 }
try("nil") { HTTP::Parser.new << nil }
try("too long a header") { HTTP::Parser.new << "GET / HTTP/1.1\r\nX: #{"a" * 100_000}\r\n\r\n" }
broken = HTTP::Parser.new
try("first") { broken << "GET / HTTP/1.1\r\n\r\nGARBAGE" }
try("again") { broken << GET }
begin
  HTTP::Parser.new << "???"
rescue IOError => e
  p e.class
end

puts "-- a callback that raises"
parser = HTTP::Parser.new
parser.on_body = proc { |chunk| raise ArgumentError, "no #{chunk}" }
try("raise") { parser << POST }
p parser.headers
parser.on_headers_complete = proc { |headers| throw :found, headers["Host"] }
parser.reset!
p catch(:found) { parser << POST }

puts "-- methods"
%w[DELETE GET HEAD POST PUT CONNECT OPTIONS TRACE COPY LOCK MKCOL MOVE PROPFIND PROPPATCH UNLOCK REPORT PATCH PURGE].each do |name|
  one = HTTP::Parser.new
  target = name == "CONNECT" ? "host:80" : "/path"
  one << "#{name} #{target} HTTP/1.1\r\n\r\n"
  print one.http_method, " "
end
puts

puts "-- many messages through one parser"
count = 0
total = 0
parser = HTTP::Parser.new
parser.on_body = proc { |chunk| total += chunk.bytesize }
parser.on_message_complete = proc { count += 1 }
200.times do |i|
  payload = "x" * (i * 7 % 300)
  parser << "POST /item/#{i} HTTP/1.1\r\nHost: h#{i}\r\nX-Pad: #{"p" * (i % 40)}\r\nContent-Length: #{payload.bytesize}\r\n\r\n#{payload}"
end
p count, total, parser.request_url, parser.headers
binary = (0..255).to_a.pack("C*")
got = nil
parser.on_body = proc { |chunk| got = chunk }
parser << "POST /bin HTTP/1.1\r\nContent-Length: 256\r\n\r\n".b + binary
p got == binary, got.encoding, got.bytesize
