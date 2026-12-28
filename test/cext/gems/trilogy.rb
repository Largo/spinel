# gem: trilogy 2.13.3
# Trilogy's connection against a server in a thread of this program that speaks
# MySQL's protocol and answers the statements used here from a table. The gem's
# trilogy.rb and error.rb make a class of each Errno one and evaluate a text
# built when they run, which Spinel refuses, so what the extension needs of
# them is written here.
class Trilogy
  module Error
    attr_reader :error_code
  end

  module ConnectionError
    include Error
  end

  module SyscallError
    def self.from_errno(errno, message) = SystemCallError.new(message, errno)
  end

  class BaseError < StandardError
    include Error

    def initialize(error_message = nil, error_code = nil)
      super(error_code ? "#{error_code}: #{error_message}" : error_message)
      @error_code = error_code
    end
  end

  class BaseConnectionError < BaseError
    include ConnectionError
  end

  class ClientError < BaseError; end
  class QueryError < ClientError; end
  class CastError < ClientError; end
  class TimeoutError < BaseConnectionError; end
  class EOFError < BaseConnectionError; end
  class AuthPluginError < BaseConnectionError; end

  class ProtocolError < BaseError
    ERROR_CODES = { 1205 => TimeoutError, 1045 => BaseConnectionError, 1064 => QueryError }.freeze

    def self.from_code(message, code) = ERROR_CODES.fetch(code, self).new(message, code)
  end

  class SSLError < BaseError
    include ConnectionError
  end

  class ConnectionClosed < IOError
    include ConnectionError
  end
end
require "bigdecimal"
require "socket"
require "trilogy/version"
require "trilogy/result"
require "trilogy/cext"
require "trilogy/encoding"
require "digest"
require "date"
require "tmpdir"

class Trilogy
  attr_reader :encoding

  def initialize(options = {})
    mysql_encoding = options[:encoding] || "utf8mb4"
    @encoding = Trilogy::Encoding.find(mysql_encoding)
    socket = options[:host] ? TCPSocket.new(options[:host], options[:port]) : UNIXSocket.new(options[:socket])
    _connect(socket, @encoding, Trilogy::Encoding.charset(mysql_encoding), options)
  ensure
    socket&.close
  end

  def query(sql) = _query(sql)
  def escape(text) = _escape(text)
  def in_transaction? = (server_status & SERVER_STATUS_IN_TRANS) != 0

  def query_with_flags(sql, flags)
    old_flags = query_flags
    self.query_flags = flags
    query(sql)
  ensure
    self.query_flags = old_flags
  end
end

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue Trilogy::Error, ArgumentError, TypeError, EncodingError, SystemCallError => e
  puts "#{label}: #{e.class}: #{e.message.gsub(/:\d{4,5}\b/, ":PORT")}"
end

