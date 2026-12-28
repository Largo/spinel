# gem: thin 2.0.1
# thin's extension, the request parser, and the Ruby files that stand on it
# without EventMachine: requests with their bodies, and responses.
require "stringio"
require "tempfile"
require "time"
require "thin_parser"
module Rack
  def self.release = "3.1"
end
require "thin/version"
require "thin/statuses"
require "thin/headers"
require "thin/request"
require "thin/response"

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue IOError, StandardError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

def execute(text, start = 0)
  parser = Thin::HttpParser.new
  env = { "rack.input" => StringIO.new }
  read = parser.execute(env, text, start)
  [read, parser.nread, parser.finished?, parser.error?, env.delete("rack.input").string, env]
end

puts "-- classes"
p Thin::HttpParser, Thin::HttpParser.superclass, Thin::InvalidRequest.superclass, Thin::HttpParser.instance_methods(false).sort

puts "-- the parser"
try("simple") { execute("GET / HTTP/1.1\r\n\r\n") }
try("fields") { execute("GET /path;p?a=b&c#frag HTTP/1.1\r\nHost: example.com:8080\r\nX-Some-Field: some value\r\nAccept: */*\r\n\r\n") }
try("host alone") { execute("GET / HTTP/1.0\r\nHost: example.com\r\n\r\n") }
try("absolute") { execute("GET http://example.com/x?y HTTP/1.1\r\n\r\n") }
try("body") { execute("POST /form HTTP/1.1\r\nContent-Type: text/plain\r\nContent-Length: 11\r\n\r\nhello world") }
try("from the middle") { execute("junkGET /later HTTP/1.1\r\n\r\n", 4) }
try("lower case") { execute("get / HTTP/1.1\r\n\r\n") }
try("junk") { execute("GET\r\n\r\n") }
try("a NUL") { execute("GET /\0 HTTP/1.1\r\n\r\n") }
try("past the end") { execute("GET / HTTP/1.1\r\n\r\n", 99) }
try("empty") { execute("") }
{ "field name" => "GET / HTTP/1.1\r\nX-#{"n" * 260}: 1\r\n\r\n", "field value" => "GET / HTTP/1.1\r\nX: #{"v" * 90_000}\r\n\r\n",
  "query" => "GET /?#{"q" * 11_000} HTTP/1.1\r\n\r\n", "path" => "GET /#{"p" * 3000} HTTP/1.1\r\n\r\n",
  "fragment" => "GET /##{"f" * 2000} HTTP/1.1\r\n\r\n", "header" => "GET / HTTP/1.1\r\n#{"X: #{"v" * 1000}\r\n" * 120}\r\n" }.each do |name, text|
  try("long #{name}") { execute(text) }
end

parser = Thin::HttpParser.new
env = {}
request = "PUT /in/pieces HTTP/1.1\r\nHost: a:1\r\nContent-Length: 0\r\n\r\n"
data = +""
at = 0
request.each_char do |char|
  data << char
  at = parser.execute(env, data, at)
end
p at, parser.finished?, parser.finish, env
p parser.reset, parser.nread, parser.finished?, parser.finish, parser.error?
200.times do |i|
  env = {}
  parser.reset
  parser.execute(env, "GET /#{i} HTTP/1.1\r\nX-Number: #{i}\r\n\r\n", 0)
  puts "wrong" unless env["HTTP_X_NUMBER"] == i.to_s && env["PATH_INFO"] == "/#{i}"
end

puts "-- requests"
p Thin::SERVER, Thin.linux?.nil?, Thin.win?
def request(*pieces)
  one = Thin::Request.new
  [one, pieces.map { |piece| one.parse(piece) }]
end
one, answers = request("GET /page?x=1 HTTP/1.1\r\nHo", "st: here:3000\r\nCookie: a=b\r\n", "\r\n")
p answers, one.finished?, one.data, one.content_length, one.persistent?, one.head?, one.body.read
p one.env.reject { |name, _| name.start_with?("rack.") }, one.env["rack.input"].equal?(one.body), one.env["rack.errors"].equal?(STDERR)
one, answers = request("POST /up HTTP/1.1\r\nContent-Length: 12\r\n\r\nfirst", " and ", "l", "ast")
p answers, one.body.read, one.content_length
try("too much") { one.parse("more") }
one, = request("HEAD / HTTP/1.0\r\nConnection: Keep-Alive\r\n\r\n")
p one.head?, !!one.persistent?
p %w[close keep-alive Upgrade].map { |value| request("GET / HTTP/1.1\r\nConnection: #{value}\r\n\r\n")[0].persistent? }
p request("GET / HTTP/1.0\r\n\r\n")[0].persistent?
try("bad") { request("GET /\r\n\r\n") }
try("endless") { request("GET / HTTP/1.1\r\nX: ", "y" * 200_000) }
big = "0123456789" * 20_000
one, answers = request("PUT /big HTTP/1.1\r\nContent-Length: #{big.size}\r\n\r\n#{big[0, 1000]}", big[1000, 100_000], big[101_000..])
p answers, one.body.class, one.body.read == big
one.remote_address = "127.0.0.1"
one.threaded = true
p one.env["REMOTE_ADDR"], one.env["rack.multithread"], one.close

puts "-- responses"
def show(response)
  parts = []
  response.each { |part| parts << part }
  parts
end
response = Thin::Response.new
response.headers = { "Content-Type" => "text/html", "Set-Cookie" => "a=1\nb=2", "X-List" => %w[one two], "X-None" => nil }
response.headers["Last-Modified"] = Time.at(0).utc
response.body = %w[some parts]
p response.status, response.persistent?
puts show(response)
response = Thin::Response.new
response.status = 404
response.headers["Content-Length"] = 7
response.persistent!
response.body = "nothing"
p response.persistent?, show(response)
response.skip_body!
p show(response).size
response = Thin::Response.new
response.body = proc { |stream| stream.write("written"); stream << "more"; stream.close; p stream.closed? }
p show(response).drop(1)
try("a line end") { response.headers["X"] = "a\nb" }
p Thin::HTTP_STATUS_CODES[503], Thin::HTTP_STATUS_CODES.size, Thin::Response::ERROR
