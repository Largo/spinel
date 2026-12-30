/* sp_hash.c -- cold CRUD ops for the 4 non-poly-valued typed hashes (see
 * sp_hash.h). None of these types are hot in optcarrot, so the whole
 * surface -- not just materializers -- lives here rather than in
 * spinel_rt.h. sp_gc_alloc / sp_mark_string / sp_str_hash / sp_str_eq /
 * sp_inspect_container are lib-visible. */
#include "sp_hash.h"
#include "sp_hash_scan.h"
#include "sp_hash_index.h"

/* D3b-ii: a nil VALUE of an Integer-valued typed hash is a bit per place
   (sp_types.h `vnil`, NULL until the first nil value). The test is one
   pointer load and branch on paths that already probe. */
#define SP_HV_NIL(h, idx) (SP_UNLIKELY((h)->vnil != NULL) && sp_nilbit_get((h)->vnil, (idx)))

/* a plain read met a nil value: the emitter took the hash for nil-free */
SP_NORETURN SP_COLD void sp_raise_hash_nil_value(void) {
  sp_raise_cls("TypeError",
               "nil value read as an Integer from a hash Spinel typed with Integer values "
               "(the hash was not marked for nil values)");
  for (;;) {}
}

/* Each active walk resumes after the entries that survived before its cursor. */
#ifdef SP_THREADS
static sp_int sp_hord_shift_next(sp_int next, const void *arg) {
  return next - (*(const sp_int *)arg < next);
}
void sp_hord_shift_cursors(const void *owner, sp_int pos) {
  sp_hash_iter_relocate(owner, sp_hord_shift_next, &pos);
}
#else
void sp_hord_free(void *owner, sp_HOrd *t, sp_int cap) {
  /* Capacity changes compact first, so the bitmap still has cap bits. */
  sp_nilbits_free(owner, t->odead, cap);
  if (t->opos) {
    sp_gc_payload_resize(owner, (size_t)t->opos_cap * sizeof(sp_int), 0);
    sp_pl_free(t->opos);
  }
  if (t->oslot) {
    sp_gc_payload_resize(owner, (size_t)t->oslot_cap * sizeof(uint32_t), 0);
    sp_pl_free(t->oslot);
  }
  *t = (sp_HOrd){0};
}
/* The slot of each live place of a String-keyed Hash's order, found by the
   pointer the order and the table both hold (sp_types.h, sp_HOrd). Every
   place is written, so a read of one is of a slot number or of 0. */
void sp_hord_oslot_build(void *owner, sp_HOrd *t, const char **keys, const char **order, sp_int olen, sp_int cap, sp_int mask) {
  size_t bytes = (size_t)cap * sizeof(uint32_t);
  uint32_t *os = (uint32_t *)sp_pl_alloc(bytes);
  if (!os) sp_oom_die();
  memset(os, 0, bytes);
  sp_gc_payload_resize(owner, (size_t)t->oslot_cap * sizeof(uint32_t), bytes);
  sp_pl_free(t->oslot);
  t->oslot = os;
  t->oslot_cap = cap;
  for (sp_int p = 0; p < olen; p++) {
    if (t->odead && sp_nilbit_get(t->odead, p)) continue;
    const char *k = order[p];
    sp_int idx = (sp_int)(sp_str_hash(k) & (uint64_t)mask);
    while (keys[idx] && keys[idx] != k) idx = (idx + 1) & mask;
    if (keys[idx]) os[p] = (uint32_t)idx;
  }
}

typedef struct { const uint64_t *odead; sp_int olen; } sp_hord_move;
static sp_int sp_hord_compact_next(sp_int next, const void *arg) {
  const sp_hord_move *move = arg;
  for (sp_int i = next < move->olen ? next : move->olen; i-- > 0;)
    if (sp_nilbit_get(move->odead, i)) next--;
  return next;
}

/* The order without its tombstones: the live places move down in order. The
   places move, so opos is let go (a delete builds it again). */
void sp_hord_compact(void *owner, void *order, size_t esz, sp_int len, sp_HOrd *t, sp_int cap) {
#ifdef SP_GC_TAIL
  /* An entry that was appended since the last collection may now go below
     the place its Hash told the collector to mark from (the tail list,
     lib/sp_gc.c): the whole Hash is scanned instead. One that is not on that
     list has no such place. */
  if (sp_gc_tail_at(owner)->obj == owner) sp_gc_wb(owner);
#endif
  char *o = (char *)order;
  sp_int olen = len + t->ndead, j = 0;
  sp_hash_iter_relocate(owner, sp_hord_compact_next, &(sp_hord_move){t->odead, olen});
  for (sp_int i = 0; i < olen; i++) {
    if (sp_nilbit_get(t->odead, i)) continue;
    if (j != i) memcpy(o + (size_t)j * esz, o + (size_t)i * esz, esz);
    j++;
  }
  sp_hord_free(owner, t, cap);
}
/* Place pos of an order of olen places (an order allocated for cap) becomes
   a tombstone; the head moves past it and the tombstones after it. */
void sp_hord_kill(void *owner, sp_HDead *t, sp_int pos, sp_int olen, sp_int cap) {
  /* The last place needs no tombstone: the caller takes len down, and the
     order ends one place earlier. An entry that is deleted and stored again
     (an LRU's touch) then never fills the order with tombstones. A head on
     this place is the only live entry's, and stays as the place the next
     append takes. A walk keeps its tombstone: its cursor counts places. */
  if (pos == olen - 1 && !sp_hash_iter_active(owner)) return;
  if (!t->odead) t->odead = sp_nilbits_new(owner, cap);
  sp_nilbit_set(t->odead, pos);
  t->ndead++;
  if (pos == t->ohead) {
    sp_int i = pos + 1;
    while (i < olen && sp_nilbit_get(t->odead, i)) i++;
    t->ohead = i;
  }
}
/* The first live place from i on (past the last place when none is). */
sp_int sp_hord_next(const uint64_t *odead, sp_int i, sp_int olen) {
  while (i < olen && sp_nilbit_get(odead, i)) i++;
  return i;
}
void sp_hord_resize_opos(void *owner, sp_HOrd *t, sp_int cap) {
  size_t bytes = (size_t)cap * sizeof(sp_int);
  sp_int *opos = (sp_int *)sp_pl_alloc(bytes);
  sp_gc_payload_resize(owner, (size_t)t->opos_cap * sizeof(sp_int), bytes);
  sp_pl_free(t->opos);
  t->opos = opos;
  t->opos_cap = cap;
}
#endif

SP_NORETURN SP_COLD void sp_raise_hash_iter_add(void) {
  sp_raise_cls("RuntimeError", "can't add a new key into hash during iteration");
  for (;;) {}
}

/* Open-addressing backward-shift condition on delete: entry at `j` whose
   natural bucket is `nj` must shift back into the vacated slot `idx` when
   `idx` lies cyclically in `[nj, j)`. */
static inline int sp_hash_should_shift(sp_int idx, sp_int j, sp_int nj) {
  return (j > idx && (nj <= idx || nj > j)) || (j < idx && nj <= idx && nj > j);
}

/* Overflow-checked table capacity for n entries given per-slot byte cost. */
static inline sp_int sp_hash_cap_checked(sp_int n, size_t slot_bytes) {
  if (n <= 2) return 4;
  if (n > INTPTR_MAX / 4) sp_oom_die();
  sp_int c = sp_hash_cap_for(n);
  if ((uintmax_t)c > SIZE_MAX / slot_bytes) sp_oom_die();
  return c;
}

static inline uint64_t sp_int_hash_val(sp_int k) {
  uint64_t x = (uint64_t)(unsigned long long)k * 11400714819323198485ULL;
  return x ^ (x >> 32);
}

/* Pre-size a StrArray to n elements (using inline storage when n <= SP_STRARR_INLINE). */
static sp_StrArray *sp_hash_str_arr_new_cap(sp_int n) {
  sp_StrArray *a = sp_StrArray_new();
  if (n > SP_STRARR_INLINE) {
    if ((uintmax_t)n > SIZE_MAX / sizeof(sp_strelem)) sp_oom_die();
    sp_strelem *nd = (sp_strelem *)sp_pl_alloc(sizeof(sp_strelem) * (size_t)n);
    if (!nd) sp_oom_die();
    a->data = nd;
    a->cap = n;
    sp_gc_payload_resize(a, 0, sizeof(sp_strelem) * (size_t)n);
  }
  return a;
}

/* ---- Key-kind policies (STR: const char *, INT: sp_int) ---- */

#define SP_HK_STR_TYPE                  const char *
#define SP_HK_STR_HASH_VAL(k)           sp_str_hash(k)
#define SP_HK_STR_EQ(a, b)              sp_str_probe_eq((a), (b))
#define SP_HK_STR_IS_FROZEN(k)          sp_str_slice_arg_frozen(k)
#define SP_HK_STR_SLICE_SNAP(k)         ((k) && !sp_str_slice_arg_frozen(k) ? sp_hash_key_from_str(k) : (k))
#define SP_HK_STR_NONE(k)               (!(k))
#define SP_HK_STR_ROOT(k)               SP_GC_ROOT_STR(k)
#define SP_HK_STR_CHECK_KEY(k)          do { if (!(k)) { sp_raise_cls("TypeError", "no implicit conversion of nil into String"); return; } } while (0)
/* a stored key's hash is read from its header (sp_str_hash) */
#define SP_HK_STR_AHEAD(k)              SP_PREFETCH((k) - 1 - sizeof(sp_str_hdr))
#define SP_HK_STR_ARR_TYPE              sp_StrArray
#define SP_HK_STR_ARR_NEW_CAP(n)        sp_hash_str_arr_new_cap(n)
#define SP_HK_STR_KEYS_FILL(a, h) \
  do { \
    for (sp_int _ki = 0; _ki < (h)->len; _ki++) { \
      sp_strelem _ke = sp_String_key_handle((h)->order[_ki]); \
      sp_gc_wb((void *)(a)); \
      (a)->data[_ki] = _ke; \
      (a)->len = _ki + 1; \
    } \
  } while (0)
