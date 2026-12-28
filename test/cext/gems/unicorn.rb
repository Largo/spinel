# gem: unicorn 6.1.0
# unicorn's extension: the request parser with its bodies, trailers and limits,
# the date of a response, and the Ruby files that stand on them alone. The
# server itself needs kgio, whose sockets are IO objects made in C.
require "stringio"
require "unicorn_http"
module Unicorn; end
require "unicorn/const"
require "unicorn/http_response"
require "unicorn/select_waiter"

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue IOError, ArgumentError, TypeError, RangeError, NameError => e
  puts "#{label}: #{e.class}: #{e.message} #{e.backtrace.class}"
end

# (as unicorn/http_request.rb has it)
class Unicorn::HttpParser
  def self.is_chunked?(v)
    vals = v.split(/[ \t]*,[ \t]*/).map!(&:downcase)
    if vals.pop == 'chunked'.freeze
      return true unless vals.include?('chunked'.freeze)
      raise Unicorn::HttpParserError, 'double chunked', []
    end
    return false unless vals.include?('chunked'.freeze)
    raise Unicorn::HttpParserError, 'chunked not last', []
  end
end
Parser = Unicorn::HttpParser

def parse(text)
  parser = Parser.new
  parser.buf << text
  env = parser.parse
  [env, parser.buf, parser.keepalive?, parser.headers?, parser.content_length, parser.body_eof?]
end

puts "-- classes"
p Unicorn::HttpParserError.ancestors.take(3), Unicorn::RequestEntityTooLargeError.superclass, Unicorn::RequestURITooLongError.superclass
p Parser::CHUNK_MAX, Parser::LENGTH_MAX, Unicorn::Const::UNICORN_VERSION, Unicorn::Const::DEFAULT_LISTEN
p Parser.instance_methods(false).sort

puts "-- requests"
parser = Parser.new
p parser.buf, parser.env, parser.parse, parser.keepalive?, parser.headers?, parser.next?, parser.response_start_sent
try("simple") { parse(+"GET / HTTP/1.1\r\n\r\n") }
try("fields") { parse(+"GET /path?a=b#frag HTTP/1.1\r\nHost: example.com:8080\r\nX-Custom-Field: some value  \r\nAccept: */*\r\n\r\n") }
try("absolute") { parse(+"GET https://example.com:123/foo?q=bar HTTP/1.1\r\nHost: other\r\n\r\n") }
try("absolute without port") { parse(+"GET http://example.com/ HTTP/1.1\r\n\r\n") }
try("star") { parse(+"OPTIONS * HTTP/1.1\r\n\r\n") }
try("0.9") { parse(+"GET /old\r\n") }
try("1.0") { parse(+"HEAD / HTTP/1.0\r\nConnection: keep-alive\r\n\r\n") }
try("close") { parse(+"GET / HTTP/1.1\r\nConnection: Close\r\n\r\n") }
try("pipelined") { parse(+"GET /a HTTP/1.1\r\n\r\nGET /b HTTP/1.1\r\n\r\n") }
try("repeated") { parse(+"GET / HTTP/1.1\r\nCookie: a=1\r\nCookie: b=2\r\nX-A: 1\r\nx-a: 2\r\n\r\n")[0] }
try("continued") { parse(+"GET / HTTP/1.1\r\nX-Long: one\r\n two\r\n\tthree\r\nX-Next:\r\n  late\r\n\r\n")[0] }
try("empty value") { parse(+"GET / HTTP/1.1\r\nX-Empty:\r\nX-Spaces:   \r\n\r\n")[0] }
try("version header") { parse(+"GET / HTTP/1.1\r\nVersion: 9\r\n\r\n")[0] }
try("forwarded") { %w[on off].map { |v| parse("GET / HTTP/1.1\r\nHost: a\r\nX-Forwarded-SSL: #{v}\r\n\r\n")[0].slice("rack.url_scheme", "SERVER_PORT") } }
try("proto") { %w[https http https,http junk].map { |v| parse("GET / HTTP/1.1\r\nX-Forwarded-Proto: #{v}\r\n\r\n")[0].slice("rack.url_scheme", "SERVER_PORT") } }
["example.com", "example.com:", "example.com:81", "[::1]", "[::1]:82", "[::1]:", "a:b"].each do |host|
  try("host #{host}") { parse("GET / HTTP/1.1\r\nHost: #{host}\r\n\r\n")[0].slice("HTTP_HOST", "SERVER_NAME", "SERVER_PORT") }
