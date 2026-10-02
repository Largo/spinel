/* Windows: the UCRT's <time.h> with the POSIX thread-safe calls switched on
   (localtime_r, gmtime_r), timegm, and a strftime with glibc's directives
   in the C locale. The UCRT's own strftime answers the Windows zone name
   for %Z, knows neither %P, %k, %l, %s nor the GNU flags, and treats an
   unknown directive as a fatal invalid-parameter error. */
#ifndef SP_WIN32_TIME_H
#define SP_WIN32_TIME_H
#ifndef _POSIX_THREAD_SAFE_FUNCTIONS
#define _POSIX_THREAD_SAFE_FUNCTIONS 200112L
#endif
#include_next <time.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
size_t sp_w32_strftime(char *buf, size_t cap, const char *fmt, const struct tm *tm);
#define strftime(b, c, f, t) sp_w32_strftime((b), (c), (f), (t))
#define timegm(t) _mkgmtime(t)
#ifdef __cplusplus
}
#endif
#endif
