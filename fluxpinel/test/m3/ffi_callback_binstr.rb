# the answer of a :binstr callback: C reads its length beside it
module Bytes
  ffi_callback :part, [:int], :binstr
  ffi_source <<~C
    #include <string.h>
    typedef const char *(*bytes_cb)(int);
    static char bytes_buf[64];
    const char *bytes_join(bytes_cb f, int n) {
      int at = 0;
      for (int i = 0; i < n; i++) {
        const char *s = f(i);
        if (!s) continue;
        memcpy(bytes_buf + at, s, sp_ffi_bin_len);
        at += sp_ffi_bin_len;
      }
      sp_ffi_bin_len = at;
      return bytes_buf;
    }
  C
  ffi_func :bytes_join, [:part, :int], :binstr
end
def part(i) = i == 1 ? nil : "<#{"\0" * i}#{i}>".b
p Bytes.bytes_join(method(:part), 4)
