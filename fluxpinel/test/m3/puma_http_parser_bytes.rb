# Puma::HttpParser in Ruby takes the bytes that the puma_http11 extension
# takes at each place of a request head, and refuses the others
require "puma/puma_http11"
PR = Puma::HttpParser.new
def ok?(s)
  PR.reset
  PR.execute({}, s.b, 0); PR.finished?
rescue Puma::HttpParserError => e
  e.message.start_with?("Invalid HTTP format, parsing") ? false : :other
end
def set(name)
  acc = (0..255).select { |b| yield(b.chr.b) == true }
  runs = acc.chunk_while { |a, b| b == a + 1 }.map { |r| r.size > 1 ? "%02x-%02x" % [r[0], r[-1]] : "%02x" % r[0] }
  puts "#{name}: #{runs.join(' ')}"
end
t = "\r\n\r\n"
set("method") { |c| ok?("G#{c}T / HTTP/1.1#{t}") }
set("method first") { |c| ok?("#{c}T / HTTP/1.1#{t}") }
set("path") { |c| ok?("GET /a#{c}b HTTP/1.1#{t}") }
set("path first") { |c| ok?("GET #{c}b HTTP/1.1#{t}") }
set("query") { |c| ok?("GET /a?x#{c}y HTTP/1.1#{t}") }
set("fragment") { |c| ok?("GET /a#x#{c}y HTTP/1.1#{t}") }
set("abs uri after scheme") { |c| ok?("GET http:x#{c}y HTTP/1.1#{t}") }
set("scheme") { |c| ok?("GET h#{c}p:x HTTP/1.1#{t}") }
set("scheme first") { |c| ok?("GET #{c}p:x HTTP/1.1#{t}") }
set("version digit") { |c| ok?("GET / HTTP/#{c}.1#{t}") }
set("field name") { |c| ok?("GET / HTTP/1.1\r\nX#{c}Y: v#{t}") }
set("field name first") { |c| ok?("GET / HTTP/1.1\r\n#{c}Y: v#{t}") }
set("field value") { |c| ok?("GET / HTTP/1.1\r\nX: a#{c}b#{t}") }
set("field value first") { |c| ok?("GET / HTTP/1.1\r\nX:#{c}b#{t}") }
(1..24).each { |n| print n, ok?("#{"A" * n} / HTTP/1.1#{t}") ? "+" : "-", " " }; puts
p ok?("GET / HTTP/1.1\r\nX: v\r\n\tcont#{t}"), ok?("GET /%zz HTTP/1.1#{t}"), ok?("GET /a?b?c HTTP/1.1#{t}"), ok?("GET /a#b#c HTTP/1.1#{t}"), ok?("GET /a# HTTP/1.1#{t}"), ok?("GET * HTTP/1.1#{t}"), ok?("GET *#f HTTP/1.1#{t}"), ok?("GET h: HTTP/1.1#{t}"), ok?("GET /a? HTTP/1.1#{t}"), ok?("GET / HTTP/1.#{t}"), ok?("GET / HTTP/.1#{t}"), ok?("GET http://h/p?q#f HTTP/1.1#{t}")
pr = Puma::HttpParser.new
cases = ["VERSION-CONTROL / HTTP/1.1\r\n\r\n", "A.B / HTTP/1.1\r\n\r\n", "GET / HTTP/1.10\r\n\r\n", "GET / HTTP/11.1\r\n\r\n", "GET / HTTP/2.0\r\n\r\n",
 "GET /p{a HTTP/1.1\r\n\r\n", "GET /p}a HTTP/1.1\r\n\r\n", "GET /p`a HTTP/1.1\r\n\r\n", "GET /p\\a HTTP/1.1\r\n\r\n", "GET /p?a{b}`\\ HTTP/1.1\r\n\r\n", "GET /p\"a<b>|^ HTTP/1.1\r\n\r\n", "GET /p?q\"<>|^ HTTP/1.1\r\n\r\n",
 "GET /p#f{}`\\\"<> HTTP/1.1\r\n\r\n", "GET /p?a?b#c HTTP/1.1\r\n\r\n", "GET /a;b=c?d HTTP/1.1\r\n\r\n", "GET /%zz HTTP/1.1\r\n\r\n", "GET /a%2 HTTP/1.1\r\n\r\n",
 "GET / HTTP/1.1\r\nX: a\x00b\r\n\r\n", "GET / HTTP/1.1\r\nX: a\x01b\r\n\r\n", "GET / HTTP/1.1\r\nX: a\x7fb\r\n\r\n", "GET / HTTP/1.1\r\nX: a\tb\r\n\r\n", "GET / HTTP/1.1\r\nX: a\xffb\r\n\r\n".b, "GET / HTTP/1.1\r\nX: a\rb\r\n\r\n",
 "GET / HTTP/1.1\r\nX:\r\n\r\n", "GET / HTTP/1.1\r\n: v\r\n\r\n", "GET / HTTP/1.1\r\nX : v\r\n\r\n", "GET / HTTP/1.1\r\n X: v\r\n\r\n", "GET / HTTP/1.1\r\nX: v\r\n  cont\r\n\r\n", "GET / HTTP/1.1\nX: v\n\n",
 "GET / HTTP/1.1\r\nX(y): v\r\n\r\n", "GET / HTTP/1.1\r\nX@y: v\r\n\r\n", "GET http://h/p{ HTTP/1.1\r\n\r\n", "GET foo HTTP/1.1\r\n\r\n", "GET *x HTTP/1.1\r\n\r\n", "GET h:p HTTP/1.1\r\n\r\n", "GET /\x7f HTTP/1.1\r\n\r\n",
 "AAAAAAAAAAAAAAAAAAAAA / HTTP/1.1\r\n\r\n", "GET / HTTP/1.1\r\nHost: a_b.c\r\n\r\n", "GET / HTTP/1.1\r\nHost: a:b\r\n\r\n", "GET / HTTP/1.1\r\nHost: a:\r\n\r\n", "GET / http/1.1\r\n\r\n", "GET /a b HTTP/1.1\r\n\r\n", "GET  / HTTP/1.1\r\n\r\n"]
