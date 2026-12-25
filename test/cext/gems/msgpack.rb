# gem: msgpack 1.8.8
require "msgpack"
require "msgpack/bigint"
require "stringio"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
def hex(s) = s.unpack1("H*")

# every size class of integers
ints = [0, 1, 127, 128, 255, 256, 65535, 65536, 2**32 - 1, 2**32, 2**63 - 1, 2**63, 2**64 - 1,
        -1, -32, -33, -128, -129, -32768, -32769, -2**31, -2**31 - 1, -2**63]
ints.each { |i| try("int #{i}") { s = i.to_msgpack; [hex(s), MessagePack.unpack(s), MessagePack.unpack(s) == i] } }
try("too big") { MessagePack.pack(2**64) }
try("too small") { MessagePack.pack(-2**63 - 1) }
[0.0, -0.0, 1.5, 1e300, Float::INFINITY, -Float::INFINITY].each { |f| try("float #{f}") { [hex(f.to_msgpack), MessagePack.unpack(f.to_msgpack)] } }
try("nan") { MessagePack.unpack(Float::NAN.to_msgpack).nan? }
[nil, true, false].each { |v| try("const") { [hex(v.to_msgpack), MessagePack.unpack(v.to_msgpack)] } }
[0, 1, 31, 32, 255, 256, 65535, 65536].each do |n|
  try("str #{n}") { s = ("a" * n).to_msgpack; [hex(s[0, 6]), s.bytesize, MessagePack.unpack(s).size] }
  try("bin #{n}") { s = ("\xff".b * n).to_msgpack; [hex(s[0, 6]), s.bytesize, MessagePack.unpack(s).encoding] }
end
[0, 1, 15, 16, 300].each do |n|
  try("ary #{n}") { s = Array.new(n) { |i| i }.to_msgpack; [hex(s[0, 5]), MessagePack.unpack(s).sum] }
  try("map #{n}") { h = {}; n.times { |i| h["k#{i}"] = i }; s = h.to_msgpack; [hex(s[0, 5]), MessagePack.unpack(s).size, MessagePack.unpack(s) == h] }
end
try("utf8") { s = "grüße äöü 日本".to_msgpack; r = MessagePack.unpack(s); [r, r.encoding, r.valid_encoding?] }
try("sym") { [:abc.to_msgpack, MessagePack.unpack(:abc.to_msgpack)] }
nested = {"list" => [1, [2, [3, {"x" => nil}]]], "h" => {"a" => {"b" => {"c" => [true, false]}}}, "f" => 1.25}
try("nested") { MessagePack.unpack(MessagePack.pack(nested)) == nested }
try("symbolize") { MessagePack.unpack(MessagePack.pack(nested), symbolize_keys: true) }
try("freeze") { r = MessagePack.unpack(MessagePack.pack(nested), freeze: true); [r.frozen?, r["list"].frozen?, r["h"]["a"].frozen?] }
try("int keys") { MessagePack.unpack({1 => 2, nil => 3, 1.5 => [], [1] => 4}.to_msgpack) }
try("eof") { MessagePack.unpack("\x93\x01".b) }
try("extra") { MessagePack.unpack("\x01\x02".b) }
try("malformed") { MessagePack.unpack("\xc1".b) }
try("empty") { MessagePack.unpack("") }
class Plain; end
try("no method") { MessagePack.pack(Plain.new) }
class Point
  attr_reader :x, :y
  def initialize(x, y) = (@x = x; @y = y)
  def to_msgpack(pk = nil)
    return MessagePack.pack(self) unless pk
    pk.write_array_header(2).write(@x).write(@y)
  end
end
try("to_msgpack") { MessagePack.unpack(MessagePack.pack([Point.new(1, 2), Point.new("a", nil)])) }

# streaming
try("each") do
  out = []
  u = MessagePack::Unpacker.new
  data = [1, "two", {"three" => 3}, [4]].map(&:to_msgpack).join
  data.each_char.each_slice(3) { |part| u.feed_each(part.join) { |o| out << o } }
  out
end
try("io each") { out = []; MessagePack::Unpacker.new(StringIO.new([1, 2, "x"].map(&:to_msgpack).join)).each { |o| out << o }; out }
try("read") { u = MessagePack::Unpacker.new; u.feed([1, {"a" => "b"}].to_msgpack); [u.read_array_header, u.read, u.read_map_header, u.read, u.read] }
try("skip") { u = MessagePack::Unpacker.new; u.feed("\x01\xc0\x92\x01\x02\x05".b); u.skip; [u.skip_nil, u.skip, u.read] }
try("type err") { u = MessagePack::Unpacker.new; u.feed("\x01".b); u.read_array_header }
try("eof read") { MessagePack::Unpacker.new.read }
try("symbolize?") { u = MessagePack::Unpacker.new(symbolize_keys: true, allow_unknown_ext: true); [u.symbolize_keys?, u.freeze?, u.allow_unknown_ext?] }
try("packer") do
  pk = MessagePack::Packer.new
  pk.write_array_header(3).write_int(5).write_string("s").write_map_header(1).write_symbol(:k).write_nil
  [pk.empty?, hex(pk.to_s), pk.buffer.size]
end
try("packer io") { io = StringIO.new; pk = MessagePack::Packer.new(io); pk.write([1, 2, 3]).flush; hex(io.string) }
try("float32") { hex(MessagePack::Packer.new.write_float32(1.5).to_s) }
try("bin") { hex(MessagePack::Packer.new.write_bin("abc").to_s) }
try("ext w") { hex(MessagePack::Packer.new.write_ext(5, "hello").to_s) }
try("write_int err") { MessagePack::Packer.new.write_int("x") }
try("write_string err") { MessagePack::Packer.new.write_string(1) }
try("write_hash err") { MessagePack::Packer.new.write_hash([]) }
try("compat") { hex(MessagePack::Packer.new(compatibility_mode: true).write("a" * 40).to_s) }
try("reset") { pk = MessagePack::Packer.new; pk.write(1); pk.reset; pk.empty? }

