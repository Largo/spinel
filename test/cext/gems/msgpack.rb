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

# timestamps: the three sizes, both classes, seconds before the epoch
TS = MessagePack::Timestamp
[[0, 0], [1, 0], [2**32 - 1, 0], [2**32, 0], [1, 1], [2**34 - 1, 999_999_999], [2**34, 0], [-1, 0], [-1, 5], [2**62, 7]].each do |sec, nsec|
  try("ts #{sec} #{nsec}") { d = TS.to_msgpack_ext(sec, nsec); t = TS.from_msgpack_ext(d); [hex(d), t.sec, t.nsec, t == TS.new(sec, nsec), hex(t.to_msgpack_ext)] }
end
try("ts size") { TS.from_msgpack_ext("abc") }
try("ts eql") { [TS.new(1, 2) == TS.new(1, 3), TS.new(1, 2) == 1, TS::TYPE, TS::TIMESTAMP32_MAX_SEC, TS::TIMESTAMP64_MAX_SEC] }
fts = MessagePack::Factory.new
fts.register_type(-1, TS)
try("ts factory") { r = fts.load(fts.dump([TS.new(5, 6), TS.new(-9, 1)])); r.map { |t| [t.class, t.sec, t.nsec] } }
try("ts time") { r = fts.load(f.dump(Time.at(77, 88, :nsec))); [r.class, r.sec, r.nsec] }
try("time ts") { r = f.load(fts.dump(TS.new(99, 5))); [r.class, r.to_i, r.nsec] }

# unpacker: chunked input, its own types, reuse
class TrickleIO
  def initialize(s, n) = (@s = s; @n = n; @i = 0)
  def read(len, buf = nil)
    part = @s.byteslice(@i, [@n, len].min)
    return nil if part.nil? || part.empty?
    @i += part.bytesize
    buf ? buf.replace(part) : part
  end
end
STREAM = [1, "two" * 20, {"three" => [3, 3.5, nil]}, -7, "\xff\x00".b, 2**40].map(&:to_msgpack).join
[1, 2, 5, 64].each { |n| try("trickle #{n}") { out = []; MessagePack::Unpacker.new(TrickleIO.new(STREAM, n)).each { |o| out << o }; out } }
[1, 3, 7].each do |n|
  try("feed_each #{n}") { out = []; u = MessagePack::Unpacker.new; (0...STREAM.bytesize).step(n) { |i| u.feed_each(STREAM.byteslice(i, n)) { |o| out << o } }; [out.size, out[1].size, out.last] }
end
try("pipe") do
  r, w = IO.pipe
  th = Thread.new { 5.times { |i| w.write({"i" => i, "pad" => "p" * (i * 700)}.to_msgpack) }; w.close }
  got = []
  MessagePack::Unpacker.new(r).each { |o| got << [o["i"], o["pad"].size] }
  th.join
  got
end
try("each break") { u = MessagePack::Unpacker.new; u.feed("\x01\x02\x03".b); a = u.each { |o| break o * 10 }; [a, u.read, u.read] }
try("each raise") { u = MessagePack::Unpacker.new; u.feed("\x01\x02".b); begin; u.each { |o| raise "stop #{o}" }; rescue => e; [e.message, u.read]; end }
try("each enum") { u = MessagePack::Unpacker.new; u.feed("\x01\x02".b); u.each.class }
try("unpacker type") do
  u = MessagePack::Unpacker.new
  u.register_type(1) { |d| "one:#{d}" }
  u.register_type(2, Money, :from_msgpack_ext)
  u.feed(MessagePack::Packer.new.write_ext(1, "xy").write_ext(2, [7].pack("N")).to_s)
  [u.read, u.read, u.registered_types.map { |t| [t[:type], t[:class], t[:unpacker].class] }, u.type_registered?(1), u.type_registered?(Money), u.type_registered?(String)]
