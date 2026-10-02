/* Windows: the UCRT's <stdlib.h> plus realpath, setenv/unsetenv,
   mkdtemp/mkstemp, posix_memalign and getentropy. A block from
   posix_memalign is an ordinary free()-able one here: the shim carves the
   aligned block out of a larger malloc only when it must, and keeps it off
   free()'s path otherwise -- see sp_win32.c. */
#ifndef SP_WIN32_STDLIB_H
#define SP_WIN32_STDLIB_H
#include_next <stdlib.h>
#include "sp_win32.h"
#ifdef __cplusplus
extern "C" {
#endif
#define realpath(p, r) sp_w32_realpath((p), (r))
int setenv(const char *name, const char *value, int overwrite);
int unsetenv(const char *name);
char *mkdtemp(char *tmpl);
int sp_w32_mkstemp(char *tmpl);
#define mkstemp(t) sp_w32_mkstemp(t)
int posix_memalign(void **out, size_t align, size_t size);
int getentropy(void *buf, size_t n);
#define system(c) sp_w32_system(c)
#ifdef __cplusplus
}
#endif
#endif
