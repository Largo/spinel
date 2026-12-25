# idn.rb -- a stand-in for the C extension of the idn-ruby gem (the gem has no
# Ruby file): GNU libidn by ffi_source.

module IDN
  class IDNError < StandardError; end

  module LibIDN # :nodoc:
    ffi_lib "idn"
    ffi_source <<~C
      #include <idna.h>
      #include <punycode.h>
      #include <stringprep.h>
      #include <idn-free.h>
      #include <stdlib.h>
      #include <string.h>
      static char *fx_idn_out;
      static int fx_idn_rc;
      static const char *fx_idn_done(int rc, char *out) {
        if (fx_idn_out) idn_free(fx_idn_out);
        fx_idn_rc = rc;
        return fx_idn_out = rc ? NULL : out;
      }
      int fx_idn_code(void) { return fx_idn_rc; }
      const char *fx_idn_error(int kind, int rc) {
        return kind == 0 ? idna_strerror(rc) : kind == 1 ? punycode_strerror(rc) : stringprep_strerror(rc);
      }
      const char *fx_idn_to_ascii(const char *s, int flags) { char *o = NULL; int rc = idna_to_ascii_8z(s, &o, flags); return fx_idn_done(rc, o); }
      const char *fx_idn_to_unicode(const char *s, int flags) { char *o = NULL; int rc = idna_to_unicode_8z8z(s, &o, flags); return fx_idn_done(rc, o); }
      const char *fx_idn_prep(const char *s, const char *profile) { char *o = NULL; int rc = stringprep_profile(s, &o, profile, 0); return fx_idn_done(rc, o); }
      const char *fx_idn_nfkc(const char *s, long n) { return fx_idn_done(0, stringprep_utf8_nfkc_normalize(s, n)); }
      const char *fx_idn_encode(const char *s, long n) {
        size_t len = 0, size = 0x100;
        punycode_uint *u = stringprep_utf8_to_ucs4(s, n, &len);
        /* no UTF-8: the gem answers the overflow of punycode for it */
        if (!u) return fx_idn_done(PUNYCODE_OVERFLOW, NULL);
        char *buf = NULL;
        int rc;
        do {
          size += 0x100;
          size_t out = size - 1;
          char *grown = realloc(buf, size);
          if (!grown) { free(buf); idn_free(u); return fx_idn_done(PUNYCODE_BIG_OUTPUT, NULL); }
          buf = grown;
          rc = punycode_encode(len, u, NULL, &out, buf);
          if (rc == PUNYCODE_SUCCESS) buf[out] = 0;
        } while (rc == PUNYCODE_BIG_OUTPUT);
        idn_free(u);
        return fx_idn_done(rc, buf);
      }
      const char *fx_idn_decode(const char *s, long n) {
        size_t len = n;
        punycode_uint *u = malloc((len + 1) * sizeof *u);
        int rc = punycode_decode(n, s, &len, u, NULL);
        char *out = rc == PUNYCODE_SUCCESS ? stringprep_ucs4_to_utf8(u, len, NULL, NULL) : NULL;
        free(u);
        return fx_idn_done(rc, out);
      }
    C
    ffi_func :fx_idn_code, [], :int
    ffi_func :fx_idn_error, [:int, :int], :str
    ffi_func :fx_idn_to_ascii, [:str, :int], :str
    ffi_func :fx_idn_to_unicode, [:str, :int], :str
    ffi_func :fx_idn_prep, [:str, :str], :str
    ffi_func :fx_idn_nfkc, [:str, :long], :str
    ffi_func :fx_idn_encode, [:str, :long], :str
    ffi_func :fx_idn_decode, [:str, :long], :str

    # The C side keeps its answer in statics, and a call lets other threads
    # run: one call at a time, until its answer is a String of Ruby
    LOCK = Mutex.new
    def self.sync
      return yield if LOCK.owned?
      LOCK.synchronize { yield }
    end

    def self.string(value)
      raise TypeError, "no implicit conversion of #{value.class} into String" unless value.respond_to?(:to_s)
      value.to_s
    end

    def self.answer(text, error, kind)
      code = fx_idn_code
      raise error, "#{fx_idn_error(kind, code)} (#{code})" unless code == 0
      text
    end
  end
  private_constant :LibIDN

  module Idna
    class IdnaError < IDNError; end
    ACE_PREFIX = "xn--"
    ALLOW_UNASSIGNED = 1
    USE_STD3_ASCII_RULES = 2

    def self.toASCII(str, flags = nil)
      LibIDN.sync { LibIDN.answer(LibIDN.fx_idn_to_ascii(LibIDN.string(str), flags || 0), IdnaError, 0) }
    end

    def self.toUnicode(str, flags = nil)
      LibIDN.sync { LibIDN.answer(LibIDN.fx_idn_to_unicode(LibIDN.string(str), flags || 0), IdnaError, 0) }
    end
  end

  module Punycode
    class PunycodeError < IDNError; end

    def self.encode(str)
      str = LibIDN.string(str)
      LibIDN.sync { LibIDN.answer(LibIDN.fx_idn_encode(str, str.bytesize), PunycodeError, 1).b }
    end

    def self.decode(str)
      str = LibIDN.string(str)
      LibIDN.sync { LibIDN.answer(LibIDN.fx_idn_decode(str, str.bytesize), PunycodeError, 1) }
    end
  end

  module Stringprep
    class StringprepError < IDNError; end

    def self.nameprep(str) = with_profile(str, "Nameprep")
    def self.nodeprep(str) = with_profile(str, "Nodeprep")
    def self.resourceprep(str) = with_profile(str, "Resourceprep")

    def self.with_profile(str, profile)
      LibIDN.sync { LibIDN.answer(LibIDN.fx_idn_prep(LibIDN.string(str), LibIDN.string(profile)), StringprepError, 2) }
    end

    def self.nfkc_normalize(str)
      str = LibIDN.string(str)
      LibIDN.sync { LibIDN.fx_idn_nfkc(str, str.bytesize) || raise(ArgumentError, "Invalid string or encoding, normalize failed") }
    end
  end
end