#define SP_HK_STR_BOX(k)                sp_box_str_new(k)

#define SP_HK_INT_TYPE                  sp_int
#define SP_HK_INT_HASH_VAL(k)           sp_int_hash_val(k)
#define SP_HK_INT_EQ(a, b)              ((a) == (b))
#define SP_HK_INT_IS_FROZEN(k)          TRUE
#define SP_HK_INT_SLICE_SNAP(k)         (k)
#define SP_HK_INT_NONE(k)               0
#define SP_HK_INT_ROOT(k)               ((void)0)
#define SP_HK_INT_CHECK_KEY(k)          ((void)0)
#define SP_HK_INT_AHEAD(k)              ((void)0)
#define SP_HK_INT_ARR_TYPE              sp_IntArray
#define SP_HK_INT_ARR_NEW_CAP(n)        sp_IntArray_new_cap(n)
#define SP_HK_INT_KEYS_FILL(a, h) \
  do { \
    if ((h)->len > 0) { \
      memcpy((a)->data, (h)->order, sizeof(sp_int) * (size_t)(h)->len); \
      (a)->len = (h)->len; \
    } \
  } while (0)
#define SP_HK_INT_BOX(k)                sp_box_int(k)

/* ---- The barriers of a set (T##_set, T##_set_nil, T##_set_e) ----
   A Hash's new entry goes on at the end of its order, so where the key or
   the value is a String its store takes the append barrier (the tail list,
   lib/sp_gc.c): the next minor collection marks the entries from the lowest
   place appended to since the last one, and not the whole table for each
   key it was given. A store into an entry that is already there can put a
   young String at any place and takes sp_gc_wb (EOVER), as does every other
   writer of these tables; an Integer is no pointer and takes nothing.

   ISET and ESET stand at the top of the set of an Integer-valued and a
   String-valued Hash, the append barrier just before a new entry is stored.
   (Where that closes the order up first, T##_compact has the Hash scanned
   whole.) Without the tail list (the threaded build, --gc=none) a set
   records its Hash before it stores anything, as it always did. */
#ifdef SP_GC_TAIL
#define SP_HTAIL_APPEND_WB(T, h)        sp_gc_wb_append((h), SP_HOLEN(h), T##_scan_tail)
#define SP_HK_STR_ISET_WB(h)            ((void)0)
#define SP_HASH_ESET_WB(h)              ((void)0)
#define SP_HASH_EOVER_WB(h)             sp_gc_wb((void *)(h))
#define SP_HK_STR_OWN_KEY_SET(h, k)     ((k) = sp_hash_key_str(k))
#else
#define SP_HTAIL_APPEND_WB(T, h)        ((void)0)
#define SP_HK_STR_ISET_WB(h)            sp_gc_wb((void *)(h))
#define SP_HASH_ESET_WB(h)              sp_gc_wb((void *)(h))
#define SP_HASH_EOVER_WB(h)             ((void)0)
#define SP_HK_STR_OWN_KEY_SET(h, k)     do { (k) = sp_hash_key_str(k); sp_gc_wb((void *)(h)); } while (0)
#endif
#define SP_HK_STR_IAPPEND_WB(T, h)      SP_HTAIL_APPEND_WB(T, h)
#define SP_HK_INT_ISET_WB(h)            ((void)0)
#define SP_HK_INT_IAPPEND_WB(T, h)      ((void)0)
#define SP_HK_INT_OWN_KEY_SET(h, k)     ((void)0)
/* the barrier of every other store of entries: none where neither the key
   nor the value is a pointer */
#define SP_HWB_PTR(h)                   sp_gc_wb((void *)(h))
#define SP_HWB_NONE(h)                  ((void)0)

/* The lookup and the set take the hash of the key (a read of the word its
   header keeps) and the probe into their own code: with every use of
   sp_str_hash in this file counted, gcc made it a call. */
#if SP_HAS_ATTRIBUTE(flatten) || (!defined(SP_PORTABLE) && SP_GNUC_PREREQ(4, 1))
#define SP_HASH_FLAT __attribute__((flatten))
#else
#define SP_HASH_FLAT
#endif

/* ---- What the four dense Hashes share (lib/sp_hash_index.h) ----
   A "place" is an entry's index in order[] and vals[]; what _slot answers is
   one. Each live entry of h, at place i: */
#define SP_HEACH(h, i) (sp_int i = SP_HNEXT(h, 0); i < SP_HOLEN(h); i = SP_HNEXT(h, i + 1))
#define SP_HROOM(h) SP_HIX_ROOM((h)->cap)
_Static_assert(sizeof(const char *) == sizeof(sp_int) && sizeof(sp_strelem) == sizeof(sp_int),
               "a dense Hash's keys and values are words (sp_hash_block_bytes, sp_hash_close_up)");
#ifdef SP_THREADS
#define sp_hgone_drop(h) (sp_hgone_free((h), &(h)->gone, SP_HROOM(h)), (h)->gap = 0)
#else
#define sp_hgone_drop(h) ((void)0)
#endif
/* The one block of a table: [order | vals | index]. */
static inline size_t sp_hash_block_bytes(sp_int cap, size_t vz) {
  return (size_t)SP_HIX_ROOM(cap) * (sizeof(sp_int) + vz) + (size_t)cap * SP_HIX_WORD(cap);
}
/* (the most a slot of any table takes) */
#define SP_HASH_SLOT_BYTES (sizeof(sp_int) + sizeof(sp_RbVal))
/* the entries ahead whose keys an index build asks for */
#define SP_HASH_BUILD_AHEAD 12

/* A new nil bit of place p, or its bit cleared. */
#define SP_HV_NIL_PUT(h, p, isnil) \
  do { \
    if (SP_UNLIKELY(isnil)) { \
      if (!(h)->vnil) (h)->vnil = sp_nilbits_new((h), SP_HROOM(h)); \
      sp_nilbit_set((h)->vnil, (p)); \
    } else if (SP_UNLIKELY((h)->vnil != NULL)) sp_nilbit_clr((h)->vnil, (p)); \
  } while (0)

/* Hashing and comparing keys allocate nothing, so pure lookups (_slot,
   _has_key, _get, _vget, _oget, _get_e, _fetch_or) need no temporary GC
   roots.
   VT is the value's type, WB the barrier of a store of entries (above), and
   DEFAULTS(d, s) copies s's default into d. */
