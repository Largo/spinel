# cbor.rb -- a stand-in for the C extension of the cbor gem (0.6), in Ruby.
# lib/cbor.rb of the gem runs on it unchanged. The remarks of
# lib/msgpack/msgpack.rb on to_a and on the end of the input hold here too.

require "fluxpinel/byte_buffer"

module CBOR
  Tagged = Struct.new(:tag, :value)
  Simple = Struct.new(:value)
  TAG_URI = 32
  TAG_REGEXP = 35

  class UnpackError < StandardError; end
  class MalformedFormatError < UnpackError; end
  class StackError < UnpackError; end
  class TypeError < StandardError; end

  class Buffer
    include Fluxpinel::ByteBuffer
  end

  class Packer
    attr_reader :buffer

    def initialize(io = nil, options = nil)
      if options.nil? && io.is_a?(Hash)
        options = io
        io = nil
      end
      raise ArgumentError, "expected Hash but found #{options.class}." unless options.nil? || options.is_a?(Hash)
      @buffer = Buffer.new(io, options)
    end

    def write(value)
      case value
      when nil then @buffer.__put("\xF6".b)
      when true then @buffer.__put("\xF5".b)
      when false then @buffer.__put("\xF4".b)
      when Integer then integer(value)
      when Symbol then string(value.name)
      when String then string(value)
      when Array
        __head(0x80, value.size)
        value.each { |element| write(element) }
      when Hash
        __head(0xA0, value.size)
        value.each_pair do |key, element|
          write(key)
          write(element)
        end
      when Float then float(value)
      else value.to_cbor(self)
      end
      self
    end
    alias pack write

    def write_nil = write(nil)

    def write_array_header(size)
      __head(0x80, size)
      self
    end

    def write_map_header(size)
      __head(0xA0, size)
      self
    end

    def flush
      @buffer.flush
      self
    end

    def clear = @buffer.clear
    def size = @buffer.size
    def empty? = @buffer.empty?
    def write_to(io) = @buffer.write_to(io)
    def to_str = @buffer.to_str
    alias to_s to_str
    def to_a = @buffer.to_a

    def __head(major, n)
      raise RangeError, "bignum too big to convert into 'unsigned long'" if n > 0xFFFFFFFFFFFFFFFF
      @buffer.__put(
        if n < 24 then [major + n].pack("C")
        elsif n < 0x100 then [major + 24, n].pack("CC")
        elsif n < 0x10000 then [major + 25, n].pack("Cn")
        elsif n < 0x100000000 then [major + 26, n].pack("CN")
        else [major + 27, n].pack("CQ>")
        end
      )
    end

    private

    def integer(value)
      major = 0x00
      if value < 0
        value = ~value
        major = 0x20
      end
      return __head(major, value) if value <= 0xFFFFFFFFFFFFFFFF
      hex = value.to_s(16)
      hex = "0#{hex}" if hex.size.odd?
      bytes = [hex].pack("H*")
      @buffer.__put(major == 0 ? "\xC2".b : "\xC3".b)
      __head(0x40, bytes.bytesize)
      @buffer.__put(bytes)
    end

    def string(value)
      encoding = value.encoding
      major = 0x60
      if encoding == Encoding::BINARY
        major = 0x40
      elsif encoding != Encoding::UTF_8 && encoding != Encoding::US_ASCII && !value.ascii_only?
        value = value.encode(Encoding::UTF_8)
      end
      __head(major, value.bytesize)
      @buffer.__put(value.b)
    end

    # The shortest of the three widths that keeps the value
    def float(value)
      return nan(value) if value.nan?
      single = [value].pack("g")
      return @buffer.__put([0xFB, value].pack("CG")) unless single.unpack1("g") == value
      bits = single.unpack1("N")
      half = bits & 0x1FFF == 0 ? half_of(bits) : nil
      @buffer.__put(half ? [0xF9, half].pack("Cn") : "\xFA".b + single)
    end

    def half_of(bits)
      sign = (bits >> 16) & 0x8000
      exponent = (bits >> 23) & 0xFF
      mantissa = bits & 0x7FFFFF
      if exponent == 0 && mantissa == 0
        sign
      elsif exponent.between?(113, 142)
        sign + ((exponent - 112) << 10) + (mantissa >> 13)
      elsif exponent.between?(103, 112)
        mantissa & ((1 << (126 - exponent)) - 1) == 0 ? sign + ((mantissa + 0x800000) >> (126 - exponent)) : nil
      elsif exponent == 255 && mantissa == 0
        sign + 0x7C00
      end
    end

    def nan(value)
      bits = [value].pack("G").unpack1("Q>")
      return @buffer.__put([0xFB, value].pack("CG")) unless bits & 0x1FFFFFFF == 0
      sign = bits >> 63
      mantissa = bits & 0xFFFFFFFFFFFFF
      if mantissa & 0x3FFFFFFFFFF == 0
        __head(0xE0, sign << 15 | 0x7C00 | mantissa >> 42)
      else
        __head(0xE0, sign << 31 | 0x7F800000 | mantissa >> 29)
      end
    end
  end

  class Unpacker
    BREAK = Object.new
    private_constant :BREAK

    attr_reader :buffer

    def initialize(io = nil, options = nil)
      if options.nil? && io.is_a?(Hash)
        options = io
        io = nil
      end
      raise ArgumentError, "expected Hash but found #{options.class}." unless options.nil? || options.is_a?(Hash)
      @buffer = Buffer.new(io, options)
      @symbolize_keys = options && options[:symbolize_keys] ? true : false
      tags = options && options[:reconstruct_from_tags]
      tags = [] unless tags.respond_to?(:include?)
      @regexps = tags.include?(TAG_REGEXP) ? true : false
      @uris = tags.include?(TAG_URI) ? true : false
    end

    def read
      @buffer.__reading do
        value = value(false)
        invalid if BREAK.equal?(value)
        value
      end
    end
    alias unpack read

    def skip
      read
      nil
    end

    # (the C code leaves the nil in its place)
    def skip_nil = @buffer.__peek == 0xF6

    def read_array_header = header(4)
    def read_map_header = header(5)

    def feed(data)
      @buffer << data
      self
    end

    def each
      return to_enum(:each) unless block_given?
      loop do
        begin
          value = read
        rescue EOFError
          return nil
        end
        yield value
      end
    end

    def feed_each(data, &block)
      feed(data)
      each(&block)
    end

    def reset = @buffer.clear

    private

    def invalid = raise(MalformedFormatError, "invalid byte")

    def header(major)
      byte = @buffer.__peek
      raise TypeError, "unexpected type" unless byte >> 5 == major && byte & 0x1F < 28
      @buffer.__reading { argument(@buffer.__byte & 0x1F) }
    end

    def argument(info)
      return info if info < 24
      case info
      when 24 then @buffer.__byte
      when 25 then @buffer.__take(2).unpack1("n")
      when 26 then @buffer.__take(4).unpack1("N")
      when 27 then @buffer.__take(8).unpack1("Q>")
      else invalid
      end
    end

    def value(key)
      byte = @buffer.__byte
      major = byte >> 5
      info = byte & 0x1F
      return indefinite(major) if info == 31
      return simple(info) if major == 7
      n = argument(info)
      case major
      when 0 then n
      when 1 then ~n
      when 2
        string = @buffer.__take(n)
        key ? string.freeze : string
      when 3
        string = @buffer.__take(n).force_encoding(Encoding::UTF_8)
        key ? (@symbolize_keys ? string.to_sym : string.freeze) : string
      when 4
        array = []
        nested(n) { n.times { array << element(false) } }
        array
      when 5
        hash = {}
        nested(n) do
          n.times do
            name = element(true)
            hash[name] = element(false)
          end
        end
        hash
      else
        nested(1) { tagged(n, element(false)) }
      end
    end

    def nested(n)
      return if n == 0
      @buffer.__deeper(StackError)
      answer = yield
      @buffer.__shallower
      answer
    end

    # A part of a container which has no room for a break
    def element(key)
      value = value(key)
      invalid if BREAK.equal?(value)
      value
    end

    def indefinite(major)
      case major
      when 7 then BREAK
      when 2, 3
        string = String.new(encoding: major == 3 ? Encoding::UTF_8 : Encoding::BINARY)
        nested(1) do
          until BREAK.equal?(part = value(false))
            invalid unless part.is_a?(String) && part.encoding == string.encoding
            string << part
          end
        end
        string
      when 4
        array = []
        nested(1) do
          until BREAK.equal?(part = value(false))
            array << part
          end
        end
        array
      when 5
        hash = {}
        nested(1) do
          until BREAK.equal?(name = value(true))
            hash[name] = element(false)
          end
        end
        hash
      else invalid
      end
    end

    def simple(info)
      case info
      when 20 then false
      when 21 then true
      when 22 then nil
      when 25 then half(argument(25))
      when 26 then @buffer.__take(4).unpack1("g")
      when 27 then @buffer.__take(8).unpack1("G")
      when 28..30 then invalid
      else Simple.new(argument(info))
      end
    end

    def half(bits)
      exponent = (bits >> 10) & 0x1F
      mantissa = bits & 0x3FF
      value =
        if exponent == 0 then Math.ldexp(mantissa, -24)
        elsif exponent != 31 then Math.ldexp(mantissa + 1024, exponent - 25)
        elsif mantissa == 0 then Float::INFINITY
        else return [(bits & 0x8000) << 48 | 0x7FF0000000000000 | mantissa << 42].pack("Q>").unpack1("G")
        end
      bits & 0x8000 == 0 ? value : -value
    end

    def tagged(tag, value)
      case tag
      when 1 then Time.at(value)
      when 2, 3
        return Tagged.new(tag, value) unless value.is_a?(String) && value.encoding == Encoding::BINARY
        number = value.unpack1("H*").to_i(16)
        tag == 2 ? number : ~number
      when TAG_REGEXP then @regexps ? Regexp.new(value) : Tagged.new(tag, value)
      when TAG_URI then @uris && defined?(::URI) ? ::URI.parse(value) : Tagged.new(tag, value)
      else Tagged.new(tag, value)
      end
    end
  end

  module_function

  def pack(value, io = nil)
    packer = Packer.new(io)
    packer.write(value)
    return packer.to_s if io.nil?
    packer.flush
    nil
  end

  def encode(value, io = nil) = pack(value, io)
  def dump(value, io = nil) = pack(value, io)

  def unpack(src, options = nil)
    options = { symbolize_keys: true } if options == :keys_as_symbols
    raise ArgumentError, "expected Hash but found #{options.class}." unless options.nil? || options.is_a?(Hash)
    if src.is_a?(String)
      unpacker = Unpacker.new(nil, options)
      unpacker.feed(src)
    else
      unpacker = Unpacker.new(src, options)
    end
    value = unpacker.read
    raise MalformedFormatError, "extra bytes follow after a deserialized object" unless unpacker.buffer.empty?
    value
  end

  def load(src, options = nil) = unpack(src, options)
  def decode(src, options = nil) = unpack(src, options)

  module CoreExt # :nodoc:
    def to_cbor(packer = nil)
      return CBOR.pack(self, packer) unless packer.instance_of?(Packer)
      packer.write(self)
    end
  end
  private_constant :CoreExt

  [NilClass, TrueClass, FalseClass, Integer, Float, String, Array, Hash, Symbol].each { |klass| klass.include(CoreExt) }

  class Simple
    def to_cbor(packer = nil)
      return CBOR.pack(self, packer) unless packer.instance_of?(Packer)
      packer.__head(0xE0, value)
      packer
    end
  end

  class Tagged
    def to_cbor(packer = nil)
      return CBOR.pack(self, packer) unless packer.instance_of?(Packer)
      packer.__head(0xC0, tag)
      packer.write(value)
    end
  end
end

class Regexp
  def to_cbor(packer = nil)
    return CBOR.pack(self, packer) unless packer.instance_of?(CBOR::Packer)
    packer.__head(0xC0, CBOR::TAG_REGEXP)
    packer.write(source)
  end
end

class Time
  def to_cbor(packer = nil)
    return CBOR.pack(self, packer) unless packer.instance_of?(CBOR::Packer)
    packer.__head(0xC0, 1)
    packer.write(to_i)
  end
end

if defined?(URI::Generic)
  class URI::Generic
    def to_cbor(packer = nil)
      return CBOR.pack(self, packer) unless packer.instance_of?(CBOR::Packer)
      packer.__head(0xC0, CBOR::TAG_URI)
      packer.write(to_s)
    end
  end
end