end
try("unpacker type args") { MessagePack::Unpacker.new.register_type(1) }
try("unpacker reset") { u = MessagePack::Unpacker.new; u.feed("\x93\x01".b); begin; u.read; rescue EOFError => e; a = e.class; end; u.reset; u.feed("\x05"); [a, u.read] }
try("resume") { u = MessagePack::Unpacker.new; u.feed("\x92\x01".b); begin; u.read; rescue EOFError; end; u.feed("\x02"); u.read }
try("full_unpack") { u = MessagePack::Unpacker.new; u.feed("\x81\xa1a\x01".b); u.full_unpack }
try("dup unpacker") { MessagePack::Unpacker.new.dup }
try("dup packer") { MessagePack::Packer.new.clone }
try("dup buffer") { MessagePack::Buffer.new.dup }
try("unpacker buffer") { u = MessagePack::Unpacker.new; u.feed("\x01\x02".b); u.read; [u.buffer.class, u.buffer.size, u.buffer.read] }
try("map key err") { u = MessagePack::Unpacker.new; u.feed("\x01".b); u.read_map_header }
try("errors") { [MessagePack::UnpackError, MessagePack::MalformedFormatError, MessagePack::StackError, MessagePack::UnexpectedTypeError, MessagePack::UnknownExtTypeError].map { |k| k.ancestors.take_while { |a| a != StandardError }.map(&:to_s) } }
try("no exttype handler") { MessagePack.unpack("\xd4\x05a".b, allow_unknown_ext: true).then { |e| [e.class, e.type, e.payload, e == MessagePack::ExtensionValue.new(5, "a")] } }
[1, 2, 4, 8, 16, 3, 255, 256, 65536].each { |n| try("ext size #{n}") { s = MessagePack::ExtensionValue.new(-7, "e" * n).to_msgpack; r = MessagePack.unpack(s, allow_unknown_ext: true); [hex(s[0, 7]), r.type, r.payload.size] } }
try("deep unpack") { d = 0; a = MessagePack.unpack("\x91".b * 5000 + "\x01"); while a.is_a?(Array); a = a[0]; d += 1; end; [d, a] }

# packer: headers, IO, its own types
try("headers") do
  pk = MessagePack::Packer.new
  [0, 15, 16, 65535, 65536].each { |n| pk.write_array_header(n); pk.write_map_header(n) }
  [0, 255, 256, 65536].each { |n| pk.write_bin_header(n) }
  hex(pk.to_s)
end
try("write kinds") { hex(MessagePack::Packer.new.write_true.write_false.write_nil.write_float(2.5).write_float(3).write_array([1]).write_hash({1 => 2}).write_extension(MessagePack::ExtensionValue.new(9, "zz")).to_s) }
try("write_float err") { MessagePack::Packer.new.write_float("x") }
try("write_float32 err") { MessagePack::Packer.new.write_float32("x") }
try("write_array err") { MessagePack::Packer.new.write_array(5) }
try("write_symbol err") { MessagePack::Packer.new.write_symbol(5) }
try("write_ext err") { MessagePack::Packer.new.write_ext(300, "x") }
try("compat?") { [MessagePack::Packer.new.compatibility_mode?, MessagePack::Packer.new(compatibility_mode: true).compatibility_mode?] }
try("compat bin") { hex(MessagePack::Packer.new(compatibility_mode: true).write("\xff".b * 40).to_s[0, 4]) }
try("write_to") { io = StringIO.new; pk = MessagePack::Packer.new; pk.write([1, "a"]); n = pk.write_to(io); [n, hex(io.string), pk.empty?] }
try("to_a") { pk = MessagePack::Packer.new; pk.write("x" * 3); [pk.to_a, pk.size, pk.to_str == pk.to_s] }
try("full_pack") { pk = MessagePack::Packer.new; pk.write(1).write(2); a = pk.full_pack; [hex(a), pk.empty?] }
try("full_pack io") { io = StringIO.new; pk = MessagePack::Packer.new(io); pk.write("abc"); [pk.full_pack, hex(io.string)] }
try("pack io") { io = StringIO.new; [MessagePack.pack({"a" => 1}, io), hex(io.string)] }
try("to_msgpack io") { io = StringIO.new; {"a" => [1, 2.5]}.to_msgpack(io); 5.to_msgpack(io); nil.to_msgpack(io); :s.to_msgpack(io); hex(io.string) }
try("to_msgpack pk") { pk = MessagePack::Packer.new; [1, "s", nil, true, false, 1.5, [2], {3 => 4}, :y, 2**63].each { |v| v.to_msgpack(pk) }; hex(pk.to_s) }
try("big io") { io = StringIO.new; pk = MessagePack::Packer.new(io); 300.times { |i| pk.write("s#{i}" * 50) }; pk.flush; [io.string.bytesize, MessagePack::Unpacker.new(StringIO.new(io.string)).each.to_a.size] rescue $!.class }
try("packer type") do
  pk = MessagePack::Packer.new
  pk.register_type(1, Money) { |m| "m#{m.cents}" }
  pk.register_type(2, Point, :x_ext)
  pk.write(Money.new(4))
  [hex(pk.to_s), pk.registered_types.map { |t| [t[:type], t[:class], t[:packer].class] }, pk.type_registered?(1), pk.type_registered?(Money), pk.type_registered?(Integer)]
end

# factory: modules, inherited types, options, IO, the default one
module Tagged; end
class TagA
  include Tagged
  def ext = "A"
end
class TagB < TagA
  def ext = "B"
