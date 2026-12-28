# gem: puma 8.2.1
# The extension (HttpParser, MiniSSL) and the Ruby files of the gem that stand
# on it; a TLS handshake runs up to the server's answer to a ClientHello.
require "puma/detect"
require "puma/http_parser_error"
require "puma/puma_http11"
require "puma/minissl"
require "puma/minissl/context_builder"
require "puma/io_buffer"
require "puma/null_io"
require "puma/json_serialization"
require "puma/const"
require "socket"
require "tmpdir"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

# ---- the HTTP parser ----
def parse(text, start = 0)
  env = {}
  parser = Puma::HttpParser.new
  n = parser.execute(env, text, start)
  [n, parser.nread, parser.finished?, parser.error?, env, parser.body]
end
get = "GET /path/to;x=1?a=b&c=%20#frag HTTP/1.1\r\nHost: example.com:8080\r\nAccept: */*\r\nX-Custom-Name: v1\r\n\r\n"
try("get") { parse(get) }
try("methods") { %w[GET POST PUT DELETE PATCH OPTIONS HEAD FOO_BAR A-B].map { |m| parse("#{m} / HTTP/1.1\r\n\r\n")[4]["REQUEST_METHOD"] } }
try("post") { parse("POST /up HTTP/1.0\r\nContent-Length: 5\r\nContent-Type: text/plain\r\n\r\nhello") }
try("full uri") { parse("GET http://example.com/x?y HTTP/1.1\r\n\r\n") }
try("star") { parse("OPTIONS * HTTP/1.1\r\n\r\n") }
try("no version") { parse("GET /\r\n\r\n") }
try("every common field") do
  names = %w[Accept Accept-Charset Accept-Encoding Accept-Language Allow Authorization Cache-Control Connection Content-Encoding
             Content-Length Content-Type Cookie Date Expect From Host If-Match If-Modified-Since If-None-Match If-Range
             If-Unmodified-Since Keep-Alive Max-Forwards Pragma Proxy-Authorization Range Referer TE Trailer Transfer-Encoding
             Upgrade User-Agent Via X-Forwarded-For X-Real-Ip Warning Not_Common lower-case UPPER]
  parse("GET / HTTP/1.1\r\n" + names.each_with_index.map { |n, i| "#{n}: v#{i}\r\n" }.join + "\r\n")[4]
end
try("duplicate") { parse("GET / HTTP/1.1\r\nVia: a\r\nVia: b\r\nX-A: 1\r\nX-A:\r\nx-a:  3 \t\r\n\r\n")[4] }
try("empty value") { parse("GET / HTTP/1.1\r\nX-Empty:\r\nX-Space:   \r\n\r\n")[4] }
try("binary value") { r = parse("GET / HTTP/1.1\r\nX-Bin: \xff\xfe\r\n\r\n".b)[4]; [r["HTTP_X_BIN"], r["HTTP_X_BIN"].encoding] }
try("key encoding") { parse(get)[4].map { |k, v| [k.encoding, k.frozen?, v.encoding, v.frozen?] }.uniq }
["example.com", "example.com:80", "[::1]", "[::1]:80", "a%20b", "", "ex ample", "[::1", "[]", "a:b", ":80", "a/b", "[::g]", "%zz", "a:"].each do |host|
  try("host #{host.inspect}") { parse("GET / HTTP/1.1\r\nHost: #{host}\r\n\r\n")[4]["HTTP_HOST"] }
end
try("two hosts") { parse("GET / HTTP/1.1\r\nHost: a\r\nHost: b\r\n\r\n") }
["GET / HTTP/1.1\r\nBad Header: x\r\n\r\n", "\x16\x03\x01\x02\x00", "GET /\xc3\xa9 HTTP/1.1\r\n\r\n", "get / HTTP/1.1\r\n\r\n",
 "GET  / HTTP/1.1\r\n\r\n", "GET / HTTP/1.1\nHost: a\n\n", "GET / HTTP/x\r\n\r\n", "GET /?q=\xff HTTP/1.1\r\n\r\n"].each_with_index do |bad, i|
  try("bad #{i}") { parse(bad) }
