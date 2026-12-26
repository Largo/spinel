# gem: hiredis-client 0.32.0
# gem: redis-client 0.32.0
# The connection of the hiredis driver, against a server in a thread of this
# program that speaks RESP3 and knows the commands used here. RedisClient's
# own Ruby files include modules into classes held in variables, which Spinel
# refuses, so the errors the extension raises are written here.
require "socket"
require "tmpdir"

class RedisClient
  class Error < StandardError
    attr_reader :config, :retry_attempt, :next_error

    def self.with_config(message, config = nil)
      error = new(message)
      error._set_config(config)
      error
    end

    def _set_config(config) = @config = config
    def _set_retry_attempt(retry_attempt) = @retry_attempt = retry_attempt
    def _set_next_error(error) = @next_error = error
    def _set_command(command) = nil
  end

  class ProtocolError < Error; end
  class DeadlineExceededError < Error; end
  class ConnectionError < Error; end
  class CannotConnectError < ConnectionError; end
  class TimeoutError < ConnectionError; end
  class ReadTimeoutError < TimeoutError; end
  class WriteTimeoutError < TimeoutError; end

  class CommandError < Error
    attr_reader :command, :code

    def self.parse(message)
      code = message.split(" ", 2).first
      klass = code == "WRONGTYPE" ? WrongTypeError : self
      klass.new(message.strip, code)
    end

    def initialize(message = nil, code = nil)
      super(message)
      @code = code
    end

    def _set_command(command) = @command = command
  end

  class WrongTypeError < CommandError; end
end
require "redis_client/hiredis_connection"

class Config
  attr_reader :host, :port, :path, :ssl_context, :read_timeout

  def initialize(host: nil, port: nil, path: nil, read_timeout: 1.0)
    @host = host
    @port = port
    @path = path
    @read_timeout = read_timeout
  end

  def server_key = [@path, @host, @port].freeze
end

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue RedisClient::Error, ArgumentError, TypeError, RuntimeError => e
  puts "#{label}: #{e.class}: #{e.message.gsub(/:\d{4,5}\b/, ":PORT")}"
end

class Mini
  attr_reader :port, :path, :log

  def initialize(dir)
    @path = File.join(dir, "mini.sock")
    @tcp = TCPServer.new("127.0.0.1", 0)
    @unix = UNIXServer.new(@path)
    @port = @tcp.addr[1]
    @store = {}
    @log = []
    @threads = [Thread.new { serve(@tcp) }, Thread.new { serve(@unix) }]
  end

  def serve(server)
    loop do
      io = server.accept
      Thread.new { talk(io) }
    end
  rescue IOError, SystemCallError
    nil
  end

  def read_command(io)
    head = io.gets or return
    return head.split unless head.start_with?("*")
    Array.new(head[1..].to_i) do
      size = io.gets[1..].to_i
      io.read(size + 2)[0, size]
    end
  end

  def bulk(text) = text ? "$#{text.bytesize}\r\n#{text}\r\n" : "_\r\n"
  def list(items) = "*#{items.size}\r\n" + items.map { |i| bulk(i) }.join

  def talk(io)
    while (command = read_command(io))
      name, *args = command
      @log << name
      case name
      when "DROP" then break
      when "SLOW" then sleep args[0].to_f; io.write("+late\r\n")
      when "PIECES" then io.write("$4\r\nsl"); io.flush; sleep 0.03; io.write("ow\r\n")
      when "SUBSCRIBE"
        args.each_with_index { |a, i| io.write(">3\r\n#{bulk("subscribe")}#{bulk(a)}:#{i + 1}\r\n") }
        io.write(">3\r\n#{bulk("message")}#{bulk(args[0])}#{bulk("hello")}")
      else io.write(answer(name, args))
      end
    end
  rescue SystemCallError, IOError
    nil
  ensure
    io.close
  end

  def answer(name, args)
    case name
    when "PING" then "+PONG\r\n"
    when "SET" then @store[args[0]] = args[1]; "+OK\r\n"
    when "GET" then bulk(@store[args[0]])
    when "ECHO" then bulk(args[0])
    when "INCR" then n = @store[args[0]].to_i + 1; @store[args[0]] = n.to_s; ":#{n}\r\n"
    when "LIST" then list(args)
    when "MAP" then "%#{args.size / 2}\r\n" + args.map { |a| bulk(a) }.join
    when "SETOF" then "~#{args.size}\r\n" + args.map { |a| bulk(a) }.join
    when "RAW" then args[0]
    when "TYPE" then "-WRONGTYPE Operation against a key holding the wrong kind of value\r\n"
    else "-ERR unknown command '#{name}'\r\n"
    end
  end

  def close
    [@tcp, @unix].each(&:close)
    @threads.each(&:join)
  end
end

Hiredis = RedisClient::HiredisConnection
def connect(config, connect: 1.0, read: 1.0, write: 1.0, deadline: nil)
  Hiredis.new(config, connect_timeout: connect, read_timeout: read, write_timeout: write, deadline: deadline)
end
def now = Process.clock_gettime(Process::CLOCK_MONOTONIC)

p Hiredis.superclass, Hiredis.include?(RedisClient::ConnectionMixin), Hiredis::SSLContext.name