class Mini
  TYPES = { decimal: 246, tiny: 1, short: 2, long: 3, float: 4, double: 5, null: 6, timestamp: 7, longlong: 8, int24: 9, date: 10,
            time: 11, datetime: 12, year: 13, bit: 16, json: 245, blob: 252, string: 253 }.freeze
  SALT = "abcdefghijklmnopqrst"
  STATUS = 2

  attr_reader :port, :path, :log

  def initialize(dir)
    @path = File.join(dir, "mini.sock")
    @tcp = TCPServer.new("127.0.0.1", 0)
    @unix = UNIXServer.new(@path)
    @port = @tcp.addr[1]
    @log = []
    @threads = [@tcp, @unix].map { |server| Thread.new { serve(server) } }
  end

  def serve(server)
    loop do
      io = server.accept
      Thread.new { talk(Link.new(io)) }
    end
  rescue IOError, SystemCallError
    nil
  end

  def int(n) = n < 251 ? [n].pack("C") : n < 65_536 ? [0xFC, n].pack("Cv") : [0xFE, n].pack("CQ<")
  def text(s) = int(s.bytesize) + s.b
  def ok(rows: 0, id: 0, status: STATUS, warnings: 0) = "\0".b + int(rows) + int(id) + [status, warnings].pack("vv")
  def error(code, state, message) = [0xFF, code].pack("Cv") + "##{state}#{message}".b
  def eof(status) = [0xFE, 0, status].pack("Cvv")

  # One connection: its packets, numbered from the client's last one.
  class Link
    def initialize(io)
      @io = io
      @seq = 0
    end

    def write(body)
      @io.write([body.bytesize].pack("V")[0, 3] + [@seq & 255].pack("C") + body)
      @seq += 1
    end

    def read
      head = @io.read(4) or return
      @seq = head.getbyte(3) + 1
      size = (head[0, 3] + "\0").unpack1("V")
      size.zero? ? "".b : @io.read(size)
    end

    def close = @io.close
  end

  def column(name, type, flags, length, decimals)
    charset = %i[string json].include?(type) ? 45 : 63
    text("def") + text("db") + text("t") + text("t") + text(name) + text(name) + "\x0C".b +
      [charset, length, TYPES.fetch(type), flags, decimals].pack("vVCvC") + "\0\0".b
  end

  def rows(io, columns, rows, status = STATUS)
    io.write(int(columns.size))
    columns.each { |name, type, flags, length, decimals| io.write(column(name, type, flags || 0, length || 20, decimals || 0)) }
    io.write(eof(status))
    rows.each { |row| io.write(row.map { |v| v.nil? ? "\xFB".b : text(v) }.join.b) }
    io.write(eof(status))
  end

  def talk(io)
    caps = 0x0008A20B | 0x00010000 | 0x00020000
    io.write("\x0A8.0.36-mini\0".b + [7].pack("V") + SALT[0, 8] + "\0" + [caps & 0xFFFF, 45, STATUS, caps >> 16, 21].pack("vCvvC") +
                    "\0" * 10 + SALT[8..] + "\0" + "mysql_native_password\0")
    hello = io.read or return
    user, rest = hello.byteslice(32..).split("\0", 2)
    size = rest.getbyte(0)
    given = rest.byteslice(1, size)
    db = rest.byteslice(1 + size..).split("\0").first
    @log << "login #{user} #{db}"
    unless user != "root" || given == scramble("secret")
      io.write(error(1045, "28000", "Access denied for user 'root'"))
      return
    end
    io.write(ok)
    while (packet = io.read)
      case packet.getbyte(0)
      when 1 then break
      when 2 then @log << "db #{packet.byteslice(1..)}"; io.write(packet.end_with?("nope") ? error(1049, "42000", "Unknown database 'nope'") : ok)
      when 3 then @log << packet.byteslice(1..); break if query(io, packet.byteslice(1..)) == :drop
      when 14 then io.write(ok)
      when 27 then @log << "option #{packet.byteslice(1, 2).unpack1("v")}"; io.write(ok)
      else io.write(error(1047, "08S01", "Unknown command"))
      end
    end
  rescue SystemCallError, IOError
    nil
  ensure
    io.close
  end

  def scramble(password)
    one = Digest::SHA1.digest(password)
    two = Digest::SHA1.digest(SALT.b + Digest::SHA1.digest(one))
    one.bytes.zip(two.bytes).map { |a, b| a ^ b }.pack("C*")
  end

  NUMBERS = [["t", :tiny, 0, 4], ["flag", :tiny, 0, 1], ["l", :long], ["ll", :longlong], ["ull", :longlong, 32], ["y", :year, 32], ["f", :float],
             ["d", :double], ["dec", :decimal, 0, 12, 2], ["whole", :decimal, 0, 12, 0]].freeze

  def query(io, sql)
    case sql
    when "BEGIN" then io.write(ok(status: STATUS | 1))
    when /\AINSERT/ then io.write(ok(rows: 3, id: 1234, warnings: 2))
    when "SELECT numbers"
      rows(io, NUMBERS, [%w[-5 1 2147483647 -9223372036854775808 18446744073709551615 2026 1.5 -2.5e10 12.34 99], [nil] * 10])
    when "SELECT times"
      rows(io, [["dt", :datetime], ["ts", :timestamp], ["day", :date], ["at", :time], ["zero", :datetime]],
           [["2026-12-26 01:02:03", "1999-12-31 23:59:59.123456", "2026-02-28", "12:34:56", "0000-00-00 00:00:00"]])
    when "SELECT text"
      rows(io, [["s", :string], ["b", :blob], ["j", :json], ["bit", :bit, 32, 1]], [["h\u00e9llo", "\xFF\x00\x01".b, '{"a":1}', "\x01"], ["", "", "[]", "\x00"], ["x" * 300, "y" * 70_000, "{}", "\x01"]])
    when "SELECT none" then rows(io, [["a", :long], ["b", :string]], [])
    when "SELECT many" then rows(io, [["i", :long], ["s", :string]], Array.new(2000) { |i| [i.to_s, "row #{i}"] })
    when "SELECT bad date" then rows(io, [["d", :date]], [["2026-00-10"]])
    when "SELECT 1; SELECT 2"
      rows(io, [["1", :long]], [["1"]], STATUS | 8)
      rows(io, [["2", :long]], [["2"]])
    when "select @@hostname" then rows(io, [["@@hostname", :string]], [["mini.example"]])
    when "SLOW" then sleep 0.3; io.write(ok)
    when "DROP" then return :drop
    when "LOCK" then io.write(error(1205, "HY000", "Lock wait timeout exceeded"))
    else io.write(error(1064, "42000", "You have an error in your SQL syntax near '#{sql}'"))
    end
  end

  def close
    [@tcp, @unix].each(&:close)
    @threads.each(&:join)
  end
