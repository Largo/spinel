# ed25519_ref10.rb -- the provider of the ed25519 gem, over OpenSSL.
# Fluxpinel loads no C extension, so `require "ed25519"` gets this file in
# place of the extension of the gem (ed25519_ref10.so).

require "openssl"

module Ed25519
  module Provider
    module Ref10
      # the seed and the public key after it, as the extension answers them
      def self.create_keypair(seed)
        raise ArgumentError, "seed must be exactly 32 bytes" unless seed.bytesize == 32

        (seed.b + OpenSSL::PKey.new_raw_private_key("ED25519", seed.b).raw_public_key).b
      end

      def self.sign(keypair, message)
        raise ArgumentError, "private signing keys must be 64 bytes" unless keypair.bytesize == 64

        OpenSSL::PKey.new_raw_private_key("ED25519", keypair.byteslice(0, 32)).sign(nil, message.b).b
      end

      def self.verify(verify_key, signature, message)
        raise ArgumentError, "public verify keys must be 32 bytes" unless verify_key.bytesize == 32
        raise ArgumentError, "signatures must be 64 bytes" unless signature.bytesize == 64

        OpenSSL::PKey.new_raw_public_key("ED25519", verify_key.b).verify(nil, signature.b, message.b)
      end
    end
  end
end