end
try("rescue as gem error") { begin; parse("bad"); parse("G@T / HTTP/1.1\r\n\r\n"); rescue Puma::HttpParserError => e; [e.class.ancestors.include?(StandardError), e.message.size] end }
{ "name" => "GET / HTTP/1.1\r\n#{"N" * 257}: v\r\n\r\n", "name ok" => "GET / HTTP/1.1\r\n#{"N" * 256}: v\r\n\r\n",
  "value" => "GET / HTTP/1.1\r\nX: #{"v" * (80 * 1024 + 1)}\r\n\r\n", "value ok" => "GET / HTTP/1.1\r\nX: #{"v" * (80 * 1024)}\r\n\r\n",
  "uri" => "GET /#{"u" * 12288} HTTP/1.1\r\n\r\n", "path" => "GET /#{"p" * 8192} HTTP/1.1\r\n\r\n",
  "query" => "GET /?#{"q" * 10241} HTTP/1.1\r\n\r\n", "query ok" => "GET /?#{"q" * 10240} HTTP/1.1\r\n\r\n",
  "fragment" => "GET /##{"f" * 1025} HTTP/1.1\r\n\r\n",
  "header" => "GET / HTTP/1.1\r\n" + "X: #{"v" * 60000}\r\n" * 2 + "\r\n" }.each do |what, text|
  try("limit #{what}") { parse(text).values_at(0, 1, 2, 3) }
end
try("incremental") do
  parser = Puma::HttpParser.new; env = {}; n = 0; steps = []; buffer = +""
  get.chars.each_slice(9) do |part|
    buffer << part.join
    n = parser.execute(env, buffer, n)
    steps << [n, parser.finished?]
  end
  [steps.last, steps.size, env, parser.finish]
end
try("byte by byte") do
  parser = Puma::HttpParser.new; env = {}; n = 0; buffer = +""
  get.each_char { |c| buffer << c; n = parser.execute(env, buffer, n) }
  [n, parser.finished?, env.size, env["HTTP_X_CUSTOM_NAME"]]
end
try("reset") do
  parser = Puma::HttpParser.new
  first = {}; parser.execute(first, get, 0)
  before = [parser.finished?, parser.nread, parser.finish]
  r = parser.reset
  second = {}; parser.execute(second, "GET /two HTTP/1.1\r\n\r\n", 0)
  [before, r, first["REQUEST_PATH"], second, parser.finished?]
end
try("finish early") { parser = Puma::HttpParser.new; parser.execute({}, "GET / HT", 0); [parser.finish, parser.error?, parser.finished?] }
try("fresh") { parser = Puma::HttpParser.new; [parser.nread, parser.finished?, parser.error?, parser.body] }
try("start past end") { Puma::HttpParser.new.execute({}, "abc", 3) }
try("empty data") { Puma::HttpParser.new.execute({}, "", 0) }
try("start inside") { parse("XXXXGET / HTTP/1.1\r\n\r\n", 4) }
try("keep-alive pipeline") do
  text = "GET /1 HTTP/1.1\r\n\r\nGET /2 HTTP/1.1\r\n\r\n"; out = []
  parser = Puma::HttpParser.new; at = 0
  2.times { env = {}; at += parser.execute(env, text.byteslice(at..), 0); out << env["REQUEST_PATH"]; parser.reset }
  [out, at == text.size]
end
class QuietParser < Puma::HttpParser
  attr_reader :log
  def initialize; super; @log = []; end
  def execute(env, data, start = 0) = (@log << data.size; super)
end
try("subclass") { q = QuietParser.new; env = {}; [q.execute(env, "GET /sub HTTP/1.1\r\n\r\n"), env["REQUEST_PATH"], q.log, q.class, q.is_a?(Puma::HttpParser)] }
try("many") { (1..200).sum { |i| parse("GET /#{i} HTTP/1.1\r\nX-Number: #{i}\r\n\r\n")[4]["HTTP_X_NUMBER"].to_i } }
try("methods list") { Puma::HttpParser.instance_methods(false).sort }
try("child subreaper") { Puma.enable_child_subreaper }