end
ft = MessagePack::Factory.new
ft.register_type(10, Tagged, packer: :ext, unpacker: ->(d) { "tag #{d}" })
try("module type") { ft.load(ft.dump([TagA.new, TagB.new])) }
try("module reg?") { [ft.type_registered?(Tagged), ft.type_registered?(TagA), ft.type_registered?(TagB, :packer), ft.type_registered?(10, :unpacker)] }
class Caller
  def initialize(t) = @t = t
  def call(v) = @t == :p ? [v.x.to_s, v.y.to_s].join(",") : Point.new(*v.split(",").map(&:to_i))
end
try("callables") { g = MessagePack::Factory.new; g.register_type(1, Point, packer: Caller.new(:p), unpacker: Caller.new(:u)); r = g.load(g.dump(Point.new(8, 9))); [r.x, r.y] }
try("bad packer") { MessagePack::Factory.new.register_type(1, Point, packer: 5) }
try("bad unpacker") { MessagePack::Factory.new.register_type(1, Point, unpacker: 5) }
try("nil procs") { g = MessagePack::Factory.new; g.register_type(1, Point, packer: nil, unpacker: ->(d) { d * 2 }); [g.registered_types(:packer), g.load("\xd4\x01z".b)] }
try("no class method") { MessagePack::Factory.new.register_type(1, TagA) }
try("class arg") { MessagePack::Factory.new.register_type(1, 5, packer: ->(x) { "" }) }
try("factory io") { io = StringIO.new; f.dump([Money.new(7)], io); io.rewind; f.load(io) }
try("factory opts") { [f.load(f.dump({"a" => 1}), symbolize_keys: true), f.load(f.dump(["s"]), freeze: true).frozen?] }
try("factory packer") { pk = f.packer; pk.write(Money.new(2)); u = f.unpacker; u.feed(pk.to_s); [pk.class, u.class, u.read] }
try("factory pack") { f.unpack(f.pack(Money.new(12))) }
try("factory dup") { g = f.dup; g.register_type(20, TagA, packer: ->(o) { "t" }, unpacker: ->(d) { d }); [g.load(g.dump(TagA.new)), f.type_registered?(20)] }
try("optimized symbols") { g = MessagePack::Factory.new; g.register_type(0, Symbol, optimized_symbols_parsing: true); r = g.load(g.dump([:a, :"é", "a"])); [r, r[1].encoding] }
MessagePack::DefaultFactory.register_type(0x11, Money)
try("default") { MessagePack.unpack(MessagePack.pack({"m" => Money.new(31)})) }

# factory pools
pool = f.pool(3)
try("pool reuse") { (1..20).map { |i| pool.load(pool.dump([Money.new(i), i])) }.sum { |m, i| m.cents == i ? 1 : 0 } }
try("pool threads") { Array.new(4) { |t| Thread.new { (1..25).count { |i| pool.load(pool.dump([t, i, "x" * i])) == [t, i, "x" * i] } } }.map(&:value) }
try("pool raise") { begin; pool.dump(Object.new); rescue NoMethodError => e; a = e.class; end; [a, pool.load(pool.dump(1))] }
try("pool eof") { begin; pool.load("\x92\x01".b); rescue EOFError => e; a = e.class; end; [a, pool.load("\x07")] }
try("pool nested") { pool.packer { |a| a.write(1); [pool.packer { |b| b.write(2); hex(b.to_s) }, hex(a.to_s)] } }
try("pool symbolize") { q = f.pool(1, symbolize_keys: true); q.load(q.dump({"a" => {"b" => 1}})) }
try("pool closed over") { q = f.pool; f.register_type(21, TagB, packer: ->(o) { "b" }, unpacker: ->(d) { d }); q.dump(TagB.new) }

# integers past 64 bits (msgpack_bigint.rb reads them back)
try("bigint hex") { [2**64, -2**80 + 1].map { |i| hex(MessagePack::Bigint.to_msgpack_ext(i)) } }
fo = MessagePack::Factory.new
fo.register_type(0x01, Integer, packer: MessagePack::Bigint.method(:to_msgpack_ext), unpacker: MessagePack::Bigint.method(:from_msgpack_ext), oversized_integer_extension: true)
try("oversized types") { fo.registered_types.map { |t| [t[:type], t[:class], t[:packer].class] } + [fo.type_registered?(Integer)] }
try("oversized flag") { MessagePack::Factory.new.register_type(1, String, packer: ->(s) { s }, unpacker: ->(s) { s }, oversized_integer_extension: true) }
try("bigint unset") { MessagePack::Factory.new.dump([2**64]) }
try("range int") { [2**63 - 1, 2**63, 2**64 - 1, -2**63].map { |i| MessagePack.unpack(MessagePack.pack([i]))[0] - i } }

# buffer
try("buffer more") do
  b = MessagePack::Buffer.new
  b << "a" * 600 << "b" * 600
  io = StringIO.new
  [b.size, b.read(3), b.skip_all(597).equal?(b), b.read_all(2), b.write_to(io), io.string.size, b.empty?, b.write("zz"), b.clear, b.size, b.io]
