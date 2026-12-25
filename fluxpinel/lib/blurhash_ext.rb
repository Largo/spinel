# blurhash_ext.rb -- a stand-in for the C extension of the blurhash gem: its
# own encode.c by ffi_source, up to the binding.

require "fluxpinel/gem_ext"

module Blurhash
  module Unstable
    dir = Fluxpinel.gem_dir("blurhash", "ext/blurhash")
    source = File.read(File.join(dir, "encode.c"))
    source = source[0, source.index(/^\S[^\n]*VALUE/) || source.size].sub("#include <ruby.h>", "")
    ffi_lib "m"
    ffi_cflags "-I#{dir}"
    ffi_source source.sub(/^/, "#include <stdint.h>\n#include <stdlib.h>\n")
    ffi_func :blurHashForPixels, [:int, :int, :int, :int, :str, :size_t], :str
    singleton_class.alias_method :__hash_for_pixels, :blurHashForPixels

    # encode.c answers a static buffer, and other threads run during a C call:
    # the lock is held until the answer is a Ruby String.
    LOCK = Mutex.new
    private_constant :LOCK

    def self.blurHashForPixels(x_comp, y_comp, width, height, pixels)
      LOCK.synchronize { __hash_for_pixels(x_comp, y_comp, width, height, pixels, width * 3) } ||
        raise(ArgumentError, "NULL pointer given")
    end
  end
end
