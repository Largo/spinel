# bcrypt_ext.rb -- a stand-in for the C extension of the bcrypt gem: its own
# crypt_blowfish, by ffi_source. The file of the binding, bcrypt_ext.c, is
# the only one that needs ruby.h.

require "fluxpinel/gem_ext"

module BCrypt
  class Engine
    module Native # :nodoc:
      dir = Fluxpinel.gem_dir("bcrypt", "ext/mri")
      ffi_cflags "-I#{dir}"
      ffi_source <<~C
        #define _GNU_SOURCE
        #include <string.h>
        #define __SKIP_GNU
        #include "crypt_blowfish.c"
        #include "crypt_gensalt.c"
        #{File.read(File.join(dir, "wrapper.c")).sub("#include <ruby/util.h>", "")}
        #include <stdint.h>
        static char *fx_bc_out;
        const char *fx_bc_salt(const char *prefix, unsigned long count, const char *input, int size) {
          free(fx_bc_out);
          return fx_bc_out = crypt_gensalt_ra(prefix, count, input, size);
        }
        const char *fx_bc_crypt(const char *key, const char *setting) {
          void *data = NULL;
          int size = 0xDEADBEEF;
          char *out = crypt_ra(key, setting, &data, &size);
          free(fx_bc_out);
          fx_bc_out = data;
          return out;
        }
      C
      ffi_func :fx_bc_salt, [:str, :long, :str, :int], :str
      ffi_func :fx_bc_crypt, [:str, :str], :str
    end
    private_constant :Native

    def self.__bc_salt(prefix, count, input)
      __bc_cstr(prefix)
      Native.fx_bc_salt(prefix, count, input, input ? input.bytesize : 0)
    end

    def self.__bc_crypt(key, setting)
      return nil if key.nil? || setting.nil?
      Native.fx_bc_crypt(__bc_cstr(key), __bc_cstr(setting))
    end

    def self.__bc_cstr(string)
      raise TypeError, "no implicit conversion of #{string.class} into String" unless string.is_a?(String)
      raise ArgumentError, "string contains null byte" if string.b.include?("\0")
      string
    end
    private_class_method :__bc_cstr
  end
end