Dir.mktmpdir do |dir|
  mini = Mini.new(dir)
  config = Config.new(host: "127.0.0.1", port: mini.port)
  redis = connect(config)

  puts "-- commands"
  p redis.connected?, redis.call(["PING"], nil), redis.revalidate
  p redis.call(["SET", "key", "value"], nil), redis.call(["GET", "key"], nil), redis.call(["GET", "none"], nil)
  echo = redis.call(["ECHO", "h\u00e9 \u2713"], nil)
  p echo, echo.encoding
  p redis.call(["ECHO", "a\0\r\nb"], nil), redis.call(["ECHO", "\xFF\xFE".b], nil).bytes, redis.call(["ECHO", ""], nil)
  p redis.call(["LIST", "a", "b", "3"], nil)
  p redis.write(["PING"]), redis.read
  big = "0123456789" * 30_000
  p redis.call(["SET", "big", big], nil), redis.call(["GET", "big"], nil) == big
  p redis.call(["PIECES"], nil)

  puts "-- replies"
  p redis.call(["MAP", "a", "1", "b", "2"], nil), redis.call(["SETOF", "x", "y"], nil)
  { "true" => "#t\r\n", "false" => "#f\r\n", "null" => "_\r\n", "integer" => ":-42\r\n", "double" => ",3.25\r\n",
    "infinity" => ",inf\r\n", "verbatim" => "=7\r\ntxt:abc\r\n", "nested" => "*3\r\n%1\r\n+k\r\n*2\r\n:1\r\n#t\r\n~1\r\n,0.5\r\n*0\r\n",
    "empty map" => "%0\r\n", "null bulk" => "$-1\r\n", "null array" => "*-1\r\n" }.each do |name, raw|
    try(name) { redis.call(["RAW", raw], nil) }
  end
  value = redis.call(["RAW", "+status\r\n"], nil)
  p value, value.frozen?

  puts "-- errors"
  try("an error") { redis.call(["NOPE"], nil) }
  begin
    redis.call(["TYPE", "x"], nil)
  rescue RedisClient::CommandError => e
    p e.class, e.command, e.code, e.message, e.config.equal?(config)
  end
  p redis.connected?, redis.call(["PING"], nil)
  p redis.call(["RAW", "*2\r\n:1\r\n-ERR inner\r\n"], nil).map(&:class)
  try("no String") { redis.write(["ECHO", 5]) }
  try("no Array") { redis.write("PING") }

  puts "-- pipelines"
  redis = connect(config)
  p redis.call_pipelined([["SET", "a", "1"], ["INCR", "a"], ["LIST", "1"], ["GET", "a"]], nil)
  try("an error in a pipeline") { redis.call_pipelined([["PING"], ["NOPE"], ["PING"]], nil) }
  p redis.call_pipelined([["PING"], ["NOPE"]], nil, exception: false).map(&:class)
  p redis.call_pipelined([["SLOW", "0.02"], ["PING"]], [1, nil])
  many = redis.call_pipelined(Array.new(500) { |i| ["ECHO", "v#{i}" * (i % 7)] }, nil)
  p many.size, many.map(&:bytesize).sum

  puts "-- timeouts, deadlines and lost connections"
  redis.read_timeout = 0.05
  try("a slow answer") { redis.call(["SLOW", "0.2"], nil) }
  p redis.connected?
  p redis.reconnect, redis.call(["PING"], nil)
  p redis.call(["SLOW", "0.1"], 1)
  redis.read_timeout = nil
  p redis.call(["SLOW", "0.01"], nil), redis.read(1) == :none rescue p $!.class
  p redis.reconnect, redis.call(["PING"], nil, now + 1)
  try("past its deadline") { redis.call(["SLOW", "0.2"], nil, now + 0.03) }
  try("a deadline behind") { redis.call(["PING"], nil, now - 1) }
  p redis.connected?, redis.reconnect(now + 1)
  try("a lost connection") { redis.call(["DROP"], nil) }
  p redis.connected?, redis.reconnect, redis.connected?
  try("a big number") { redis.call(["RAW", "(3492890328409238509324850943850943825024385\r\n"], nil) }
  p redis.reconnect
  try("a protocol error") { redis.call(["RAW", "?what\r\n"], nil) }
  p redis.reconnect, redis.measure_round_trip_delay.class
  p redis.close, redis.connected?
  try("closed") { redis.write(["PING"]) }
  try("closed") { redis.read }
  p redis.reconnect, redis.call(["PING"], nil), mini.log.count("DROP")

  puts "-- a socket file"
  unix = connect(Config.new(path: mini.path))
  p unix.call(["GET", "key"], nil)
  unix.write(["SUBSCRIBE", "ch", "other"])
  3.times { p unix.read(1) }
  try("no more") { unix.read(0.02) }
  p unix.close

  puts "-- no server"
  spare = TCPServer.new("127.0.0.1", 0)
  port = spare.addr[1]
  spare.close
  try("refused") { connect(Config.new(host: "127.0.0.1", port: port)) }
  try("no such file") { connect(Config.new(path: "/nonexistent/redis.sock")) }

  puts "-- a TLS context"
  p Hiredis::SSLContext.new.class
  p Hiredis.ssl_context({ verify_mode: OpenSSL::SSL::VERIFY_NONE }).class
  try("no such CA file") { Hiredis::SSLContext.new(ca_file: "/nonexistent/ca.pem") }
  try("a certificate alone") { Hiredis::SSLContext.new(cert: "/nonexistent/cert.pem") }
  mini.close
end
