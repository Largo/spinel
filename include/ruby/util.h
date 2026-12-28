#ifndef SPINEL_RUBY_UTIL_H
#define SPINEL_RUBY_UTIL_H
#include <ruby.h>
char *ruby_strdup(const char *);
/* Not libc's strdup: CRuby's ruby/util.h redirects it, so an extension xfree's the copy. */
#undef strdup
#define strdup(s) ruby_strdup(s)
extern const signed char ruby_digit36_to_number_table[];
extern const char ruby_hexdigits[];
/* what they hold, for the runtime and for the recorder, which links none of it */
#define SP_CEXT_HEXDIGITS "0123456789abcdef0123456789ABCDEF"
#define SP_CEXT_NO_DIGIT -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
#define SP_CEXT_LETTERS 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35
#define SP_CEXT_DIGITS { \
  SP_CEXT_NO_DIGIT, SP_CEXT_NO_DIGIT, SP_CEXT_NO_DIGIT, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, -1, -1, -1, -1, -1, -1, \
  -1, SP_CEXT_LETTERS, -1, -1, -1, -1, -1, -1, SP_CEXT_LETTERS, -1, -1, -1, -1, -1, \
  SP_CEXT_NO_DIGIT, SP_CEXT_NO_DIGIT, SP_CEXT_NO_DIGIT, SP_CEXT_NO_DIGIT, \
  SP_CEXT_NO_DIGIT, SP_CEXT_NO_DIGIT, SP_CEXT_NO_DIGIT, SP_CEXT_NO_DIGIT }
unsigned long ruby_scan_digits(const char *, ssize_t, int, size_t *, int *);
unsigned long ruby_scan_oct(const char *, size_t, size_t *);
unsigned long ruby_scan_hex(const char *, size_t, size_t *);
#define scan_oct(s, l, e) ((int)ruby_scan_oct((s), (l), (e)))
#define scan_hex(s, l, e) ((int)ruby_scan_hex((s), (l), (e)))
double ruby_strtod(const char *, char **);
#undef strtod
#define strtod(s, e) ruby_strtod((s), (e))
#endif