end
names = %w[Accept Accept-Charset Accept-Encoding Accept-Language Allow Authorization Cache-Control Connection Content-Encoding
           Content-Type Cookie Date Expect From Host If-Match If-Modified-Since If-None-Match If-Range If-Unmodified-Since
           Keep-Alive Max-Forwards Pragma Proxy-Authorization Range Referer TE Upgrade User-Agent Via X-Forwarded-For X-Real-IP Warning Other]
try("common fields") { parse("GET / HTTP/1.1\r\n#{names.map { |n| "#{n}: #{n.size}\r\n" }.join}\r\n")[0] }
try("keys") { parse(+"GET / HTTP/1.1\r\nHost: x\r\nX-Other: y\r\n\r\n")[0].map { |k, v| [k.frozen?, k.encoding, v.encoding] }.uniq }

puts "-- in pieces"
request = "POST /in/pieces?x HTTP/1.1\r\nHost: pieces\r\nContent-Length: 5\r\n\r\nhello"
[1, 2, 7, 30, 100].each do |size|
  parser = Parser.new
  env = nil
  request.each_char.each_slice(size) { |piece| env ? parser.buf << piece.join : env = parser.add_parse(piece.join) }
  p [size, env, parser.buf, parser.content_length]
end
parser = Parser.new
try("not a String") { parser.add_parse(1) }

puts "-- reuse"
parser = Parser.new
parser.buf << "GET /1 HTTP/1.1\r\nHost: a\r\n\r\nGET /2 HTTP/1.1\r\n\r\nGET /3 HTTP/1.0\r\n\r\n"
seen = []
while (env = parser.parse)
  seen << [env["REQUEST_PATH"], env["HTTP_HOST"], env.size, parser.keepalive?]
  break unless parser.next?
end
p seen, parser.buf, parser.next?
p parser.clear.equal?(parser), parser.env, parser.buf
parser.response_start_sent = true
p parser.response_start_sent, (parser.response_start_sent = nil), parser.response_start_sent
kept = parser.env
parser.hijacked!
parser.clear
p parser.env.equal?(kept), parser.buf
env = {}
data = +"GET /given HTTP/1.1\r\n\r\nrest"
p parser.headers(env, data).equal?(env), env, data

puts "-- bodies"
parser = Parser.new
parser.add_parse(+"PUT / HTTP/1.1\r\nContent-Length: 10\r\n\r\n01234")
out = +""
p parser.content_length, parser.filter_body(out, parser.buf), out, parser.buf, parser.content_length, parser.body_eof?
more = +"56789next"
p parser.filter_body(out, more), out, more, parser.content_length, parser.body_eof?
p parser.filter_body(out, more), out, more

def chunked(parts, trailer = "")
  parser = Parser.new
  parser.add_parse(+"PUT / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n#{trailer.empty? ? "" : "Trailer: X-Sum\r\n"}\r\n")
  body = +""
  out = +""
  steps = parts.map do |part|
    input = part.dup
    result = parser.filter_body(out, input)
    body << out
    [result && result.dup, out.dup, input, parser.body_eof?]
  end
  [parser, body, steps]
end
p parse(+"PUT / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n").last(2)
p chunked(["5\r\nhello\r\n", "6;ext=1\r\n world\r\n", "0\r\n\r\n"]).drop(1)
p chunked(["b\r\nhello world\r\n0\r\n\r\n", ""]).drop(1)
p chunked("4\r\nwiki\r\n5\r\npedia\r\n0\r\n\r\n".chars)[1]
big = "z" * 70_000
parser, body, = chunked(["#{big.size.to_s(16)}\r\n", big[0, 40_000], big[40_000..], "\r\n0\r\n\r\n"])
p body == big, parser.body_eof?
parser, body, steps = chunked(["3\r\nabc\r\n0\r\n", "X-Sum: 9\r\n"], "yes")
p body, steps.last
tail = +"X-Sum: 99\r\n\r\nextra"
p parser.trailers(parser.env, tail).equal?(parser.env), parser.env["HTTP_X_SUM"], tail, parser.keepalive?

puts "-- transfer encodings"
["chunked", "Chunked", "gzip, chunked", "chunked, gzip", "chunked,chunked", "gzip", "identity"].each do |value|
  try(value) { parse("PUT / HTTP/1.1\r\nTransfer-Encoding: #{value}\r\n\r\n").last(2) }
end
try("both") { parse(+"PUT / HTTP/1.1\r\nContent-Length: 4\r\nTransfer-Encoding: chunked\r\n\r\n").last(2) }
try("twice") { parse(+"PUT / HTTP/1.1\r\nTransfer-Encoding: chunked\r\nTransfer-Encoding: chunked\r\n\r\n") }
try("not the last") { parse(+"PUT / HTTP/1.1\r\nTransfer-Encoding: chunked\r\nTransfer-Encoding: gzip\r\n\r\n") }

puts "-- errors"
try("junk") { parse(+"GET\r\n\r\n") }
try("bad field") { parse(+"GET / HTTP/1.1\r\nBad Field: x\r\n\r\n") }
try("bad length") { parse(+"PUT / HTTP/1.1\r\nContent-Length: 5x\r\n\r\n") }
try("negative length") { parse(+"PUT / HTTP/1.1\r\nContent-Length: -1\r\n\r\n") }
try("two lengths") { parse(+"PUT / HTTP/1.1\r\nContent-Length: 5\r\nContent-Length: 5\r\n\r\n") }
try("huge length") { parse(+"PUT / HTTP/1.1\r\nContent-Length: 99999999999999999999\r\n\r\n") }
try("largest length") { parse("PUT / HTTP/1.1\r\nContent-Length: #{Parser::LENGTH_MAX}\r\n\r\n")[4] }
try("bad continuation") { parse(+"GET / HTTP/1.1\r\n x\r\n\r\n") }
try("bad chunk") { chunked(["zz\r\n"]) }
try("huge chunk") { chunked(["#{"f" * 17}\r\n"]) }
try("long name") { parse("GET / HTTP/1.1\r\n#{"N" * 257}: v\r\n\r\n") }
try("long value") { parse("GET / HTTP/1.1\r\nX: #{"v" * 81_921}\r\n\r\n") }
try("long uri") { parse("GET /#{"u" * 15_360} HTTP/1.1\r\n\r\n") }
try("long path") { parse("GET /#{"p" * 4096} HTTP/1.1\r\n\r\n") }
try("long query") { parse("GET /?#{"q" * 10_241} HTTP/1.1\r\n\r\n") }
try("long fragment") { parse("GET /##{"f" * 1025} HTTP/1.1\r\n\r\n") }
try("many fields") { parse("GET / HTTP/1.1\r\n#{"X-Pad: #{"p" * 60_000}\r\n" * 2}\r\n") }
p Parser.send(:max_header_len=, 100)
try("a lower limit") { parse("GET / HTTP/1.1\r\nX-Pad: #{"p" * 100}\r\n\r\n") }
try("under it") { parse(+"GET / HTTP/1.1\r\nX: 1\r\n\r\n")[0].size }
Parser.max_header_len = 112 * 1024
begin
  parse(+"GET\r\n\r\n")
rescue EOFError, Unicorn::HttpParserError => e
  p e.class, e.backtrace
end

puts "-- a response"
class Server
  include Unicorn::HttpResponse
end
server = Server.new
date = server.httpdate
p date =~ /\A(Sun|Mon|Tue|Wed|Thu|Fri|Sat), \d\d [A-Z][a-z][a-z] \d{4} \d\d:\d\d:\d\d GMT\z/, date.size
p server.httpdate.equal?(date)
socket = StringIO.new(+"")
server.http_response_write(socket, 200, { "Content-Type" => "text/plain", "X-Two" => "a\nb", "Date" => "never" }, ["hello", " ", "world"], Parser.new)
puts socket.string.sub(/^Date: .*\r$/, "Date: now\r")
sent = Parser.new
sent.response_start_sent = true
p server.err_response(404, false), server.err_response(500, sent.response_start_sent)
hijacked = nil
server.http_response_write(StringIO.new(+""), "299 Odd", { "rack.hijack" => proc { |io| hijacked = io.class } }, [], sent)
p hijacked

puts "-- waiting"
r, w = IO.pipe
ready = []
p Unicorn::SelectWaiter.new.get_readers(ready, [r], 0), ready
w << "x"
Unicorn::SelectWaiter.new.get_readers(ready, [r], 1)
p ready == [r]
