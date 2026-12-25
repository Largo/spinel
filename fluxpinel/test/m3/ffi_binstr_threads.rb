# :binstr answers of C calls from several threads: each gets its own length.
# Every thread has a buffer of its own, so only the length is shared.
module Rep
  ffi_source <<~C
    #include <string.h>
    #include <unistd.h>
    static char rep_bufs[6][4096];
    const char *rep(int byte, int count) {
      char *rep_buf = rep_bufs[byte - 65];
      memset(rep_buf, byte, count);
      usleep(200);
      sp_ffi_bin_len = count;
      return rep_buf;
    }
  C
  ffi_func :rep, [:int, :int], :binstr
end
threads = 6.times.map do |i|
  Thread.new { 40.times.all? { |k| Rep.rep(65 + i, 10 * (i + 1) + k) == (65 + i).chr * (10 * (i + 1) + k) } }
end
p threads.map(&:value)