#define SP_HASH_DEFINE_DENSE(T, KK, VT, SCAN, WB, DEFAULTS) \
  /* The place of key k, whose hash is hv, or -1. T##_find leaves the slot
     the search ended at in *at: the empty one a new entry of k goes into
     when the answer is -1. */ \
  static SP_NOINLINE SP_COLD sp_int T##_find_wide(const T *h, SP_HK_##KK##_TYPE k, uint64_t hv, sp_int *at) { \
    uint64_t w; \
    sp_int x = (sp_int)(hv & (uint64_t)h->mask), p = -1; \
    for (; (w = sp_hix_get(h->index, h->cap, x)); x = (x + 1) & h->mask) { \
      if (!sp_hix_tagged(h->cap, w, hv)) continue; \
      p = SP_HPLACE(h, sp_hix_place(h->cap, w)); \
      if (SP_HK_##KK##_EQ(h->order[p], k)) break; \
      p = -1; \
    } \
    *at = x; \
    return p; \
  } \
  static inline sp_int T##_find32(const T *h, SP_HK_##KK##_TYPE k, uint64_t hv, sp_int *at) { \
    const uint32_t *ix = (const uint32_t *)h->index; \
    uint32_t m = (uint32_t)h->mask, tag = sp_hix_tag32(hv, m), x = (uint32_t)hv & m, w; \
    sp_int p = -1; \
    while ((w = ix[x])) { \
      if (((w ^ tag) & ~m) == 0) { \
        sp_int q = SP_HPLACE(h, (sp_int)(w & m) - 1); \
        if (SP_HK_##KK##_EQ(h->order[q], k)) { p = q; break; } \
      } \
      x = (x + 1) & m; \
    } \
    *at = (sp_int)x; \
    return p; \
  } \
  static inline sp_int T##_find(const T *h, SP_HK_##KK##_TYPE k, uint64_t hv, sp_int *at) { \
    return SP_HIX_WIDE(h->cap) ? T##_find_wide(h, k, hv, at) : T##_find32(h, k, hv, at); \
  } \
  static SP_NOINLINE sp_int T##_slot_big(T *h, SP_HK_##KK##_TYPE k) { \
    sp_int at; \
    SP_HASH_WALK_PLACE(h, k, SP_HK_##KK##_NONE(k)); \
    return T##_find(h, k, SP_HK_##KK##_HASH_VAL(k), &at); \
  } \
  static SP_NOINLINE sp_int T##_slot_rest(const T *h, SP_HK_##KK##_TYPE k, uint64_t hv) { \
    sp_int at; \
    return T##_find32(h, k, hv, &at); \
  } \
  /* (the first word of the chain answers most lookups in a small table: the
     rest of the search is a call, so that this one saves few registers) */ \
  static SP_ALWAYS_INLINE inline sp_int T##_slot_small(const T *h, SP_HK_##KK##_TYPE k) { \
    uint64_t hv = SP_HK_##KK##_HASH_VAL(k); \
    uint32_t m = (uint32_t)h->mask, w = ((const uint32_t *)h->index)[(uint32_t)hv & m]; \
    if (!w) return -1; \
    if (((w ^ (uint32_t)(hv >> 32)) & ~m) == 0) { \
      sp_int p = SP_HPLACE(h, (sp_int)(w & m) - 1); \
      if (SP_LIKELY(SP_HK_##KK##_EQ(h->order[p], k))) return p; \
    } \
    return T##_slot_rest(h, k, hv); \
  } \
  static SP_HASH_FLAT sp_int T##_slot(T *h, SP_HK_##KK##_TYPE k) { \
    if (!h) return -1; \
    if (h->cap >= SP_HWALK_MIN_CAP || SP_HIX_WIDE(h->cap)) return T##_slot_big(h, k); \
    return T##_slot_small(h, k); \
  } \
  sp_int T##_find_slot(const T *h, SP_HK_##KK##_TYPE k) { \
    if (!h || SP_HK_##KK##_NONE(k)) return -1; \
    sp_int at; \
    return T##_find(h, k, SP_HK_##KK##_HASH_VAL(k), &at); \
  } \
  sp_bool T##_has_key(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("key?"); \
    return T##_slot(h, k) >= 0; \
  } \
  sp_int T##_length(T *h) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("length"); \
    return h->len; \
  } \
  SP_HK_##KK##_ARR_TYPE *T##_keys(T *h) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("keys"); \
    SP_GC_ROOT(h); \
    SP_HDENSE(h); \
    SP_HK_##KK##_ARR_TYPE *a = SP_HK_##KK##_ARR_NEW_CAP(h->len); \
    SP_GC_ROOT(a); \
    SP_HK_##KK##_KEYS_FILL(a, h); \
    return a; \
  } \
  /* cap is a power of two >= 4, so every part of the block is aligned. */ \
  static inline void T##_alloc_buf(T *h, sp_int cap) { \
    if (cap <= 0 || (uintmax_t)cap > SIZE_MAX / SP_HASH_SLOT_BYTES) sp_oom_die(); \
    char *buf = (char *)sp_pl_alloc(sp_hash_block_bytes(cap, sizeof(VT))); \
    if (!buf) sp_oom_die(); \
    size_t kb = (size_t)SP_HIX_ROOM(cap) * sizeof(sp_int); \
    h->order = (SP_HK_##KK##_TYPE *)buf; \
    h->vals = (VT *)(buf + kb); \
    h->index = buf + kb + (size_t)SP_HIX_ROOM(cap) * sizeof(VT); \
    SP_HGAP_NONE(h); \
  } \
  static inline void T##_index_clear(T *h) { \
    memset(h->index, 0, (size_t)h->cap * SP_HIX_WORD(h->cap)); \
  } \
  /* the index, empty before, of the len entries of a closed-up order */ \
  static void T##_index_build(T *h) { \
    for (sp_int i = 0; i < h->len; i++) { \
      if (i + SP_HASH_BUILD_AHEAD < h->len) SP_HK_##KK##_AHEAD(h->order[i + SP_HASH_BUILD_AHEAD]); \
      uint64_t hv = SP_HK_##KK##_HASH_VAL(h->order[i]); \
      sp_hix_store(h->index, h->cap, sp_hix_free_slot(h->index, h->cap, hv), sp_hix_word(h->cap, hv, i)); \
    } \
  } \
  void T##_fin(void *p) { \
    sp_hash_iter_forget(p); \
    T *h = (T *)p; \
    sp_gc_payload_resize(h, sp_hash_block_bytes(h->cap, sizeof(VT)), 0); \
    sp_pl_free(h->order - SP_HGAP(h)); \
    sp_hdead_free(h, &h->ho, SP_HROOM(h)); \
    if (h->vnil) sp_pl_free(h->vnil - 1); \
  } \
  static void T##_init_cap(T *h, sp_int cap) { \
    T##_alloc_buf(h, cap); \
    h->cap = cap; \
    h->mask = cap - 1; \
    T##_index_clear(h); \
    sp_gc_payload_resize(h, 0, sp_hash_block_bytes(cap, sizeof(VT))); \
  } \
  /* A GC-owned staging table, so an allocation that unwinds frees the block
     without mutating the live receiver. Its scan is NULL because every key
     and value copied into it remains rooted through its source hash. */ \
  static T *T##_stage_alloc(sp_int cap) { \
    T *tmp = (T *)sp_gc_alloc(sizeof(T), T##_fin, NULL); \
    SP_GC_ROOT(tmp); \
    T##_init_cap(tmp, cap); \
    return tmp; \
  } \
  /* Atomically publish a staged table into h, whose order is closed up
     (preserving defaults), and release h's previous block. Performs no
     allocations and cannot unwind. */ \
  static void T##_commit_stage(T *h, T *tmp) { \
    WB(h); \
    sp_int oc = h->cap, nc = tmp->cap; \
    SP_HK_##KK##_TYPE *oo = h->order - SP_HGAP(h); \
    uint64_t *ovn = h->vnil, *nvn = tmp->vnil; \
    sp_hgone_drop(h); \
    h->cap = nc; \
    h->mask = tmp->mask; \
    h->len = tmp->len; \
    h->order = tmp->order; \
    h->vals = tmp->vals; \
    h->index = tmp->index; \
    h->vnil = nvn; \
    tmp->cap = 0; \
    tmp->mask = 0; \
    tmp->len = 0; \
    tmp->order = NULL; \
    tmp->vals = NULL; \
    tmp->index = NULL; \
    tmp->vnil = NULL; \
    sp_gc_payload_resize(tmp, sp_hash_block_bytes(nc, sizeof(VT)), 0); \
    sp_gc_payload_resize(h, sp_hash_block_bytes(oc, sizeof(VT)), sp_hash_block_bytes(nc, sizeof(VT))); \
    if (nvn) { \
      size_t nnb = sp_nilbits_words(SP_HIX_ROOM(nc)) * sizeof(uint64_t); \
      sp_gc_payload_resize(tmp, nnb, 0); \
      sp_gc_payload_resize(h, 0, nnb); \
    } \
    sp_pl_free(oo); \
    if (ovn) sp_nilbits_free(h, ovn, SP_HIX_ROOM(oc)); \
  } \
  void T##_init_embedded(T *h) { \
    h->len = 0; \
    h->vnil = NULL; \
    SP_HASH_DEFAULT_NONE(DEFAULTS, h); \
    T##_init_cap(h, SP_HASH_INIT_CAP); \
  } \
  static T *T##_new_table(sp_int cap) { \
    T *h = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
    SP_HASH_DEFAULT_NONE(DEFAULTS, h); \
    T##_init_cap(h, cap); \
    return h; \
  } \
  T *T##_new(void) { return T##_new_table(SP_HASH_INIT_CAP); } \
  T *T##_new_cap(sp_int n) { return T##_new_table(sp_hash_cap_checked(n, SP_HASH_SLOT_BYTES)); } \
  static sp_bool T##_any_nil(const T *h) { \
    if (!h->vnil) return FALSE; \
    size_t words = sp_nilbits_words(SP_HROOM(h)); \
    for (size_t w = 0; w < words; w++) \
      if (h->vnil[w]) return TRUE; \
    return FALSE; \
  } \
  /* The entries of src, whose order is closed up, into dst: an empty table
     with room for them, no nil bits and a cleared index. A table of the same
     size takes the index as it is, another builds its own. */ \
  static void T##_fill(T *dst, const T *src) { \
    size_t n = (size_t)src->len; \
    if (T##_any_nil(src)) { \
      dst->vnil = sp_nilbits_new(dst, SP_HROOM(dst)); \
      memcpy(dst->vnil, src->vnil, sp_nilbits_words(src->len) * sizeof(uint64_t)); \
    } \
    memcpy(dst->order, src->order, n * sizeof(sp_int)); \
    memcpy(dst->vals, src->vals, n * sizeof(VT)); \
    dst->len = src->len; \
    if (dst->cap == src->cap && !SP_HLEFT(src)) memcpy(dst->index, src->index, (size_t)src->cap * SP_HIX_WORD(src->cap)); \
    else T##_index_build(dst); \
  } \
  static void T##_grow_to(T *h, sp_int new_cap) { \
    if (!h->vnil) { \
      /* (nothing here allocates an object: no staging table) */ \
      SP_HDENSE(h); \
      WB(h); \
      T n = *h; \
      T##_alloc_buf(&n, new_cap); \
      n.cap = new_cap; \
      n.mask = new_cap - 1; \
      T##_index_clear(&n); \
      T##_fill(&n, h); \
      SP_HK_##KK##_TYPE *oo = h->order - SP_HGAP(h); \
      sp_int oc = h->cap; \
      sp_hgone_drop(h); \
      *h = n; \
      sp_pl_free(oo); \
      sp_gc_payload_resize(h, sp_hash_block_bytes(oc, sizeof(VT)), sp_hash_block_bytes(new_cap, sizeof(VT))); \
      return; \
    } \
    SP_GC_ROOT(h); \
    SP_HDENSE(h); \
    T *tmp = T##_stage_alloc(new_cap); \
    SP_GC_ROOT(tmp); \
    T##_fill(tmp, h); \
    T##_commit_stage(h, tmp); \
  } \
  void T##_grow(T *h) { \
    if (h->cap > INTPTR_MAX / 2 || (uintmax_t)h->cap > SIZE_MAX / SP_HASH_SLOT_BYTES / 2) sp_oom_die(); \
    T##_grow_to(h, h->cap * 2); \
  } \
  SP_HASH_DEFINE_CLOSE(T, KK) \
  /* The order is full: tombstones that are a quarter of it make room, else
     the table grows (closing up for a few places would run again soon). */ \
  static SP_NOINLINE void T##_make_room(T *h) { \
    if (SP_HASH_DEAD_QUARTER(h)) T##_close(h); \
    else T##_grow(h); \
  } \
  /* Room for one more entry, under hash hv, whose slot is *at: the slots
     move when the table grows. */ \
  static inline void T##_room(T *h, uint64_t hv, sp_int *at) { \
    if (SP_LIKELY(SP_HNUMBER(h) < SP_HROOM(h))) return; \
    T##_make_room(h); \
    *at = sp_hix_free_slot(h->index, h->cap, hv); \
  } \
  /* A new entry, which the table has room for, at the end of the order and
     in slot `at`. The caller has taken the barrier. */ \
  static inline sp_int T##_append(T *h, SP_HK_##KK##_TYPE k, uint64_t hv, sp_int at, VT v) { \
    sp_int p = SP_HOLEN(h); \
    h->order[p] = k; \
    h->vals[p] = v; \
    if (SP_UNLIKELY(h->vnil != NULL)) sp_nilbit_clr(h->vnil, p); \
    sp_hix_store(h->index, h->cap, at, sp_hix_word(h->cap, hv, SP_HNUMBER(h))); \
    h->len++; \
    return p; \
  } \
  /* The entry at place p, whose slot is x, leaves the table: its word goes
     from the index, and the words of its chain behind it move up. */ \
  static void T##_drop(T *h, sp_int x, sp_int p) { \
    void *ix = h->index; \
    sp_int cap = h->cap, mask = h->mask, num = sp_hix_place(cap, sp_hix_get(ix, cap, x)); \
    uint64_t w; \
    for (sp_int j = (x + 1) & mask; (w = sp_hix_get(ix, cap, j)); j = (j + 1) & mask) { \
      sp_int nj = (sp_int)(SP_HK_##KK##_HASH_VAL(h->order[SP_HPLACE(h, sp_hix_place(cap, w))]) & (uint64_t)mask); \
      if (sp_hash_should_shift(x, j, nj)) { \
        sp_hix_store(ix, cap, x, w); \
        x = j; \
      } \
    } \
    sp_hix_store(ix, cap, x, 0); \
    T##_leave_place(h, p, num); \
  } \
  /* Fold src into dst. Overwrites existing keys in place; dst grows only
     when a new key finds it full. */ \
  static void T##_merge_into(T *dst, T *src) { \
    SP_GC_ROOT(dst); \
    SP_GC_ROOT(src); \
    SP_HDENSE(src); \
    WB(dst); \
    for (sp_int i = 0; i < src->len; i++) { \
      SP_HK_##KK##_TYPE k = src->order[i]; \
      uint64_t hv = SP_HK_##KK##_HASH_VAL(k); \
      sp_int at, p = T##_find(dst, k, hv, &at); \
      if (p < 0) { \
        sp_hash_iter_check_add(dst); \
        T##_room(dst, hv, &at); \
        WB(dst); \
        p = T##_append(dst, k, hv, at, src->vals[i]); \
      } else dst->vals[p] = src->vals[i]; \
      SP_HV_NIL_PUT(dst, p, SP_HV_NIL(src, i)); \
    } \
  } \
  /* the slots a copy of h's entries takes: h's own, but fewer for a table
     that most of its entries have left */ \
  static sp_int T##_copy_cap(const T *h) { \
    if (h->cap <= SP_HASH_INIT_CAP || h->len * 4 >= h->cap) return h->cap; \
    return sp_hash_cap_checked(h->len, SP_HASH_SLOT_BYTES); \
  } \
  T *T##_dup(T *h) { \
    if (!h) return NULL; \
    SP_GC_ROOT(h); \
    SP_HDENSE(h); \
    T *r = T##_new_table(h->len == 0 ? SP_HASH_INIT_CAP : T##_copy_cap(h)); \
    DEFAULTS(r, h); \
    if (h->len > 0) T##_fill(r, h); \
    return r; \
  } \
  static void T##_empty(T *h) { \
    if (h->len > 0 || SP_HLEFT(h)) { \
      T##_index_clear(h); \
      h->order -= SP_HGAP(h); \
      h->vals -= SP_HGAP(h); \
      sp_hgone_drop(h); \
      h->len = 0; \
    } \
    if (h->vnil) { sp_nilbits_free(h, h->vnil, SP_HROOM(h)); h->vnil = NULL; } \
  } \
  /* h (never the same Hash as o) with o's entries for its own */ \
  static void T##_take_entries(T *h, T *o) { \
    SP_GC_ROOT(h); \
    SP_GC_ROOT(o); \
    SP_HDENSE(h); \
    if (o) SP_HDENSE(o); \
    if (!o || o->len == 0) { T##_empty(h); return; } \
    sp_int cap = T##_copy_cap(o); \
    if (h->cap == cap) { \
      WB(h); \
      T##_empty(h); \
      T##_fill(h, o); \
      return; \
    } \
    T *tmp = T##_stage_alloc(cap); \
    SP_GC_ROOT(tmp); \
    T##_fill(tmp, o); \
    T##_commit_stage(h, tmp); \
  } \
  T *T##_merge(T *a, T *b) { \
    if (SP_UNLIKELY(!a)) sp_nil_recv("merge"); \
    SP_GC_ROOT(a); \
    SP_GC_ROOT(b); \
    if (!b || b->len == 0 || a == b) return T##_dup(a); \
    T *r = NULL; \
    SP_GC_ROOT(r); \
    if (a->len == 0) { \
      r = T##_dup(b); \
      WB(r); \
      DEFAULTS(r, a); \
      return r; \
    } \
    SP_HDENSE(a); \
    sp_int cap = T##_copy_cap(a), min_cap = sp_hash_cap_checked(b->len, SP_HASH_SLOT_BYTES); \
    r = T##_new_table(cap > min_cap ? cap : min_cap); \
    DEFAULTS(r, a); \
    T##_fill(r, a); \
    T##_merge_into(r, b); \
    return r; \
  } \
  static void T##_update_entries(T *a, T *b) { \
    if (!b || b->len == 0 || a == b) return; \
    if (a->len == 0) { \
      sp_hash_iter_check_add(a); \
      T##_take_entries(a, b); \
      return; \
    } \
    SP_GC_ROOT(a); \
    SP_GC_ROOT(b); \
    sp_int min_cap = sp_hash_cap_checked(b->len, SP_HASH_SLOT_BYTES); \
    if (min_cap > a->cap) T##_grow_to(a, min_cap); \
    T##_merge_into(a, b); \
  }

