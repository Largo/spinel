# charlock_holmes.rb -- a stand-in for the C extension of the charlock_holmes
# gem: ICU by ffi_source, whose headers name the functions of its version.

module CharlockHolmes
  module ICU # :nodoc:
    ffi_lib "icui18n"
    ffi_lib "icuuc"
    ffi_source <<~C
      #include <unicode/ucsdet.h>
      #include <unicode/ucnv.h>
      #include <unicode/utrans.h>
      #include <unicode/ustring.h>
      #include <stdlib.h>
      static UErrorCode fx_icu_status;
      static UCharsetDetector *fx_icu_det;
      static const UCharsetMatch **fx_icu_all;
      static const UCharsetMatch *fx_icu_one;
      static char *fx_icu_out;
      const char *fx_icu_error(void) { return U_FAILURE(fx_icu_status) ? u_errorName(fx_icu_status) : NULL; }
      const char *fx_icu_status_name(void) { return u_errorName(fx_icu_status); }
      int fx_icu_detect(const char *text, long size, const char *hint, long hint_size, int strip, int all) {
        int32_t n = 0;
        fx_icu_status = U_ZERO_ERROR;
        if (fx_icu_det) ucsdet_close(fx_icu_det);
        fx_icu_det = ucsdet_open(&fx_icu_status);
        ucsdet_enableInputFilter(fx_icu_det, strip);
        ucsdet_setText(fx_icu_det, text, size, &fx_icu_status);
        if (hint) ucsdet_setDeclaredEncoding(fx_icu_det, hint, hint_size, &fx_icu_status);
        if (all) { fx_icu_all = ucsdet_detectAll(fx_icu_det, &n, &fx_icu_status); return n; }
        fx_icu_one = ucsdet_detect(fx_icu_det, &fx_icu_status);
        fx_icu_all = &fx_icu_one;
        return fx_icu_one != NULL;
      }
      const char *fx_icu_name(int i) { UErrorCode e = U_ZERO_ERROR; return ucsdet_getName(fx_icu_all[i], &e); }
      const char *fx_icu_language(int i) { UErrorCode e = U_ZERO_ERROR; return ucsdet_getLanguage(fx_icu_all[i], &e); }
      int fx_icu_confidence(int i) { UErrorCode e = U_ZERO_ERROR; return ucsdet_getConfidence(fx_icu_all[i], &e); }
      const char *fx_icu_charset(int i) {
        static UEnumeration *list;
        UErrorCode e = U_ZERO_ERROR;
        if (!list) list = ucsdet_getAllDetectableCharsets(ucsdet_open(&e), &e);
        if (i == 0) uenum_reset(list, &e);
        return uenum_next(list, NULL, &e);
      }
      const char *fx_icu_convert(const char *to, const char *from, const char *text, long size) {
        fx_icu_status = U_ZERO_ERROR;
        int32_t n = ucnv_convert(to, from, NULL, 0, text, size, &fx_icu_status);
        if (fx_icu_status != U_BUFFER_OVERFLOW_ERROR) return NULL;
        free(fx_icu_out);
        fx_icu_out = malloc(n + 1);
        fx_icu_status = U_ZERO_ERROR;
        n = ucnv_convert(to, from, fx_icu_out, n, text, size, &fx_icu_status);
        sp_ffi_bin_len = n;
        return U_FAILURE(fx_icu_status) ? NULL : fx_icu_out;
      }
    C
    ffi_func :fx_icu_error, [], :str
    ffi_func :fx_icu_status_name, [], :str
    ffi_func :fx_icu_detect, [:str, :long, :str, :long, :int, :int], :int
    ffi_func :fx_icu_name, [:int], :str
    ffi_func :fx_icu_language, [:int], :str
    ffi_func :fx_icu_confidence, [:int], :int
    ffi_func :fx_icu_charset, [:int], :str
    ffi_func :fx_icu_convert, [:str, :str, :str, :long], :binstr

    # The C side keeps its answer in statics, and a call lets other threads
    # run: one call at a time, until its answer is a String of Ruby
    LOCK = Mutex.new
    def self.sync
      return yield if LOCK.owned?
      LOCK.synchronize { yield }
    end

    def self.string!(value)
      return value if value.is_a?(String)
      raise TypeError, "wrong argument type #{value.nil? ? "nil" : value.class} (expected String)"
    end
  end
  private_constant :ICU

  module Converter
    def self.convert(text, from, to)
      [text, from, to].each { |value| ICU.string!(value) }
      out = ICU.sync do
        ICU.fx_icu_convert(to, from, text, text.bytesize) || raise(ArgumentError, ICU.fx_icu_status_name)
      end
      begin
        out.force_encoding(to)
      rescue ArgumentError
        out
      end
    end
  end

  module Transliterator
    def self.transliterate(*) = raise(NotImplementedError, "CharlockHolmes::Transliterator.transliterate")
  end

  class EncodingDetector
    # What the head of a content says of it: true for a binary one
    MAGIC = [["%!PS-Adobe-", false], ["\x89PNG\r\n\x1A\n", true], ["GIF87a", true], ["GIF89a", true], ["%PDF-", true],
             ["\0\0\xFE\xFF", false], ["\xFF\xFE\0\0", false], ["\xFF\xD8\xFF", true], ["\xFE\xFF", false],
             ["\xFF\xFE", false]].map { |head, binary| [head.b, binary] }.freeze
    private_constant :MAGIC

    def self.supported_encodings
      @supported_encodings ||= ICU.sync do
        names = %w[windows-1250 windows-1252 windows-1253 windows-1254 windows-1255]
        i = 0
        while (name = ICU.fx_icu_charset(i))
          names << name
          i += 1
        end
        names
      end
    end

    def strip_tags = @strip_tags ? true : false

    def strip_tags=(value)
      @strip_tags = value == true
    end

    def is_binary?(string)
      head = string.byteslice(0, 11).b
      MAGIC.each { |magic, binary| return binary if head.start_with?(magic) }
      string.b.byteslice(0, @binary_scan_length).include?("\0")
    end

    def detect(string, hint = nil)
      ICU.string!(string)
      return { type: :binary, confidence: 100 } if is_binary?(string)
      __matches(string, hint, 0).first
    end

    def detect_all(string, hint = nil)
      ICU.string!(string)
      matches = __matches(string, hint, 1)
      matches.unshift({ type: :binary, confidence: 100 }) if is_binary?(string)
      matches
    end

    private

    def __matches(string, hint, all)
      ICU.string!(hint) unless hint.nil?
      ICU.sync do
        count = ICU.fx_icu_detect(string, string.bytesize, hint, hint ? hint.bytesize : 0, strip_tags ? 1 : 0, all)
        Array.new(count) do |i|
          name = ICU.fx_icu_name(i)
          match = { type: :text, encoding: name }
          ruby = EncodingDetector.encoding_table[name]
          match[:ruby_encoding] = ruby if ruby
          match[:confidence] = ICU.fx_icu_confidence(i)
          language = ICU.fx_icu_language(i)
          match[:language] = language unless language.nil? || language.empty?
          match
    
      end
    end
    end
  end
end
