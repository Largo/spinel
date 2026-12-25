# trilogy/cext.rb -- the native methods of the trilogy gem, in Ruby.
# Fluxpinel loads no C extension, so `require "trilogy/cext"` of the gem gets
# this file. The Ruby files of the gem run unchanged on it.
#
# The extension has the client side of the protocol of MySQL in C. This file
# has it in Ruby over the socket that the gem opens, so it needs no library.
#
# The differences from the extension:
# - There is no TLS. A connection with an ssl_mode that requires it raises
#   Trilogy::SSLError, and SSL_PREFERRED_NOVERIFY connects with none.
# - caching_sha2_password works when the server has the password in its
#   cache, and over a unix socket. The full exchange over TCP needs TLS or
#   RSA, and raises Trilogy::AuthPluginError.
# - last_gtid answers nil: the session state of the server is not read.
# - The keepalive options and max_allowed_packet of the server are the ones
#   the gem sets on the socket; a query has no limit of its own here.

require "digest"
require "bigdecimal"
require "date"

class Trilogy
  TLS_VERSION_10 = 1
  TLS_VERSION_11 = 2
  TLS_VERSION_12 = 3
  TLS_VERSION_13 = 4

  SSL_DISABLED = 0
  SSL_VERIFY_IDENTITY = 1
  SSL_VERIFY_CA = 2
  SSL_REQUIRED_NOVERIFY = 3
  SSL_PREFERRED_NOVERIFY = 4

  QUERY_FLAGS_NONE = 0
  QUERY_FLAGS_CAST = 1
  QUERY_FLAGS_CAST_BOOLEANS = 2
  QUERY_FLAGS_LOCAL_TIMEZONE = 4
  QUERY_FLAGS_FLATTEN_ROWS = 8
  QUERY_FLAGS_CAST_ALL_DECIMALS_TO_BIGDECIMALS = 16
  QUERY_FLAGS_DEFAULT = QUERY_FLAGS_CAST

  SERVER_STATUS_IN_TRANS = 0x0001
  SERVER_STATUS_AUTOCOMMIT = 0x0002
  SERVER_STATUS_MORE_RESULTS_EXISTS = 0x0008
  SERVER_STATUS_NO_GOOD_INDEX_USED = 0x0010
  SERVER_STATUS_NO_INDEX_USED = 0x0020
  SERVER_STATUS_CURSOR_EXISTS = 0x0040
  SERVER_STATUS_LAST_ROW_SENT = 0x0080
  SERVER_STATUS_DB_DROPPED = 0x0100
  SERVER_STATUS_NO_BACKSLASH_ESCAPES = 0x0200
  SERVER_STATUS_METADATA_CHANGED = 0x0400
  SERVER_STATUS_QUERY_WAS_SLOW = 0x0800
  SERVER_STATUS_PS_OUT_PARAMS = 0x1000
  SERVER_STATUS_STATUS_IN_TRANS_READONLY = 0x2000
  SERVER_STATUS_SESSION_STATE_CHANGED = 0x4000

  SET_SERVER_MULTI_STATEMENTS_ON = 0
  SET_SERVER_MULTI_STATEMENTS_OFF = 1

  # The numbers of the character sets and collations of MySQL (charset.h of trilogy)
  {
    CHARSET_NONE: 0, CHARSET_BIG5_CHINESE_CI: 1, CHARSET_LATIN2_CZECH_CS: 2, CHARSET_DEC8_SWEDISH_CI: 3,
    CHARSET_CP850_GENERAL_CI: 4, CHARSET_LATIN1_GERMAN1_CI: 5, CHARSET_HP8_ENGLISH_CI: 6,
    CHARSET_KOI8R_GENERAL_CI: 7, CHARSET_LATIN1_SWEDISH_CI: 8, CHARSET_LATIN2_GENERAL_CI: 9,
    CHARSET_SWE7_SWEDISH_CI: 10, CHARSET_ASCII_GENERAL_CI: 11, CHARSET_UJIS_JAPANESE_CI: 12,
    CHARSET_SJIS_JAPANESE_CI: 13, CHARSET_CP1251_BULGARIAN_CI: 14, CHARSET_LATIN1_DANISH_CI: 15,
    CHARSET_HEBREW_GENERAL_CI: 16, CHARSET_TIS620_THAI_CI: 18, CHARSET_EUCKR_KOREAN_CI: 19,
    CHARSET_LATIN7_ESTONIAN_CS: 20, CHARSET_LATIN2_HUNGARIAN_CI: 21, CHARSET_KOI8U_GENERAL_CI: 22,
    CHARSET_CP1251_UKRAINIAN_CI: 23, CHARSET_GB2312_CHINESE_CI: 24, CHARSET_GREEK_GENERAL_CI: 25,
    CHARSET_CP1250_GENERAL_CI: 26, CHARSET_LATIN2_CROATIAN_CI: 27, CHARSET_GBK_CHINESE_CI: 28,
    CHARSET_CP1257_LITHUANIAN_CI: 29, CHARSET_LATIN5_TURKISH_CI: 30, CHARSET_LATIN1_GERMAN2_CI: 31,
    CHARSET_ARMSCII8_GENERAL_CI: 32, CHARSET_UTF8_GENERAL_CI: 33, CHARSET_CP1250_CZECH_CS: 34,
    CHARSET_UCS2_GENERAL_CI: 35, CHARSET_CP866_GENERAL_CI: 36, CHARSET_KEYBCS2_GENERAL_CI: 37,
    CHARSET_MACCE_GENERAL_CI: 38, CHARSET_MACROMAN_GENERAL_CI: 39, CHARSET_CP852_GENERAL_CI: 40,
    CHARSET_LATIN7_GENERAL_CI: 41, CHARSET_LATIN7_GENERAL_CS: 42, CHARSET_MACCE_BIN: 43,
    CHARSET_CP1250_CROATIAN_CI: 44, CHARSET_UTF8MB4_GENERAL_CI: 45, CHARSET_UTF8MB4_BIN: 46,
    CHARSET_LATIN1_BIN: 47, CHARSET_LATIN1_GENERAL_CI: 48, CHARSET_LATIN1_GENERAL_CS: 49,
    CHARSET_CP1251_BIN: 50, CHARSET_CP1251_GENERAL_CI: 51, CHARSET_CP1251_GENERAL_CS: 52,
    CHARSET_MACROMAN_BIN: 53, CHARSET_UTF16_GENERAL_CI: 54, CHARSET_UTF16_BIN: 55,
    CHARSET_CP1256_GENERAL_CI: 57, CHARSET_CP1257_BIN: 58, CHARSET_CP1257_GENERAL_CI: 59,
    CHARSET_UTF32_GENERAL_CI: 60, CHARSET_UTF32_BIN: 61, CHARSET_BINARY: 63, CHARSET_ARMSCII8_BIN: 64,
    CHARSET_ASCII_BIN: 65, CHARSET_CP1250_BIN: 66, CHARSET_CP1256_BIN: 67, CHARSET_CP866_BIN: 68,
    CHARSET_DEC8_BIN: 69, CHARSET_GREEK_BIN: 70, CHARSET_HEBREW_BIN: 71, CHARSET_HP8_BIN: 72,
    CHARSET_KEYBCS2_BIN: 73, CHARSET_KOI8R_BIN: 74, CHARSET_KOI8U_BIN: 75, CHARSET_LATIN2_BIN: 77,
    CHARSET_LATIN5_BIN: 78, CHARSET_LATIN7_BIN: 79, CHARSET_CP850_BIN: 80, CHARSET_CP852_BIN: 81,
    CHARSET_SWE7_BIN: 82, CHARSET_UTF8_BIN: 83, CHARSET_BIG5_BIN: 84, CHARSET_EUCKR_BIN: 85,
    CHARSET_GB2312_BIN: 86, CHARSET_GBK_BIN: 87, CHARSET_SJIS_BIN: 88, CHARSET_TIS620_BIN: 89,
    CHARSET_UCS2_BIN: 90, CHARSET_UJIS_BIN: 91, CHARSET_GEOSTD8_GENERAL_CI: 92, CHARSET_GEOSTD8_BIN: 93,
    CHARSET_LATIN1_SPANISH_CI: 94, CHARSET_CP932_JAPANESE_CI: 95, CHARSET_CP932_BIN: 96,
    CHARSET_EUCJPMS_JAPANESE_CI: 97, CHARSET_EUCJPMS_BIN: 98, CHARSET_CP1250_POLISH_CI: 99,
    CHARSET_UTF16_UNICODE_CI: 101, CHARSET_UTF16_ICELANDIC_CI: 102, CHARSET_UTF16_LATVIAN_CI: 103,
    CHARSET_UTF16_ROMANIAN_CI: 104, CHARSET_UTF16_SLOVENIAN_CI: 105, CHARSET_UTF16_POLISH_CI: 106,
    CHARSET_UTF16_ESTONIAN_CI: 107, CHARSET_UTF16_SPANISH_CI: 108, CHARSET_UTF16_SWEDISH_CI: 109,
    CHARSET_UTF16_TURKISH_CI: 110, CHARSET_UTF16_CZECH_CI: 111, CHARSET_UTF16_DANISH_CI: 112,
    CHARSET_UTF16_LITHUANIAN_CI: 113, CHARSET_UTF16_SLOVAK_CI: 114, CHARSET_UTF16_SPANISH2_CI: 115,
    CHARSET_UTF16_ROMAN_CI: 116, CHARSET_UTF16_PERSIAN_CI: 117, CHARSET_UTF16_ESPERANTO_CI: 118,
    CHARSET_UTF16_HUNGARIAN_CI: 119, CHARSET_UTF16_SINHALA_CI: 120, CHARSET_UCS2_UNICODE_CI: 128,
    CHARSET_UCS2_ICELANDIC_CI: 129, CHARSET_UCS2_LATVIAN_CI: 130, CHARSET_UCS2_ROMANIAN_CI: 131,
    CHARSET_UCS2_SLOVENIAN_CI: 132, CHARSET_UCS2_POLISH_CI: 133, CHARSET_UCS2_ESTONIAN_CI: 134,
    CHARSET_UCS2_SPANISH_CI: 135, CHARSET_UCS2_SWEDISH_CI: 136, CHARSET_UCS2_TURKISH_CI: 137,
    CHARSET_UCS2_CZECH_CI: 138, CHARSET_UCS2_DANISH_CI: 139, CHARSET_UCS2_LITHUANIAN_CI: 140,
    CHARSET_UCS2_SLOVAK_CI: 141, CHARSET_UCS2_SPANISH2_CI: 142, CHARSET_UCS2_ROMAN_CI: 143,
    CHARSET_UCS2_PERSIAN_CI: 144, CHARSET_UCS2_ESPERANTO_CI: 145, CHARSET_UCS2_HUNGARIAN_CI: 146,
    CHARSET_UCS2_SINHALA_CI: 147, CHARSET_UCS2_GENERAL_MYSQL500_CI: 159, CHARSET_UTF32_UNICODE_CI: 160,
    CHARSET_UTF32_ICELANDIC_CI: 161, CHARSET_UTF32_LATVIAN_CI: 162, CHARSET_UTF32_ROMANIAN_CI: 163,
    CHARSET_UTF32_SLOVENIAN_CI: 164, CHARSET_UTF32_POLISH_CI: 165, CHARSET_UTF32_ESTONIAN_CI: 166,
    CHARSET_UTF32_SPANISH_CI: 167, CHARSET_UTF32_SWEDISH_CI: 168, CHARSET_UTF32_TURKISH_CI: 169,
    CHARSET_UTF32_CZECH_CI: 170, CHARSET_UTF32_DANISH_CI: 171, CHARSET_UTF32_LITHUANIAN_CI: 172,
    CHARSET_UTF32_SLOVAK_CI: 173, CHARSET_UTF32_SPANISH2_CI: 174, CHARSET_UTF32_ROMAN_CI: 175,
    CHARSET_UTF32_PERSIAN_CI: 176, CHARSET_UTF32_ESPERANTO_CI: 177, CHARSET_UTF32_HUNGARIAN_CI: 178,
    CHARSET_UTF32_SINHALA_CI: 179, CHARSET_UTF8_UNICODE_CI: 192, CHARSET_UTF8_ICELANDIC_CI: 193,
    CHARSET_UTF8_LATVIAN_CI: 194, CHARSET_UTF8_ROMANIAN_CI: 195, CHARSET_UTF8_SLOVENIAN_CI: 196,
    CHARSET_UTF8_POLISH_CI: 197, CHARSET_UTF8_ESTONIAN_CI: 198, CHARSET_UTF8_SPANISH_CI: 199,
    CHARSET_UTF8_SWEDISH_CI: 200, CHARSET_UTF8_TURKISH_CI: 201, CHARSET_UTF8_CZECH_CI: 202,
    CHARSET_UTF8_DANISH_CI: 203, CHARSET_UTF8_LITHUANIAN_CI: 204, CHARSET_UTF8_SLOVAK_CI: 205,
    CHARSET_UTF8_SPANISH2_CI: 206, CHARSET_UTF8_ROMAN_CI: 207, CHARSET_UTF8_PERSIAN_CI: 208,
    CHARSET_UTF8_ESPERANTO_CI: 209, CHARSET_UTF8_HUNGARIAN_CI: 210, CHARSET_UTF8_SINHALA_CI: 211,
    CHARSET_UTF8_GENERAL_MYSQL500_CI: 223, CHARSET_UTF8MB4_UNICODE_CI: 224, CHARSET_UTF8MB4_ICELANDIC_CI: 225,
    CHARSET_UTF8MB4_LATVIAN_CI: 226, CHARSET_UTF8MB4_ROMANIAN_CI: 227, CHARSET_UTF8MB4_SLOVENIAN_CI: 228,
    CHARSET_UTF8MB4_POLISH_CI: 229, CHARSET_UTF8MB4_ESTONIAN_CI: 230, CHARSET_UTF8MB4_SPANISH_CI: 231,
    CHARSET_UTF8MB4_SWEDISH_CI: 232, CHARSET_UTF8MB4_TURKISH_CI: 233, CHARSET_UTF8MB4_CZECH_CI: 234,
    CHARSET_UTF8MB4_DANISH_CI: 235, CHARSET_UTF8MB4_LITHUANIAN_CI: 236, CHARSET_UTF8MB4_SLOVAK_CI: 237,
    CHARSET_UTF8MB4_SPANISH2_CI: 238, CHARSET_UTF8MB4_ROMAN_CI: 239, CHARSET_UTF8MB4_PERSIAN_CI: 240,
    CHARSET_UTF8MB4_ESPERANTO_CI: 241, CHARSET_UTF8MB4_HUNGARIAN_CI: 242, CHARSET_UTF8MB4_SINHALA_CI: 243,
    CHARSET_UTF8MB4_GERMAN2_CI: 244, CHARSET_UTF8MB4_CROATIAN_CI: 245, CHARSET_UTF8MB4_UNICODE_520_CI: 246,
    CHARSET_UTF8MB4_VIETNAMESE_CI: 247, CHARSET_GB18030_CHINESE_CI: 248, CHARSET_GB18030_BIN_CI: 249,
    CHARSET_GB18030_UNICODE_520_CI: 250, CHARSET_UTF8MB4_0900_AI_CI: 255,
  }.each { |name, number| const_set(name, number) }

  # The client side of the protocol: packets on the socket, the handshake,
  # the commands and the answers of the server
  class Protocol # :nodoc:
    CLIENT_LONG_PASSWORD = 0x1
    CLIENT_FOUND_ROWS = 0x2
    CLIENT_LONG_FLAG = 0x4
    CLIENT_CONNECT_WITH_DB = 0x8
    CLIENT_PROTOCOL_41 = 0x200
    CLIENT_SSL = 0x800
    CLIENT_TRANSACTIONS = 0x2000
    CLIENT_SECURE_CONNECTION = 0x8000
    CLIENT_MULTI_STATEMENTS = 0x10000
    CLIENT_MULTI_RESULTS = 0x20000
    CLIENT_PLUGIN_AUTH = 0x80000
    CLIENT_PLUGIN_AUTH_LENENC_CLIENT_DATA = 0x200000
    CLIENT_SESSION_TRACK = 0x800000

    COM_QUIT = 1
    COM_INIT_DB = 2
    COM_QUERY = 3
    COM_PING = 14
    COM_SET_OPTION = 27

    MAX_PACKET = 0xffffff

    TYPE_DECIMAL = 0
    TYPE_TINY = 1
    TYPE_SHORT = 2
    TYPE_LONG = 3
    TYPE_FLOAT = 4
    TYPE_DOUBLE = 5
    TYPE_TIMESTAMP = 7
    TYPE_LONGLONG = 8
    TYPE_INT24 = 9
    TYPE_DATE = 10
    TYPE_TIME = 11
    TYPE_DATETIME = 12
    TYPE_YEAR = 13
    TYPE_BIT = 16
    TYPE_NEWDECIMAL = 246

    UNSIGNED_FLAG = 32
    BINARY_CHARSET = 63

    Column = Struct.new(:name, :type, :flags, :length, :charset, :decimals)

    # The error packet of the server
    class ServerError < StandardError
      attr_reader :code

      def initialize(message, code)
        super(message)
        @code = code
      end
    end

    # The server closed the connection; phase is "send" or "recv"
    class Closed < StandardError
      attr_reader :phase

      def initialize(phase)
        super()
        @phase = phase
      end
    end

    # No answer within the timeout
    class Timeout < StandardError
    end

    # The server has no TLS and the connection requires it
    class NoTLS < StandardError
    end

    # The server asks for an exchange that this file does not have
    class AuthPlugin < StandardError
    end

    attr_reader :server_version, :server_status, :affected_rows, :last_insert_id, :warning_count
    attr_accessor :read_timeout, :write_timeout

    def initialize(io, read_timeout, write_timeout)
      @io = io
      @read_timeout = read_timeout
      @write_timeout = write_timeout
      @buffer = "".b
      @sequence = 0
      @server_status = 0
      @affected_rows = 0
      @last_insert_id = 0
      @warning_count = 0
      @server_version = nil
    end

    def close
      @io.close unless @io.closed?
    end

    # true after an error of the connection: the socket is closed, and the
    # object of the gem is not, as the extension has it
    def dead? = @io.closed?

    # Whether the server has closed its side: bytes or an end of file wait
    # on a connection that sent no command
    def stale?
      return false unless @buffer.empty?
      return false unless @io.wait_readable(0)

      chunk = @io.read_nonblock(1, exception: false)
      return true if chunk.nil?

      @buffer << chunk if chunk.is_a?(String)
      false
    end

    # The handshake of the server and the answer of the client, then the
    # exchange of the authentication plugin
    def handshake(username, password, database, charset, flags, cleartext, unix, tls)
      packet = read_packet
      raise_server_error(packet) if packet.getbyte(0) == 0xff

      at = 1
      finish = packet.index("\0".b, at)
      @server_version = packet.byteslice(at, finish - at).force_encoding(::Encoding::UTF_8)
      at = finish + 1 + 4
      scramble = packet.byteslice(at, 8)
      at += 9
      capabilities = packet.unpack1("v", offset: at)
      at += 3
      @server_status = packet.unpack1("v", offset: at)
      at += 2
      capabilities |= packet.unpack1("v", offset: at) << 16
      at += 2
      raise NoTLS if tls && capabilities & CLIENT_SSL == 0
      raise AuthPlugin, "TLS is not supported by the trilogy of Fluxpinel" if tls

      auth_length = packet.getbyte(at)
      at += 11
      plugin = "mysql_native_password"
      if capabilities & CLIENT_SECURE_CONNECTION != 0
        length = [13, auth_length - 8].max
        scramble << packet.byteslice(at, length - 1)
        at += length
        if capabilities & CLIENT_PLUGIN_AUTH != 0
          finish = packet.index("\0".b, at) || packet.bytesize
          plugin = packet.byteslice(at, finish - at)
        end
      end

      flags |= CLIENT_LONG_PASSWORD | CLIENT_LONG_FLAG | CLIENT_PROTOCOL_41 | CLIENT_TRANSACTIONS |
               CLIENT_SECURE_CONNECTION | CLIENT_PLUGIN_AUTH | CLIENT_PLUGIN_AUTH_LENENC_CLIENT_DATA |
               CLIENT_SESSION_TRACK
      flags |= CLIENT_CONNECT_WITH_DB if database
      answer = auth_answer(plugin, password, scramble, cleartext)
      reply = [flags, MAX_PACKET, charset].pack("VVC") << ("\0".b * 23)
      reply << username.to_s.b << "\0".b << lenenc(answer.bytesize) << answer
      reply << database.b << "\0".b if database
      reply << plugin.b << "\0".b
      write_packet(reply)
      authenticate(plugin, password, scramble, cleartext, unix)
    end

    def command(code, body = "".b)
      @sequence = 0
      write_packet([code].pack("C") << body)
    end

    def quit
      command(COM_QUIT)
    rescue StandardError
      nil
    end

    # The answer to a command with no result: an OK packet
    def read_ok
      packet = read_packet
      raise_server_error(packet) if packet.getbyte(0) == 0xff

      parse_ok(packet)
      true
    end

    # The answer to a query: nil after an OK packet, or the columns
    def read_columns
      packet = read_packet
      first = packet.getbyte(0)
      raise_server_error(packet) if first == 0xff
      if first == 0
        parse_ok(packet)
        return nil
      end

      count, = read_lenenc(packet, 0)
      columns = Array.new(count) do
        definition = read_packet
        at = 0
        name = nil
        6.times do |i|
          length, at = read_lenenc(definition, at)
          name = definition.byteslice(at, length) if i == 4
          at += length
        end
        at += 1
        charset, length, type, column_flags, decimals = definition.unpack("vVCvC", offset: at)
        Column.new(name, type, column_flags, length, charset, decimals)
      end
      read_packet # the end of the columns
      columns
    end

    # The next row as an Array of binary Strings and nils; nil after the last
    def read_row(count)
      packet = read_packet
      first = packet.getbyte(0)
      raise_server_error(packet) if first == 0xff
      if first == 0xfe && packet.bytesize < 9
        @warning_count, @server_status = packet.unpack("vv", offset: 1)
        return nil
      end

      at = 0
      Array.new(count) do
        if packet.getbyte(at) == 0xfb
          at += 1
          nil
        else
          length, at = read_lenenc(packet, at)
          value = packet.byteslice(at, length)
          at += length
          value
        end
      end
    end

    private

    def lenenc(number)
      if number < 251 then [number].pack("C")
      elsif number < 0x10000 then [0xfc, number].pack("Cv")
      elsif number < 0x1000000 then [0xfd, number & 0xffff, number >> 16].pack("CvC")
      else [0xfe, number].pack("CQ<")
      end
    end

    # The number at the offset, and the offset after it
    def read_lenenc(packet, at)
      first = packet.getbyte(at)
      case first
      when 0xfc then [packet.unpack1("v", offset: at + 1), at + 3]
      when 0xfd then [packet.unpack1("v", offset: at + 1) | packet.getbyte(at + 3) << 16, at + 4]
      when 0xfe then [packet.unpack1("Q<", offset: at + 1), at + 9]
      else [first, at + 1]
      end
    end

    def parse_ok(packet)
      @affected_rows, at = read_lenenc(packet, 1)
      @last_insert_id, at = read_lenenc(packet, at)
      @server_status, @warning_count = packet.unpack("vv", offset: at)
    end

    def raise_server_error(packet)
      code = packet.unpack1("v", offset: 1)
      at = packet.getbyte(3) == 0x23 ? 9 : 3
      raise ServerError.new(packet.byteslice(at, packet.bytesize - at).force_encoding(::Encoding::UTF_8), code)
    end

    def xor(a, b)
      a.bytes.each_with_index.map { |byte, i| byte ^ b.getbyte(i % b.bytesize) }.pack("C*")
    end

    def auth_answer(plugin, password, scramble, cleartext)
      password = password.to_s.b
      seed = scramble.byteslice(0, 20)
      case plugin
      when "mysql_native_password"
        return "".b if password.empty?

        hash = Digest::SHA1.digest(password)
        xor(hash, Digest::SHA1.digest(seed + Digest::SHA1.digest(hash)))
      when "caching_sha2_password"
        return "".b if password.empty?

        hash = Digest::SHA256.digest(password)
        xor(hash, Digest::SHA256.digest(Digest::SHA256.digest(hash) + seed))
      when "mysql_clear_password"
        raise AuthPlugin, "the server asks for mysql_clear_password, and enable_cleartext_plugin is off" unless cleartext

        password + "\0".b
      else
        raise AuthPlugin, "the authentication plugin #{plugin} is not supported"
      end
    end

    def authenticate(plugin, password, scramble, cleartext, unix)
      loop do
        packet = read_packet
        case packet.getbyte(0)
        when 0x00
          parse_ok(packet)
          return
        when 0xff then raise_server_error(packet)
        when 0xfe
          # the server switches to another plugin, with a new scramble
          finish = packet.index("\0".b, 1) || packet.bytesize
          plugin = packet.byteslice(1, finish - 1)
          scramble = packet.byteslice(finish + 1, packet.bytesize - finish - 1) || "".b
          scramble = scramble.byteslice(0, scramble.bytesize - 1) if scramble.end_with?("\0".b)
          write_packet(auth_answer(plugin, password, scramble, cleartext))
        when 0x01
          # caching_sha2_password: 3 for a password in the cache of the
          # server, 4 for the full exchange
          next if packet.getbyte(1) == 3
          unless unix
            raise AuthPlugin, "caching_sha2_password needs TLS for a password that is not in the cache of the server"
          end

          write_packet(password.to_s.b + "\0".b)
        else
          raise AuthPlugin, "an unknown packet in the authentication"
        end
      end
    end

    def fill
      raise Timeout unless @io.wait_readable(@read_timeout)

      chunk = @io.read_nonblock(32_768, exception: false)
      raise Closed, "recv" if chunk.nil?

      @buffer << chunk if chunk.is_a?(String)
    rescue EOFError, Errno::ECONNRESET, Errno::EPIPE, IOError
      raise Closed, "recv"
    end

    def read_bytes(count)
      fill while @buffer.bytesize < count
      bytes = @buffer.byteslice(0, count)
      @buffer = @buffer.byteslice(count, @buffer.bytesize - count)
      bytes
    end

    # One packet of the protocol; a payload of 16 MB goes on in the next one
    def read_packet
      payload = nil
      loop do
        header = read_bytes(4)
        length = header.unpack1("V") & MAX_PACKET
        @sequence = (header.getbyte(3) + 1) & 0xff
        part = read_bytes(length)
        payload = payload ? payload << part : part
        return payload if length < MAX_PACKET
      end
    end

    def write_packet(payload)
      at = 0
      loop do
        length = [payload.bytesize - at, MAX_PACKET].min
        header = [length | @sequence << 24].pack("V")
        @sequence = (@sequence + 1) & 0xff
        write_all(header << payload.byteslice(at, length))
        at += length
        break if length < MAX_PACKET
      end
    end

    def write_all(bytes)
      until bytes.empty?
        written = @io.write_nonblock(bytes, exception: false)
        if written == :wait_writable
          raise Timeout unless @io.wait_writable(@write_timeout)
        else
          bytes = bytes.byteslice(written, bytes.bytesize - written)
        end
      end
    rescue Errno::ECONNRESET, Errno::EPIPE, IOError
      # the server may have told why it closed (a packet over its limit)
      packet = begin
        read_packet
      rescue Closed, Timeout
        nil
      end
      raise_server_error(packet) if packet && packet.getbyte(0) == 0xff
      raise Closed, "send"
    end
  end

  def change_db(name)
    name = String.try_convert(name) or raise TypeError, "no implicit conversion into String"
    request("trilogy_change_db") do |protocol|
      protocol.command(Protocol::COM_INIT_DB, name.b)
      protocol.read_ok
    end
  end
  alias select_db change_db

  def ping
    request("trilogy_ping") do |protocol|
      protocol.command(Protocol::COM_PING)
      protocol.read_ok
    end
  end

  def set_server_option(option)
    request("trilogy_set_option") do |protocol|
      protocol.command(Protocol::COM_SET_OPTION, [Integer(option)].pack("v"))
      # the answer is the end packet of the old protocol, or an OK packet
      protocol.read_row(0)
      true
    end
  end

  def close
    protocol = @protocol
    return nil unless protocol

    @protocol = nil
    protocol.quit
    protocol.close
    nil
  end

  def closed? = @protocol.nil?

  # Raises unless the connection can take a command
  def check
    protocol = open_protocol
    raise Trilogy::SyscallError.from_errno(Errno::EBADF::Errno, "trilogy_sock_check") if protocol.dead?

    if protocol.stale?
      protocol.close
      raise Trilogy::EOFError, "trilogy_sock_check: TRILOGY_CLOSED_CONNECTION"
    end
    true
  end

  # Closes the socket and tells the server nothing, for a connection that a
  # child process has from its parent
  def discard!
    protocol = @protocol
    @protocol = nil
    protocol&.close
    true
  end

  def last_insert_id = open_protocol.last_insert_id
  def affected_rows = open_protocol.affected_rows
  def warning_count = open_protocol.warning_count
  def server_status = open_protocol.server_status
  def server_version = open_protocol.server_version
  def last_gtid = open_protocol && nil
  def query_flags = @query_flags

  def query_flags=(flags)
    @query_flags = Integer(flags)
  end

  def read_timeout = open_protocol.read_timeout
  def write_timeout = open_protocol.write_timeout

  def read_timeout=(seconds)
    open_protocol.read_timeout = seconds&.to_f
  end

  def write_timeout=(seconds)
    open_protocol.write_timeout = seconds&.to_f
  end

  def more_results_exist? = open_protocol.server_status & SERVER_STATUS_MORE_RESULTS_EXISTS != 0

  def next_result
    return nil unless pending_results?

    request("trilogy_query") { |protocol| read_result(protocol) }
  end

  # Reads and drops each result that the server still has; answers their count
  def abandon_results!
    count = 0
    while pending_results?
      count += 1
      request("trilogy_drain_results") do |protocol|
        columns = protocol.read_columns
        nil while columns && protocol.read_row(columns.size)
      end
    end
    count
  end

  private

  def _connect(socket, encoding, charset, options)
    raise TypeError, "wrong argument type #{options.class} (expected Hash)" unless options.is_a?(Hash)

    mode = options[:ssl_mode]
    tls = !mode.nil? && mode != SSL_DISABLED && mode != SSL_PREFERRED_NOVERIFY
    flags = 0
    flags |= Protocol::CLIENT_FOUND_ROWS if options[:found_rows]
    flags |= Protocol::CLIENT_MULTI_RESULTS unless options[:multi_result] == false
    flags |= Protocol::CLIENT_MULTI_STATEMENTS if options[:multi_statement]
    @query_flags = QUERY_FLAGS_DEFAULT
    @encoding = encoding
    @protocol = Protocol.new(socket.dup, options[:read_timeout]&.to_f, options[:write_timeout]&.to_f)
    request("trilogy_auth") do |protocol|
      protocol.handshake(options[:username] || "root", options[:password], options[:database]&.to_s, charset, flags,
                         options[:enable_cleartext_plugin], options[:host].nil?, tls)
    end
    nil
  end

  def _query(sql)
    request("trilogy_query") do |protocol|
      protocol.command(Protocol::COM_QUERY, sql.b)
      read_result(protocol)
    end
  end

  def _escape(string)
    escaped =
      if open_protocol.server_status & SERVER_STATUS_NO_BACKSLASH_ESCAPES != 0
        string.b.gsub("'".b, "''".b)
      else
        string.b.gsub(/[\0\n\r\\'"\x1a]/n) do |char|
          case char
          when "\0".b then "\\0".b
          when "\n".b then "\\n".b
          when "\r".b then "\\r".b
          when "\x1a".b then "\\Z".b
          else "\\".b + char
          end
        end
      end
    escaped.force_encoding(string.encoding)
  end

  # (The gem wraps each public method in a lock that one thread takes once,
  # so a public method calls no other public method.)
  def pending_results? = open_protocol.server_status & SERVER_STATUS_MORE_RESULTS_EXISTS != 0

  def open_protocol
    protocol = @protocol
    raise Trilogy::ConnectionClosed, "Attempted to use closed connection" if protocol.nil?

    protocol
  end

  # Runs the block with the protocol, and raises the error of the gem for an
  # error of the protocol. The connection closes after each error but one
  # that the server sent as a packet.
  # what names the call of the extension (trilogy_query), which its messages
  # carry with _send or _recv.
  def request(what)
    protocol = open_protocol
    raise Trilogy::EOFError, "#{what}_send: TRILOGY_CLOSED_CONNECTION" if protocol.dead?

    yield protocol
  rescue Protocol::ServerError => e
    raise Trilogy::ProtocolError.from_code("#{e.message} (#{what}_recv)", e.code)
  rescue Protocol::Timeout
    protocol.close
    raise Trilogy::TimeoutError, "#{what}_recv"
  rescue Protocol::Closed => e
    protocol.close
    raise Trilogy::EOFError, "#{what}_#{e.phase}: TRILOGY_CLOSED_CONNECTION"
  rescue Protocol::NoTLS
    protocol.close
    raise Trilogy::SSLError, "SSL required, not supported by server"
  rescue Protocol::AuthPlugin => e
    protocol.close
    raise Trilogy::AuthPluginError, "#{what}_recv: TRILOGY_AUTH_PLUGIN_ERROR (#{e.message})"
  rescue SystemCallError => e
    protocol.close
    raise Trilogy::SyscallError.from_errno(e.errno, "#{what}_recv")
  end

  def read_result(protocol)
    started = Process.clock_gettime(Process::CLOCK_MONOTONIC)
    columns = protocol.read_columns
    query_time = Process.clock_gettime(Process::CLOCK_MONOTONIC) - started
    unless columns
      return Result.new(nil, nil, query_time, protocol.server_status & SERVER_STATUS_IN_TRANS != 0,
                        protocol.affected_rows, protocol.last_insert_id)
    end

    flags = @query_flags
    flatten = flags & QUERY_FLAGS_FLATTEN_ROWS != 0
    fields = columns.map { |column| column.name.force_encoding(@encoding).freeze }
    count = columns.size
    rows = []
    while (raw = protocol.read_row(count))
      row = flatten ? rows : []
      raw.each_with_index { |value, i| row << (value.nil? ? nil : cast(value, columns[i], flags)) }
      rows << row unless flatten
    end
    Result.new(fields, rows, query_time, protocol.server_status & SERVER_STATUS_IN_TRANS != 0, nil, nil)
  end

  def cast_time(year, month, day, hour, minute, second, fraction, flags)
    usec = fraction ? fraction.ljust(6, "0").to_i : 0
    if flags & QUERY_FLAGS_LOCAL_TIMEZONE != 0
      Time.local(year, month, day, hour, minute, second, usec)
    else
      Time.utc(year, month, day, hour, minute, second, usec)
    end
  end

  # The value of a column from its text, as cast.c of the extension has it
  def cast(raw, column, flags)
    if flags & QUERY_FLAGS_CAST != 0
      type = column.type
      case type
      when Protocol::TYPE_BIT
        return raw.getbyte(0) == 1 if flags & QUERY_FLAGS_CAST_BOOLEANS != 0 && column.length == 1
      when Protocol::TYPE_TINY, Protocol::TYPE_SHORT, Protocol::TYPE_LONG, Protocol::TYPE_LONGLONG,
           Protocol::TYPE_INT24, Protocol::TYPE_YEAR
        if type == Protocol::TYPE_TINY && flags & QUERY_FLAGS_CAST_BOOLEANS != 0 && column.length == 1
          return raw != "0"
        end

        return raw.to_i
      when Protocol::TYPE_DECIMAL, Protocol::TYPE_NEWDECIMAL
        if column.decimals == 0 && flags & QUERY_FLAGS_CAST_ALL_DECIMALS_TO_BIGDECIMALS == 0
          return Integer(raw)
        end

        return BigDecimal(raw)
      when Protocol::TYPE_FLOAT, Protocol::TYPE_DOUBLE
        begin
          return Float(raw)
        rescue ArgumentError
          raise Trilogy::CastError, "Invalid double value: #{raw}"
        end
      when Protocol::TYPE_TIMESTAMP, Protocol::TYPE_DATETIME
        match = /\A(\d{4})-(\d\d)-(\d\d)(?: (\d\d):(\d\d):(\d\d)(?:\.(\d{1,6}))?)?\z/.match(raw) or return nil
        year, month, day, hour, minute, second = (1..6).map { |i| match[i].to_i }
        return nil if year + month + day + hour + minute + second == 0
        raise Trilogy::CastError, "Invalid date: #{raw}" if month < 1 || day < 1

        return cast_time(year, month, day, hour, minute, second, match[7], flags)
      when Protocol::TYPE_DATE
        match = /\A(\d{4})-(\d\d)-(\d\d)\z/.match(raw) or return nil
        year, month, day = match[1].to_i, match[2].to_i, match[3].to_i
        return nil if year + month + day == 0
        raise Trilogy::CastError, "Invalid date: #{raw}" if month < 1 || day < 1

        return Date.new(year, month, day)
      when Protocol::TYPE_TIME
        match = /\A(\d\d):(\d\d):(\d\d)(?:\.(\d{1,6}))?\z/.match(raw) or return nil
        return cast_time(2000, 1, 1, match[1].to_i, match[2].to_i, match[3].to_i, match[4], flags)
      end
    end
    column.charset == Protocol::BINARY_CHARSET ? raw : raw.force_encoding(@encoding)
  end
end
