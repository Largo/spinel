/* prism_xallocator.h -- the allocator of the prism of the binary.

   The Makefile compiles prism with PRISM_XALLOCATOR, and prism then includes
   this file. The functions are those of malloc, but for a parse that
   Fluxpinel starts for a tree that it copies: such a parse takes its memory
   from one arena, which goes at its end (src/tree.c). */
#ifndef FX_PRISM_XALLOCATOR_H
#define FX_PRISM_XALLOCATOR_H

#include <stddef.h>

void *fx_pm_malloc(size_t size);
void *fx_pm_calloc(size_t count, size_t size);
void *fx_pm_realloc(void *p, size_t size);
void fx_pm_free(void *p);

#ifdef PRISM_XALLOCATOR   /* prism itself; the names are those of ruby.h too */
#define xmalloc fx_pm_malloc
#define xcalloc fx_pm_calloc
#define xrealloc fx_pm_realloc
#define xfree fx_pm_free
#endif

#endif
