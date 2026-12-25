# frozen_string_literal: true

# Puma::HttpParser in Ruby, for Fluxpinel, which does not load the
# puma_http11 extension of the puma gem. It reads the head of an HTTP/1
# request into the env Hash with the keys, the limits and the errors of
# the extension (ext/puma_http11 of puma). A head arrives whole or not at
# all: `execute` leaves env alone until the blank line is there.
# There is no MiniSSL::Engine, so Puma answers plain HTTP only (HAS_SSL is
# false, as in a puma built with no OpenSSL).
module Puma
  # (lib/puma/http_parser_error.rb of puma has the class before this file)
  class HttpParserError < StandardError; end unless const_defined?(:HttpParserError, false)

  class HttpParser
    MAX_FIELD_NAME_LENGTH = 256
    MAX_FIELD_VALUE_LENGTH = 80 * 1024
    MAX_REQUEST_URI_LENGTH = 1024 * 12
    MAX_FRAGMENT_LENGTH = 1024
    MAX_REQUEST_PATH_LENGTH = 8192
    MAX_QUERY_STRING_LENGTH = 1024 * 10
    MAX_HEADER_LENGTH = 1024 * (80 + 32)

    FORMAT_ERROR = "Invalid HTTP format, parsing fails. Are you trying to open an SSL connection to a non-SSL Puma?"
    RAW_FIELDS = { "CONTENT_LENGTH" => true, "CONTENT_TYPE" => true }.freeze
    FIELD_NAMES = {}

    METHOD = /\A[A-Z0-9$_]{1,20}\z/n
    VERSION = /\AHTTP\/[0-9]+\.[0-9]+\z/n
    TOKEN = /\A[!#$%&'*+\-.^_`|~0-9A-Za-z]+\z/n
    # no control character and no space; a fragment has no "#" either
    URI_TEXT = /\A[^\x00-\x20\x7f]*\z/n
    SCHEME = /\A[A-Za-z][A-Za-z0-9+\-.]*:/n
    HOST_PLAIN = /\A(?:[A-Za-z0-9._~\-]|%[0-9A-Fa-f]{2})+(?::[0-9]*)?\z/n
    HOST_BRACKET = /\A\[[0-9A-Fa-f:.]+\](?::[0-9]*)?\z/n

    def initialize
      reset
    end

    def reset
      @nread = 0
      @body = nil
      @finished = false
      @error = false
      nil
    end

    def finished?
      @finished
    end

    def finish
      @finished
    end

    def error?
      @error
    end

    attr_reader :nread, :body

    # Reads the head of a request from data into env. Answers the number
    # of bytes of the head, or the bytes of data when the head is not all
    # there yet.
    def execute(env, data, start)
      len = data.bytesize
      raise HttpParserError, "Requested start is after data buffer end." if start >= len
      stop = data.byteindex("\r\n\r\n")
      unless stop
        too_long(len, MAX_HEADER_LENGTH, "HEADER")
        check_start(data, len)
        @nread = len
        return len
      end
      head_len = stop + 4
      too_long(head_len, MAX_HEADER_LENGTH, "HEADER")
      lines = data.byteslice(0, stop).split("\r\n", -1)
      request_line(env, lines.shift)
      lines.each { |line| field(env, line) }
      @body = data.byteslice(head_len, len - head_len)
      @finished = true
      @nread = head_len
    end

    private

    def invalid
      @error = true
      raise HttpParserError, FORMAT_ERROR
    end

    # The limits as the messages of the extension spell them.
    LIMIT_TEXT = {
      "FIELD_NAME" => "256", "FIELD_VALUE" => "80 * 1024", "REQUEST_URI" => "(1024 * 12)",
      "FRAGMENT" => "1024", "REQUEST_PATH" => "(8192)", "QUERY_STRING" => "(1024 * 10)",
      "HEADER" => "(1024 * (80 + 32))"
    }.freeze

    def too_long(len, max, name)
      return if len <= max
      raise HttpParserError, "HTTP element #{name} is longer than the #{LIMIT_TEXT[name]} allowed length (was #{len})"
    end

    def ascii(str)
      raise HttpParserError, "Invalid HTTP format, non-ASCII byte in request URI" unless str.ascii_only?
    end

    # A head that is not whole yet: its first bytes are those of a method.
    def check_start(data, len)
      head = data.byteslice(0, len < 20 ? len : 20)
      sp = head.index(" ")
      head = head.byteslice(0, sp) if sp
      invalid unless head.empty? || METHOD.match?(head)
    end

    def request_line(env, line)
      invalid unless line
      a = line.index(" ")
      invalid unless a
      b = line.index(" ", a + 1)
      invalid unless b
      meth = line.byteslice(0, a)
      uri = line.byteslice(a + 1, b - a - 1)
      proto = line.byteslice(b + 1, line.bytesize - b - 1)
      invalid unless METHOD.match?(meth) && VERSION.match?(proto) && !uri.empty?
      env["REQUEST_METHOD"] = meth

      hash = uri.index("#")
      if hash
        frag = uri.byteslice(hash + 1, uri.bytesize - hash - 1)
        uri = uri.byteslice(0, hash)
        invalid if uri.empty? || frag.include?("#") || !URI_TEXT.match?(frag)
      end
      invalid unless URI_TEXT.match?(uri)
      too_long(uri.bytesize, MAX_REQUEST_URI_LENGTH, "REQUEST_URI")
      ascii(uri)
      env["REQUEST_URI"] = uri
      if frag
        too_long(frag.bytesize, MAX_FRAGMENT_LENGTH, "FRAGMENT")
        ascii(frag)
        env["FRAGMENT"] = frag
      end

      if uri.start_with?("/")
        q = uri.index("?")
        if q
          path = uri.byteslice(0, q)
          query = uri.byteslice(q + 1, uri.bytesize - q - 1)
          too_long(query.bytesize, MAX_QUERY_STRING_LENGTH, "QUERY_STRING")
          env["QUERY_STRING"] = query
        else
          path = uri
        end
        too_long(path.bytesize, MAX_REQUEST_PATH_LENGTH, "REQUEST_PATH")
        env["REQUEST_PATH"] = path
      elsif uri != "*" && !SCHEME.match?(uri)
        invalid
      end
      env["SERVER_PROTOCOL"] = proto
    end

    def field_name(name)
      FIELD_NAMES[name] ||= begin
        up = name.tr("a-z_\\-", "A-Z,_")
        (RAW_FIELDS[up] ? up : "HTTP_#{up}").encode("UTF-8").freeze
      end
    end

    def field(env, line)
      colon = line.index(":")
      invalid unless colon && colon > 0
      name = line.byteslice(0, colon)
      invalid unless TOKEN.match?(name)
      too_long(name.bytesize, MAX_FIELD_NAME_LENGTH, "FIELD_NAME")
      value = line.byteslice(colon + 1, line.bytesize - colon - 1)
      invalid if value.include?("\r") || value.include?("\n")
      too_long(value.bytesize, MAX_FIELD_VALUE_LENGTH, "FIELD_VALUE")
      value = value.sub(/\A[ \t]+/n, "").sub(/[ \t]+\z/n, "")
      key = FIELD_NAMES.size < 1024 ? field_name(name) : field_name(name).dup
      old = env[key]
      if key == "HTTP_HOST"
        raise HttpParserError, "Invalid Host header" if old
        unless value.empty? || HOST_PLAIN.match?(value) || HOST_BRACKET.match?(value)
          raise HttpParserError, "Invalid Host header"
        end
      end
      if old
        old << ", " << value
      else
        env[key] = value
      end
    end
  end
end