/* What a delete does to the entry's place and what closes the order up,
   which the threaded build does at once: its readers must not write, so
   there are no tombstones. The entries of the shorter side move a place, and
   so do the places the index names (the gap, lib/sp_types.h). */
#ifdef SP_THREADS
#define SP_HASH_WALK_PLACE(h, k, none) ((void)0)
#define SP_HASH_DEAD_QUARTER(h) (SP_HLEFT(h) >= (SP_HROOM(h) + 3) / 4)
/* The list of the numbers that left (sp_HGone): 16 bytes for 64 numbers, made
   by the first delete that would give many entries new ones. The gap numbers
   before the first entry are on it from the start. */
static size_t sp_hgone_bytes(sp_int room) {
  sp_HGone *g = NULL;
  return sizeof *g + ((size_t)room / 64 + 1) * sizeof g->w[0];
}
SP_NOINLINE sp_int sp_hgone_place(const sp_HGone *g, sp_int num) {
  uint64_t lower = g->w[num >> 6].left & (((uint64_t)1 << (num & 63)) - 1);
  return num - g->w[num >> 6].before - (sp_int)SP_POPCOUNT64(lower);
}
sp_HGone *sp_hgone_new(void *owner, sp_int room, sp_int gap) {
  size_t bytes = sp_hgone_bytes(room);
  sp_HGone *g = (sp_HGone *)sp_pl_alloc(bytes);
  if (!g) sp_oom_die();
  memset(g, 0, bytes);
  sp_gc_payload_resize(owner, 0, bytes);
  g->n = gap;
  for (sp_int i = 0; i <= room >> 6; i++) {
    sp_int first = i << 6;
    g->w[i].before = gap < first ? gap : first;
    if (gap >= first + 64) g->w[i].left = ~(uint64_t)0;
    else if (gap > first) g->w[i].left = ((uint64_t)1 << (gap - first)) - 1;
  }
  return g;
}
void sp_hgone_add(sp_HGone *g, sp_int num, sp_int room) {
  g->n++;
  g->w[num >> 6].left |= (uint64_t)1 << (num & 63);
  for (sp_int i = (num >> 6) + 1, e = room >> 6; i <= e; i++) g->w[i].before++;
}
void sp_hgone_free(void *owner, sp_HGone **g, sp_int room) {
  if (!*g) return;
  sp_gc_payload_resize(owner, sp_hgone_bytes(room), 0);
  sp_pl_free(*g);
  *g = NULL;
}
/* leave_place: entry number num leaves place p, and the `moved` entries of
   the side that moves keep their numbers on the list, or, where they are few,
   get the next one up (the front side) or down.
   close: the entries go back to the beginning of the block, and their places
   are their numbers again. */
#define SP_HASH_DEFINE_CLOSE(T, KK) \
  static void T##_renumber(T *h, sp_int p, sp_int num, int front) { \
    sp_int moved = front ? p : h->len - 1 - p, by = front ? 1 : -1; \
    if (!h->gone && moved > SP_HRENUMBER_MAX) h->gone = sp_hgone_new(h, SP_HROOM(h), h->gap); \
    if (h->gone) { sp_hgone_add(h->gone, num, SP_HROOM(h)); return; } \
    /* (the nearest first, so that no two words have one number) */ \
    for (sp_int i = p - by; moved > 0; moved--, i -= by) { \
      sp_int x = (sp_int)(SP_HK_##KK##_HASH_VAL(h->order[i]) & (uint64_t)h->mask); \
      uint64_t w; \
      while (sp_hix_place(h->cap, w = sp_hix_get(h->index, h->cap, x)) != h->gap + i) x = (x + 1) & h->mask; \
      sp_hix_store(h->index, h->cap, x, w + (uint64_t)(int64_t)by); \
    } \
  } \
  static void T##_leave_place(T *h, sp_int p, sp_int num) { \
    sp_int tail = h->len - 1 - p; \
    sp_hord_shift_cursors(h, p); \
    if (p < tail && !h->vnil) { \
      T##_renumber(h, p, num, 1); \
      memmove(h->order + 1, h->order, sizeof *h->order * (size_t)p); \
      memmove(h->vals + 1, h->vals, sizeof *h->vals * (size_t)p); \
      h->order++; \
      h->vals++; \
      h->gap++; \
      h->len--; \
      return; \
    } \
    T##_renumber(h, p, num, 0); \
    if (tail > 0) { \
      memmove(h->order + p, h->order + p + 1, sizeof *h->order * (size_t)tail); \
      memmove(h->vals + p, h->vals + p + 1, sizeof *h->vals * (size_t)tail); \
      if (h->vnil) \
        for (sp_int i = p; i < h->len - 1; i++) { \
          if (sp_nilbit_get(h->vnil, i + 1)) sp_nilbit_set(h->vnil, i); \
          else sp_nilbit_clr(h->vnil, i); \
        } \
    } \
    if (h->vnil) sp_nilbit_clr(h->vnil, h->len - 1); \
    h->len--; \
  } \
  static void T##_close(T *h) { \
    sp_int g = h->gap; \
    memmove(h->order - g, h->order, sizeof *h->order * (size_t)h->len); \
    memmove(h->vals - g, h->vals, sizeof *h->vals * (size_t)h->len); \
    h->order -= g; \
    h->vals -= g; \
    sp_hgone_drop(h); \
    T##_index_clear(h); \
    T##_index_build(h); \
  }
