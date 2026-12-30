#ifndef SP_HASH_SCAN_H
#define SP_HASH_SCAN_H
/* sp_hash_scan.h -- what the collector's scans of the Hash tables share
   (lib/sp_hash.c, lib/sp_poly_cold.c). */
#include "sp_gc.h"

/* ---- The scan of a table past the caches ----
   Marking a key reads its marker byte and the header of its object, and
   marking a value its header: lines the processor cannot see coming,
   because the slots hold them in hash order. In a table of a
   million keys that was a cache miss or two per entry, nearly the whole
   cost of scanning it. The slots ahead are in hand, though, so their lines
   are asked for SP_HSCAN_AHEAD slots before they are read. A table whose
   entries fit the cache is walked as before. */
#ifndef SP_HSCAN_AHEAD
#define SP_HSCAN_AHEAD 8
#endif
#define SP_HSCAN_MIN_CAP 4096
/* (from a key's bytes back to its object's header: the marker byte, the
   payload header, the handle, the header -- sp_gc_mark_str) */
#define SP_HSCAN_KEY_HDR (1 + sizeof(sp_str_hdr) + sizeof(struct sp_String_s) + sizeof(sp_gc_hdr))
static inline void sp_hscan_ahead_key(const char *s) {
  if (s) { SP_PREFETCH(s - 1); SP_PREFETCH(s - SP_HSCAN_KEY_HDR); }
}
static inline void sp_hscan_ahead_val(sp_strelem e) {
  if (e) SP_PREFETCH((const char *)e - sizeof(sp_gc_hdr));
}
static inline void sp_hscan_ahead_rbval(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ) SP_PREFETCH((const char *)v.v.p - sizeof(sp_gc_hdr));
}

#endif
