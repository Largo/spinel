# gem: msgpack 1.8.8
# options: --int-overflow=promote
# (MessagePack::Bigint reads an Integer back with String#to_i(16), which holds past 64 bits in that mode only)
require "msgpack"
require "msgpack/bigint"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
def hex(s) = s.unpack1("H*")
Bigint = MessagePack::Bigint

try("module") { [0, 1, -1, 2**31, 2**64, -2**64, 3**200, -3**99].map { |i| Bigint.from_msgpack_ext(Bigint.to_msgpack_ext(i)) == i } }
f = MessagePack::Factory.new
f.register_type(0x01, Integer, packer: Bigint.method(:to_msgpack_ext), unpacker: Bigint.method(:from_msgpack_ext), oversized_integer_extension: true)
[2**63, 2**64 - 1, 2**64, -2**63, -2**63 - 1, -2**80, 2**200 + 7, 5].each do |i|
  try("integer") { d = f.dump(i); r = f.load(d); [hex(d), r, r == i, r.class] }
end
try("nested") { v = {"a" => [2**64, -1, 2**63, {"b" => -2**100}]}; d = f.dump(v); [f.load(d) == v, f.load(d), d.bytesize] }
try("pool") { q = f.pool(2); [2**64, 7, -2**64].map { |i| q.load(q.dump(i)) } }
try("arithmetic") { r = f.load(f.dump([2**70, 3])); [r[0] + r[1], r[0] * r[1], r[0] >> 60, r[0] - 2**70 + 1] }
try("stream") do
  data = [2**64, 1, -2**90].map { |i| f.dump(i) }.join
  u = f.unpacker
  out = []
  data.each_char { |c| u.feed_each(c) { |o| out << o } }
  out
end
try("default") { MessagePack::DefaultFactory.registered_types }
MessagePack::DefaultFactory.register_type(0x02, Integer, packer: Bigint.method(:to_msgpack_ext), unpacker: Bigint.method(:from_msgpack_ext), oversized_integer_extension: true)
try("to_msgpack") { [(2**64).to_msgpack, [1, 2**65].to_msgpack].map { |d| [hex(d), MessagePack.unpack(d)] } }
