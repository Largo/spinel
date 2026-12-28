# gem: cbor 0.6.2.2
require "uri"
require "cbor"
require "stringio"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
def hex(s) = s.unpack1("H*")
def bytes(h) = [h].pack("H*")

p CBOR::VERSION, CBOR::TAG_URI, CBOR::TAG_REGEXP
p CBOR::UnpackError.superclass, CBOR::MalformedFormatError.superclass, CBOR::StackError.superclass, CBOR::TypeError.superclass

# every kind of value, there and back
# (a computed Integer past 64 bits raises where Spinel is not asked to promote it: written out)
VALUES = [nil, true, false, 0, 1, 23, 24, 255, 256, 65_535, 65_536, (1 << 32) - 1, 1 << 32, (1 << 62) + 1, 18_446_744_073_709_551_615, 18_446_744_073_709_551_616,
          1_606_938_044_258_990_275_541_962_092_341_162_602_522_202_993_782_792_835_301_376,
          -1, -24, -25, -256, -257, -(1 << 31), -9_223_372_036_854_775_808, -18_446_744_073_709_551_616, -18_446_744_073_709_551_617,
          -1_606_938_044_258_990_275_541_962_092_341_162_602_522_202_993_782_792_835_301_376,
          0.0, -0.0, 1.0, -2.0, 65_504.0, 65_536.0, 1.5e-8, 0.1, 3.4028234663852886e38, 1e300, Float::INFINITY, -Float::INFINITY,
          "", "a", "x" * 23, "x" * 24, "y" * 300, "é😀", "\xFF\x00".b, :sym, :"é", [], [1, [2, [3]]], (0..30).to_a, {}, {"a" => 1, 2 => [nil], nil => {}},
          {1 => {2 => {3 => "deep"}}}]
VALUES.each do |v|
  packed = CBOR.encode(v)
  back = CBOR.decode(packed)
  same = v.is_a?(Symbol) ? back == v.to_s : back.eql?(v)
  puts "#{packed.size > 40 ? packed.size : hex(packed)} #{same} #{packed.encoding}"
end
p CBOR.decode(CBOR.encode(Float::NAN)).nan?, hex(CBOR.encode(Float::NAN))
p CBOR.decode(CBOR.encode("é")).encoding, CBOR.decode(CBOR.encode("é".b)).encoding
p VALUES.all? { |v| v.to_cbor == CBOR.encode(v) }

# the other names, and an IO on either side
io = StringIO.new
p CBOR.dump([1, "two"], io), CBOR.pack({"k" => 3.5}, io), hex(io.string)
p CBOR.load(StringIO.new(CBOR.dump([1, 2]))), CBOR.unpack(CBOR.pack(nil))
p "text".to_cbor(io).equal?(io), hex(io.string)[-12..]
p({"a" => {"b" => 1}}.to_cbor == CBOR.dump({"a" => {"b" => 1}}))
p CBOR.decode(CBOR.encode({"a" => {"b" => 1}}), symbolize_keys: true), CBOR.decode(CBOR.encode({"a" => [{"b" => 1}]}), :keys_as_symbols)
try("options") { CBOR.decode("\x01", 3) }
try("two io") { CBOR.pack(1, 2, 3) }
p((CBOR.pack(Object.new) rescue $!.class))
class Point
  attr_reader :x
  def initialize(x) = @x = x
  def to_cbor(packer = nil)
    return CBOR.pack(self) unless packer
    packer.write_map_header(1).write("x").write(@x)
  end
end
p CBOR.decode(CBOR.encode([Point.new(3), {"p" => Point.new([4])}]))

# tags and simple values
p CBOR::Tagged.members, CBOR::Simple.members, CBOR::Tagged.ancestors.include?(Struct)
t = CBOR::Tagged.new(1000, ["x", nil])
p t, hex(t.to_cbor), CBOR.decode(t.to_cbor) == t, CBOR.decode(t.to_cbor).class, CBOR.decode(t.to_cbor).tag
p CBOR::Simple.new(99).to_cbor.bytes, CBOR.decode(CBOR::Simple.new(3).to_cbor), CBOR.decode("\xF8\xFF".b)
p CBOR.decode(CBOR.encode([CBOR::Tagged.new(7, CBOR::Simple.new(1)), {"t" => CBOR::Tagged.new(1 << 40, 2.5)}]))
time = Time.at(1_700_000_000)
p hex(time.to_cbor), CBOR.decode(time.to_cbor) == time, CBOR.decode(bytes("c1fb41d452d9e20ccccd")).class
p hex(/a+b/i.to_cbor), CBOR.decode(CBOR.encode(/a+b/))
p CBOR.decode(CBOR.encode(/a+b/), reconstruct_from_tags: [CBOR::TAG_REGEXP])
p CBOR.decode(CBOR.encode(CBOR::Tagged.new(32, "http://example.com/a"))), CBOR.decode(CBOR.encode(CBOR::Tagged.new(32, "http://example.com/a")), reconstruct_from_tags: [32])

