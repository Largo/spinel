# bcrypt_ext.rb -- the two native methods of the bcrypt gem, over
# String#crypt. Fluxpinel loads no C extension, so `require "bcrypt"` gets
# this file in place of the extension of the gem.
#
# The hash comes from crypt(3) of the machine, which has the bcrypt methods
# where it is libxcrypt (Linux). Elsewhere __bc_crypt raises
# NotImplementedError: a crypt(3) of DES alone reads "$2a$..." as a salt of
# its own and answers a weak hash.

module BCrypt
  class Engine
    BASE64 = "A-Za-z0-9+/"
    ITOA64 = "./A-Za-z0-9"
    private_constant :BASE64, :ITOA64

    # A salt: the prefix, the cost and the 16 bytes of `input` in the base64
    # of bcrypt; nil for a prefix, a cost or an input that it does not take.
    def self.__bc_salt(prefix, cost, input)
      return nil if input.bytesize < 16 || !cost.between?(4, 31)
      return nil unless ["$2a$", "$2b$", "$2y$"].include?(prefix)

      format("%s%02d$", prefix, cost) + [input.byteslice(0, 16)].pack("m0").delete("=").tr(BASE64, ITOA64)
    end

    # The hash of the key, or nil where the setting is no salt of bcrypt.
    def self.__bc_crypt(key, setting)
      return nil if key.nil? || setting.nil?
      raise ArgumentError, "string contains null byte" if key.include?("\0") || setting.include?("\0")

      hash = key.crypt(setting)
      return hash if hash.bytesize == 60 && hash.start_with?(setting[0, 7])

      raise NotImplementedError, "crypt(3) of this machine has no bcrypt"
    rescue Errno::EINVAL
      nil
    end
  end
end