end

p Trilogy::VERSION, Trilogy::TLS_VERSION_12, Trilogy::SSL_DISABLED, Trilogy::QUERY_FLAGS_DEFAULT, Trilogy::CHARSET_UTF8MB4_GENERAL_CI
p Trilogy::Encoding.find("utf8mb4"), Trilogy::Encoding.find("latin1"), Trilogy::Encoding.charset("utf8mb4")
try("an encoding") { Trilogy::Encoding.find("utf16") }

Dir.mktmpdir do |dir|
  mini = Mini.new(dir)
  puts "-- connecting"
  client = Trilogy.new(host: "127.0.0.1", port: mini.port, username: "root", password: "secret", database: "shop", read_timeout: 60, write_timeout: 60)
  p client.closed?, client.server_version, client.encoding, client.ping, client.check
  p client.server_status, client.in_transaction?
  p client.read_timeout, client.write_timeout, client.query_flags, mini.log
  try("a wrong password") { Trilogy.new(host: "127.0.0.1", port: mini.port, username: "root", password: "no") }

  puts "-- queries"
  result = client.query("SELECT numbers")
  p result.class, result.fields, result.rows, result.count, result.query_time.class, result.affected_rows, result.last_insert_id
  p result.each_hash.first, result.to_a == result.rows, result.map(&:size), result.in_transaction?
  p client.query("SELECT times").rows
  text = client.query("SELECT text").rows
  p text[0], text[0].first(3).map(&:encoding), text[1], text[2].map(&:size)
  p client.query("SELECT none").fields, client.query("SELECT none").rows, client.query("SELECT none").to_a
  many = client.query("SELECT many")
  p many.count, many.rows.first, many.rows.last, many.rows.sum { |row| row[0] }
  result = client.query("INSERT INTO t")
  p result.rows, result.affected_rows, result.last_insert_id, client.affected_rows, client.last_insert_id, client.warning_count
  p client.query("BEGIN").in_transaction?, client.in_transaction?
  p client.last_gtid

  puts "-- flags"
  p client.query_with_flags("SELECT numbers", Trilogy::QUERY_FLAGS_NONE).rows.first
  p client.query_with_flags("SELECT numbers", Trilogy::QUERY_FLAGS_CAST | Trilogy::QUERY_FLAGS_CAST_BOOLEANS).rows.first
  p client.query_with_flags("SELECT numbers", Trilogy::QUERY_FLAGS_CAST | Trilogy::QUERY_FLAGS_CAST_ALL_DECIMALS_TO_BIGDECIMALS).rows.first.last
  p client.query_with_flags("SELECT many", Trilogy::QUERY_FLAGS_DEFAULT | Trilogy::QUERY_FLAGS_FLATTEN_ROWS).rows.first(4)
  p client.query_flags == Trilogy::QUERY_FLAGS_DEFAULT

  puts "-- several results"
  client.set_server_option(Trilogy::SET_SERVER_MULTI_STATEMENTS_ON)
  p client.query("SELECT 1; SELECT 2").rows, client.more_results_exist?, client.next_result.rows, client.more_results_exist?, client.next_result
  p client.query("SELECT none").rows, client.abandon_results!, client.query("SELECT none").rows
  p client.change_db("other"), client.select_db("third"), mini.log.last(2)
  try("no such database") { client.change_db("nope") }

  puts "-- escape and errors"
  p client.escape("it's \"q\" \\ \0 \n \r \x1A \u00e9"), client.escape(""), client.escape("plain").encoding
  try("no String") { client.escape(5) }
  try("no String") { client.query(nil) }
  begin
    client.query("SELEKT")
  rescue Trilogy::QueryError => e
    p e.class, e.error_code, e.message
  end
  try("a lock") { client.query("LOCK") }
  p client.ping
  try("a date") { client.query("SELECT bad date") }
  try("after it") { client.ping }
  client = Trilogy.new(host: "127.0.0.1", port: mini.port, username: "root", password: "secret")

  puts "-- closing"
  client.read_timeout = 0.05
  p client.read_timeout
  try("a slow answer") { client.query("SLOW") }
  try("after it") { client.query("SELECT none") }
  other = Trilogy.new(socket: mini.path, username: "guest")
  p other.query("SELECT none").fields, other.close, other.closed?
  try("closed") { other.query("SELECT none") }
  try("closed") { other.ping }
  other = Trilogy.new(host: "127.0.0.1", port: mini.port, username: "guest")
  try("dropped") { other.query("DROP") }
  p other.close
  mini.close
end