# buffer
try("buffer") do
  b = MessagePack::Buffer.new
  b << "abc"; b.write("defgh")
  [b.size, b.read(2), b.skip(1), b.read_all(3), b.empty?, b.to_a, b.to_s, b.read, b.empty?]
end
try("buffer eof") { MessagePack::Buffer.new.read_all(3) }
try("buffer io") { b = MessagePack::Buffer.new(StringIO.new("xyz")); [b.read(2), b.read, b.read(1)] }

# ext types
class Money
  attr_reader :cents
  def initialize(c) = @cents = c
  def to_msgpack_ext = [cents].pack("N")
  def self.from_msgpack_ext(d) = new(d.unpack1("N"))
  def ==(o) = o.is_a?(Money) && cents == o.cents
  def inspect = "#<Money #{cents}>"
end
f = MessagePack::Factory.new
f.register_type(1, Money)
f.register_type(2, Point, packer: ->(pt) { MessagePack.pack([pt.x, pt.y]) }, unpacker: ->(d) { Point.new(*MessagePack.unpack(d)) })
f.register_type(0, Symbol)
f.register_type(-1, Time, packer: MessagePack::Time::Packer, unpacker: MessagePack::Time::Unpacker)
try("ext") { s = f.dump([Money.new(500), :sym]); [hex(s), f.load(s)] }
try("ext point") { r = f.load(f.dump(Point.new(3, 4))); [r.class, r.x, r.y] }
[Time.at(0), Time.at(1_700_000_000, 123_456_789, :nsec), Time.at(-5), Time.at(2**33, 1, :nsec)].each { |t| try("time") { r = f.load(f.dump(t)); [hex(f.dump(t)), r == t, r.nsec] } }
try("registered") { f.registered_types.map { |h| [h[:type], h[:class], h[:packer].class, h[:unpacker].class] } }
try("reg?") { [f.type_registered?(1), f.type_registered?(Money), f.type_registered?(9), f.type_registered?(Integer)] }
try("sel") { [f.registered_types(:packer).size, f.registered_types(:unpacker).size] }
try("bad sel") { f.registered_types(:x) }
try("range") { f.register_type(200, Money) }
try("unknown ext") { MessagePack.unpack(f.dump(Money.new(1))) }
try("allow unknown") { r = MessagePack.unpack(f.dump(Money.new(1)), allow_unknown_ext: true); [r, r.type, r.payload, hex(MessagePack.pack(r))] }
fb = MessagePack::Factory.new
fb.register_type(0x01, Integer, packer: MessagePack::Bigint.method(:to_msgpack_ext), unpacker: MessagePack::Bigint.method(:from_msgpack_ext), oversized_integer_extension_type: true)
[2**64, -2**80, 2**200 + 7, 5].each { |i| try("bigint") { r = fb.load(fb.dump(i)); [hex(fb.dump(i)), r == i] } }
fr = MessagePack::Factory.new
fr.register_type(3, Point, packer: ->(pt, pk) { pk.write(pt.x); pk.write(pt.y) }, unpacker: ->(u) { Point.new(u.read, u.read) }, recursive: true)
try("recursive") { r = fr.load(fr.dump([Point.new({"a" => [1]}, Point.new(1, 2))])); [r[0].x, r[0].y.class, r[0].y.y] }
try("pool") { pool = f.pool(2); [pool.load(pool.dump({"a" => Money.new(3)})), pool.packer { |pk| pk.write(1).to_s }, pool.unpacker { |u| u.feed("\x07"); u.read }] }
try("pool frozen") { pool = f.pool(1, freeze: true); pool.load(pool.dump(["x"])).frozen? }
try("frozen factory") { g = f.dup.freeze; g.register_type(7, String) }
try("superclass") do
  k = MessagePack::Factory.new
  k.register_type(4, Exception, packer: ->(e) { e.message }, unpacker: ->(d) { RuntimeError.new(d) })
  r = k.load(k.dump(ArgumentError.new("boom"))); [r.class, r.message]
end
try("raise in packer") { g = MessagePack::Factory.new; g.register_type(1, Money, packer: ->(x) { raise "inner" }); g.dump(Money.new(1)) }
try("raise in unpacker") { g = MessagePack::Factory.new; g.register_type(1, Money, unpacker: ->(x) { raise ArgumentError, "inner" }); g.load("\xd4\x01\x00".b) }
try("deep") { a = []; 200.times { a = [a] }; MessagePack.unpack(MessagePack.pack(a)).flatten }
try("ts") { t = MessagePack::Timestamp.from_msgpack_ext([1, 2].pack("L>q>")); [t.sec, t.nsec, t == MessagePack::Timestamp.new(2, 1)] }
try("dump alias") { [MessagePack.dump(1), MessagePack.load("\x01"), MessagePack::VERSION] }
try("file io") { r, w = IO.pipe; MessagePack.pack({"k" => "v" * 5000}, w); w.close; MessagePack.load(r)["k"].size }
try("big") do
  h = {}
  2000.times { |i| h["key#{i}"] = [i, i * 1.5, "v#{i}" * 3, {"n" => nil, "t" => true}] }
  s = MessagePack.pack(h); [s.bytesize, MessagePack.unpack(s) == h]
end
