# mysql2/mysql2.rb -- the native methods of the mysql2 gem, in Ruby over the
# client library of MariaDB or MySQL. Fluxpinel loads no C extension, so
# `require "mysql2/mysql2"` of the gem gets this file. The Ruby files of the
# gem run unchanged on it.
#
# The library is libmariadb, or libmysqlclient where there is no libmariadb.
# The numbers of mysql_options differ between the two, and the tables below
# hold both. The tests run on libmariadb.
#
# The differences from the extension:
# - A Mysql2::Result copies its rows out of the library when it is made, and
#   the library's copy is freed at once. With `stream: true` the rows are read
#   as #each asks for them.
# - The collector does not close a connection or a statement that is never
#   closed.
# - The SQL text is sent as the bytes it has: a connection in another
#   character set (`encoding: "latin1"`) needs it in that encoding, where the
#   extension converts it. What the server answers carries the encoding.
# - Result#server_flags answers false for each flag.
# - `LOAD DATA LOCAL INFILE` reads the file through the library's own
#   handler, with no check of the path against the statement.

module Mysql2
  module LibMySQL # :nodoc:
    native_func :malloc, [:int], :int, "sp_ffi_malloc"
    native_func :calloc, [:int], :int, "sp_ffi_calloc"
    native_func :free, [:int], :void, "sp_ffi_free"
    native_func :strlen, [:int], :int, "sp_ffi_strlen"
    native_func :read_bytes, [:int, :int], :cbinstr, "sp_ffi_read_bytes"
    native_func :write_bytes, [:int, :string, :int, :int], :void, "sp_ffi_write_bytes"
    native_func :get_int, [:int, :int], :int, "sp_ffi_get_int"
    native_func :put_int, [:int, :int, :int], :void, "sp_ffi_put_int"
    native_func :get_float, [:int, :int], :float, "sp_ffi_get_float"
    native_func :put_float, [:int, :int, :float], :void, "sp_ffi_put_float"

    begin
      ffi_lib "mariadb"
      MARIADB = true
    rescue LoadError
      ffi_lib "mysqlclient"
      MARIADB = false
    end

    # A pointer is a :long: the address, with 0 for NULL.
    ffi_func :mysql_server_init, [:int, :long, :long], :int
    ffi_func :mysql_get_client_info, [], :str
    ffi_func :mysql_get_client_version, [], :long
    ffi_func :mysql_init, [:long], :long
    ffi_func :mysql_close, [:long], :void
    ffi_func :mysql_options, [:long, :int, :long], :int
    ffi_func :mysql_options4, [:long, :int, :long, :long], :int
    ffi_func :mysql_ssl_set, [:long, :long, :long, :long, :long, :long], :int
    ffi_func :mysql_real_connect, [:long, :long, :long, :long, :long, :uint, :long, :long], :long, offload: true
    ffi_func :mysql_errno, [:long], :uint
    ffi_func :mysql_error, [:long], :long
    ffi_func :mysql_sqlstate, [:long], :str
    ffi_func :mysql_get_server_info, [:long], :str
    ffi_func :mysql_get_server_version, [:long], :long
    ffi_func :mysql_get_socket, [:long], :int
    ffi_func :mysql_get_ssl_cipher, [:long], :str
    ffi_func :mysql_character_set_name, [:long], :str
    ffi_func :mysql_thread_id, [:long], :long
    ffi_func :mysql_info, [:long], :str
    ffi_func :mysql_warning_count, [:long], :uint
    ffi_func :mysql_insert_id, [:long], :uint64
    ffi_func :mysql_affected_rows, [:long], :uint64
    ffi_func :mysql_field_count, [:long], :uint
    ffi_func :mysql_ping, [:long], :int, offload: true
    ffi_func :mysql_select_db, [:long, :str], :int, offload: true
    ffi_func :mysql_set_server_option, [:long, :int], :int, offload: true
    ffi_func :mysql_escape_string, [:long, :long, :long], :long
    ffi_func :mysql_real_escape_string, [:long, :long, :long, :long], :long
    ffi_func :mysql_session_track_get_first, [:long, :int, :long, :long], :int
    ffi_func :mysql_session_track_get_next, [:long, :int, :long, :long], :int

    ffi_func :mysql_send_query, [:long, :long, :long], :int
    ffi_func :mysql_read_query_result, [:long], :int8, offload: true
    ffi_func :mysql_more_results, [:long], :int8
    ffi_func :mysql_next_result, [:long], :int, offload: true
    ffi_func :mysql_store_result, [:long], :long, offload: true
    ffi_func :mysql_use_result, [:long], :long
    ffi_func :mysql_free_result, [:long], :void
    ffi_func :mysql_num_fields, [:long], :uint
    ffi_func :mysql_num_rows, [:long], :uint64
    ffi_func :mysql_fetch_field_direct, [:long, :uint], :long
    ffi_func :mysql_fetch_row, [:long], :long
    ffi_func :mysql_fetch_lengths, [:long], :long

    ffi_func :mysql_stmt_init, [:long], :long
    ffi_func :mysql_stmt_prepare, [:long, :long, :long], :int, offload: true
    ffi_func :mysql_stmt_attr_set, [:long, :int, :long], :int8
    ffi_func :mysql_stmt_param_count, [:long], :long
    ffi_func :mysql_stmt_field_count, [:long], :uint
    ffi_func :mysql_stmt_bind_param, [:long, :long], :int8
    ffi_func :mysql_stmt_bind_result, [:long, :long], :int8
    ffi_func :mysql_stmt_execute, [:long], :int, offload: true
    ffi_func :mysql_stmt_store_result, [:long], :int, offload: true
    ffi_func :mysql_stmt_result_metadata, [:long], :long
    ffi_func :mysql_stmt_fetch, [:long], :int
    ffi_func :mysql_stmt_free_result, [:long], :int8
    ffi_func :mysql_stmt_next_result, [:long], :int, offload: true
    ffi_func :mysql_stmt_close, [:long], :int8
    ffi_func :mysql_stmt_errno, [:long], :uint
    ffi_func :mysql_stmt_error, [:long], :long
    ffi_func :mysql_stmt_sqlstate, [:long], :str
    ffi_func :mysql_stmt_insert_id, [:long], :uint64
    ffi_func :mysql_stmt_affected_rows, [:long], :uint64

    # mysql_library_init of the C API: the character sets, which
    # mysql_escape_string reads with no connection
    mysql_server_init(0, 0, 0)

    # The kinds of get_int and put_int
    INT8 = 1
    UINT8 = 2
    INT32 = 5
    UINT32 = 6
    INT64 = 7
    FLOAT32 = 9
    FLOAT64 = 10

    # enum mysql_option. The two libraries agree up to MYSQL_OPT_USE_RESULT.
    OPT_CONNECT_TIMEOUT = 0
    INIT_COMMAND = 3
    READ_DEFAULT_FILE = 4
    READ_DEFAULT_GROUP = 5
    SET_CHARSET_NAME = 7
    OPT_LOCAL_INFILE = 8
    OPT_READ_TIMEOUT = 11
    OPT_WRITE_TIMEOUT = 12
    if MARIADB
      SECURE_AUTH = 18
      OPT_RECONNECT = 20
      OPT_SSL_VERIFY_SERVER_CERT = 21
      DEFAULT_AUTH = 23
      OPT_CONNECT_ATTR_ADD = 33
      ENABLE_CLEARTEXT_PLUGIN = 36
      OPT_SSL_ENFORCE = 38
      OPT_SSL_MODE = nil
      OPT_GET_SERVER_PUBLIC_KEY = nil
    else
      SECURE_AUTH = nil
      OPT_RECONNECT = 15
      OPT_SSL_VERIFY_SERVER_CERT = nil
      DEFAULT_AUTH = 17
      OPT_CONNECT_ATTR_ADD = 27
      ENABLE_CLEARTEXT_PLUGIN = 30
      OPT_SSL_ENFORCE = nil
      OPT_SSL_MODE = 35
      OPT_GET_SERVER_PUBLIC_KEY = 36
    end

    STMT_ATTR_UPDATE_MAX_LENGTH = 0
    NO_DATA = 100
    DATA_TRUNCATED = 101

    # enum enum_field_types
    TYPE_DECIMAL = 0
    TYPE_TINY = 1
    TYPE_SHORT = 2
    TYPE_LONG = 3
    TYPE_FLOAT = 4
    TYPE_DOUBLE = 5
    TYPE_NULL = 6
    TYPE_TIMESTAMP = 7
    TYPE_LONGLONG = 8
    TYPE_INT24 = 9
    TYPE_DATE = 10
    TYPE_TIME = 11
    TYPE_DATETIME = 12
    TYPE_YEAR = 13
    TYPE_NEWDATE = 14
    TYPE_VARCHAR = 15
    TYPE_BIT = 16
    TYPE_NEWDECIMAL = 246
    TYPE_ENUM = 247
    TYPE_SET = 248
    TYPE_TINY_BLOB = 249
    TYPE_MEDIUM_BLOB = 250
    TYPE_LONG_BLOB = 251
    TYPE_BLOB = 252
    TYPE_VAR_STRING = 253
    TYPE_STRING = 254

    UNSIGNED_FLAG = 32
    ENUM_FLAG = 256
    SET_FLAG = 2048
    BINARY_CHARSET = 63

    # MYSQL_BIND, which the two libraries lay out alike: the pointers
    # length, is_null, buffer and error, then buffer_length at 64,
    # buffer_type at 96 and is_unsigned at 101
    BIND_SIZE = 112
    BIND_LENGTH = 0
    BIND_IS_NULL = 8
    BIND_BUFFER = 16
    BIND_ERROR = 24
    BIND_BUFFER_LENGTH = 64
    BIND_BUFFER_TYPE = 96
    BIND_IS_UNSIGNED = 101

    # MYSQL_TIME: year, month, day, hour, minute and second as unsigned int,
    # second_part as unsigned long at 24, then neg and time_type. MySQL 8 adds
    # an int, so the block is 48 bytes.
    TIME_SIZE = 48

    # The Ruby names of the character sets of MySQL
    ENCODINGS = {
      "utf8" => "UTF-8", "utf8mb3" => "UTF-8", "utf8mb4" => "UTF-8", "binary" => "ASCII-8BIT",
      "ascii" => "US-ASCII", "latin1" => "ISO-8859-1", "latin2" => "ISO-8859-2", "latin5" => "ISO-8859-9",
      "latin7" => "ISO-8859-13", "greek" => "ISO-8859-7", "hebrew" => "ISO-8859-8", "cp1250" => "Windows-1250",
      "cp1251" => "Windows-1251", "cp1256" => "Windows-1256", "cp1257" => "Windows-1257", "cp850" => "CP850",
      "cp852" => "CP852", "cp866" => "IBM866", "cp932" => "Windows-31J", "sjis" => "Shift_JIS",
      "ujis" => "EUC-JP", "eucjpms" => "eucJP-ms", "euckr" => "EUC-KR", "gb2312" => "GB2312", "gbk" => "GBK",
      "gb18030" => "GB18030", "big5" => "Big5", "koi8r" => "KOI8-R", "koi8u" => "KOI8-U", "tis620" => "TIS-620",
      "macroman" => "macRoman", "macce" => "macCentEuro", "utf16" => "UTF-16", "utf16le" => "UTF-16LE",
      "utf32" => "UTF-32", "ucs2" => "UTF-16BE",
    }.freeze

    class << self
      # The String of a char pointer, or nil for NULL
      def text(address)
        return if address == 0

        read_bytes(address, strlen(address)).force_encoding(Encoding::UTF_8)
      end

      # The address of a C copy of the String, which the caller frees; 0 for nil
      def cstring(string)
        return 0 if string.nil?

        string = string.to_s
        size = string.bytesize
        address = malloc(size + 1)
        write_bytes(address, string, 0, size)
        put_int(address + size, UINT8, 0)
        address
      end

      # Runs the block with the addresses of C copies of the Strings
      def with_cstrings(*strings)
        addresses = strings.map { |string| cstring(string) }
        yield(*addresses)
      ensure
        addresses&.each { |address| free(address) unless address == 0 }
      end

      def encoding(charset)
        Encoding.find(ENCODINGS[charset] || charset)
      rescue ArgumentError
        Encoding::BINARY
      end

      # The name of the value in a TypeError of CRuby
      def type_name(value)
        value.nil? || value == true || value == false ? value.inspect : value.class.to_s
      end

      # An unsigned 64-bit number that came back as a signed one
      def unsigned(number) = number < 0 ? number + (1 << 64) : number

      # The description of the columns of a MYSQL_RES: name, type, length,
      # flags, decimals and character set of each
      def columns(result)
        Array.new(mysql_num_fields(result)) do |i|
          field = mysql_fetch_field_direct(result, i)
          name = read_bytes(get_int(field, INT64), get_int(field + 72, UINT32))
          Column.new(name, get_int(field + 112, INT32), get_int(field + 56, INT64), get_int(field + 64, INT64),
                     get_int(field + 100, UINT32), get_int(field + 104, UINT32), get_int(field + 108, UINT32))
        end
      end

      # The next row of a MYSQL_RES as an Array of binary Strings and nils;
      # nil after the last one
      def row(result, count)
        row = mysql_fetch_row(result)
        return if row == 0

        lengths = mysql_fetch_lengths(result)
        Array.new(count) do |i|
          value = get_int(row + i * 8, INT64)
          value == 0 ? nil : read_bytes(value, get_int(lengths + i * 8, INT64))
        end
      end
    end

    Column = Struct.new(:name, :type, :length, :max_length, :flags, :decimals, :charset)
  end

  class Client
    {
      LONG_PASSWORD: 1, FOUND_ROWS: 2, LONG_FLAG: 4, CONNECT_WITH_DB: 8, NO_SCHEMA: 16, COMPRESS: 32, ODBC: 64,
      LOCAL_FILES: 128, IGNORE_SPACE: 256, PROTOCOL_41: 512, INTERACTIVE: 1024, SSL: 2048,
      IGNORE_SIGPIPE: 4096, TRANSACTIONS: 8192, RESERVED: 16384, SECURE_CONNECTION: 32768,
      MULTI_STATEMENTS: 1 << 16, PS_MULTI_RESULTS: 1 << 18, CONNECT_ATTRS: 1 << 20, SESSION_TRACK: 1 << 23,
      SSL_VERIFY_SERVER_CERT: 1 << 30, REMEMBER_OPTIONS: 1 << 31,
      OPTION_MULTI_STATEMENTS_ON: 0, OPTION_MULTI_STATEMENTS_OFF: 1,
      SESSION_TRACK_SYSTEM_VARIABLES: 0, SESSION_TRACK_SCHEMA: 1, SESSION_TRACK_STATE_CHANGE: 2,
      SESSION_TRACK_GTIDS: 3, SESSION_TRACK_TRANSACTION_CHARACTERISTICS: 4, SESSION_TRACK_TRANSACTION_STATE: 5,
      SSL_MODE_DISABLED: 1, SSL_MODE_PREFERRED: 2, SSL_MODE_REQUIRED: 3, SSL_MODE_VERIFY_CA: 4,
      SSL_MODE_VERIFY_IDENTITY: 5,
    }.each { |name, value| const_set(name, value) }
    BASIC_FLAGS = LONG_PASSWORD | FOUND_ROWS | LONG_FLAG | CONNECT_WITH_DB | NO_SCHEMA | COMPRESS | ODBC |
                  LOCAL_FILES | IGNORE_SPACE | PROTOCOL_41 | INTERACTIVE | IGNORE_SIGPIPE | TRANSACTIONS |
                  RESERVED | SECURE_CONNECTION | MULTI_STATEMENTS
    ALL_FLAGS = BASIC_FLAGS | SSL | PS_MULTI_RESULTS | SSL_VERIFY_SERVER_CERT | REMEMBER_OPTIONS

    class << self
      # The String with the characters that end a literal of SQL escaped
      def escape(string)
        raise TypeError, "wrong argument type #{LibMySQL.type_name(string)} (expected String)" unless string.is_a?(String)

        escape_with(string) { |to, from, size| LibMySQL.mysql_escape_string(to, from, size) }
      end

      def info
        { id: LibMySQL.mysql_get_client_version, version: LibMySQL.mysql_get_client_info.dup.force_encoding("UTF-8") }
      end

      def escape_with(string) # :nodoc:
        lib = LibMySQL
        size = string.bytesize
        from = lib.cstring(string)
        to = lib.malloc(size * 2 + 1)
        length = yield(to, from, size)
        return string if length == size

        lib.read_bytes(to, length).force_encoding(string.encoding)
      ensure
        lib.free(from) if from
        lib.free(to) if to
      end
    end

    def automatic_close? = @automatic_close

    def automatic_close=(value)
      @automatic_close = value ? true : false
    end

    def closed? = @handle.nil?

    def close
      handle = @handle
      return unless handle

      @handle = @socket_io = nil
      @active = false
      LibMySQL.mysql_close(handle)
      nil
    end

    def escape(string)
      raise TypeError, "wrong argument type #{LibMySQL.type_name(string)} (expected String)" unless string.is_a?(String)

      address = handle
      self.class.escape_with(string) { |to, from, size| LibMySQL.mysql_real_escape_string(address, to, from, size) }
    end

    def server_info
      { id: LibMySQL.mysql_get_server_version(handle),
        version: LibMySQL.mysql_get_server_info(handle).dup.force_encoding(@encoding) }
    end

    def socket = LibMySQL.mysql_get_socket(handle)
    def last_id = LibMySQL.mysql_insert_id(handle)
    def thread_id = LibMySQL.mysql_thread_id(handle)
    def warning_count = LibMySQL.mysql_warning_count(handle)
    def ssl_cipher = LibMySQL.mysql_get_ssl_cipher(handle)&.dup&.force_encoding(@encoding)
    def query_info_string = LibMySQL.mysql_info(handle)&.dup&.force_encoding(@encoding)
    def encoding = @encoding
    def more_results? = LibMySQL.mysql_more_results(handle) != 0

    def affected_rows
      count = LibMySQL.mysql_affected_rows(handle)
      raise_error if count == (1 << 64) - 1

      count
    end

    def ping
      return false unless @handle

      LibMySQL.mysql_ping(@handle) == 0
    end

    def select_db(name)
      raise_error unless LibMySQL.mysql_select_db(handle, name.to_s) == 0

      name
    end

    def database
      result = query("SELECT DATABASE()", as: :array)
      result&.first&.first
    end

    def set_server_option(option)
      LibMySQL.mysql_set_server_option(handle, Integer(option)) == 0
    end

    # The entries of one kind that the server sent with its last OK; nil with none
    def session_track(type)
      lib = LibMySQL
      out = lib.calloc(16, 1)
      entries = []
      status = lib.mysql_session_track_get_first(handle, Integer(type), out, out + 8)
      while status == 0
        entries << lib.read_bytes(lib.get_int(out, lib::INT64), lib.get_int(out + 8, lib::INT64)).force_encoding(@encoding)
        status = lib.mysql_session_track_get_next(@handle, Integer(type), out, out + 8)
      end
      entries.empty? ? nil : entries
    ensure
      lib.free(out) if out
    end

    def next_result
      status = LibMySQL.mysql_next_result(handle)
      raise_error if status > 0

      status == 0
    end

    def store_result
      result = LibMySQL.mysql_store_result(handle)
      if result == 0
        raise_error unless LibMySQL.mysql_field_count(@handle) == 0

        return nil
      end
      Result.new(self, @encoding, result, @current_query_options || @query_options.dup)
    end

    # Reads and drops each result that the server still has for this connection
    def abandon_results!
      return nil unless @handle

      while LibMySQL.mysql_more_results(@handle) != 0
        break unless LibMySQL.mysql_next_result(@handle) == 0

        result = LibMySQL.mysql_store_result(@handle)
        LibMySQL.mysql_free_result(result) unless result == 0
      end
      nil
    end

    # The result of the query that was sent with `async: true`
    def async_result
      return nil unless @active

      address = handle
      failed = LibMySQL.mysql_read_query_result(address) != 0
      @active = false
      raise_error if failed

      options = @current_query_options
      result = options[:stream] ? LibMySQL.mysql_use_result(address) : LibMySQL.mysql_store_result(address)
      if result == 0
        raise_error unless LibMySQL.mysql_field_count(address) == 0

        return nil
      end
      Result.new(self, @encoding, result, options)
    end

    def prepare(sql)
      Statement.new(self, sql)
    end

    def reconnect=(value)
      set_option(LibMySQL::OPT_RECONNECT, value ? 1 : 0, LibMySQL::UINT8)
    end

    # The address of the MYSQL; raises on a closed connection
    def handle # :nodoc:
      @handle or raise Mysql2::Error, "MySQL client is not connected"
    end

    def raise_error # :nodoc:
      lib = LibMySQL
      address = @handle
      message = lib.text(lib.mysql_error(address)).to_s
      message = message.dup.force_encoding(@encoding) if @encoding
      state = lib.mysql_sqlstate(address).to_s.dup.force_encoding(Encoding::US_ASCII)
      number = lib.mysql_errno(address)
      error = Mysql2::Error.new_with_args(message, @server_version, number, state)
      # The library has closed its socket after an error of the connection
      @socket_io = nil
      raise error
    end

    private

    def initialize_ext
      @handle = LibMySQL.mysql_init(0)
      raise NoMemoryError, "out of memory" if @handle == 0

      @encoding = Encoding::UTF_8
      @automatic_close = true
      @active = false
      @server_version = nil
      @socket_io = nil
      self
    end

    def set_option(option, value, kind = LibMySQL::UINT32)
      return value if option.nil?

      lib = LibMySQL
      if value.is_a?(String)
        lib.with_cstrings(value) do |address|
          warn "mysql2: the option #{option} was refused" unless lib.mysql_options(handle, option, address) == 0
        end
      else
        buffer = lib.calloc(8, 1)
        lib.put_int(buffer, kind, value)
        status = lib.mysql_options(handle, option, buffer)
        lib.free(buffer)
        warn "mysql2: the option #{option} was refused" unless status == 0
      end
      value
    end

    def connect_timeout=(seconds)
      raise Mysql2::Error, "time interval must not be negative" if seconds < 0

      set_option(LibMySQL::OPT_CONNECT_TIMEOUT, seconds)
    end

    def read_timeout=(seconds)
      raise Mysql2::Error, "time interval must not be negative" if seconds < 0

      @read_timeout = seconds
      set_option(LibMySQL::OPT_READ_TIMEOUT, seconds)
    end

    def write_timeout=(seconds)
      raise Mysql2::Error, "time interval must not be negative" if seconds < 0

      set_option(LibMySQL::OPT_WRITE_TIMEOUT, seconds)
    end

    def local_infile=(value)
      set_option(LibMySQL::OPT_LOCAL_INFILE, value ? 1 : 0)
    end

    def secure_auth=(value)
      set_option(LibMySQL::SECURE_AUTH, value ? 1 : 0, LibMySQL::UINT8)
    end

    def default_file=(path)
      set_option(LibMySQL::READ_DEFAULT_FILE, path.to_s)
    end

    def default_group=(name)
      set_option(LibMySQL::READ_DEFAULT_GROUP, name.to_s)
    end

    def init_command=(sql)
      set_option(LibMySQL::INIT_COMMAND, sql.to_s)
    end

    def default_auth=(name)
      set_option(LibMySQL::DEFAULT_AUTH, name.to_s)
    end


    def enable_cleartext_plugin=(value)
      set_option(LibMySQL::ENABLE_CLEARTEXT_PLUGIN, value ? 1 : 0, LibMySQL::UINT8)
    end

    def get_server_public_key=(value)
      set_option(LibMySQL::OPT_GET_SERVER_PUBLIC_KEY, value ? 1 : 0, LibMySQL::UINT8)
    end

    def charset_name=(name)
      name = name.to_s
      @encoding = LibMySQL.encoding(name.downcase)
      set_option(LibMySQL::SET_CHARSET_NAME, name)
    end

    def ssl_set(key, cert, ca, capath, cipher)
      lib = LibMySQL
      lib.with_cstrings(key, cert, ca, capath, cipher) do |*addresses|
        lib.mysql_ssl_set(handle, *addresses)
      end
      self
    end

    def ssl_mode=(mode)
      lib = LibMySQL
      if lib::OPT_SSL_MODE
        set_option(lib::OPT_SSL_MODE, mode)
      elsif mode == SSL_MODE_DISABLED
        set_option(lib::OPT_SSL_ENFORCE, 0, lib::UINT8)
        set_option(lib::OPT_SSL_VERIFY_SERVER_CERT, 0, lib::UINT8)
      elsif mode == SSL_MODE_REQUIRED
        set_option(lib::OPT_SSL_ENFORCE, 1, lib::UINT8)
        set_option(lib::OPT_SSL_VERIFY_SERVER_CERT, 0, lib::UINT8)
      elsif mode == SSL_MODE_VERIFY_CA || mode == SSL_MODE_VERIFY_IDENTITY
        set_option(lib::OPT_SSL_ENFORCE, 1, lib::UINT8)
        set_option(lib::OPT_SSL_VERIFY_SERVER_CERT, 1, lib::UINT8)
      end
      mode
    end

    def connect(user, pass, host, port, database, socket, flags, conn_attrs)
      lib = LibMySQL
      address = handle
      conn_attrs&.each do |key, value|
        lib.with_cstrings(key, value) { |k, v| lib.mysql_options4(address, lib::OPT_CONNECT_ATTR_ADD, k, v) }
      end
      connected = lib.with_cstrings(host, user, pass, database, socket) do |h, u, p, d, s|
        lib.mysql_real_connect(address, h, u, p, d, port || 0, s, flags)
      end
      raise_error if connected == 0

      @server_version = lib.mysql_get_server_version(address)
      self
    end

    def _query(sql, options)
      lib = LibMySQL
      address = handle
      raise Mysql2::Error, "This connection is still waiting for a result, try again once you have the result" if @active
      raise TypeError, "wrong argument type #{LibMySQL.type_name(sql)} (expected String)" unless sql.is_a?(String)

      @current_query_options = options
      sent = lib.with_cstrings(sql) { |text| lib.mysql_send_query(address, text, sql.bytesize) }
      raise_error unless sent == 0

      @active = true
      return nil if options[:async]

      wait_for_result
      async_result
    end

    # Waits until the answer of the server can be read, as other threads run
    def wait_for_result
      descriptor = LibMySQL.mysql_get_socket(@handle)
      return if descriptor < 0

      unless @socket_io && @socket_descriptor == descriptor
        @socket_descriptor = descriptor
        @socket_io = BasicSocket.for_fd(descriptor)
        @socket_io.autoclose = false
      end
      return if @socket_io.wait_readable(@read_timeout)

      @active = false
      close
      raise Mysql2::Error::TimeoutError.new("Timeout waiting for a response from the last query. (waited #{@read_timeout} seconds)", @server_version, nil, nil)
    end
  end

  class Result
    # The casts of one #each, from the options of the query and of the call
    class Cast # :nodoc:
      def initialize(options, encoding)
        @cast = options[:cast]
        @booleans = options[:cast_booleans]
        @database_timezone = options[:database_timezone] == :utc ? :utc : :local
        @application_timezone = options[:application_timezone]
        @encoding = encoding
      end

      def value(raw, column)
        lib = LibMySQL
        type = column.type
        unless raw.is_a?(String)
          return raw != 0 if @cast && @booleans && type == lib::TYPE_TINY && column.length == 1

          return raw
        end
        return string(raw, column) unless @cast

        case type
        when lib::TYPE_NULL then nil
        when lib::TYPE_BIT
          @booleans && column.length == 1 ? raw.getbyte(0) == 1 : raw
        when lib::TYPE_TINY
          @booleans && column.length == 1 ? raw != "0" : raw.to_i
        when lib::TYPE_SHORT, lib::TYPE_LONG, lib::TYPE_INT24, lib::TYPE_LONGLONG, lib::TYPE_YEAR then raw.to_i
        when lib::TYPE_DECIMAL, lib::TYPE_NEWDECIMAL
          if column.decimals == 0 then raw.to_i
          elsif raw.to_f == 0.0 then BigDecimal("0.0")
          else BigDecimal(raw)
          end
        when lib::TYPE_FLOAT, lib::TYPE_DOUBLE then raw.to_f
        when lib::TYPE_TIME then time_of_day(raw)
        when lib::TYPE_TIMESTAMP, lib::TYPE_DATETIME then datetime(raw, column)
        when lib::TYPE_DATE, lib::TYPE_NEWDATE then date(raw, column)
        else string(raw, column)
        end
      end

      private

      def string(raw, column)
        column.charset == LibMySQL::BINARY_CHARSET ? raw : raw.force_encoding(@encoding)
      end

      def microseconds(digits) = digits ? digits.ljust(6, "0")[0, 6].to_i : 0

      def localize(time)
        case @application_timezone
        when :local then time.localtime
        when :utc then time.utc
        else time
        end
      end

      def time_of_day(raw)
        match = /\A(\d+):(\d+):(\d+)(?:\.(\d+))?/.match(raw) or return
        localize(Time.public_send(@database_timezone, 2000, 1, 1, match[1].to_i, match[2].to_i, match[3].to_i,
                                  microseconds(match[4])))
      end

      def datetime(raw, column)
        match = /\A(\d+)-(\d+)-(\d+) (\d+):(\d+):(\d+)(?:\.(\d+))?/.match(raw) or return
        year, month, day, hour, minute, second = (1..6).map { |i| match[i].to_i }
        return if year + month + day + hour + minute + second == 0
        raise Mysql2::Error, "Invalid date in field '#{column.name}': #{raw}" if month < 1 || day < 1

        localize(Time.public_send(@database_timezone, year, month, day, hour, minute, second, microseconds(match[7])))
      end

      def date(raw, column)
        match = /\A(\d+)-(\d+)-(\d+)/.match(raw) or return
        year, month, day = match[1].to_i, match[2].to_i, match[3].to_i
        return if year + month + day == 0
        raise Mysql2::Error, "Invalid date in field '#{column.name}': #{raw}" if month < 1 || day < 1

        Date.new(year, month, day)
      end
    end

    # result is the address of a MYSQL_RES, or nil for a result whose columns
    # and rows the caller has read (a statement)
    def initialize(client, encoding, result, options, columns = nil, rows = nil) # :nodoc:
      @client = client
      @encoding = encoding
      @query_options = options
      @server_flags = { no_good_index_used: false, no_index_used: false, query_was_slow: false }
      @streaming = false
      @done = false
      @cast_rows = nil
      @fields = nil
      if result
        lib = LibMySQL
        @columns = lib.columns(result)
        if options[:stream]
          @streaming = true
          @result = result
          @raw = nil
        else
          count = @columns.size
          @raw = []
          while (row = lib.row(result, count))
            @raw << row
          end
          lib.mysql_free_result(result)
          @result = nil
        end
      else
        @columns = columns
        @raw = rows
        @result = nil
      end
    end

    def fields
      symbols = @query_options[:symbolize_keys]
      @fields ||= @columns.map do |column|
        name = column.name.dup.force_encoding(@encoding)
        symbols ? name.to_sym : name.freeze
      end
    end

    def field_types
      @field_types ||= @columns.map { |column| type_name(column) }
    end

    def count
      return @count || 0 if @streaming

      @raw.size
    end
    alias size count

    def free
      result = @result
      @result = nil
      LibMySQL.mysql_free_result(result) if result
      nil
    end

    def each(**options, &block)
      options = @query_options.merge(options)
      return each_stream(options, &block) if @streaming

      rows = @cast_rows
      unless rows
        rows = build(@raw, options)
        @cast_rows = rows if options[:cache_rows]
      end
      rows.each(&block) if block
      rows
    end

    private

    def build(raw, options)
      cast = Cast.new(options, @encoding)
      columns = @columns
      if options[:as] == :array
        raw.map { |row| row.each_with_index.map { |value, i| value.nil? ? nil : cast.value(value, columns[i]) } }
      else
        names = options[:symbolize_keys] == @query_options[:symbolize_keys] ? fields : keys(options)
        raw.map do |row|
          hash = {}
          row.each_with_index { |value, i| hash[names[i]] = value.nil? ? nil : cast.value(value, columns[i]) }
          hash
        end
      end
    end

    def keys(options)
      @columns.map do |column|
        name = column.name.dup.force_encoding(@encoding)
        options[:symbolize_keys] ? name.to_sym : name.freeze
      end
    end

    def each_stream(options)
      if @done
        raise Mysql2::Error, "You have already fetched all the rows for this query and streaming is true. (to reiterate you must requery)."
      end

      lib = LibMySQL
      count = @columns.size
      @count = 0
      begin
        while (row = lib.row(@result, count))
          @count += 1
          yield build([row], options).first if block_given?
        end
        if lib.mysql_errno(@client.handle) != 0
          @client.raise_error
        end
      ensure
        @done = true
        free
      end
      []
    end

    def type_name(column)
      lib = LibMySQL
      length = column.length
      binary = column.charset == lib::BINARY_CHARSET
      case column.type
      when lib::TYPE_NULL then "null"
      when lib::TYPE_TINY then "tinyint(#{length})"
      when lib::TYPE_SHORT then "smallint(#{length})"
      when lib::TYPE_YEAR then "year(#{length})"
      when lib::TYPE_INT24 then "mediumint(#{length})"
      when lib::TYPE_LONG then "int(#{length})"
      when lib::TYPE_LONGLONG then "bigint(#{length})"
      when lib::TYPE_FLOAT then "float(#{length},#{column.decimals})"
      when lib::TYPE_DOUBLE then "double(#{length},#{column.decimals})"
      when lib::TYPE_TIME then "time"
      when lib::TYPE_DATE, lib::TYPE_NEWDATE then "date"
      when lib::TYPE_DATETIME then "datetime"
      when lib::TYPE_TIMESTAMP then "timestamp"
      when lib::TYPE_DECIMAL, lib::TYPE_NEWDECIMAL
        "decimal(#{length - (column.decimals > 0 ? 2 : 1)},#{column.decimals})"
      when lib::TYPE_STRING
        if column.flags & lib::ENUM_FLAG != 0 then "enum"
        elsif column.flags & lib::SET_FLAG != 0 then "set"
        elsif binary then "binary(#{length})"
        else "char(#{length / 3})"
        end
      when lib::TYPE_VAR_STRING then binary ? "varbinary(#{length})" : "varchar(#{length / 3})"
      when lib::TYPE_VARCHAR then "varchar(#{length / 3})"
      when lib::TYPE_TINY_BLOB then "tinyblob"
      when lib::TYPE_BLOB
        if binary
          { 255 => "tinyblob", 65_535 => "blob", 16_777_215 => "mediumblob", 4_294_967_295 => "longblob" }[length]
        else
          { 255 * 3 => "tinytext", 65_535 * 3 => "text", 16_777_215 * 3 => "mediumtext",
            4_294_967_295 => "longtext" }[length] || "text(#{length})"
        end
      when lib::TYPE_MEDIUM_BLOB then "mediumblob"
      when lib::TYPE_LONG_BLOB then "longblob"
      when lib::TYPE_BIT then "bit(#{length})"
      when lib::TYPE_SET then "set"
      when lib::TYPE_ENUM then "enum"
      when 255 then "geometry"
      when 245 then "json"
      else "unknown"
      end
    end
  end

  class Statement
    def initialize(client, sql) # :nodoc:
      raise TypeError, "wrong argument type #{LibMySQL.type_name(sql)} (expected String)" unless sql.is_a?(String)

      lib = LibMySQL
      @client = client
      @encoding = client.encoding
      @handle = lib.mysql_stmt_init(client.handle)
      raise Mysql2::Error, "Unable to initialize prepared statement: out of memory" if @handle == 0

      flag = lib.calloc(8, 1)
      lib.put_int(flag, lib::UINT8, 1)
      lib.mysql_stmt_attr_set(@handle, lib::STMT_ATTR_UPDATE_MAX_LENGTH, flag)
      lib.free(flag)
      status = lib.with_cstrings(sql) { |text| lib.mysql_stmt_prepare(@handle, text, sql.bytesize) }
      return if status == 0

      begin
        raise_error
      ensure
        close
      end
    end

    def param_count = LibMySQL.mysql_stmt_param_count(handle)
    def field_count = LibMySQL.mysql_stmt_field_count(handle)
    def last_id = LibMySQL.mysql_stmt_insert_id(handle)
    def affected_rows = LibMySQL.mysql_stmt_affected_rows(handle)
    def closed? = @handle.nil?

    def close
      address = @handle
      @handle = nil
      LibMySQL.mysql_stmt_close(address) if address && !@client.closed?
      nil
    end

    # The names of the columns of the result; nil for a statement with none
    def fields
      lib = LibMySQL
      metadata = lib.mysql_stmt_result_metadata(handle)
      if metadata == 0
        raise_error unless lib.mysql_stmt_errno(@handle) == 0

        return nil
      end
      names = lib.columns(metadata).map { |column| column.name.force_encoding(@encoding).freeze }
      lib.mysql_free_result(metadata)
      names
    end

    def _execute(*args, **options)
      lib = LibMySQL
      address = handle
      count = lib.mysql_stmt_param_count(address)
      unless args.size == count
        raise Mysql2::Error, "Bind parameter count (#{count}) doesn't match number of arguments (#{args.size})"
      end

      blocks = []
      begin
        unless count == 0
          binds = allocate(blocks, count * lib::BIND_SIZE)
          args.each_with_index { |value, i| bind_param(binds + i * lib::BIND_SIZE, value, blocks) }
          raise_error unless lib.mysql_stmt_bind_param(address, binds) == 0
        end
        raise_error unless lib.mysql_stmt_execute(address) == 0
      ensure
        blocks.each { |block| lib.free(block) }
      end

      return nil if lib.mysql_stmt_field_count(address) == 0

      raise_error unless lib.mysql_stmt_store_result(address) == 0
      metadata = lib.mysql_stmt_result_metadata(address)
      if metadata == 0
        raise_error unless lib.mysql_stmt_errno(address) == 0

        return nil
      end
      columns = lib.columns(metadata)
      lib.mysql_free_result(metadata)
      rows = fetch_rows(address, columns)
      Result.new(@client, @encoding, nil, @client.query_options.merge(options), columns, rows)
    end

    private

    def handle
      @handle or raise Mysql2::Error, "Invalid statement handle"
    end

    def raise_error
      lib = LibMySQL
      message = lib.text(lib.mysql_stmt_error(@handle)).to_s.dup.force_encoding(@encoding)
      state = lib.mysql_stmt_sqlstate(@handle).to_s.dup.force_encoding(Encoding::US_ASCII)
      raise Mysql2::Error.new_with_args(message, @client.server_info[:id], lib.mysql_stmt_errno(@handle), state)
    end

    def allocate(blocks, size)
      block = LibMySQL.calloc(size < 1 ? 1 : size, 1)
      blocks << block
      block
    end

    def bind_string(bind, type, string, blocks)
      lib = LibMySQL
      size = string.bytesize
      buffer = allocate(blocks, size + 1)
      lib.write_bytes(buffer, string, 0, size)
      length = allocate(blocks, 8)
      lib.put_int(length, lib::INT64, size)
      lib.put_int(bind + lib::BIND_BUFFER_TYPE, lib::INT32, type)
      lib.put_int(bind + lib::BIND_BUFFER, lib::INT64, buffer)
      lib.put_int(bind + lib::BIND_BUFFER_LENGTH, lib::INT64, size)
      lib.put_int(bind + lib::BIND_LENGTH, lib::INT64, length)
    end

    def bind_time(bind, type, value, blocks, with_time)
      lib = LibMySQL
      buffer = allocate(blocks, lib::TIME_SIZE)
      parts = [value.year, value.month, value.day]
      if with_time
        parts.push(value.hour, value.min, value.sec)
        fraction = value.is_a?(Time) ? value.usec : (value.sec_fraction * 1_000_000).to_i
        lib.put_int(buffer + 24, lib::INT64, fraction)
      end
      parts.each_with_index { |part, i| lib.put_int(buffer + i * 4, lib::UINT32, part) }
      lib.put_int(bind + lib::BIND_BUFFER_TYPE, lib::INT32, type)
      lib.put_int(bind + lib::BIND_BUFFER, lib::INT64, buffer)
    end

    def bind_param(bind, value, blocks)
      lib = LibMySQL
      case value
      when nil
        lib.put_int(bind + lib::BIND_BUFFER_TYPE, lib::INT32, lib::TYPE_NULL)
      when true, false
        buffer = allocate(blocks, 8)
        lib.put_int(buffer, lib::INT8, value ? 1 : 0)
        lib.put_int(bind + lib::BIND_BUFFER_TYPE, lib::INT32, lib::TYPE_TINY)
        lib.put_int(bind + lib::BIND_BUFFER, lib::INT64, buffer)
      when Integer
        if value >= -(1 << 63) && value < (1 << 63)
          buffer = allocate(blocks, 8)
          lib.put_int(buffer, lib::INT64, value)
          lib.put_int(bind + lib::BIND_BUFFER_TYPE, lib::INT32, lib::TYPE_LONGLONG)
          lib.put_int(bind + lib::BIND_BUFFER, lib::INT64, buffer)
        else
          bind_string(bind, lib::TYPE_NEWDECIMAL, value.to_s, blocks)
        end
      when Float
        buffer = allocate(blocks, 8)
        lib.put_float(buffer, lib::FLOAT64, value)
        lib.put_int(bind + lib::BIND_BUFFER_TYPE, lib::INT32, lib::TYPE_DOUBLE)
        lib.put_int(bind + lib::BIND_BUFFER, lib::INT64, buffer)
      when String then bind_string(bind, lib::TYPE_STRING, value, blocks)
      when Time, DateTime then bind_time(bind, lib::TYPE_DATETIME, value, blocks, true)
      when Date then bind_time(bind, lib::TYPE_DATE, value, blocks, false)
      when BigDecimal then bind_string(bind, lib::TYPE_NEWDECIMAL, value.to_s, blocks)
      else
        # the extension binds no value for any other class, and the server reads NULL
        lib.put_int(bind + lib::BIND_BUFFER_TYPE, lib::INT32, lib::TYPE_NULL)
      end
    end

    # The rows of the stored result: an Integer, a Float or a BigDecimal for a
    # column of numbers, and the text of the value for every other one, which
    # Result casts as it casts the text of a query
    def fetch_rows(address, columns)
      lib = LibMySQL
      blocks = []
      count = columns.size
      binds = allocate(blocks, count * lib::BIND_SIZE)
      # for each column: the length at 0, is_null at 8 and error at 9
      states = allocate(blocks, count * 16)
      kinds = columns.each_with_index.map do |column, i|
        bind = binds + i * lib::BIND_SIZE
        state = states + i * 16
        kind, type, size =
          case column.type
          when lib::TYPE_TINY, lib::TYPE_SHORT, lib::TYPE_LONG, lib::TYPE_INT24, lib::TYPE_LONGLONG, lib::TYPE_YEAR
            [column.flags & lib::UNSIGNED_FLAG != 0 ? :unsigned : :integer, lib::TYPE_LONGLONG, 8]
          when lib::TYPE_FLOAT then [:float, lib::TYPE_FLOAT, 8]
          when lib::TYPE_DOUBLE then [:double, lib::TYPE_DOUBLE, 8]
          when lib::TYPE_DECIMAL, lib::TYPE_NEWDECIMAL then [:decimal, lib::TYPE_STRING, column.max_length + 1]
          when lib::TYPE_TIME then [:time, lib::TYPE_STRING, column.max_length + 1]
          else [:text, lib::TYPE_STRING, column.max_length + 1]
          end
        buffer = allocate(blocks, size)
        lib.put_int(bind + lib::BIND_BUFFER_TYPE, lib::INT32, type)
        lib.put_int(bind + lib::BIND_BUFFER, lib::INT64, buffer)
        lib.put_int(bind + lib::BIND_BUFFER_LENGTH, lib::INT64, size)
        lib.put_int(bind + lib::BIND_LENGTH, lib::INT64, state)
        lib.put_int(bind + lib::BIND_IS_NULL, lib::INT64, state + 8)
        lib.put_int(bind + lib::BIND_ERROR, lib::INT64, state + 9)
        lib.put_int(bind + lib::BIND_IS_UNSIGNED, lib::UINT8, 1) if kind == :unsigned
        [kind, buffer, state]
      end
      raise_error unless lib.mysql_stmt_bind_result(address, binds) == 0

      rows = []
      loop do
        status = lib.mysql_stmt_fetch(address)
        break if status == lib::NO_DATA
        raise_error if status == 1

        rows << kinds.map do |kind, buffer, state|
          next nil if lib.get_int(state + 8, lib::UINT8) != 0

          case kind
          when :integer then lib.get_int(buffer, lib::INT64)
          when :unsigned then lib.unsigned(lib.get_int(buffer, lib::INT64))
          when :float then lib.get_float(buffer, lib::FLOAT32)
          when :double then lib.get_float(buffer, lib::FLOAT64)
          when :decimal then BigDecimal(lib.read_bytes(buffer, lib.get_int(state, lib::INT64)))
          when :time then lib.read_bytes(buffer, lib.get_int(state, lib::INT64)).delete_prefix("-")
          else lib.read_bytes(buffer, lib.get_int(state, lib::INT64))
          end
        end
      end
      lib.mysql_stmt_free_result(address)
      rows
    ensure
      blocks&.each { |block| lib.free(block) }
    end
  end
end
