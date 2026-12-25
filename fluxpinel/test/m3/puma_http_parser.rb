# Puma::HttpParser in Ruby (lib/puma/puma_http11.rb), with the env of the
# puma_http11 extension
require "puma/puma_http11"
pr = Puma::HttpParser.new
env = {}
d = "GET /a/b?x=1&y=2#frag HTTP/1.1\r\nHost: localhost:3000\r\nuser-agent: curl\r\nX-Foo_Bar:  a b \r\nAccept: a\r\nAccept: b\r\nContent-Length: 3\r\n\r\nabc".b
p pr.execute(env, d, 0), pr.finished?, pr.body, pr.nread
env.sort.each { |k, v| puts "#{k}=#{v}" }
pr.reset
p pr.finished?, pr.body
p pr.execute({}, "POST /x HT".b, 0), pr.finished?
env = {}
pr.reset
p pr.execute(env, "OPTIONS * HTTP/1.0\r\n\r\n".b, 0), pr.finished?, env.sort
env = {}
pr.reset
pr.execute(env, "GET http://example.com/p?q HTTP/1.1\r\nHost:\r\n\r\n".b, 0)
p env.sort
[
  "\x16\x03\x01\x02\x00".b,
  "GET / HTTP/1.1\r\nHost: a\r\nHost: b\r\n\r\n",
  "GET / HTTP/1.1\r\nHost: a b\r\n\r\n",
  "GET /\xc3\xa4 HTTP/1.1\r\n\r\n".b,
  "GET / HTTP/1.1\r\nBad Header: x\r\n\r\n",
  "GET / HTTP/1.1\r\nnocolon\r\n\r\n",
  "get / HTTP/1.1\r\n\r\n",
  "GET  HTTP/1.1\r\n\r\n",
  "GET /#{"a" * 9000} HTTP/1.1\r\n\r\n",
  "GET /?#{"a" * 10300} HTTP/1.1\r\n\r\n",
  "GET / HTTP/1.1\r\n#{"X" * 300}: 1\r\n\r\n",
  "GET / HTTP/1.1\r\nHost: [::1]:3000\r\n\r\n",
  "GET / HTTP/1.1\r\nHost: [::1\r\n\r\n",
].each do |s|
  pr.reset
  begin
    pr.execute({}, s, 0)
    p [:ok, pr.error?]
  rescue Puma::HttpParserError => e
    p [e.message, pr.error?]
  end
end
begin
  pr.reset
  pr.execute({}, "GET", 3)
rescue Puma::HttpParserError => e
  p e.message
end