#else
/* A walk asks for its entries' values by the keys the order holds, one after
   the other (`get(h, h->order[i])`): the place the last one was behind is
   looked at first. (No live entry but k's own has a key equal to it.) */
#define SP_HASH_WALK_PLACE(h, k, none) \
  do { \
    if (!(none)) { \
      sp_int _wp = (h)->ho.wp; \
      if ((size_t)_wp >= (size_t)SP_HOLEN(h) || (h)->order[_wp] != (k)) _wp = (h)->ho.ohead; \
      if ((size_t)_wp < (size_t)SP_HOLEN(h) && (h)->order[_wp] == (k) && \
          !((h)->ho.ndead && sp_nilbit_get((h)->ho.odead, _wp))) { \
        (h)->ho.wp = _wp + 1; \
        return _wp; \
      } \
    } \
  } while (0)
#define SP_HASH_DEAD_QUARTER(h) ((h)->ho.ndead >= (SP_HROOM(h) + 3) / 4)
void sp_hdead_free(void *owner, sp_HDead *t, sp_int room) {
  sp_nilbits_free(owner, t->odead, room);
  *t = (sp_HDead){0};
}
/* The entries of a dense Hash without its tombstones: keys, values and nil
   bits move down in order, and the index names their new places. No key is
   read: what an entry moves by is the number of tombstones before it, which
   the bitmap and a running count per word of it tell. */
static SP_ALWAYS_INLINE inline void sp_hash_close_up_of(void *owner, void *order, const size_t kz, void *vals, const size_t vz, uint32_t *hs, uint64_t *vnil,
                                                        void *ix, sp_int len, sp_HDead *t, sp_int cap, sp_int room) {
  sp_int olen = len + t->ndead, j = 0;
  const uint64_t *dead = t->odead;
#ifdef SP_GC_TAIL
  /* as in sp_hord_compact */
  if (sp_gc_tail_at(owner)->obj == owner) sp_gc_wb(owner);
#endif
  sp_hash_iter_relocate(owner, sp_hord_compact_next, &(sp_hord_move){dead, olen});
  sp_int few[64], *before = few;
  size_t words = sp_nilbits_words(olen);
  if (words > sizeof few / sizeof *few) {
    before = (sp_int *)sp_pl_alloc(words * sizeof *before);
    if (!before) sp_oom_die();
  }
  for (size_t w = 0, n = 0; w < words; w++) { before[w] = (sp_int)n; n += (size_t)SP_POPCOUNT64(dead[w]); }
  char *o = (char *)order, *v = (char *)vals;
  for (sp_int i = 0; i < olen; i++) {
    if (sp_nilbit_get(dead, i)) continue;
    if (j != i) {
      memcpy(o + (size_t)j * kz, o + (size_t)i * kz, kz);
      memcpy(v + (size_t)j * vz, v + (size_t)i * vz, vz);
      if (hs) hs[j] = hs[i];
      if (vnil) { if (sp_nilbit_get(vnil, i)) sp_nilbit_set(vnil, j); else sp_nilbit_clr(vnil, j); }
    }
    j++;
  }
  if (vnil) for (; j < olen; j++) sp_nilbit_clr(vnil, j);
  for (sp_int x = 0; x < cap; x++) {
    uint64_t w = sp_hix_get(ix, cap, x);
    if (!w) continue;
    sp_int p = sp_hix_place(cap, w);
    size_t b = (size_t)p >> 6;
    uint64_t low = dead[b] & (((uint64_t)1 << (p & 63)) - 1);
    sp_hix_store(ix, cap, x, w - (uint64_t)(before[b] + (sp_int)SP_POPCOUNT64(low)));
  }
  if (before != few) sp_pl_free(before);
  sp_hdead_free(owner, t, room);
}
static void sp_hash_close_up(void *owner, void *order, void *vals, uint64_t *vnil, void *ix, sp_int len, sp_HDead *t, sp_int cap) {
  sp_hash_close_up_of(owner, order, sizeof(sp_int), vals, sizeof(sp_int), NULL, vnil, ix, len, t, cap, SP_HIX_ROOM(cap));
}
/* ... of boxed values */
static void sp_hash_close_up_vals(void *owner, void *order, void *vals, uint64_t *vnil, void *ix, sp_int len, sp_HDead *t, sp_int cap) {
  sp_hash_close_up_of(owner, order, sizeof(sp_int), vals, sizeof(sp_RbVal), NULL, vnil, ix, len, t, cap, SP_HIX_ROOM(cap));
}
/* The same for a Hash of boxed keys and values, which stores its keys'
   hashes in hs. A small one has no index: cap, the slots of that, is 0. */
void sp_hash_close_up_boxed(void *owner, sp_RbVal *keys, sp_RbVal *vals, uint32_t *hs, void *ix, sp_int len, sp_HDead *t, sp_int cap, sp_int room) {
  sp_hash_close_up_of(owner, keys, sizeof(sp_RbVal), vals, sizeof(sp_RbVal), hs, NULL, ix, len, t, cap, room);
}
#define SP_HASH_DEFINE_CLOSE(T, KK) \
  void T##_compact(T *h) { \
    (sizeof *h->vals == sizeof(sp_int) ? sp_hash_close_up : sp_hash_close_up_vals)(h, h->order, h->vals, h->vnil, h->index, h->len, &h->ho, h->cap); \
  } \
  static inline void T##_close(T *h) { T##_compact(h); } \
  static inline void T##_leave_place(T *h, sp_int p, sp_int num) { \
    (void)num; \
    h->order[p] = 0; \
    memset(&h->vals[p], 0, sizeof h->vals[p]); \
    if (h->vnil) sp_nilbit_clr(h->vnil, p); \
    sp_hord_kill(h, &h->ho, p, SP_HOLEN(h), SP_HROOM(h)); \
    h->len--; \
    SP_HORD_TRIM(h); \
  }
#endif

/* ---- Integer-valued typed hashes (sp_StrIntHash, sp_IntIntHash) ----
   Carry `default_nil` (TRUE for {} / {k=>v}, FALSE for Hash.new(N), #801)
   and a lazy `vnil` nil-value bitmap (D3b-ii). */
#define SP_HASH_INT_DEFAULTS(d, s) ((d)->default_v = (s)->default_v, (d)->default_nil = (s)->default_nil)
#define SP_HASH_INT_DEFAULTS_NONE(d) ((d)->default_v = 0, (d)->default_nil = TRUE)
#define SP_HASH_STR_DEFAULTS(d, s) ((d)->default_v = (s)->default_v)
#define SP_HASH_STR_DEFAULTS_NONE(d) ((d)->default_v = NULL)
#define SP_HASH_DEFAULT_NONE(DEFAULTS, h) DEFAULTS##_NONE(h)

