# msgpack.rb -- a stand-in for the C extension of the msgpack gem (1.8), in
# Ruby: Buffer, Packer, Unpacker, Factory and ExtensionValue. The Ruby files of
# the gem run on it unchanged.
#
# What differs: Packer#to_a and Buffer#to_a answer one String, where the C code
# answers its chunks, and an Unpacker which meets the end of its input starts
# the object again when more input comes, where the C code goes on within it.

require "fluxpinel/byte_buffer"

module MessagePack
  class UnpackError < StandardError; end
  class MalformedFormatError < UnpackError; end
  class StackError < UnpackError; end
  module TypeError; end
  class UnexpectedTypeError < UnpackError
    include TypeError
  end
  class UnknownExtTypeError < UnpackError; end

  ExtensionValue = Struct.new(:type, :payload)

  class HeldBuffer < BasicObject; end

  class Buffer
    include Fluxpinel::ByteBuffer
  end

  module ExtType # :nodoc:
    RECURSIVE = 1

    def self.check(type)
      raise ::TypeError, "no implicit conversion of #{type.nil? ? "nil" : type.class} into Integer" unless type.is_a?(Integer)
      raise RangeError, "integer #{type} too big to convert to `signed char'" unless type.between?(-128, 127)
      type
    end
  end
  private_constant :ExtType

  class Packer
    attr_reader :buffer

    def initialize(io = nil, options = nil)
      if options.nil? && io.is_a?(Hash)
        options = io
        io = nil
      end
      raise ::TypeError, "wrong argument type #{options.class} (expected Hash)" unless options.nil? || options.is_a?(Hash)
      @buffer = Buffer.new(io, options)
      @compatibility_mode = options && options[:compatibility_mode] ? true : false
      @types = {}
      @bigint_type = false
    end

    def __types(types, bigint_type)
      @types = types
      @bigint_type = bigint_type
      self
    end

    def compatibility_mode? = @compatibility_mode

    def write(value)
      case value
      when nil then @buffer.__put("\xC0".b)
      when true then @buffer.__put("\xC3".b)
      when false then @buffer.__put("\xC2".b)
      when Integer then write_int(value)
      when String
        string_value(value) unless !value.instance_of?(String) && ext_value(value)
      when Symbol then write_symbol(value)
      when Array
        write_array(value) unless !value.instance_of?(Array) && ext_value(value)
      when Hash
        write_hash(value) unless !value.instance_of?(Hash) && ext_value(value)
      when Float then @buffer.__put([0xCB, value].pack("CG"))
      else
        ext_value(value) || value.to_msgpack(self)
      end
      self
    end
    alias pack write

    def write_nil = write(nil)
    def write_true = write(true)
    def write_false = write(false)

    def write_float(value)
      @buffer.__put([0xCB, Float(value)].pack("CG"))
      self
    end

    def write_float32(value)
      raise ArgumentError, "Expected numeric" unless value.is_a?(Numeric)
      @buffer.__put([0xCA, value.to_f].pack("Cg"))
      self
    end

    def write_string(value)
      expect(value, String)
      string_value(value)
      self
    end

    def write_bin(value)
      expect(value, String)
      string_value(value.encoding == Encoding::BINARY ? value : value.encode(Encoding::BINARY))
      self
    end

    def write_symbol(value)
      expect(value, Symbol)
      if @types.key?(Symbol) && @types[Symbol][1]
        ext_value(value)
      else
        string_value(value.name)
      end
      self
    end

    def write_array(value)
      expect(value, Array)
      write_array_header(value.size)
      value.each { |element| write(element) }
      self
    end

    def write_hash(value)
      expect(value, Hash)
      write_map_header(value.size)
      value.each_pair do |key, element|
        write(key)
        write(element)
      end
      self
    end

    def write_int(value)
      expect(value, Integer)
      bytes =
        if value >= 0
          if value < 0x80 then [value].pack("C")
          elsif value < 0x100 then [0xCC, value].pack("CC")
          elsif value < 0x10000 then [0xCD, value].pack("Cn")
          elsif value < 0x100000000 then [0xCE, value].pack("CN")
          elsif value < 0x10000000000000000 then [0xCF, value].pack("CQ>")
          end
        elsif value >= -0x20 then [value].pack("c")
        elsif value >= -0x80 then [0xD0, value].pack("Cc")
        elsif value >= -0x8000 then [0xD1, value].pack("Cs>")
        elsif value >= -0x80000000 then [0xD2, value].pack("Cl>")
        elsif value >= -0x8000000000000000 then [0xD3, value].pack("Cq>")
        end
      if bytes
        @buffer.__put(bytes)
      elsif !(@bigint_type && ext_value(value))
        raise RangeError, "bignum too big to convert into '#{value > 0 ? "unsigned long long" : "long long"}'"
      end
      self
    end

    def write_extension(value)
      raise ::TypeError, "wrong argument type #{value.class} (expected Struct)" unless value.is_a?(Struct)
      write_ext(value[0], value[1])
    end

    def write_ext(type, payload)
      ExtType.check(type)
      raise ::TypeError, "no implicit conversion of #{payload.nil? ? "nil" : payload.class} into String" unless payload.respond_to?(:to_str)
      payload = payload.to_str
      size = payload.bytesize
      head =
        case size
        when 1 then [0xD4, type].pack("Cc")
        when 2 then [0xD5, type].pack("Cc")
        when 4 then [0xD6, type].pack("Cc")
        when 8 then [0xD7, type].pack("Cc")
        when 16 then [0xD8, type].pack("Cc")
        else
          if size < 0x100 then [0xC7, size, type].pack("CCc")
          elsif size < 0x10000 then [0xC8, size, type].pack("Cnc")
          else [0xC9, size, type].pack("CNc")
          end
        end
      @buffer.__put(head)
      @buffer.__put(payload.b)
      self
    end

    def write_array_header(size)
      @buffer.__put(size < 16 ? [0x90 | size].pack("C") : size < 0x10000 ? [0xDC, size].pack("Cn") : [0xDD, size].pack("CN"))
      self
    end

    def write_map_header(size)
      @buffer.__put(size < 16 ? [0x80 | size].pack("C") : size < 0x10000 ? [0xDE, size].pack("Cn") : [0xDF, size].pack("CN"))
      self
    end

    def write_bin_header(size)
      @buffer.__put(size < 0x100 ? [0xC4, size].pack("CC") : size < 0x10000 ? [0xC5, size].pack("Cn") : [0xC6, size].pack("CN"))
      self
    end

    def flush
      @buffer.flush
      self
    end

    def reset = @buffer.clear
    alias clear reset

    def size = @buffer.size
    def empty? = @buffer.empty?
    def write_to(io) = @buffer.write_to(io)
    def to_str = @buffer.to_str
    alias to_s to_str
    def to_a = @buffer.to_a

    def register_type_internal(type, klass, block)
      raise FrozenError.new("can't modify frozen MessagePack::Packer", receiver: self) if frozen?
      @types = @types.merge(klass => [ExtType.check(type), block, 0])
      nil
    end

    def full_pack
      if @buffer.io
        @buffer.flush
        bytes = nil
      else
        bytes = @buffer.to_str
      end
      @buffer.clear
      bytes
    end

    private

    def registered_types_internal = @types.dup

    def expect(value, klass)
      return if value.is_a?(klass)
      raise ::TypeError, "wrong argument type #{value.nil? ? "nil" : value.class} (expected #{klass})"
    end

    def string_value(value)
      size = value.bytesize
      encoding = value.encoding
      if !@compatibility_mode && encoding == Encoding::BINARY
        write_bin_header(size)
      else
        unless @compatibility_mode || encoding == Encoding::UTF_8 || encoding == Encoding::US_ASCII || value.ascii_only?
          value = value.encode(Encoding::UTF_8)
          size = value.bytesize
        end
        head =
          if size < 32 then [0xA0 | size].pack("C")
          elsif size < 0x100 && !@compatibility_mode then [0xD9, size].pack("CC")
          elsif size < 0x10000 then [0xDA, size].pack("Cn")
          else [0xDB, size].pack("CN")
          end
        @buffer.__put(head)
      end
      @buffer.__put(value.b)
    end

    # Whether an extension type wrote the value
    def ext_value(value)
      return false if @types.empty?
      entry = @types[value.class]
      unless entry
        klass = @types.keys.find { |registered| registered === value }
        entry = klass && @types[klass]
      end
      return false unless entry && entry[1]
      type, block, flags = entry
      if flags & ExtType::RECURSIVE != 0
        write_ext(type, @buffer.__capture { block.call(value, self) })
      else
        write_ext(type, block.call(value))
      end
      true
    end
  end

  class Unpacker
    attr_reader :buffer

    def initialize(io = nil, options = nil)
      if options.nil? && io.is_a?(Hash)
        options = io
        io = nil
      end
      raise ArgumentError, "expected Hash but found #{options.class}." unless options.nil? || options.is_a?(Hash)
      options ||= {}
      @buffer = Buffer.new(io, options)
      @symbolize_keys = options[:symbolize_keys] ? true : false
      @freeze = options[:freeze] ? true : false
      @allow_unknown_ext = options[:allow_unknown_ext] ? true : false
      @types = {}
    end

    def __types(types)
      @types = types
      self
    end

    def symbolize_keys? = @symbolize_keys
    def freeze? = @freeze
    def allow_unknown_ext? = @allow_unknown_ext

    def read = @buffer.__reading { value(false) }
    alias unpack read

    def skip
      read
      nil
    end

    def skip_nil
      return false unless @buffer.__peek == 0xC0
      @buffer.__byte
      true
    end

    def read_array_header = header(0x90, 0xDC)
    def read_map_header = header(0x80, 0xDE)

    def feed(data)
      @buffer << data
      self
    end
    alias feed_reference feed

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
      return to_enum(:feed_each, data) unless block
      feed(data)
      each(&block)
    end

    def reset = @buffer.clear

    def full_unpack
      value = read
      extra = @buffer.size
      raise MalformedFormatError, "#{extra} extra bytes after the deserialized object" if extra > 0
      value
    end

    private

    def registered_types_internal = @types.dup

    def register_type_internal(type, klass, block)
      raise FrozenError.new("can't modify frozen MessagePack::Unpacker", receiver: self) if frozen?
      @types = @types.merge(ExtType.check(type) => [klass, block, 0])
      nil
    end

    def header(fixed, wide)
      byte = @buffer.__peek
      if byte & 0xF0 == fixed
        @buffer.__byte
        byte & 0x0F
      elsif byte == wide
        @buffer.__reading { @buffer.__take(3).unpack1("@1n") }
      elsif byte == wide + 1
        @buffer.__reading { @buffer.__take(5).unpack1("@1N") }
      else
        raise UnexpectedTypeError, "unexpected type"
      end
    end

    def value(key)
      byte = @buffer.__byte
      if byte < 0x80 then byte
      elsif byte >= 0xE0 then byte - 0x100
      elsif byte >= 0xC0 then wide(byte, key)
      elsif byte >= 0xA0 then string(byte & 0x1F, key)
      elsif byte >= 0x90 then array(byte & 0x0F)
      else map(byte & 0x0F)
      end
    end

    def wide(byte, key)
      buffer = @buffer
      case byte
      when 0xC0 then nil
      when 0xC2 then false
      when 0xC3 then true
      when 0xC4 then binary(buffer.__byte)
      when 0xC5 then binary(buffer.__take(2).unpack1("n"))
      when 0xC6 then binary(buffer.__take(4).unpack1("N"))
      when 0xC7
        size, type = buffer.__take(2).unpack("Cc")
        extension(size, type)
      when 0xC8
        size, type = buffer.__take(3).unpack("nc")
        extension(size, type)
      when 0xC9
        size, type = buffer.__take(5).unpack("Nc")
        extension(size, type)
      when 0xCA then buffer.__take(4).unpack1("g")
      when 0xCB then buffer.__take(8).unpack1("G")
      when 0xCC then buffer.__byte
      when 0xCD then buffer.__take(2).unpack1("n")
      when 0xCE then buffer.__take(4).unpack1("N")
      when 0xCF then buffer.__take(8).unpack1("Q>")
      when 0xD0 then buffer.__take(1).unpack1("c")
      when 0xD1 then buffer.__take(2).unpack1("s>")
      when 0xD2 then buffer.__take(4).unpack1("l>")
      when 0xD3 then buffer.__take(8).unpack1("q>")
      when 0xD4, 0xD5, 0xD6, 0xD7, 0xD8 then extension(1 << (byte - 0xD4), buffer.__take(1).unpack1("c"))
      when 0xD9 then string(buffer.__byte, key)
      when 0xDA then string(buffer.__take(2).unpack1("n"), key)
      when 0xDB then string(buffer.__take(4).unpack1("N"), key)
      when 0xDC then array(buffer.__take(2).unpack1("n"))
      when 0xDD then array(buffer.__take(4).unpack1("N"))
      when 0xDE then map(buffer.__take(2).unpack1("n"))
      when 0xDF then map(buffer.__take(4).unpack1("N"))
      else raise MalformedFormatError, "invalid byte"
      end
    end

    def string(size, key)
      string = @buffer.__take(size).force_encoding(Encoding::UTF_8)
      if key
        @symbolize_keys ? string.to_sym : string.freeze
      else
        @freeze ? string.freeze : string
      end
    end

    def binary(size)
      string = @buffer.__take(size)
      @freeze ? string.freeze : string
    end

    def array(size)
      array = []
      if size > 0
        @buffer.__deeper(StackError)
        size.times { array << value(false) }
        @buffer.__shallower
      end
      @freeze ? array.freeze : array
    end

    def map(size)
      hash = {}
      if size > 0
        @buffer.__deeper(StackError)
        size.times do
          key = value(true)
          hash[key] = value(false)
        end
        @buffer.__shallower
      end
      @freeze ? hash.freeze : hash
    end

    def extension(size, type)
      _, block, flags = @types[type]
      if block && flags & ExtType::RECURSIVE != 0
        @buffer.__deeper(StackError)
        object = block.call(self)
        @buffer.__shallower
      else
        payload = @buffer.__take(size)
        if block
          object = block.call(payload)
        elsif @allow_unknown_ext
          object = ExtensionValue.new(type, payload)
        else
          raise UnknownExtTypeError, "unexpected extension type"
        end
      end
      @freeze ? object.freeze : object
    end
  end

  class Factory
    def initialize
      @packer_types = {}
      @unpacker_types = {}
      @bigint_type = false
    end

    def dup
      copy = self.class.allocate
      copy.__types(@packer_types.dup, @unpacker_types.dup, @bigint_type)
      copy
    end

    def __types(packer_types, unpacker_types, bigint_type)
      @packer_types = packer_types
      @unpacker_types = unpacker_types
      @bigint_type = bigint_type
    end

    def packer(*args) = Packer.new(*args).__types(@packer_types.dup, @bigint_type)
    def unpacker(*args) = Unpacker.new(*args).__types(@unpacker_types.dup)

    private

    def registered_types_internal = [@packer_types.dup, @unpacker_types.dup]

    def register_type_internal(type, klass, options)
      raise ::TypeError, "wrong argument type #{type.class} (expected Integer)" unless type.is_a?(Integer)
      raise ArgumentError, "expected Module/Class but found #{klass.class}." unless klass.is_a?(Module)
      ExtType.check(type)
      options ||= {}
      if options[:oversized_integer_extension]
        raise ArgumentError, "oversized_integer_extension: true is only for Integer class" unless klass == Integer
        @bigint_type = true
      elsif klass == Integer
        @bigint_type = false
      end
      flags = options[:recursive] ? ExtType::RECURSIVE : 0
      @packer_types[klass] = [type, options[:packer], flags]
      @unpacker_types[type] = [klass, options[:unpacker], flags]
      nil
    end
  end
end