end
try("buffer read into") { b = MessagePack::Buffer.new; b << "hello"; s = +"old"; b.read(3, s); [s, b.read(0), b.read(10), b.read(1)] }
try("buffer flush") { io = StringIO.new; b = MessagePack::Buffer.new(io); b << "qq"; b.flush; [io.string, b.io.equal?(io), b.close, io.closed?] }
try("buffer opts") { b = MessagePack::Buffer.new(StringIO.new("a" * 5000), io_buffer_size: 1024, read_reference_threshold: 256); [b.read(1500).size, b.read_all(3000).size, b.read.size] }
try("buffer skip eof") { MessagePack::Buffer.new.skip_all(1) }

# more of the Ruby side
try("feed reference") { u = MessagePack::Unpacker.new; s = ["r" * 700, 5].to_msgpack; u.feed_reference(s).equal?(u) && [u.read.map(&:to_s).map(&:size), u.read] }
try("key cache") do
  u = MessagePack::Unpacker.new(key_cache: true)
  a = Array.new(3) { |i| {"name" => i, "a longer key than most" => [i]} }
  u.feed(a.to_msgpack)
  b = u.read
  [b, b.map { |h| h.keys[0].equal?(b[0].keys[0]) }, b[0].keys[0].frozen?]
end
class Point
  attr_reader :x, :y
  def initialize(x, y) = (@x = x; @y = y)
  def to_msgpack_ext = [x, y].pack("l>2")
  def self.from_msgpack_ext(data) = new(*data.unpack("l>2"))
  def ==(o) = o.is_a?(Point) && x == o.x && y == o.y
  def to_msgpack(pk = nil)
    return MessagePack.pack(self) unless pk
    pk.write_array_header(2).write(x).write(y)
  end
end
f = MessagePack::Factory.new
f.register_type(3, Point)
try("default procs") { d = f.dump([Point.new(1, -2)]); [d.unpack1("H*"), f.load(d) == [Point.new(1, -2)]] }
try("own to_msgpack") { [MessagePack.unpack(MessagePack.pack([Point.new(4, 5)])), Point.new(1, 2).to_msgpack.unpack1("H*")] }
%w[packer unpacker].each { |k| try("bad #{k}") { MessagePack::Factory.new.register_type(200, Point, k.to_sym => :nope) } }
try("proc arity") { g = MessagePack::Factory.new; g.register_type(4, Point, packer: ->(o) { o.x.to_s }, unpacker: ->(s) { Point.new(s.to_i, 0) }); g.load(g.dump({"p" => Point.new(77, 1)}))["p"].x }
module Shape; def area = 1; end
class Sq; include Shape; end
class Tri; include Shape; end
try("module type") { g = MessagePack::Factory.new; g.register_type(5, Shape, packer: ->(o) { o.class.name }, unpacker: ->(s) { Object.const_get(s).new }); g.load(g.dump([Sq.new, Tri.new])).map { |o| [o.class, o.area] } }
try("recursive") do
  g = MessagePack::Factory.new
  g.register_type(6, Point, recursive: true, packer: ->(o, pk) { pk.write(o.x); pk.write({"y" => o.y}) }, unpacker: ->(u) { Point.new(u.read, u.read["y"]) })
  g.load(g.dump([Point.new([1, Point.new(2, 3)], "z")])).then { |r| [r[0].x[0], r[0].x[1].y, r[0].y] }
end
try("write to closed") { io = StringIO.new; io.close; MessagePack.pack([1], io) }
try("load io") { MessagePack.load(StringIO.new([1, {"a" => 2}].to_msgpack)) }
try("load io option") { MessagePack.load(StringIO.new([1, {"a" => 2}].to_msgpack), symbolize_keys: true, freeze: true).then { |r| [r, r.frozen?, r[1].frozen?] } }
try("pack hash order") { MessagePack.unpack({3 => 1, :a => [nil, true], 1.5 => "x", nil => 0}.to_msgpack) }
try("deep") { a = []; 200.times { a = [a] }; MessagePack.unpack(a.to_msgpack).flatten }
try("too deep") { MessagePack.unpack("\x91".b * 100_000 + "\x01") }
try("garbage") { MessagePack.unpack("\xc1".b) }
try("extra") { MessagePack.unpack("\x01\x02".b) }
try("types") { ["\xd4\x01a", "\xd8\x05" + "q" * 16, "\xc7\x03\x06abc"].map { |d| MessagePack.unpack(d.b, allow_unknown_ext: true) } }
try("utf8") { s = "h\u00e9"; r = MessagePack.unpack(s.to_msgpack); [r, r.encoding, r == s, MessagePack.unpack(s.b.to_msgpack).encoding] }