#define SP_HASH_DEFINE_INT_VAL(T, KK, SCAN, WB) \
  SP_HASH_DEFINE_DENSE(T, KK, sp_int, SCAN, WB, SP_HASH_INT_DEFAULTS) \
  static inline sp_oint T##_at(const T *h, sp_int p) { \
    return SP_HV_NIL(h, p) ? sp_oint_nil() : sp_oint_of(h->vals[p]); \
  } \
  T *T##_new_with_default(sp_int d) { \
    T *h = T##_new(); \
    h->default_v = d; \
    h->default_nil = FALSE; \
    return h; \
  } \
  sp_int T##_get(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("[]"); \
    sp_int p = T##_slot(h, k); \
    if (p < 0) return h->default_v; \
    if (SP_HV_NIL(h, p)) sp_raise_hash_nil_value(); \
    return h->vals[p]; \
  } \
  sp_oint T##_vget(T *h, SP_HK_##KK##_TYPE k) { \
    sp_int p = T##_slot(h, k); \
    return p < 0 ? sp_oint_nil() : T##_at(h, p); \
  } \
  /* Hash#slice's one-key copy: one probe, and the matched entry's value goes
     into dst (its nil included) under the key. Probing twice -- has_key,
     then get -- lets a mutable String key move between the two probes and
     stores the moved key against the matched value. */ \
  void T##_slice_into(T *dst, T *src, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!src)) sp_nil_recv("slice"); \
    SP_GC_ROOT(dst); \
    SP_GC_ROOT(src); \
    SP_HK_##KK##_ROOT(k); \
    k = SP_HK_##KK##_SLICE_SNAP(k); \
    sp_int p = T##_slot(src, k); \
    if (p >= 0) T##_oset(dst, k, T##_at(src, p)); \
  } \
  sp_oint T##_oget(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("[]"); \
    sp_int p = T##_slot(h, k); \
    if (p >= 0) return T##_at(h, p); \
    return h->default_nil ? sp_oint_nil() : sp_oint_of(h->default_v); \
  } \
  sp_oint T##_fetch_or(T *h, SP_HK_##KK##_TYPE k, sp_oint d) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("fetch"); \
    sp_int p = T##_slot(h, k); \
    return p >= 0 ? T##_at(h, p) : d; \
  } \
  sp_bool T##_try_get(T *h, SP_HK_##KK##_TYPE k, sp_int *out) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("fetch"); \
    sp_int p = T##_slot(h, k); \
    if (p < 0) return FALSE; \
    if (SP_HV_NIL(h, p)) sp_raise_hash_nil_value(); \
    *out = h->vals[p]; \
    return TRUE; \
  } \
  sp_bool T##_try_vget(T *h, SP_HK_##KK##_TYPE k, sp_oint *out) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("fetch"); \
    sp_int p = T##_slot(h, k); \
    if (p < 0) return FALSE; \
    *out = T##_at(h, p); \
    return TRUE; \
  } \
  sp_int T##_opw_slot(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("[]"); \
    return T##_slot(h, k); \
  } \
  static SP_NOINLINE void T##_store(T *h, SP_HK_##KK##_TYPE k, sp_int v, int isnil) { \
    SP_GC_ROOT(h); \
    SP_HK_##KK##_ROOT(k); \
    SP_HK_##KK##_CHECK_KEY(k); \
    SP_HK_##KK##_ISET_WB(h); \
    uint64_t hv; \
    sp_int p, at; \
    for (;;) { \
      /* Frozenness is snapshotted before the hash: a key frozen at the
         snapshot cannot move under the probe, where a key that freezes
         mid-probe (an ABA write and back) must still re-walk the chain
         the first probe compared against its moving bytes. */ \
      sp_bool kf = SP_HK_##KK##_IS_FROZEN(k); \
      hv = SP_HK_##KK##_HASH_VAL(k); \
      p = T##_find(h, k, hv, &at); \
      if (p >= 0) break; \
      sp_hash_iter_check_add(h); \
      if (kf) break; \
      SP_HK_##KK##_OWN_KEY_SET(h, k); \
      /* a mutation that raced the key copy moved its hash off the probed
         chain: probe again with the copy's own hash. The probe above
         compared the pre-copy bytes, so a copy under the same hash
         re-walks the chain before it is stored. */ \
      if (SP_HK_##KK##_HASH_VAL(k) != hv) continue; \
      p = T##_find(h, k, hv, &at); \
      break; \
    } \
    if (p < 0) { \
      T##_room(h, hv, &at); \
      SP_HK_##KK##_IAPPEND_WB(T, h); \
      p = T##_append(h, k, hv, at, v); \
      if (!isnil) return; \
    } else h->vals[p] = v; \
    SP_HV_NIL_PUT(h, p, isnil); \
  } \
  /* A key that is there takes the value with no root and no barrier. */ \
  void T##_set(T *h, SP_HK_##KK##_TYPE k, sp_int v) { \
    if (!SP_HK_##KK##_NONE(k)) { \
      sp_int p = T##_slot(h, k); \
      if (p >= 0) { \
        h->vals[p] = v; \
        if (SP_UNLIKELY(h->vnil != NULL)) sp_nilbit_clr(h->vnil, p); \
        return; \
      } \
    } \
    T##_store(h, k, v, 0); \
  } \
  void T##_set_nil(T *h, SP_HK_##KK##_TYPE k) { T##_store(h, k, 0, 1); } \
  sp_bool T##_has_value(T *h, sp_int v) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("value?"); \
    for SP_HEACH(h, i) \
      if (h->vals[i] == v && !SP_HV_NIL(h, i)) return TRUE; \
    return FALSE; \
  } \
  sp_bool T##_has_nil_value(T *h) { return h && T##_any_nil(h); } \
  sp_oint T##_delete_o(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("delete"); \
    uint64_t hv = SP_HK_##KK##_HASH_VAL(k); \
    sp_int at, p = T##_find(h, k, hv, &at); \
    if (p < 0) return sp_oint_nil(); \
    sp_oint removed = T##_at(h, p); \
    T##_drop(h, at, p); \
    return removed; \
  } \
  void T##_delete(T *h, SP_HK_##KK##_TYPE k) { \
    (void)T##_delete_o(h, k); \
  } \
  sp_IntArray *T##_values(T *h) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("values"); \
    SP_GC_ROOT(h); \
    SP_HDENSE(h); \
    sp_IntArray *a = sp_IntArray_new_cap(h->len); \
    if (h->len == 0) return a; \
    memcpy(a->data, h->vals, (size_t)h->len * sizeof(sp_int)); \
    if (SP_UNLIKELY(h->vnil != NULL)) { \
      for (sp_int i = 0; i < h->len; i++) { \
        if (!sp_nilbit_get(h->vnil, i)) continue; \
        if (!a->nilbits) SP_NILBITS_NEW_A(a); \
        SP_NILBIT_SET_A(a, i); \
      } \
    } \
    a->len = h->len; \
    return a; \
  } \
  T *T##_replace(T *h, T *o) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("replace"); \
    if (h != o) T##_take_entries(h, o); \
    return h; \
  } \
  void T##_update(T *a, T *b) { \
    if (SP_UNLIKELY(!a)) sp_nil_recv("update"); \
    T##_update_entries(a, b); \
  } \
  void T##_clear(T *h) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("clear"); \
    SP_HDENSE(h); \
    T##_empty(h); \
  } \
  sp_bool T##_eq(T *a, T *b) { \
    if (a == b) return TRUE; \
    if (!a || !b || a->len != b->len) return FALSE; \
    for SP_HEACH(a, i) { \
      sp_int bi = T##_slot(b, a->order[i]); \
      if (bi < 0) return FALSE; \
      int an = SP_HV_NIL(a, i), bn = SP_HV_NIL(b, bi); \
      if (an != bn || (!an && a->vals[i] != b->vals[bi])) return FALSE; \
    } \
    return TRUE; \
  }

/* ---- String-valued typed hashes (sp_StrStrHash, sp_IntStrHash) ---- */

#define SP_HASH_DEFINE_STR_VAL(T, KK, SCAN, IS_ENV, ENV_SET, ENV_DEL, ENV_CLR) \
  SP_HASH_DEFINE_DENSE(T, KK, sp_strelem, SCAN, SP_HWB_PTR, SP_HASH_STR_DEFAULTS) \
  T *T##_new_with_default_e(sp_strelem d) { \
    SP_GC_ROOT(d); \
    T *h = T##_new(); \
    h->default_v = d; \
    return h; \
  } \
  sp_strelem T##_get_e(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("[]"); \
    sp_int p = T##_slot(h, k); \
    return p >= 0 ? h->vals[p] : h->default_v; \
  } \
  /* Hash#slice's one-key copy, as the Integer-valued one: one probe, the
     matched entry's value under the key. */ \
  void T##_slice_into(T *dst, T *src, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!src)) sp_nil_recv("slice"); \
    SP_GC_ROOT(dst); \
    SP_GC_ROOT(src); \
    SP_HK_##KK##_ROOT(k); \
    k = SP_HK_##KK##_SLICE_SNAP(k); \
    sp_int p = T##_slot(src, k); \
    if (p < 0) return; \
    sp_strelem v = src->vals[p]; \
    SP_GC_ROOT(v); \
    T##_set_e(dst, k, v); \
  } \
  const char *T##_fetch_or(T *h, SP_HK_##KK##_TYPE k, const char *d) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("fetch"); \
    sp_int p = T##_slot(h, k); \
    return p >= 0 ? SP_SEB(h->vals[p]) : d; \
  } \
  sp_bool T##_try_get_e(T *h, SP_HK_##KK##_TYPE k, sp_strelem *out) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("fetch"); \
    sp_int p = T##_slot(h, k); \
    if (p < 0) return FALSE; \
    *out = h->vals[p]; \
    return TRUE; \
  } \
  SP_HASH_FLAT void T##_set_e(T *h, SP_HK_##KK##_TYPE k, sp_strelem v) { \
    SP_GC_ROOT(h); \
    SP_HK_##KK##_ROOT(k); \
    SP_GC_ROOT(v); \
    SP_HK_##KK##_CHECK_KEY(k); \
    ENV_SET(h, k, v); \
    SP_HASH_ESET_WB(h); \
    uint64_t hv; \
    sp_int p, at; \
    for (;;) { \
      sp_bool kf = SP_HK_##KK##_IS_FROZEN(k); \
      hv = SP_HK_##KK##_HASH_VAL(k); \
      p = T##_find(h, k, hv, &at); \
      if (p >= 0) break; \
      sp_hash_iter_check_add(h); \
      if (kf) break; \
      SP_HK_##KK##_OWN_KEY_SET(h, k); \
      if (SP_HK_##KK##_HASH_VAL(k) != hv) continue; \
      p = T##_find(h, k, hv, &at); \
      break; \
    } \
    if (p >= 0) { \
      SP_HASH_EOVER_WB(h); \
      h->vals[p] = v; \
      return; \
    } \
    T##_room(h, hv, &at); \
    SP_HTAIL_APPEND_WB(T, h); \
    (void)T##_append(h, k, hv, at, v); \
  } \
  sp_bool T##_has_value_e(T *h, sp_strelem value) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("value?"); \
    const char *needle = SP_SEB(value); \
    for SP_HEACH(h, i) \
      if (h->vals[i] == value || sp_str_eq(SP_SEB(h->vals[i]), needle)) return TRUE; \
    return FALSE; \
  } \
  sp_strelem T##_delete_e(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("delete"); \
    SP_GC_ROOT(h); \
    SP_HK_##KK##_ROOT(k); \
    ENV_DEL(h, k); \
    uint64_t hv = SP_HK_##KK##_HASH_VAL(k); \
    sp_int at, p = T##_find(h, k, hv, &at); \
    if (p < 0) return NULL; \
    sp_strelem removed = h->vals[p]; \
    T##_drop(h, at, p); \
    return removed; \
  } \
  void T##_delete(T *h, SP_HK_##KK##_TYPE k) { \
    (void)T##_delete_e(h, k); \
  } \
  sp_StrArray *T##_values(T *h) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("values"); \
    SP_GC_ROOT(h); \
    SP_HDENSE(h); \
    sp_StrArray *a = sp_hash_str_arr_new_cap(h->len); \
    if (h->len == 0) return a; \
    memcpy(a->data, h->vals, (size_t)h->len * sizeof(sp_strelem)); \
    a->len = h->len; \
    return a; \
  } \
  T *T##_replace(T *h, T *o) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("replace"); \
    if (h == o) return h; \
    if (SP_UNLIKELY(IS_ENV(h))) { \
      SP_GC_ROOT(h); \
      SP_GC_ROOT(o); \
      SP_HDENSE(h); \
      T##_empty(h); \
      if (o) { \
        SP_HDENSE(o); \
        for (sp_int i = 0; i < o->len; i++) T##_set_e(h, o->order[i], o->vals[i]); \
      } \
      return h; \
    } \
    T##_take_entries(h, o); \
    return h; \
  } \
  void T##_update(T *a, T *b) { \
    if (SP_UNLIKELY(!a)) sp_nil_recv("update"); \
    if (SP_UNLIKELY(IS_ENV(a)) && b && a != b) { \
      SP_GC_ROOT(a); \
      SP_GC_ROOT(b); \
      SP_HDENSE(b); \
      for (sp_int i = 0; i < b->len; i++) T##_set_e(a, b->order[i], b->vals[i]); \
      return; \
    } \
    T##_update_entries(a, b); \
  } \
  void T##_clear(T *h) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("clear"); \
    SP_HDENSE(h); \
    ENV_CLR(h); \
    T##_empty(h); \
  } \
  sp_bool T##_eq(T *a, T *b) { \
    if (a == b) return TRUE; \
    if (!a || !b || a->len != b->len) return FALSE; \
    for SP_HEACH(a, i) { \
      sp_int bi = T##_slot(b, a->order[i]); \
      if (bi < 0) return FALSE; \
      if (a->vals[i] != b->vals[bi] && !sp_str_eq(SP_SEB(a->vals[i]), SP_SEB(b->vals[bi]))) return FALSE; \
    } \
    return TRUE; \
  }