# what the packer does not write itself: strings and containers of indefinite length, tagged numbers
["7f657374726561646d696e67ff", "5f42010243030405ff", "9f018202039f0405ffff", "bf61610161629f0203ffff", "c249010000000000000000", "c349010000000000000000",
 "f90001", "f97e00", "fa47c35000", "a0", "f7", "d9d9f700"].each { |h| try(h) { CBOR.decode(bytes(h)) } }
["", "61", "8201", "1c", "ff", "9f01", "0101", "a101", "5f6161ff", "fc"].each { |h| try("bad #{h}") { CBOR.decode(bytes(h)) } }
try("too deep") { CBOR.decode(("\x81" * 200_000).b) }

# Packer
packer = CBOR::Packer.new
p packer.empty?, packer.write_array_header(3).write(1).write_nil.write("s").equal?(packer), packer.size, packer.empty?
p hex(packer.to_s), packer.to_a, hex(packer.to_str)
packer.clear
p packer.size, hex(packer.pack({a: 1}).to_s)
out = StringIO.new
p packer.write_to(out), out.string.size, packer.empty?
packer = CBOR::Packer.new(out)
packer.write([1, 2]).flush
p hex(out.string), packer.buffer.class, packer.buffer.io.equal?(out)
try("header") { CBOR::Packer.new.write_map_header("x") }
try("packer") { CBOR::Packer.new(1, 2) }

# Unpacker
unpacker = CBOR::Unpacker.new
p unpacker.feed(CBOR.encode([1, 2]) + CBOR.encode("next") + CBOR.encode(nil) + CBOR.encode({"k" => 1})).equal?(unpacker)
p unpacker.read_array_header, unpacker.read, unpacker.skip, unpacker.unpack, unpacker.skip_nil, unpacker.read, unpacker.read_map_header, unpacker.read, unpacker.read
try("at the end") { unpacker.read }
try("not an array") { unpacker.feed("\x01").read_array_header }
seen = []
parts = CBOR.encode([1, "two", {"three" => 3.0}]).chars.each_slice(4).map(&:join)
stream = CBOR::Unpacker.new
parts.each { |part| stream.feed_each(part) { |v| seen << v } }
p seen
stream = CBOR::Unpacker.new(StringIO.new(CBOR.encode(1) + CBOR.encode([2]) + CBOR.encode("3")))
all = []
stream.each { |v| all << v }
p all
p CBOR::Unpacker.new(StringIO.new(CBOR.encode({"a" => 1})), symbolize_keys: true).read, CBOR::Unpacker.new.feed(CBOR.encode([1])).read
try("raise in each") { CBOR::Unpacker.new.feed("\x01\x02").each { |v| raise ArgumentError, "got #{v}" } }
u = CBOR::Unpacker.new.feed("\x82\x01")
try("partial") { u.read }
u.reset
p u.feed("\x02").read, u.buffer.empty?

# Buffer
b = CBOR::Buffer.new
p b.empty?, (b << "abc").equal?(b), b.write("defg"), b.size, b.read(2), b.skip(1), b.to_s, b.to_a
p b.read_all(2), b.read_all, b.empty?, b.read(1), b.read
try("read_all") { b.read_all(3) }
try("skip_all") { b.skip_all(3) }
b << "tail"
out = StringIO.new
p b.write_to(out), out.string, b.clear, b.size
b = CBOR::Buffer.new(StringIO.new("from an io"), io_buffer_size: 1024)
p b.read(4), b.read_all(3), b.read, b.io.class, b.close

# a lot of them
data = Array.new(300) { |i| {"id" => i, "name" => "n#{i}" * (i % 5), "list" => [i, i.to_f / 3, nil], CBOR::Simple.new(i % 20) => CBOR::Tagged.new(i + 100, "t")} }
p CBOR.decode(CBOR.encode(data)) == data

# an Enumerator over what the stream holds
stream = CBOR::Unpacker.new
stream.feed([1, 2].to_cbor + "x".to_cbor + {"a" => nil}.to_cbor)
values = stream.each
p values.class, values.to_a
