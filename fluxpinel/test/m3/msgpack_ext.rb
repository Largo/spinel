# lib/msgpack/msgpack.rb, the stand-in for the C extension of the msgpack gem
require "msgpack/msgpack"
factory = MessagePack::Factory.new
pack = ->(v) { factory.packer.write(v).full_pack }
unpack = ->(s, **o) { factory.unpacker(o).feed(s).full_unpack }
[nil, false, 127, 65_536, -33, 2**64 - 1, 1.5, "a" * 32, "\xFF".b, :sym, [1, [2]], { "a" => { b: 1 } }].each { |v| p pack[v].unpack1("H*"), unpack[pack[v]] }
p unpack[pack[{ "a" => 1 }], symbolize_keys: true], unpack["\xD4\x05a".b, allow_unknown_ext: true]
["", "\xC1", "\x01\x02", "\x91" * 200].each do |s|
  unpack[s.b]
rescue MessagePack::UnpackError, EOFError => e
  puts "#{e.class}: #{e.message}"
end
# an object that comes in pieces
unpacker = MessagePack::Unpacker.new
pack[[1, "abc", { "k" => [1.5] }]].each_char { |c| unpacker.feed_each(c) { |o| p o } }