/* TO_A's value of the entry at place i */
#define SP_HASH_DEFINE_TO_A(T, KK, BOX_V) \
  sp_PolyArray *T##_to_a(T *h) { \
    SP_GC_ROOT(h); \
    if (h) SP_HDENSE(h); \
    sp_int n = h ? h->len : 0; \
    sp_PolyArray *r = sp_PolyArray_new_cap(n); \
    SP_GC_ROOT(r); \
    sp_RbVal kv = sp_box_nil(); \
    SP_GC_ROOT_RBVAL(kv); \
    sp_RbVal vv = sp_box_nil(); \
    SP_GC_ROOT_RBVAL(vv); \
    for (sp_int i = 0; i < n; i++) { \
      kv = SP_HK_##KK##_BOX(h->order[i]); \
      vv = BOX_V(h, i); \
      sp_PolyArray *p = sp_PolyArray_new_cap(2); \
      p->data[0] = kv; \
      p->data[1] = vv; \
      p->len = 2; \
      sp_gc_wb((void *)r); \
      r->data[i] = sp_box_poly_array(p); \
      r->len = i + 1; \
    } \
    return r; \
  }

/* ---- 1. sp_StrIntHash ---- */

/* The keys and the values of the live entries from place `from` on; a
   tombstone holds neither (its key and value are 0). */
#define SP_HASH_MARK_FROM(h, from, AHEAD, MARK) \
  do { \
    sp_int _mi = (from), _mn = SP_HOLEN(h); \
    if (_mn - _mi >= SP_HSCAN_MIN_CAP / 2) \
      for (; _mi < _mn - SP_HSCAN_AHEAD; _mi++) { AHEAD(h, _mi + SP_HSCAN_AHEAD); MARK(h, _mi); } \
    for (; _mi < _mn; _mi++) MARK(h, _mi); \
  } while (0)
#define SP_HMARK_KEY(h, i)       do { if ((h)->order[i]) sp_mark_string((h)->order[i]); } while (0)
#define SP_HMARK_VAL(h, i)       sp_strelem_mark((h)->vals[i])
#define SP_HMARK_KEY_VAL(h, i)   do { SP_HMARK_KEY(h, i); SP_HMARK_VAL(h, i); } while (0)
#define SP_HAHEAD_KEY(h, i)      sp_hscan_ahead_key((h)->order[i])
#define SP_HAHEAD_VAL(h, i)      sp_hscan_ahead_val((h)->vals[i])
#define SP_HAHEAD_KEY_VAL(h, i)  do { SP_HAHEAD_KEY(h, i); SP_HAHEAD_VAL(h, i); } while (0)

void sp_StrIntHash_scan(void *p) {
  sp_StrIntHash *h = (sp_StrIntHash *)p;
  SP_HASH_MARK_FROM(h, 0, SP_HAHEAD_KEY, SP_HMARK_KEY);
}

#ifdef SP_GC_TAIL
/* What a minor collection marks of a Hash on the tail list: the entries at
   the places from `from` on. */
static void sp_StrIntHash_scan_tail(void *p, sp_int from) {
  sp_StrIntHash *h = (sp_StrIntHash *)p;
  SP_HASH_MARK_FROM(h, from, SP_HAHEAD_KEY, SP_HMARK_KEY);
}
#endif

SP_HASH_DEFINE_INT_VAL(sp_StrIntHash, STR, sp_StrIntHash_scan, SP_HWB_PTR)

/* Hash#to_proc lookup fn -- cap is the hash, args[0] the string key. */
sp_int sp_StrIntHash_proc_fn(void *cap, sp_int argc, sp_int *args) {
  if (argc < 1) return 0;
  return sp_StrIntHash_get((sp_StrIntHash *)cap, (const char *)(uintptr_t)args[0]);
}

/* ---- 2. sp_StrStrHash (with ENV write-through hook) ---- */

/* ENV's snapshot as a value (sp_env_value) is told by its finalizer: a
   String stored into it is a frozen copy, as ENV keeps */
static void sp_StrStrHash_env_fin(void *p) { sp_StrStrHash_fin(p); }
/* (lib/sp_cold.c: a marked snapshot's stores go on to the environment) */
void sp_env_write_through(const char *k, const char *v);
void sp_env_clear_through(void);
static int sp_StrStrHash_is_env(sp_StrStrHash *h) {
  return h && ((sp_gc_hdr *)((char *)h - sizeof(sp_gc_hdr)))->finalize == sp_StrStrHash_env_fin;
}
int sp_StrStrHash_env_p(sp_StrStrHash *h) { return sp_StrStrHash_is_env(h); }
void sp_StrStrHash_mark_env(sp_StrStrHash *h) {
  if (h) ((sp_gc_hdr *)((char *)h - sizeof(sp_gc_hdr)))->finalize = sp_StrStrHash_env_fin;
}
static sp_strelem sp_StrStrHash_env_copy(sp_strelem v) {
  sp_String *c = sp_String_new_inline_len(v->data, v->len);
  if (v->binary) { c->binary = 1; c->enc = v->enc; sp_fd_publish(c); }
  return sp_String_freeze(c);
}

void sp_StrStrHash_scan(void *p) {
  sp_StrStrHash *h = (sp_StrStrHash *)p;
  SP_HASH_MARK_FROM(h, 0, SP_HAHEAD_KEY_VAL, SP_HMARK_KEY_VAL);
  if (h->default_v) sp_strelem_mark(h->default_v);
}

#define SP_STRSTR_ENV_SET(h, k, v) \
  do { \
    if (SP_UNLIKELY(sp_StrStrHash_is_env(h))) { \
      if (v) (v) = sp_StrStrHash_env_copy(v); \
      sp_env_write_through((k), (v) ? SP_SEB(v) : NULL); \
    } \
  } while (0)
#define SP_STRSTR_ENV_DEL(h, k) \
  do { if (SP_UNLIKELY(sp_StrStrHash_is_env(h))) sp_env_write_through((k), NULL); } while (0)
#define SP_STRSTR_ENV_CLR(h) \
  do { \
    if (SP_UNLIKELY(sp_StrStrHash_is_env(h))) { \
      SP_GC_ROOT(h); \
      sp_env_clear_through(); \
    } \
  } while (0)

#define SP_NO_ENV_SET(h, k, v) ((void)0)
#define SP_NO_ENV_DEL(h, k)    ((void)0)
#define SP_NO_ENV_CLR(h)       ((void)0)

#define SP_STRSTR_IS_ENV(h)    sp_StrStrHash_is_env(h)
#define SP_NO_IS_ENV(h)        0

#ifdef SP_GC_TAIL
static void sp_StrStrHash_scan_tail(void *p, sp_int from) {
  sp_StrStrHash *h = (sp_StrStrHash *)p;
  SP_HASH_MARK_FROM(h, from, SP_HAHEAD_KEY_VAL, SP_HMARK_KEY_VAL);
}
#endif

SP_HASH_DEFINE_STR_VAL(sp_StrStrHash, STR, sp_StrStrHash_scan, SP_STRSTR_IS_ENV,
                       SP_STRSTR_ENV_SET, SP_STRSTR_ENV_DEL, SP_STRSTR_ENV_CLR)

sp_StrStrHash *sp_StrStrHash_invert(sp_StrStrHash *h) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("invert");
  SP_GC_ROOT(h);
  SP_HDENSE(h);
  sp_StrStrHash *r = sp_StrStrHash_new_cap(h->len);
  SP_GC_ROOT(r);
  /* (a set copies a value that is still mutable, and refuses a nil one) */
  for (sp_int i = 0; i < h->len; i++) {
    sp_strelem nv = sp_String_key_handle(h->order[i]);
    sp_StrStrHash_set_e(r, SP_SEB(h->vals[i]), nv);
  }
  return r;
}

/* ---- 3. sp_IntStrHash ---- */

void sp_IntStrHash_scan(void *p) {
  sp_IntStrHash *h = (sp_IntStrHash *)p;
  SP_HASH_MARK_FROM(h, 0, SP_HAHEAD_VAL, SP_HMARK_VAL);
  if (h->default_v) sp_strelem_mark(h->default_v);
}

#ifdef SP_GC_TAIL
static void sp_IntStrHash_scan_tail(void *p, sp_int from) {
  sp_IntStrHash *h = (sp_IntStrHash *)p;
  SP_HASH_MARK_FROM(h, from, SP_HAHEAD_VAL, SP_HMARK_VAL);
}
#endif

SP_HASH_DEFINE_STR_VAL(sp_IntStrHash, INT, sp_IntStrHash_scan, SP_NO_IS_ENV,
                       SP_NO_ENV_SET, SP_NO_ENV_DEL, SP_NO_ENV_CLR)

/* ---- 4. sp_IntIntHash ---- */

