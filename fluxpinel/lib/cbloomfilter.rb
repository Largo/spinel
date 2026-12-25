# cbloomfilter.rb -- a stand-in for the C extension of the bloom_fit gem, with
# the salts of its salts.h.

require "fluxpinel/gem_ext"

class CBloomFilter
  SALTS = File.read(File.join(Fluxpinel.gem_dir("bloom_fit", "ext/cbloomfilter"), "salts.h"))[/\{(.*?)\}/m, 1]
              .gsub(%r{/\*.*?\*/}m, "").scan(/0x\h+|\d+/).map { |salt| Integer(salt) }.freeze
  private_constant :SALTS

  attr_reader :m, :k

  def initialize(m = 1000, k = 4)
    m = Integer(m)
    k = Integer(k)
    raise RangeError, "bit length is too large" if m > 0x7FFFFFFF - 15
    raise RangeError, "hash length is too large" if k > 0x7FFFFFFF
    raise ArgumentError, "bit length must be >= 1" if m < 1
    raise ArgumentError, "hash length must be >= 1" if k < 1
    raise ArgumentError, "hash length must be <= #{SALTS.size}" if k > SALTS.size
    @m = m
    @k = k
    @bits = zeros
  end

  def clear
    @bits = zeros
    true
  end

  def set_bits
    count = 0
    @bits.each_byte { |byte| count += byte.digits(2).sum if byte != 0 }
    count
  end

  def add(key)
    each_index(key) { |index| @bits.setbyte(index >> 3, @bits.getbyte(index >> 3) | 1 << (index & 7)) }
    nil
  end

  def include?(key)
    each_index(key) { |index| return false if @bits.getbyte(index >> 3)[index & 7] == 0 }
    true
  end

  def merge(other)
    @bits = combine(other) { |a, b| a | b }
    nil
  end

  def &(other) = self.class.new(@m, @k).__bits(combine(other) { |a, b| a & b })
  def |(other) = self.class.new(@m, @k).__bits(combine(other) { |a, b| a | b })

  def bitmap = @bits.dup

  def load(bitmap)
    raise TypeError, "no implicit conversion of #{bitmap.nil? ? "nil" : bitmap.class} into String" unless bitmap.respond_to?(:to_str)
    bitmap = bitmap.to_str
    raise ArgumentError, "bitmap length must be #{@bits.bytesize} bytes" unless bitmap.bytesize == @bits.bytesize
    @bits = bitmap.b
    # the bits after the last one are padding
    full = @m / 8
    if @m % 8 > 0
      @bits.setbyte(full, @bits.getbyte(full) & (1 << @m % 8) - 1)
      full += 1
    end
    full.upto(@bits.bytesize - 1) { |i| @bits.setbyte(i, 0) }
    nil
  end

  def __bits(bits = nil)
    return @bits if bits.nil?
    @bits = bits
    self
  end

  private

  def zeros = ("\0".b * ((@m + 15) / 8))

  # The hash is djb2 in an unsigned long
  def each_index(key)
    hash = 5381
    key.to_s.each_byte { |byte| hash = (hash * 33 + byte) & 0xFFFFFFFFFFFFFFFF }
    i = 0
    while i < @k
      yield((hash ^ SALTS[i]) % @m)
      i += 1
    end
  end

  def combine(other)
    raise TypeError, "wrong argument type #{other.nil? ? "nil" : other.class} (expected CBloomFilter)" unless other.is_a?(CBloomFilter)
    raise ArgumentError, "bloom filters must have matching size and hash count" unless @m == other.m && @k == other.k
    @bits.bytes.zip(other.__bits.bytes).map { |a, b| yield(a, b) }.pack("C*")
  end
end