# ---- MiniSSL ----
SSL = Puma::MiniSSL
try("versions") { [SSL::OPENSSL_VERSION.start_with?("OpenSSL "), SSL::OPENSSL_LIBRARY_VERSION[/\AOpenSSL \d/], SSL::HAS_TLS1_3, SSL.check] }
try("Engine.new") { SSL::Engine.new }
try("SSLError") { SSL::SSLError.superclass }
Dir.mktmpdir do |dir|
  key, cert, locked = %w[key.pem cert.pem locked.pem].map { |f| File.join(dir, f) }
  system("openssl ecparam -name prime256v1 -genkey -noout -out #{key} 2>/dev/null")
  system("openssl req -x509 -new -key #{key} -subj /CN=localhost -days 2 -out #{cert} 2>/dev/null")
  system("openssl ec -in #{key} -aes128 -passout pass:secret -out #{locked} 2>/dev/null")
  short = ->(text) { text.gsub(dir, "DIR").gsub(/error:[0-9A-F]+:/, "error:") }
  attempt = ->(name, &work) do
    r = work.call
    puts "#{name}: #{r.inspect}"
  rescue StandardError => e
    puts "#{name}: #{e.class}: #{short.(e.message)}"
  end
  context = ->(**options) do
    ctx = SSL::Context.new
    ctx.key = key; ctx.cert = cert
    options.each { |name, value| ctx.public_send(:"#{name}=", value) }
    ctx
  end
  attempt.("context") { c = context.(); [c.key == key, c.cert == cert, c.check, c.no_tlsv1, c.reuse] }
  attempt.("no key") { SSL::Context.new.check }
  attempt.("missing file") { SSL::Context.new.key = "/nonexistent/key" }
  attempt.("bad flag") { SSL::Context.new.no_tlsv1 = 3 }
  attempt.("bad pem") { SSL::Context.new.cert_pem = 3 }
  %w[off dflt 100 100,20 ,30].each { |v| attempt.("reuse #{v}") { c = SSL::Context.new; c.reuse = v; [c.reuse, c.reuse_cache_size, c.reuse_timeout] } }
  attempt.("server context") { s = SSL::SSLContext.new(context.()); [s.class, s.frozen?] }
  attempt.("options") do
    SSL::SSLContext.new(context.(no_tlsv1: true, no_tlsv1_1: true, reuse: "100,20", verify_mode: SSL::VERIFY_NONE,
                                 ssl_cipher_filter: "HIGH:!aNULL", ssl_ciphersuites: "TLS_AES_128_GCM_SHA256",
                                 verification_flags: SSL::VERIFICATION_FLAGS["PARTIAL_CHAIN"], ca: cert)).class
  end
  attempt.("pem strings") { c = SSL::Context.new; c.key_pem = File.read(key); c.cert_pem = File.read(cert); c.check; SSL::SSLContext.new(c).class }
  attempt.("bad key pem") { c = SSL::Context.new; c.key_pem = "junk"; c.cert_pem = File.read(cert); SSL::SSLContext.new(c) }
  attempt.("bad cert pem") { c = SSL::Context.new; c.key_pem = File.read(key); c.cert_pem = "junk"; SSL::SSLContext.new(c) }
  attempt.("cert as key") { c = SSL::Context.new; c.key = cert; c.cert = cert; SSL::SSLContext.new(c) }
  attempt.("key as cert") { c = SSL::Context.new; c.key = key; c.cert = key; SSL::SSLContext.new(c) }
  attempt.("cipher filter") { SSL::SSLContext.new(context.(ssl_cipher_filter: "NOPE")).class }
  attempt.("verify flags type") { SSL::SSLContext.new(context.(verification_flags: "x")) }
  attempt.("locked key") { SSL::SSLContext.new(context.(key: locked, key_password_command: "echo secret")).class }
  attempt.("wrong password") { SSL::SSLContext.new(context.(key: locked, key_password_command: "echo wrong")) }
  attempt.("password command fails") { SSL::SSLContext.new(context.(key: locked, key_password_command: "echo no >&2; exit 3")) }
  attempt.("no such reader") { SSL::SSLContext.new(Object.new) }

  class Writer
    attr_reader :lines
    def initialize = @lines = []
    def error(text) = @lines << text
  end
  attempt.("builder") do
    log = Writer.new
    params = {"key" => key, "cert" => cert, "no_tlsv1" => "true", "verify_mode" => "none", "ssl_cipher_filter" => "HIGH", "reuse" => "dflt",
              "verification_flags" => "CRL_CHECK,X509_STRICT"}
    c = SSL::ContextBuilder.new(params, log).context
    [c.verify_mode, c.no_tlsv1, c.no_tlsv1_1, c.ssl_cipher_filter, c.verification_flags, c.reuse, log.lines, SSL::SSLContext.new(c).class]
  end
  attempt.("builder errors") { log = Writer.new; SSL::ContextBuilder.new({"verify_mode" => "odd"}, log).context; log.lines }

  server = SSL::SSLContext.new(context.())
  # a TLS 1.2 ClientHello that offers ECDHE-ECDSA with P-256
  hello = lambda do |version|
    ciphers = [0xc02b, 0xc02c, 0xc009, 0xc00a].pack("n*")
    extensions = [10, 4, 2, 23].pack("n4") + [11, 2, 1, 0].pack("nnCC") + [13, 8, 6, 0x0403, 0x0203, 0x0804].pack("n6")
    body = [version].pack("n") + "r" * 32 + "\0" + [ciphers.bytesize].pack("n") + ciphers + "\x01\0" + [extensions.bytesize].pack("n") + extensions
    handshake = "\x01" + [body.bytesize].pack("N")[1..] + body
    ("\x16\x03\x01".b + [handshake.bytesize].pack("n") + handshake.b).b
  end
  records = lambda do |bytes|
    out = []
    until bytes.empty?
      type, major, minor, size = bytes.unpack("CCCn")
      out << [type, major, minor, type == 21 ? bytes.byteslice(5, size).unpack("C*") : bytes.getbyte(5)]
      bytes = bytes.byteslice(5 + size..)
    end
    out
  end
  attempt.("engine fresh") { e = SSL::Engine.server(server); [e.class, e.init?, e.read, e.extract, e.peercert, e.shutdown, e.ssl_vers_st] }
  attempt.("server hello") do
    e = SSL::Engine.server(server)
    bytes = hello.(0x0303)
    sent = [e.inject(bytes) == bytes.bytesize, e.read]
    answer = +"".b
    while (part = e.extract) do answer << part end
    [sent, records.(answer), e.init?, e.ssl_vers_st, e.extract]
  end
  attempt.("hello in pieces") do
    e = SSL::Engine.server(server)
    hello.(0x0303).each_char.each_slice(7) { |part| e.inject(part.join); e.read }
    records.(e.extract).first
  end
  attempt.("old hello") { e = SSL::Engine.server(SSL::SSLContext.new(context.(no_tlsv1_1: true))); e.inject(hello.(0x0301)); e.read }
  attempt.("plain http") { e = SSL::Engine.server(server); e.inject(get); e.read }
  attempt.("garbage") { e = SSL::Engine.server(server); e.inject("\x17\x03\x01\x00\x01x"); e.read }
  attempt.("alert") { e = SSL::Engine.server(server); e.inject("\x15\x03\x01\x00\x02\x02\x28"); e.read }
  attempt.("inject empty") { SSL::Engine.server(server).inject("") }
  attempt.("inject type") { SSL::Engine.server(server).inject(5) }
  attempt.("write early") { SSL::Engine.server(server).write("data") }
  attempt.("server type") { SSL::Engine.server(5) }
  attempt.("client") { e = SSL::Engine.client; first = e.read; hi = e.extract; [e.class, first, hi.encoding, hi.getbyte(0), hi.getbyte(1), e.init?, e.ssl_vers_st] }
  attempt.("client write") { e = SSL::Engine.client; [e.write("x"), e.extract.getbyte(0)] }

  attempt.("socket") do
    here, there = UNIXSocket.pair
    s = SSL::Socket.new(here, SSL::Engine.server(server))
    there.write(hello.(0x0303))
    first = s.read_nonblock(1024, exception: false)
    answer = there.readpartial(16384)
    raised = begin; s.read_nonblock(1024); rescue IO::WaitReadable => e; e.class; end
    state = [first, records.(answer).size, raised, s.ssl_version_state, s.closed?, s.to_io.equal?(here), s.peercert, s.write_pending?, s.write("")]
    there.close
    eof = begin; s.readpartial(10); rescue EOFError => e; e.message; end
    s.close
    state + [eof, s.closed?, here.closed?]
  end
