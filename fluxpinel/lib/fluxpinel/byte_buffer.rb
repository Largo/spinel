# byte_buffer.rb -- the Buffer of the msgpack gem and of the cbor gem, which is
# the same C code in both (buffer.c and buffer_class.c). The stand-ins for the
# two C extensions (lib/msgpack/msgpack.rb and lib/cbor/cbor.rb) include it.

module Fluxpinel
  module ByteBuffer
    IO_BUFFER_SIZE = 32 * 1024
    IO_BUFFER_MINIMUM = 1024

    attr_reader :io

    def initialize(io = nil, options = nil)
      if io.is_a?(Hash) && options.nil?
        options = io
        io = nil
      elsif !options.nil? && !options.is_a?(Hash)
        raise ArgumentError, "expected Hash but found #{io.class}."
      end
      @data = String.new(encoding: Encoding::BINARY)
      @pos = 0
      @reads = 0
      @depth = 0
      __attach(io, options)
    end

    def __attach(io, options)
      @io = io
      @reader = io.respond_to?(:readpartial) ? :readpartial : :read
      @writer = !io.nil? && !io.respond_to?(:write) && io.respond_to?(:<<) ? :<< : :write
      size = options && options[:io_buffer_size]
      @io_buffer_size = size ? [size, IO_BUFFER_MINIMUM].max : IO_BUFFER_SIZE
    end

    def clear
      @data = String.new(encoding: Encoding::BINARY)
      @pos = 0
      @depth = 0
      nil
    end

    def size = @data.bytesize - @pos
    def empty? = @data.bytesize == @pos

    def write(string)
      string = __string(string)
      __append(string)
      string.bytesize
    end

    def <<(string)
      __append(__string(string))
      self
    end

    def skip(n)
      return 0 if n == 0
      taken = __read_some(n)
      taken ? taken.bytesize : 0
    end

    def skip_all(n)
      return self if n == 0
      __need(n)
      @pos += n
      self
    end

    def read(n = nil, out = nil)
      return read_all(nil, out) if n.nil?
      return __into(out, "") if n == 0
      taken = __read_some(n)
      return __into(out, taken) if taken
      out&.clear
      nil
    end

    def read_all(n = nil, out = nil)
      if n.nil?
        taken = String.new(encoding: Encoding::BINARY)
        while (part = __read_some(@io_buffer_size))
          taken << part
        end
        return __into(out, taken)
      end
      return __into(out, "") if n == 0
      __need(n)
      __into(out, __take(n))
    end

    def flush
      write_to(@io, @writer) if @io
      self
    end

    def close = @io&.close

    def write_to(io, writer = :write)
      string = to_str
      return 0 if string.empty?
      io.public_send(writer, string)
      @pos = 0
      @data = String.new(encoding: Encoding::BINARY)
      string.bytesize
    end

    def to_str = @pos == 0 ? @data.dup : @data.byteslice(@pos, @data.bytesize - @pos)
    alias to_s to_str
    def to_a = [to_str]

    # The bytes that the block writes, apart from the ones that are here
    def __capture
      outer = @data
      from = @pos
      @data = String.new(encoding: Encoding::BINARY)
      @pos = 0
      begin
        yield
        to_str
      ensure
        @data = outer
        @pos = from
      end
    end

    # Runs a read: at the end of the input the bytes that it took are back,
    # and a later read, after more input, starts again with them.
    def __reading
      if @reads == 0 && @pos > 0
        @data = @data.byteslice(@pos, @data.bytesize - @pos)
        @pos = 0
      end
      from = @pos
      depth = @depth
      @reads += 1
      begin
        yield
      rescue EOFError
        @pos = from
        raise
      ensure
        @reads -= 1
        @depth = depth
      end
    end

    # One container deeper: the C code has room for 128
    def __deeper(error)
      raise error, "stack level too deep" if @depth >= 128
      @depth += 1
    end

    def __shallower = @depth -= 1

    def __append(string)
      if @pos == @data.bytesize && @reads == 0
        @data = string.b
        @pos = 0
      else
        @data << (string.encoding == Encoding::BINARY ? string : string.b)
      end
    end

    # The bytes of a pack: these are binary
    def __put(bytes) = @data << bytes

    def __byte
      __need(1) if @pos >= @data.bytesize
      byte = @data.getbyte(@pos)
      @pos += 1
      byte
    end

    def __peek
      __need(1) if @pos >= @data.bytesize
      @data.getbyte(@pos)
    end

    def __take(n)
      __need(n) if @data.bytesize - @pos < n
      bytes = @data.byteslice(@pos, n)
      @pos += n
      bytes
    end

    def __need(n)
      while @data.bytesize - @pos < n
        raise EOFError, "end of buffer reached" if @io.nil?
        __fill(@io_buffer_size)
      end
    end

    private

    def __fill(n)
      bytes = @io.public_send(@reader, n)
      raise EOFError, "IO reached end of file" if bytes.nil? || bytes.empty?
      @data << __string(bytes).b
    end

    # As many as n bytes, or nil at the end
    def __read_some(n)
      if @io
        begin
          __fill([n - size, @io_buffer_size].min) while size < n
        rescue EOFError
          nil
        end
      end
      n = size if size < n
      n == 0 ? nil : __take(n)
    end

    def __into(out, bytes)
      return bytes.b if out.nil?
      raise TypeError, "instance of String needed" unless out.is_a?(String)
      out.replace(bytes)
    end

    def __string(value)
      return value if value.is_a?(String)
      raise TypeError, "no implicit conversion of #{value.nil? ? "nil" : value.class} into String" unless value.respond_to?(:to_str)
      value.to_str
    end
  end
end