cases.each do |c|
  pr.reset; env = {}
  begin
    n = pr.execute(env, c, 0)
    puts "#{c[0, 40].inspect} => ok #{pr.finished?} #{env.sort.inspect}"
  rescue Puma::HttpParserError => e
    puts "#{c[0, 40].inspect} => #{e.message[0, 40]}"
  end
end

# a head that arrives in pieces: every start of each request is taken or
# refused where the extension takes or refuses it
heads = [
  "GET /a/b?x=1#f HTTP/1.1\r\nHost: localhost:3000\r\nX-A:  b \r\n\r\n",
  "OPTIONS * HTTP/1.0\r\n\r\n",
  "GET http://h/p?q HTTP/1.1\r\nHost:\r\n\r\n",
  "GET / SsUTF/1.1\r\n\r\n",
  "GET /a{b HTTP/1.1\r\n\r\n",
  "GET /a?b{c#d#e HTTP/1.1\r\n\r\n",
  "GET  / HTTP/1.1\r\n\r\n",
  "GET / HTTP/1.1 \r\n\r\n",
  "GET / HTTP/1.10\r\n\r\n",
  "GET / HTTP/1.1\r\nX y: 1\r\n\r\n",
  "GET / HTTP/1.1\r\nX: a\rb\r\n\r\n",
  "GET / HTTP/1.1\r\nX: a\r\n b\r\n\r\n",
  "GET / HTTP/1.1\r\nHost: a\r\nHost: b\r\n\r\n",
  "GET / HTTP/1.1\nHost: a\n\n",
  "get / HTTP/1.1\r\n\r\n",
  "GET *a HTTP/1.1\r\n\r\n",
  "GET /\xc3\xa4?\xff HTTP/1.1\r\n\r\n".b,
  "\x16\x03\x01\x02\x00\x01\x00",
]
heads.each do |head|
  marks = (1..head.bytesize).map do |n|
    pr.reset
    begin
      pr.execute({}, head.byteslice(0, n), 0)
      pr.finished? ? "F" : "."
    rescue Puma::HttpParserError => e
      e.message.start_with?("Invalid HTTP format, parsing") ? "x" : "o"
    end
  end
  puts "#{head.inspect}\n  #{marks.join}"
end

# The limits, at the place where each part ends.
a = "a"
{
  "value after a space" => "GET / HTTP/1.1\r\nX: " + (a * 81920) + "\r\n\r\n",
  "value after two spaces" => "GET / HTTP/1.1\r\nX:  " + (a * 81920) + "\r\n\r\n",
  "value after a tab" => "GET / HTTP/1.1\r\nX:\t" + (a * 81920) + "\r\n\r\n",
  "value after space and tab" => "GET / HTTP/1.1\r\nX: \t" + (a * 81919) + "\r\n\r\n",
  "value at the limit" => "GET / HTTP/1.1\r\nX:" + (a * 81920) + "\r\n\r\n",
  "value past the limit" => "GET / HTTP/1.1\r\nX:" + (a * 81921) + "\r\n\r\n",
  "value with spaces at the end" => "GET / HTTP/1.1\r\nX: " + (a * 81919) + "  \r\n\r\n",
  "long path, ?" => "GET /" + (a * 8192) + "?",
  "long path, #" => "GET /" + (a * 8192) + "#",
  "long path, open" => "GET /" + (a * 8192),
  "long path, space" => "GET /" + (a * 8192) + " ",
  "path past ASCII, #" => "GET /\xFF#".b,
  "path past ASCII, ?" => "GET /\xFF?".b,
  "path past ASCII, open" => "GET /\xFF".b,
  "path past ASCII, space" => "GET /\xFF ".b,
  "long query, #" => "GET /?" + (a * 10241) + "#",
  "long query, open" => "GET /?" + (a * 10241),
  "query past ASCII, #" => "GET /?\xFF#".b,
  "long URI, open" => "GET /" + (a * 8000) + "?" + (a * 5000),
  "long URI, #" => "GET /" + (a * 8000) + "?" + (a * 5000) + "#",
  "long fragment, open" => "GET /#" + (a * 1025),
  "long fragment, space" => "GET /#" + (a * 1025) + " ",
  "absolute past ASCII, #" => "GET http://\xFF#".b,
  "long absolute, open" => "GET http://" + (a * 13000),
  "long absolute, #" => "GET http://" + (a * 13000) + "#",
}.each do |name, head|
  pr.reset
  begin
    n = pr.execute({}, head.b, 0)
    puts "#{name}: #{n} #{pr.finished?}"
  rescue Puma::HttpParserError => e
    puts "#{name}: #{e.message}"
  end
end
