# OpenSSL::PKey.new_raw_public_key: an Ed25519 key that only verifies, from
# its 32 public bytes (the ed25519 gem's provider is built on it). The
# .expected file is CRuby's output.
require "openssl"

seed = ("\x01" * 32).b
key = OpenSSL::PKey.new_raw_private_key("ED25519", seed)
pub = key.raw_public_key
sig = key.sign(nil, "hello")
puts pub.unpack1("H*")

only = OpenSSL::PKey.new_raw_public_key("ED25519", pub)
puts only.oid
puts only.raw_public_key == pub
puts only.verify(nil, sig, "hello")
puts only.verify(nil, sig, "hellp")
begin
  only.sign(nil, "hello")
rescue OpenSSL::PKey::PKeyError => e
  puts e.class
end
begin
  OpenSSL::PKey.new_raw_public_key("ED25519", "short")
rescue OpenSSL::PKey::PKeyError => e
  puts e.class
end