SP_HASH_DEFINE_INT_VAL(sp_IntIntHash, INT, NULL, SP_HWB_NONE)

/* ---- inspect & to_a ---- */

const char *sp_StrIntHash_inspect(sp_StrIntHash *h) {
  SP_GC_ROOT(h);
  return h ? sp_inspect_container(sp_box_obj(h, SP_BUILTIN_STR_INT_HASH)) : SPL("nil");
}
const char *sp_StrStrHash_inspect(sp_StrStrHash *h) {
  SP_GC_ROOT(h);
  return h ? sp_inspect_container(sp_box_obj(h, SP_BUILTIN_STR_STR_HASH)) : SPL("nil");
}
const char *sp_IntStrHash_inspect(sp_IntStrHash *h) {
  SP_GC_ROOT(h);
  return h ? sp_inspect_container(sp_box_obj(h, SP_BUILTIN_INT_STR_HASH)) : SPL("nil");
}
const char *sp_IntIntHash_inspect(sp_IntIntHash *h) {
  SP_GC_ROOT(h);
  if (!h) return SPL("nil");
  SP_HDENSE(h);
  sp_int n = h->len;
  if (n == 0) {
    char *r = sp_str_alloc(2);
    r[0] = '{';
    r[1] = '}';
    (((sp_str_hdr *)(r - 1)) - 1)->size |= SP_STR_SIZE_ASCII7;
    return r;
  }
  /* Small hashes (<= 10 entries: max 2 + 10*44 + 9*2 = 460 bytes) format on
     the stack; larger hashes format into a single pre-sized payload buffer. */
  char sbuf[512];
  char *buf;
  size_t cap;
  if (n <= 10) {
    buf = sbuf;
    cap = sizeof(sbuf);
  } else {
    if ((size_t)n > (SIZE_MAX - 64) / 16) sp_oom_die();
    cap = (size_t)n * 16 + 64;
    buf = (char *)sp_pl_alloc(cap);
    if (!buf) sp_oom_die();
  }
  char *p = buf;
  *p++ = '{';
  uint64_t *vn = h->vnil;
  for (sp_int i = 0; i < n; i++) {
    /* Each entry writes at most 2 (", ") + 20 (key) + 4 (" => ") + 20 (val) = 46 bytes,
       plus 1 byte for the closing '}'. */
    if (SP_UNLIKELY(cap - (size_t)(p - buf) < 48)) {
      size_t used = (size_t)(p - buf);
      size_t ncap = cap <= SIZE_MAX / 2 ? cap * 2 : (used <= SIZE_MAX - 64 ? used + 64 : SIZE_MAX);
      if (ncap - used < 48) { sp_pl_free(buf); sp_oom_die(); }
      char *nb = (char *)sp_pl_realloc(buf, ncap);
      if (!nb) { sp_pl_free(buf); sp_oom_die(); }
      buf = nb;
      p = buf + used;
      cap = ncap;
    }
    if (i > 0) {
      *p++ = ',';
      *p++ = ' ';
    }
    sp_int k = h->order[i];
    p = sp_w_int(p, k);
    memcpy(p, " => ", 4);
    p += 4;
    if (SP_UNLIKELY(vn != NULL) && sp_nilbit_get(vn, i)) {
      memcpy(p, "nil", 3);
      p += 3;
    } else {
      p = sp_w_int(p, h->vals[i]);
    }
  }
  *p++ = '}';
  size_t len = (size_t)(p - buf);
  char *r = sp_str_alloc(len);
  memcpy(r, buf, len);
  if (buf != sbuf) sp_pl_free(buf);
  (((sp_str_hdr *)(r - 1)) - 1)->size |= SP_STR_SIZE_ASCII7;
  return r;
}

#define SP_HASH_BOX_INT_AT(h, i) (SP_HV_NIL(h, i) ? sp_box_nil() : sp_box_int((h)->vals[i]))
#define SP_HASH_BOX_STR_AT(h, i) SP_SEBOX((h)->vals[i])
/* ---- sp_StrPolyHash (boxed values; the rest is in lib/sp_poly_cold.c) ---- */

#define SP_HASH_POLY_DEFAULTS(d, s) ((d)->default_v = (s)->default_v, (d)->dproc = (s)->dproc, (d)->dproc_self = (s)->dproc_self)
#define SP_HASH_POLY_DEFAULTS_NONE(d) ((d)->default_v = sp_box_nil(), (d)->dproc = NULL, (d)->dproc_self = NULL)
#define SP_HMARK_KEY_BOX(h, i)   do { SP_HMARK_KEY(h, i); sp_mark_rbval((h)->vals[i]); } while (0)
#define SP_HAHEAD_KEY_BOX(h, i)  do { SP_HAHEAD_KEY(h, i); sp_hscan_ahead_rbval((h)->vals[i]); } while (0)
void sp_StrPolyHash_scan(void *p) {
  sp_StrPolyHash *h = (sp_StrPolyHash *)p;
  SP_HASH_MARK_FROM(h, 0, SP_HAHEAD_KEY_BOX, SP_HMARK_KEY_BOX);
  sp_mark_rbval(h->default_v);
  if (h->dproc_self) sp_gc_mark(h->dproc_self);
}
#ifdef SP_GC_TAIL
static void sp_StrPolyHash_scan_tail(void *p, sp_int from) {
  sp_StrPolyHash *h = (sp_StrPolyHash *)p;
  SP_HASH_MARK_FROM(h, from, SP_HAHEAD_KEY_BOX, SP_HMARK_KEY_BOX);
}
#endif

SP_HASH_DEFINE_DENSE(sp_StrPolyHash, STR, sp_RbVal, sp_StrPolyHash_scan, SP_HWB_PTR, SP_HASH_POLY_DEFAULTS)

/* the two calls of sp_StrPolyHash_look (lib/spinel_rt.h) */
sp_int sp_StrPolyHash_look_big(sp_StrPolyHash *h, const char *k) { return sp_StrPolyHash_slot(h, k); }
sp_int sp_StrPolyHash_look_rest(const sp_StrPolyHash *h, const char *k, uint64_t hv) { return sp_StrPolyHash_slot_rest(h, k, hv); }
sp_StrPolyHash *sp_StrPolyHash_new_with_default(sp_RbVal d) {
  SP_GC_ROOT_RBVAL(d);
  sp_StrPolyHash *h = sp_StrPolyHash_new();
  h->default_v = d;
  return h;
}
sp_StrPolyHash *sp_StrPolyHash_new_dproc(sp_strpoly_dproc_t fn, void *self) {
  sp_StrPolyHash *h = sp_StrPolyHash_new();
  h->dproc = fn;
  h->dproc_self = self;
  return h;
}
/* A new entry whose key has to be copied, or that the table has no room for */
static SP_NOINLINE void sp_StrPolyHash_set_slow(sp_StrPolyHash *h, const char *k, sp_RbVal v, sp_bool copy) {
  SP_GC_ROOT(h);
  SP_GC_ROOT_STR(k);
  SP_GC_ROOT_RBVAL(v);
  if (copy) SP_HK_STR_OWN_KEY_SET(h, k);
  uint64_t hv = SP_HK_STR_HASH_VAL(k);
  sp_int at, p = sp_StrPolyHash_find(h, k, hv, &at);   /* (a mutation can have raced the copy) */
  if (p >= 0) {
    SP_HASH_EOVER_WB(h);
    h->vals[p] = v;
    return;
  }
  sp_StrPolyHash_room(h, hv, &at);
  SP_HTAIL_APPEND_WB(sp_StrPolyHash, h);
  (void)sp_StrPolyHash_append(h, k, hv, at, v);
}
SP_HASH_FLAT void sp_StrPolyHash_set(sp_StrPolyHash *h, const char *k, sp_RbVal v) {
  SP_HASH_ESET_WB(h);
  SP_HK_STR_CHECK_KEY(k);
  uint64_t hv;
  sp_int p, at;
  sp_bool kf = SP_HK_STR_IS_FROZEN(k);
  hv = SP_HK_STR_HASH_VAL(k);
  p = sp_StrPolyHash_find(h, k, hv, &at);
  if (p < 0) {
    sp_hash_iter_check_add(h);
    if (SP_UNLIKELY(!kf || SP_HNUMBER(h) >= SP_HROOM(h))) {   /* what follows can collect */
      sp_StrPolyHash_set_slow(h, k, v, !kf);
      return;
    }
    SP_HTAIL_APPEND_WB(sp_StrPolyHash, h);
    (void)sp_StrPolyHash_append(h, k, hv, at, v);
    return;
  }
  SP_HASH_EOVER_WB(h);
  h->vals[p] = v;
}
sp_RbVal sp_StrPolyHash_delete_value(sp_StrPolyHash *h, const char *k) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("delete");
  sp_int at, p = sp_StrPolyHash_find(h, k, SP_HK_STR_HASH_VAL(k), &at);
  if (p < 0) return sp_box_nil();
  sp_RbVal removed = h->vals[p];
  sp_StrPolyHash_drop(h, at, p);
  return removed;
}
void sp_StrPolyHash_delete(sp_StrPolyHash *h, const char *k) { (void)sp_StrPolyHash_delete_value(h, k); }
sp_StrPolyHash *sp_StrPolyHash_replace(sp_StrPolyHash *h, sp_StrPolyHash *o) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("replace");
  if (h != o) sp_StrPolyHash_take_entries(h, o);
  return h;
}
void sp_StrPolyHash_update(sp_StrPolyHash *a, sp_StrPolyHash *b) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("update");
  sp_StrPolyHash_update_entries(a, b);
}
void sp_StrPolyHash_clear(sp_StrPolyHash *h) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("clear");
  SP_HDENSE(h);
  sp_StrPolyHash_empty(h);
}

SP_HASH_DEFINE_TO_A(sp_StrIntHash, STR, SP_HASH_BOX_INT_AT)
SP_HASH_DEFINE_TO_A(sp_StrStrHash, STR, SP_HASH_BOX_STR_AT)
SP_HASH_DEFINE_TO_A(sp_IntStrHash, INT, SP_HASH_BOX_STR_AT)
