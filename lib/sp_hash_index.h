#ifndef SP_HASH_INDEX_H
#define SP_HASH_INDEX_H
/* sp_hash_index.h -- the index of a dense Hash (lib/sp_hash.c).
 *
 * A dense Hash keeps its entries, key and value, one after the other in
 * insertion order (order[p] and vals[p] are the entry of place p), and an
 * open-addressing table of small words that finds an entry's place from its
 * key's hash. With cap slots it has room for cap / 2 entries.
 *
 * A word is 0 for an empty slot, else
 *
 *     the low log2(cap) bits:   the place + 1
 *     the bits above them:      as many bits of the key's hash (the tag)
 *
 * The slot a chain starts at comes from the low bits of the hash and the tag
 * from bits the slot does not tell, so a probe reads an entry's key only
 * where the tag agrees: a chain's other keys, each a cache miss or two in a
 * big Hash, are passed by in the table itself.
 *
 * (In the threaded build the place is the entry's number, sp_HGone in
 * lib/sp_types.h.)
 *
 * A word has 32 bits, which hold the place of 2^31 entries; a table of more
 * than SP_HIX_WIDE_CAP slots takes 64-bit words (cap alone tells which). A
 * test build can lower it to walk that path with small tables. */
#include "sp_types.h"
#include "sp_array.h"

#ifndef SP_HIX_WIDE_CAP
#define SP_HIX_WIDE_CAP ((uint64_t)1 << 32)
#endif
#define SP_HIX_WIDE(cap) SP_UNLIKELY((uint64_t)(cap) > (uint64_t)SP_HIX_WIDE_CAP)
#define SP_HIX_WORD(cap) (SP_HIX_WIDE(cap) ? sizeof(uint64_t) : sizeof(uint32_t))
/* the entries a table of cap slots has room for */
#define SP_HIX_ROOM(cap) ((cap) >> 1)

/* the tag of hash hv in a table of 32-bit words, whose slot mask is m */
static inline uint32_t sp_hix_tag32(uint64_t hv, uint32_t m) { return (uint32_t)(hv >> 32) & ~m; }

static inline uint64_t sp_hix_get(const void *ix, sp_int cap, sp_int x) {
  return SP_HIX_WIDE(cap) ? ((const uint64_t *)ix)[x] : ((const uint32_t *)ix)[x];
}
static inline void sp_hix_store(void *ix, sp_int cap, sp_int x, uint64_t w) {
  if (SP_HIX_WIDE(cap)) ((uint64_t *)ix)[x] = w;
  else ((uint32_t *)ix)[x] = (uint32_t)w;
}
/* the word of the entry at place p under hash hv */
static inline uint64_t sp_hix_word(sp_int cap, uint64_t hv, sp_int p) {
  uint64_t m = (uint64_t)cap - 1;
  return (SP_HIX_WIDE(cap) ? hv & ~m : (uint64_t)sp_hix_tag32(hv, (uint32_t)m)) | (uint64_t)(p + 1);
}
/* whether word w can be of an entry under hash hv */
static inline int sp_hix_tagged(sp_int cap, uint64_t w, uint64_t hv) {
  uint64_t m = (uint64_t)cap - 1;
  return SP_HIX_WIDE(cap) ? ((w ^ hv) & ~m) == 0 : (((uint32_t)w ^ (uint32_t)(hv >> 32)) & ~(uint32_t)m) == 0;
}
static inline sp_int sp_hix_place(sp_int cap, uint64_t w) { return (sp_int)(w & ((uint64_t)cap - 1)) - 1; }

/* the empty slot that ends the chain of hash hv */
static inline sp_int sp_hix_free_slot(const void *ix, sp_int cap, uint64_t hv) {
  sp_int m = cap - 1, x = (sp_int)(hv & (uint64_t)m);
  while (sp_hix_get(ix, cap, x)) x = (x + 1) & m;
  return x;
}

#ifdef SP_THREADS
/* the most entries whose words a delete looks up to give them new numbers */
#define SP_HRENUMBER_MAX 8
sp_HGone *sp_hgone_new(void *owner, sp_int room, sp_int gap);
void sp_hgone_add(sp_HGone *g, sp_int num, sp_int room);
#endif
#ifndef SP_THREADS
void sp_hash_close_up_boxed(void *owner, sp_RbVal *keys, sp_RbVal *vals, uint32_t *hs, void *ix, sp_int len, sp_HDead *t, sp_int cap, sp_int room);
#endif

#endif
