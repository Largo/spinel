/* rt-san-slab-test: a host that writes one byte past the end of a small
 * object, and reads an object the roots lost.
 *
 * With the slab on, both go unseen by AddressSanitizer: the slab cuts its
 * slots out of memory it reserved itself, so the byte after a 13-byte
 * object is the slack of its slot, and a slot the sweep freed is memory
 * the process still owns. rt-san-check's first two runs must stay silent
 * here. With SPINEL_GC_SLAB=0 every block is a malloc of exactly the header
 * and the object, and the sweep ends it in a free: the third run
 * (SPINEL_GC_SLAB=0 SPINEL_GC_STRESS=1) must report the write as a
 * heap-buffer-overflow and the read as a heap-use-after-free. */
#include <stdio.h>
#include "sp_alloc.h"

typedef struct { long v; } box;

int main(void) {
  char *small = (char *)sp_gc_alloc(13, NULL, NULL);
  SP_GC_ROOT(small);
  small[12] = 'a';
  small[13] = 'b';                      /* one past the end */
  box *lost = (box *)sp_gc_alloc(sizeof(box), NULL, NULL);
  lost->v = 7;
  /* past the stress level's 2 KB between collections */
  for (int i = 0; i < 64; i++) (void)sp_gc_alloc(64, NULL, NULL);
  printf("lost %ld\n", lost->v == 7 ? 7L : 0L);   /* freed by then, with the slab off */
  return 0;
}