end

# ---- what the gem builds on its own ----
try("io buffer") do
  b = Puma::IOBuffer.new
  empty = b.empty?
  n = b.append("one", " ", "two")
  b << "!"
  r = [empty, n, b.empty?, b.to_s, b.read_and_reset, b.empty?, b.string.encoding]
  b.append("x"); b.reset
  r + [b.to_s, b.is_a?(StringIO)]
end
try("null io") do
  io = Puma::NullIO.new
  buffer = +"old"
  [io.gets, io.read, io.read(3), io.read(0, buffer), buffer, io.eof?, io.size, io.external_encoding, io.closed?, io.sync]
end
try("null io negative") { Puma::NullIO.new.read(-1) }
try("null io buffer") { Puma::NullIO.new.read(1, 5) }
try("json") { Puma::JSONSerialization.generate({"a" => [1, 2.5, nil, true, false, "q\"\\\n"], b: {"c" => []}}) }
try("json key") { Puma::JSONSerialization.generate({1 => 2}) }
try("json value") { Puma::JSONSerialization.generate([Object]) }
try("const") { [Puma::Const::VERSION, Puma::Const::HTTP_STATUS_CODES[404], Puma::Const::STATUS_WITH_NO_ENTITY_BODY[204], Puma::Const::LINE_END] }
try("detect") { [Puma.jruby?, Puma.windows?, Puma::IS_LINUX, Puma.forkable?, Puma::HAS_NATIVE_IO_WAIT] }
