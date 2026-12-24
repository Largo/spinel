# lib/cbor/cbor.rb, the stand-in for the C extension of the cbor gem
require "cbor/cbor"
values = [nil, true, -25, 2**64, -2**80, 1.5, 0.1, 65_536.0, "ü", "\xFF".b, :sym, [1, [2]], { "a" => [1.0] }, Time.at(77), CBOR::Tagged.new(99, "x")]
values.each { |v| p v.to_cbor.unpack1("H*"), CBOR.decode(CBOR.encode(v)) }
p CBOR.decode(["bf6161019f0203ffff"].pack("H*")), CBOR.decode({ "a" => 1 }.to_cbor, symbolize_keys: true)
%w[9fff01 83 1c ff].each do |hex|
  CBOR.decode([hex].pack("H*"))
rescue CBOR::UnpackError, EOFError => e
  puts "#{e.class}: #{e.message}"
end
