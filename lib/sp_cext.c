/* Extension values. In direct mode (sp_cext.h) an object's VALUE is its own
 * address and its header names its tag and class; only the kinds with no
 * header to stamp take a canonical handle. Without direct mode every object
 * does. The handle table is weak; arenas and registered VALUE addresses
 * provide the roots. Collection runs under the GC barrier. Extension access
 * is serialized by the CXL. */
#ifdef SP_CEXT
#include "sp_cext.h"
#include "sp_alloc.h"
#include "sp_exc.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

typedef struct sp_cext_handle {
    union {
        sp_RbVal value;
        struct sp_cext_handle *next_free;
    } u;
    size_t pins;
    unsigned marked;
    unsigned in_pinned;
    /* a handle's address is its VALUE: on a 32-bit target the struct is 28 bytes, and a handle
       inside a chunk at an address ending in 0x0c read as a Symbol (SYMBOL_P); 16-byte alignment
       keeps every handle clear of the immediate tags, as malloc's alignment did */
} __attribute__((aligned(16))) sp_cext_handle;

#ifdef SP_CEXT_DIRECT
#define HANDLE_VALUE(h) ((VALUE)(uintptr_t)(h) | SP_CEXT_HANDLE_BIT)
#define VALUE_HANDLE(v) ((sp_cext_handle *)(uintptr_t)((v) & ~SP_CEXT_HANDLE_BIT))
/* a VALUE that names a handle: neither an immediate nor an object's address */
static inline int handle_value_p(VALUE v) { return (v & 7) == 0 && (intptr_t)v < 0; }
static inline int class_value_p(VALUE v) { return (v & 0xff) == SP_CEXT_CLASS_FLAG; }
_Static_assert(sizeof(((sp_gc_hdr *)0)->guard) == 4 && offsetof(sp_gc_hdr, guard) == sizeof(sp_gc_hdr) - 4,
               "the stamp is the three bytes below the header's marker byte");
/* What an extension object's inline accessors read for themselves
 * (include/ruby/spinel_direct.h): each fact there against the type it
 * describes here. A failure means the header no longer describes this
 * runtime: correct it there and take a new SP_CEXT_DIRECT_ABI, so that an
 * object compiled against the old layout does not link. A Float narrower
 * than a double is not what the accessors read; such a runtime defines no
 * ABI symbol, and the recorder compiles extension objects without them. */
#if !SP_USE_FLOAT32
#define LAYOUT_SAME(type, field, layout, name) \
    (offsetof(type, field) == offsetof(struct layout, name) && \
     sizeof(((type *)0)->field) == sizeof(((struct layout *)0)->name))
_Static_assert(sizeof(sp_RbVal) == sizeof(struct sp_cext_rbval_layout) &&
               LAYOUT_SAME(sp_RbVal, tag, sp_cext_rbval_layout, tag) &&
               LAYOUT_SAME(sp_RbVal, cls_id, sp_cext_rbval_layout, cls_id) &&
               LAYOUT_SAME(sp_RbVal, v, sp_cext_rbval_layout, v) &&
               LAYOUT_SAME(sp_RbVal, v.i, sp_cext_rbval_layout, v.i) &&
               LAYOUT_SAME(sp_RbVal, v.b, sp_cext_rbval_layout, v.i) &&
               LAYOUT_SAME(sp_RbVal, v.f, sp_cext_rbval_layout, v.f) &&
               LAYOUT_SAME(sp_RbVal, v.p, sp_cext_rbval_layout, v.p) &&
               _Generic(((sp_RbVal *)0)->v.f, double: 1, default: 0),
               "spinel_direct.h: an Array's element is an sp_RbVal");
_Static_assert(SP_TAG_INT == SP_CEXT_TAG_INT && SP_TAG_FLT == SP_CEXT_TAG_FLT && SP_TAG_BOOL == SP_CEXT_TAG_BOOL &&
               SP_TAG_NIL == SP_CEXT_TAG_NIL && SP_TAG_OBJ == SP_CEXT_TAG_OBJ && SP_TAG_SYM == SP_CEXT_TAG_SYM,
               "spinel_direct.h: the tags of an sp_RbVal");
_Static_assert(SP_BUILTIN_STRBUF == SP_CEXT_CLS_STRING && SP_BUILTIN_POLY_ARRAY == SP_CEXT_CLS_ARRAY &&
               SP_BUILTIN_POLY_POLY_HASH == SP_CEXT_CLS_HASH,
               "spinel_direct.h: the class ids of the shared String, the general Array and the general Hash");
_Static_assert(SP_CEXT_STAMP_STRING == (SP_CEXT_STAMP_OBJ | (((uint32_t)SP_BUILTIN_STRBUF & 0xfffffu) << 4)) &&
               (unsigned)(SP_BUILTIN_STRBUF + 0x80000) < 0x100000u && (unsigned)(SP_BUILTIN_POLY_ARRAY + 0x80000) < 0x100000u &&
               (unsigned)(SP_BUILTIN_POLY_POLY_HASH + 0x80000) < 0x100000u,
               "spinel_direct.h: the stamps of the three are the ones value_of writes");
_Static_assert(LAYOUT_SAME(struct sp_String_s, data, sp_cext_string_layout, data) &&
               LAYOUT_SAME(struct sp_String_s, len, sp_cext_string_layout, len),
               "spinel_direct.h: the head of sp_String");
_Static_assert(offsetof(sp_str_hdr, len) + 13 == sizeof(sp_str_hdr) + 1 && sizeof(((sp_str_hdr *)0)->len) == 4 &&
               SP_STR_LEN_UNSET == SP_CEXT_STR_LEN_UNSET,
               "spinel_direct.h: a String's byte length is the header word 13 bytes before its bytes");
_Static_assert(SP_STR_MARKER_HEAP == 0xfe && SP_STR_MARKER_PAYLOAD == 0xfd && SP_STR_MARKER_FROZEN == 0xf1 &&
               SP_STR_MARKER_STATIC_HDR == 0xfb && SP_STR_MARKER_HEAP_FROZEN == 0xfa && SP_STR_MARKER_RETIRED == 0xf9,
               "spinel_direct.h: the markers of bytes that carry a header (sp_str_marker_has_hdr)");
_Static_assert(LAYOUT_SAME(sp_PolyArray, data, sp_cext_array_layout, data) &&
               LAYOUT_SAME(sp_PolyArray, len, sp_cext_array_layout, len) &&
               sizeof(*((sp_PolyArray *)0)->data) == sizeof(struct sp_cext_rbval_layout),
               "spinel_direct.h: the head of sp_PolyArray");
_Static_assert(sizeof(sp_cext_data) == sizeof(struct sp_cext_data_layout) &&
               LAYOUT_SAME(sp_cext_data, cls_id, sp_cext_data_layout, cls_id) &&
               LAYOUT_SAME(sp_cext_data, cext_data, sp_cext_data_layout, cext_data) &&
               LAYOUT_SAME(sp_cext_data, cext_type, sp_cext_data_layout, cext_type),
               "spinel_direct.h: the prefix of a data object");
#undef LAYOUT_SAME
const int SP_CEXT_DIRECT_ABI_SYMBOL = SP_CEXT_DIRECT_ABI;
#endif
#else
#define HANDLE_VALUE(h) ((VALUE)(uintptr_t)(h))
#define VALUE_HANDLE(v) ((sp_cext_handle *)(uintptr_t)(v))
static inline int handle_value_p(VALUE v) { return !SPECIAL_CONST_P(v); }
#endif

static void *allocate(size_t bytes) {
    void *p = malloc(bytes);
    if (!p) { fputs("spinel: C extension handle allocation failed\n", stderr); abort(); }
    return p;
}

#define HANDLE_CHUNK_SIZE 256
typedef struct sp_cext_handle_chunk {
    struct sp_cext_handle_chunk *next;
    sp_cext_handle items[HANDLE_CHUNK_SIZE];
} sp_cext_handle_chunk;
static sp_cext_handle_chunk *handle_chunks;
static size_t handle_chunk_used = HANDLE_CHUNK_SIZE;
static sp_cext_handle *handle_freelist;

static sp_cext_handle *handle_alloc(void) {
    if (handle_freelist) {
        sp_cext_handle *h = handle_freelist;
        handle_freelist = h->u.next_free;
        return h;
    }
    if (handle_chunk_used == HANDLE_CHUNK_SIZE) {
        sp_cext_handle_chunk *c = allocate(sizeof(*c));
        c->next = handle_chunks;
        handle_chunks = c;
        handle_chunk_used = 0;
    }
    return &handle_chunks->items[handle_chunk_used++];
}
static void handle_free(sp_cext_handle *h) {
    h->u.next_free = handle_freelist;
    handle_freelist = h;
}

static sp_cext_handle **pinned;
static size_t pinned_n, pinned_cap;
static void handle_pin(sp_cext_handle *h) {
    SP_ATOMIC_FETCH_ADD(&h->pins, (size_t)1, __ATOMIC_RELAXED);
    if (!h->in_pinned) {
        if (pinned_n == pinned_cap) {
            size_t n = pinned_cap ? pinned_cap * 2 : 32;
            sp_cext_handle **next = allocate(n * sizeof(*next));
            if (pinned_n) memcpy(next, pinned, pinned_n * sizeof(*next));
            free(pinned); pinned = next; pinned_cap = n;
        }
        h->in_pinned = 1;
        pinned[pinned_n++] = h;
    }
}
static void handle_unpin(sp_cext_handle *h) {
    SP_ATOMIC_FETCH_SUB(&h->pins, (size_t)1, __ATOMIC_RELAXED);
}
static void pinned_remove_slow(sp_cext_handle *h) {
    for (size_t k = 0; k < pinned_n; ++k) {
        if (pinned[k] == h) {
            pinned[k] = pinned[--pinned_n];
            break;
        }
    }
    h->in_pinned = 0;
}
SP_TLS void *sp_cext_current_block;
SP_TLS VALUE sp_cext_errinfo = Qnil;
static void errinfo_root(VALUE value);
void sp_cext_set_errinfo(VALUE value) {
    if (handle_value_p(value)) handle_pin(VALUE_HANDLE(value));
    if (handle_value_p(sp_cext_errinfo)) handle_unpin(VALUE_HANDLE(sp_cext_errinfo));
    sp_cext_errinfo = value;
    errinfo_root(value);
}
int (*sp_cext_data_class_fn)(int);
int (*sp_cext_c_class_fn)(int);
const sp_cext_host *sp_cext_live;
/* set by an interpreter: `rescue Exception` takes a fatal (lib/sp_exc.c) */
int sp_cext_fatal_rescued;
/* The class of an exception that rb_rescue never catches: a host's jump through C frames. */
const char *sp_cext_pass_cls;
static sp_cext_handle **table;
static size_t capacity, count;
#ifdef SP_CEXT_DIRECT
/* A context's arena: the VALUEs C took since its calls were entered, each an
 * object's address (the collector marks it through the registry below) or a
 * pinned handle. A thread starts on the empty one all share, and gets its own
 * at its first pin. */
static sp_cext_arena_blk arena_none;
SP_TLS sp_cext_arena_blk *sp_cext_arena_cur = &arena_none;
SP_TLS size_t sp_cext_arena_depth;
#define arena_depth sp_cext_arena_depth
#define arena_n (sp_cext_arena_cur->n)
static sp_cext_arena_blk *arena_all;
#ifdef SP_THREADS
static char arena_all_busy;
static void arena_all_lock(void) { while (__atomic_test_and_set(&arena_all_busy, __ATOMIC_ACQUIRE)) { } }
static void arena_all_unlock(void) { __atomic_clear(&arena_all_busy, __ATOMIC_RELEASE); }
#else
static void arena_all_lock(void) { }
static void arena_all_unlock(void) { }
#endif
#else
static SP_TLS sp_cext_handle **arena;
static SP_TLS size_t arena_n, arena_cap, arena_depth;
#endif
static VALUE **globals;
static size_t globals_n, globals_cap;
static void install_hooks(void) {
    sp_gc_mark_cext_hook = sp_cext_mark_roots;
    sp_gc_sweep_cext_hook = sp_cext_sweep_handles;
}
static inline void ensure_hooks(void) {
    if (SP_UNLIKELY(!sp_gc_mark_cext_hook)) install_hooks();
}

/* A class known by name is keyed by its characters: the runtime and the program
 * each hold a literal for a builtin name, and the linker may not merge them. */
static uint64_t name_bits(const char *s) {
    uint64_t bits = UINT64_C(0xcbf29ce484222325);
    for (; s && *s; ++s) bits = (bits ^ (unsigned char)*s) * UINT64_C(0x100000001b3);
    return bits;
}
/* and so is an Encoding, which is its name */
static int keyed_by_name(sp_RbVal v) {
    return v.tag == SP_TAG_ENCODING || (v.tag == SP_TAG_CLASS && v.cls_id == SP_CLASS_BY_NAME);
}
static uint64_t payload(sp_RbVal v) {
    uint64_t bits = 0;
    if (keyed_by_name(v)) bits = name_bits(v.v.s);
    else if (v.tag == SP_TAG_FLT) memcpy(&bits, &v.v.f, sizeof(v.v.f));
    else if (v.tag == SP_TAG_INT || v.tag == SP_TAG_SYM ||
             (v.tag == SP_TAG_CLASS && v.cls_id != SP_CLASS_BY_NAME)) bits = (uint64_t)v.v.i;
    else bits = (uintptr_t)v.v.p;
    return bits;
}
static int name_immortal(const char *s) {
    unsigned char tag = s ? (unsigned char)s[-1] : SP_STR_MARKER_STATIC;
    return tag == SP_STR_MARKER_STATIC || tag == SP_STR_MARKER_STATIC_HDR || tag == SP_STR_MARKER_FROZEN;
}
static int same_key(sp_RbVal a, sp_RbVal b, uint64_t bp) {
    if (a.tag != b.tag || a.cls_id != b.cls_id || payload(a) != bp) return 0;
    if (keyed_by_name(a))
        return a.v.s == b.v.s || (a.v.s && b.v.s && !strcmp(a.v.s, b.v.s));
    return 1;
}
static size_t hash_with_payload(sp_RbVal v, uint64_t vp) {
    uint64_t x = vp ^ ((uint64_t)(unsigned)v.tag << 32) ^ (unsigned)v.cls_id;
    x ^= x >> 30; x *= UINT64_C(0xbf58476d1ce4e5b9);
    x ^= x >> 27; x *= UINT64_C(0x94d049bb133111eb);
    return (size_t)(x ^ (x >> 31));
}
static size_t hash(sp_RbVal v) {
    return hash_with_payload(v, payload(v));
}
static size_t slot(sp_RbVal v) {
    uint64_t vp = payload(v);
    size_t mask = capacity - 1;
    size_t i = hash_with_payload(v, vp) & mask;
    while (table[i] && !same_key(table[i]->u.value, v, vp))
        i = (i + 1) & mask;
    return i;
}
static void rehash(size_t n) {
    sp_cext_handle **old = table;
    size_t old_cap = capacity;
    table = allocate(n * sizeof(*table)); memset(table, 0, n * sizeof(*table));
    capacity = n;
    for (size_t i = 0; i < old_cap; ++i)
        if (old[i]) table[slot(old[i]->u.value)] = old[i];
    free(old);
}
static void delete_at(size_t hole) {
    size_t mask = capacity - 1;
    table[hole] = NULL;
    size_t j = (hole + 1) & mask;
    while (table[j]) {
        size_t home = hash(table[j]->u.value) & mask;
        if (((hole - home) & mask) < ((j - home) & mask)) {
            table[hole] = table[j];
            table[j] = NULL;
            hole = j;
        }
        j = (j + 1) & mask;
    }
}
#ifdef SP_CEXT_DIRECT
static sp_cext_arena_blk *arena_own(void) {
    sp_cext_arena_blk *a = sp_cext_arena_cur;
    if (a != &arena_none) return a;
    a = allocate(sizeof(*a)); memset(a, 0, sizeof(*a)); a->errinfo = Qnil;
    arena_all_lock();
    a->next = arena_all; if (arena_all) arena_all->prev = a; arena_all = a;
    arena_all_unlock();
    sp_cext_arena_cur = a;
    return a;
}
static void arena_push(VALUE v) {
    sp_cext_arena_blk *a = arena_own();
    if (a->n == a->cap) {
        size_t n = a->cap ? a->cap * 2 : 32;
        VALUE *next = allocate(n * sizeof(*next));
        if (a->n) memcpy(next, a->entries, a->n * sizeof(*next));
        free(a->entries); a->entries = next; a->cap = n;
    }
    a->entries[a->n++] = v;
}
static void arena_release(sp_cext_arena_blk *a) {
    if (!a || a == &arena_none) return;
    arena_all_lock();
    if (a->prev) a->prev->next = a->next; else arena_all = a->next;
    if (a->next) a->next->prev = a->prev;
    arena_all_unlock();
    free(a->entries); free(a);
}
static void pin(sp_cext_handle *h) {
    if (!arena_depth) return;
    arena_push(HANDLE_VALUE(h)); handle_pin(h);
}
/* an object C took by its address: kept until the call that took it is left */
static void pin_object(VALUE v) {
    if (arena_depth) arena_push(v);
}
static void errinfo_root(VALUE value) {
    VALUE root = sp_cext_direct_value_p(value) ? value : Qnil;
    if (root == Qnil && sp_cext_arena_cur == &arena_none) return;
    arena_own()->errinfo = root;
}
#else
static void pin(sp_cext_handle *h) {
    if (!arena_depth) return;
    if (arena_n == arena_cap) {
        size_t n = arena_cap ? arena_cap * 2 : 32;
        sp_cext_handle **next = allocate(n * sizeof(*next));
        if (arena_n) memcpy(next, arena, arena_n * sizeof(*next));
        free(arena); arena = next; arena_cap = n;
    }
    arena[arena_n++] = h; handle_pin(h);
}
static void errinfo_root(VALUE value) { (void)value; }
#endif
/* keep: the VALUE is one C acquired inside a call, to be held until that call
 * is left; without it the caller holds the value (sp_cext_value_borrowed). A
 * handle is pinned either way: nothing else keeps it in the weak table. */
static VALUE value_of(sp_RbVal v, int keep) {
    if (v.tag == SP_TAG_NIL) return Qnil;
    if (v.tag == SP_TAG_BOOL) return v.v.b ? Qtrue : Qfalse;
    if (v.tag == SP_TAG_INT && v.v.i >= RUBY_FIXNUM_MIN && v.v.i <= RUBY_FIXNUM_MAX)
        return LONG2FIX(v.v.i);
    if (v.tag == SP_TAG_SYM) return ID2SYM(v.v.i);
    /* an interpreter boxes one class in more than one way: its one box first */
    if (v.tag == SP_TAG_CLASS && sp_cext_live) v = sp_cext_live->class_value(v);
    else if (v.tag == SP_TAG_CLASS && v.cls_id == SP_CLASS_BY_NAME) {
        /* a builtin class has one VALUE: rb_cString, rb_obj_class (by name)
           and a String the program passes (by id) are the same class */
        sp_int id = sp_builtin_id_of_name(v.v.s);
        if (id != SP_CLASS_NIL_ID) { v.cls_id = (int)id; v.v.i = id; }
    }
#ifdef SP_CEXT_DIRECT
    if (v.tag == SP_TAG_FLT) { VALUE f; if (sp_cext_flonum_of((double)v.v.f, &f)) return f; }
    if (v.tag == SP_TAG_CLASS && v.cls_id != SP_CLASS_BY_NAME && (sp_int)v.cls_id == v.v.i)
        return ((VALUE)(uint32_t)v.cls_id << 8) | SP_CEXT_CLASS_FLAG;
#endif
    ensure_hooks();
    if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id >= 0 && sp_cext_data_class_fn && sp_cext_data_class_fn(v.cls_id))
        v.cls_id = (int)((sp_cext_data *)v.v.p)->cls_id;
#ifdef SP_CEXT_DIRECT
    if ((v.tag == SP_TAG_OBJ || v.tag == SP_TAG_BIGINT) && sp_cext_direct_obj_p(v)) {
        uint32_t *word = sp_cext_stamp_word(v.v.p);
        uint32_t stamp = sp_cext_stamp_of(v.tag == SP_TAG_OBJ ? SP_CEXT_STAMP_OBJ : SP_CEXT_STAMP_BIGINT, v.cls_id);
        if ((*word & SP_CEXT_STAMP_MASK) != stamp) *word = (*word & ~SP_CEXT_STAMP_MASK) | stamp;
        VALUE direct = (VALUE)(uintptr_t)v.v.p;
        if (keep) pin_object(direct);
        return direct;
    }
#endif
    if (!capacity) rehash(32);
    if ((count + 1) * 2 >= capacity) rehash(capacity * 2);
    size_t i = slot(v);
    if (!table[i]) {
        sp_cext_handle *h = handle_alloc();
        h->u.value = v; h->pins = 0; h->marked = 0; h->in_pinned = 0;
        table[i] = h; ++count;
    } else if (v.tag == SP_TAG_CLASS && v.cls_id == SP_CLASS_BY_NAME && !name_immortal(table[i]->u.value.v.s) && name_immortal(v.v.s)) {
        /* the handle outlives a heap copy of the name once an immortal one names it */
        table[i]->u.value.v.s = v.v.s;
    }
    pin(table[i]);
    return HANDLE_VALUE(table[i]);
}
VALUE sp_cext_value(sp_RbVal v) { return value_of(v, 1); }
VALUE sp_cext_value_lent(sp_RbVal v) { return value_of(v, 0); }
sp_RbVal sp_cext_rbval(VALUE v) {
    sp_RbVal r = {0};
    if (v == Qnil) r.tag = SP_TAG_NIL;
    else if (v == Qtrue || v == Qfalse) { r.tag = SP_TAG_BOOL; r.v.b = v == Qtrue; }
    else if (FIXNUM_P(v)) { r.tag = SP_TAG_INT; r.v.i = FIX2LONG(v); }
    else if (SYMBOL_P(v)) { r.tag = SP_TAG_SYM; r.v.i = SYM2ID(v); }
    else if (v == Qundef) { fputs("spinel: Qundef is not a Ruby value\n", stderr); abort(); }
#ifdef SP_CEXT_DIRECT
    else if ((v & 3) == 2) { r.tag = SP_TAG_FLT; r.v.f = (sp_float)sp_cext_flonum_value(v); }
    else if (class_value_p(v)) { r.tag = SP_TAG_CLASS; r.cls_id = (int)(int32_t)(uint32_t)(v >> 8); r.v.i = r.cls_id; }
    else if (sp_cext_direct_value_p(v)) {
        uint32_t stamp = *sp_cext_stamp_word((void *)(uintptr_t)v) & SP_CEXT_STAMP_MASK;
        if ((stamp & 15) == SP_CEXT_STAMP_OBJ) r.tag = SP_TAG_OBJ;
        else if ((stamp & 15) == SP_CEXT_STAMP_BIGINT) r.tag = SP_TAG_BIGINT;
        else { fputs("spinel: a VALUE that no C extension call was given\n", stderr); abort(); }
        r.cls_id = sp_cext_stamp_cls(stamp); r.v.p = (void *)(uintptr_t)v;
    }
    else if (!handle_value_p(v)) { fputs("spinel: not a VALUE\n", stderr); abort(); }
#endif
    else r = VALUE_HANDLE(v)->u.value;
    return r;
}
sp_cext_arena_mark sp_cext_arena_enter(void) {
    ensure_hooks();
    sp_cext_arena_mark mark = {arena_n, arena_depth, sp_cext_current_block, sp_cext_cxl_depth};
    ++arena_depth;
    return mark;
}
sp_cext_arena_mark sp_cext_arena_snapshot(void) {
    sp_cext_arena_mark mark = {arena_n, arena_depth, sp_cext_current_block, sp_cext_cxl_depth}; return mark;
}
/* ---- RARRAY_PTR ----
 * An Array holds no VALUEs, so the pointer C gets is to a buffer of them: one
 * for an Array and a C call, until that call is left. Asked for again it is
 * the same buffer, filled again only when something ran that may have changed
 * the Array since (turn). What C writes to it is stored in the Array before
 * anything else reads the Array, and at the latest when the call is left:
 * `was` is what both held last. The elements are pinned as all that C takes. */
typedef struct {
    VALUE ary;
    VALUE *at, *was;      /* was: NULL while C only reads */
    long len, cap;        /* len -1: too short now, and C may still read it */
    long next, place;     /* the one before it in its bucket, or -1; where it stands in `written` */
    size_t depth, pin;    /* the call's depth; the Array's place among the pins */
    size_t turn;
} array_view;
struct sp_cext_views {
    array_view *all; long n, cap;     /* in the order they were opened: those of the running call are the last */
    long *buckets, width;             /* the last of each, by its Array, once there are many */
    long *written, writes, room;      /* those that have a `was` */
    size_t turn;
};
SP_TLS struct sp_cext_views *sp_cext_views;
static SP_TLS struct sp_cext_views *views_spare;   /* one that is empty, for the next call that needs one */

static void *grown(void *old, long *cap, long least, size_t size) {
    long n = *cap;
    while (n < least) n = n ? n * 2 : 8;
    void *p = realloc(old, (size_t)n * size);
    if (!p) { fputs("spinel: C extension handle allocation failed\n", stderr); abort(); }
    *cap = n;
    return p;
}
static VALUE *view_buffer(long n) {
    VALUE *p = calloc((size_t)n + 1, sizeof(*p));
    if (!p) { fputs("spinel: C extension handle allocation failed\n", stderr); abort(); }
    return p;
}
static long *view_bucket(struct sp_cext_views *s, VALUE ary) {
    return &s->buckets[hash_with_payload((sp_RbVal){0}, (uint64_t)ary) & (uint64_t)(s->width - 1)];
}
static void views_link(struct sp_cext_views *s, long i) {
    long *bucket = view_bucket(s, s->all[i].ary);
    s->all[i].next = *bucket; *bucket = i;
}
/* the running call's view of the Array */
static array_view *view_of(VALUE ary) {
    struct sp_cext_views *s = sp_cext_views;
    if (!s) return NULL;
    long i = s->width ? *view_bucket(s, ary) : s->n - 1;
    while (i >= 0 && s->all[i].depth >= arena_depth) {
        if (s->all[i].ary == ary && s->all[i].len >= 0) return &s->all[i];
        i = s->width ? s->all[i].next : i - 1;
    }
    return NULL;
}
static array_view *view_open(VALUE ary, long cap) {
    struct sp_cext_views *s = sp_cext_views;
    if (!s) {
        if (!(s = views_spare)) { s = allocate(sizeof(*s)); memset(s, 0, sizeof(*s)); }
        views_spare = NULL; sp_cext_views = s;
    }
    if (s->n == s->cap) s->all = grown(s->all, &s->cap, s->n + 1, sizeof(*s->all));
    const long i = s->n++;
    s->all[i] = (array_view){.ary = ary, .at = view_buffer(cap), .cap = cap, .next = -1,
                             .depth = arena_depth, .pin = arena_n};
    (void)sp_cext_value(sp_cext_rbval(ary));
    if (s->n > 8 && s->n > s->width) {
        s->buckets = grown(s->buckets, &s->width, s->n * 2, sizeof(*s->buckets));
        for (long k = 0; k < s->width; k++) s->buckets[k] = -1;
        for (long k = 0; k < s->n; k++) views_link(s, k);
    } else if (s->width) views_link(s, i);
    return &s->all[i];
}
static void view_close(struct sp_cext_views *s) {
    array_view *v = &s->all[--s->n];
    if (s->width) *view_bucket(s, v->ary) = v->next;
    if (v->was) {
        const long last = s->written[--s->writes];
        s->written[v->place] = last; s->all[last].place = v->place;
    }
    free(v->at); free(v->was);
}
static void views_release(struct sp_cext_views *s) {
    while (s->n) view_close(s);
    free(s->all); free(s->buckets); free(s->written); free(s);
}
/* a general Array; NULL for one that keeps elements of one kind unboxed (sp_cext_ary_get and its kin) */
static sp_PolyArray *general(sp_RbVal ary) {
    return ary.tag == SP_TAG_OBJ && ary.cls_id == SP_BUILTIN_POLY_ARRAY ? ary.v.p : NULL;
}
/* The elements from `from` on as the Array has them. One that is the same is not pinned again. */
static void view_fill(array_view *v, long from) {
    const sp_RbVal ary = sp_cext_rbval(v->ary);
    const sp_PolyArray *a = general(ary);
    for (long i = from; i < v->len; i++) {
        const sp_RbVal e = a ? a->data[i] : sp_cext_ary_get(ary, (sp_int)i);
        if (handle_value_p(v->at[i]) && same_key(VALUE_HANDLE(v->at[i])->u.value, e, payload(e))) continue;
        const VALUE value = value_of(e, 0);
        if (value == v->at[i]) continue;
        v->at[i] = value;
#ifdef SP_CEXT_DIRECT
        if (sp_cext_direct_value_p(value)) pin_object(value);
#endif
    }
    if (v->was) memcpy(v->was + from, v->at + from, (size_t)(v->len - from) * sizeof(*v->at));
}
/* Stores what C wrote, as CRuby has it in a frozen Array too. An Array with elements of one kind raises for one of
 * another; while an exception leaves the call (quiet), it takes only what it can hold. */
static void view_settle(array_view *v, long from, long to, int quiet) {
    if (!v->was || from >= to || !memcmp(v->at + from, v->was + from, (size_t)(to - from) * sizeof(*v->at))) return;
    const sp_RbVal ary = sp_cext_rbval(v->ary);
    sp_PolyArray *a = general(ary);
    const long len = a ? (long)a->len : (long)sp_cext_ary_len(ary);
    if (!a && quiet && sp_cext_frozen(ary)) return;
    for (long i = from; i < to; i++) {
        const sp_RbVal old = sp_cext_rbval(v->was[i]), e = sp_cext_rbval(v->at[i]);
        if (v->at[i] == v->was[i]) continue;
        v->was[i] = v->at[i];
        if (i >= len) continue;
        if (a) { sp_gc_wb(a); a->data[i] = e; }
        else if (!quiet || (e.tag == old.tag && e.cls_id == old.cls_id)) sp_cext_ary_set(ary, (sp_int)i, e);
    }
}
/* (a call that is waiting for another has settled its own when it left C) */
static void views_settle(struct sp_cext_views *s, int quiet) {
    for (long i = 0; i < s->writes; i++) {
        array_view *v = &s->all[s->written[i]];
        if (v->depth >= arena_depth) view_settle(v, 0, v->len, quiet);
    }
}
void sp_cext_views_turn(void) {
    sp_cext_views->turn++;
    views_settle(sp_cext_views, 0);
}
/* rb_ary_entry and rb_ary_store of a loop, for their one element */
void sp_cext_view_read(VALUE ary, long i) {
    array_view *v = view_of(ary);
    if (v && i >= 0 && i < v->len) view_settle(v, i, i + 1, 0);
}
void sp_cext_view_stored(VALUE ary, long i, VALUE item) {
    array_view *v = view_of(ary);
    if (!v || i >= v->len) return;
    v->at[i] = item;
    if (v->was) v->was[i] = item;
    if (!general(sp_cext_rbval(ary))) v->turn = sp_cext_views->turn - 1;   /* (a Float for an Integer, say) */
}
VALUE *sp_cext_array_view(VALUE ary, int writes) {
    if (sp_cext_live || !arena_depth) return NULL;
    const long len = sp_cext_array_len(ary);
    array_view *v = view_of(ary);
    long cap = len;
    if (v && len > v->cap) {
        view_settle(v, 0, v->len, 0);
        if (cap < v->cap * 2) cap = v->cap * 2;
        writes |= v->was != NULL;
        v->len = -1; v = NULL;
    }
    const int fresh = !v;
    if (fresh) v = view_open(ary, cap);
    const size_t turn = sp_cext_views->turn;
    if (writes && !v->was) {
        struct sp_cext_views *s = sp_cext_views;
        if (s->writes == s->room) s->written = grown(s->written, &s->room, s->writes + 1, sizeof(*s->written));
        v->place = s->writes; s->written[s->writes++] = v - s->all;
        v->was = view_buffer(v->cap);
        memcpy(v->was, v->at, (size_t)v->len * sizeof(*v->at));
    }
    if (fresh || v->turn != turn) {
        if (!fresh) view_settle(v, 0, v->len, 0);
        v->len = len; v->turn = turn;
        view_fill(v, 0);
    } else if (len != v->len) {
        const long from = v->len;
        v->len = len;
        view_fill(v, from);
    }
    return v->at;
}
/* The part of the restore below: what C wrote is stored, a view goes with the pin of its Array, and one whose pins stay
 * (SP_CEXT_KEEP_PINS) is its caller's from here on. */
static void views_back(sp_cext_arena_mark mark) {
    struct sp_cext_views *s = sp_cext_views;
    s->turn++;
    views_settle(s, 1);
    while (s->n && s->all[s->n - 1].pin >= mark.handles) view_close(s);
    for (long i = s->n; i-- > 0 && s->all[i].depth > mark.depth;) s->all[i].depth = mark.depth;
    if (s->n) return;
    if (views_spare) views_release(s); else views_spare = s;
    sp_cext_views = NULL;
}
/* Put a checkpoint back: the pins and depth, the block of the C frame the
 * checkpoint was taken in, and the extension lock down to its depth there
 * (a raise that left compiled C calls behind did not run their exits). */
void sp_cext_arena_restore(sp_cext_arena_mark mark) {
    if (mark.depth > arena_depth || (mark.handles != SP_CEXT_KEEP_PINS && mark.handles > arena_n)) abort();
    if (SP_UNLIKELY(sp_cext_views != NULL)) views_back(mark);
#ifdef SP_CEXT_DIRECT
    sp_cext_arena_blk *a = sp_cext_arena_cur;
    while (a->n > mark.handles) {
        VALUE v = a->entries[--a->n];
        if (handle_value_p(v)) handle_unpin(VALUE_HANDLE(v));
    }
#else
    while (arena_n > mark.handles) handle_unpin(arena[--arena_n]);
#endif
    arena_depth = mark.depth;
    sp_cext_current_block = mark.block;
#ifdef SP_THREADS
    while (sp_cext_cxl_depth > mark.lock) sp_cext_unlock();
#endif
}
/* The same once a C function has returned, where an Array that cannot hold what it wrote may still raise */
void sp_cext_arena_leave(sp_cext_arena_mark mark) {
    sp_cext_views_sync();
    sp_cext_arena_restore(mark);
}
size_t sp_cext_handle_count(void) { return count; }
size_t sp_cext_handle_capacity(void) { return capacity; }

void rb_gc_mark(VALUE v) {
    if (SPECIAL_CONST_P(v)) return;
#ifdef SP_CEXT_DIRECT
    if (class_value_p(v)) return;
    if (sp_cext_direct_value_p(v)) { sp_mark_rbval(sp_cext_rbval(v)); return; }
    if (!handle_value_p(v)) return;
#endif
    sp_cext_handle *h = VALUE_HANDLE(v);
    h->marked = sp_gc_mark_gen;
    sp_mark_rbval(h->u.value);
}
/* Words C passes through the runtime as a VALUE that may be pointers of its
 * own: they are told apart by address, and nothing at a pointer is read. */
#ifdef SP_CEXT_DIRECT
void sp_gc_mark_maybe(void *);   /* lib/sp_gc.c */
int sp_cext_handle_p(VALUE v) { return handle_value_p(v); }
int sp_cext_foreign_p(VALUE v) { return sp_cext_direct_value_p(v) && !sp_slab_object_at((sp_gc_hdr *)(uintptr_t)v - 1); }
void sp_cext_mark_maybe(VALUE v) { if (sp_cext_direct_value_p(v)) sp_gc_mark_maybe((void *)(uintptr_t)v); }
#else
int sp_cext_handle_p(VALUE v) {
    for (sp_cext_handle_chunk *c = handle_chunks; c; c = c->next)
        if ((uintptr_t)v - (uintptr_t)c->items < sizeof(c->items)) return 1;
    return 0;
}
int sp_cext_foreign_p(VALUE v) { return !SPECIAL_CONST_P(v) && !sp_cext_handle_p(v); }
void sp_cext_mark_maybe(VALUE v) { (void)v; }
#endif
void rb_gc_mark_movable(VALUE v) { rb_gc_mark(v); }
VALUE rb_gc_location(VALUE v) { return v; }
int sp_cext_register_address(VALUE *address) {
    ensure_hooks();
    for (size_t i = 0; i < globals_n; ++i) if (globals[i] == address) return 0;
    if (globals_n == globals_cap) {
        size_t n = globals_cap ? globals_cap * 2 : 16;
        VALUE **next = allocate(n * sizeof(*next));
        if (globals_n) memcpy(next, globals, globals_n * sizeof(*next));
        free(globals); globals = next; globals_cap = n;
    }
    globals[globals_n++] = address;
    return 1;
}
void rb_gc_register_address(VALUE *address) { (void)sp_cext_register_address(address); }
void rb_global_variable(VALUE *address) { rb_gc_register_address(address); }
void rb_gc_unregister_address(VALUE *address) {
    for (size_t i = 0; i < globals_n; ++i) if (globals[i] == address) {
        globals[i] = globals[--globals_n]; return;
    }
}
void sp_cext_mark_roots(void) {
    /* Pins belong to active AND suspended fiber arenas. */
    size_t i = 0;
    while (i < pinned_n) {
        sp_cext_handle *h = pinned[i];
        if (SP_ATOMIC_LOAD(&h->pins, __ATOMIC_RELAXED)) {
            rb_gc_mark(HANDLE_VALUE(h));
            ++i;
        } else {
            h->in_pinned = 0;
            pinned[i] = pinned[--pinned_n];
        }
    }
    for (size_t j = 0; j < globals_n; ++j) rb_gc_mark(*globals[j]);
#ifdef SP_CEXT_DIRECT
    /* The objects C holds by address, in every context: a running thread's, a
       parked worker's, a suspended fiber's. Their owners change them only
       under the CXL, which the collector holds. */
    for (sp_cext_arena_blk *a = arena_all; a; a = a->next) {
        for (size_t j = 0; j < a->n; ++j)
            if (sp_cext_direct_value_p(a->entries[j])) rb_gc_mark(a->entries[j]);
        if (sp_cext_direct_value_p(a->errinfo)) rb_gc_mark(a->errinfo);
    }
#endif
}
#ifdef SP_CEXT_DIRECT
/* The arena travels with its context as the block itself, which stays in the
 * collector's registry while the context is suspended. */
void sp_cext_arena_context_save(sp_cext_arena_context *ctx) {
    sp_cext_arena_blk *a = sp_cext_arena_cur;
    ctx->entries = a == &arena_none ? NULL : a; ctx->length = a->n;
    ctx->capacity = a->cap; ctx->depth = arena_depth;ctx->block=sp_cext_current_block;ctx->errinfo=sp_cext_errinfo;
    ctx->lock = sp_cext_cxl_depth; ctx->views = sp_cext_views;
}
void sp_cext_arena_context_load(sp_cext_arena_context *ctx) {
    sp_cext_arena_cur = ctx->entries ? (sp_cext_arena_blk *)ctx->entries : &arena_none;
    arena_depth = ctx->depth;sp_cext_current_block=ctx->block;sp_cext_errinfo=ctx->errinfo?ctx->errinfo:Qnil;
    sp_cext_views = ctx->views; ctx->views = NULL;   /* (they are freed with their last call) */
#ifdef SP_THREADS
    sp_cext_cxl_depth = ctx->lock;
#endif
}
void sp_cext_arena_context_dispose(sp_cext_arena_context *ctx) {
    sp_cext_arena_blk *a = ctx->entries;
    if (a) {
        for (size_t i = 0; i < a->n; ++i)
            if (handle_value_p(a->entries[i])) handle_unpin(VALUE_HANDLE(a->entries[i]));
        if (sp_cext_arena_cur == a) sp_cext_arena_cur = &arena_none;
        arena_release(a);
    }
    if (ctx->errinfo && handle_value_p(ctx->errinfo)) handle_unpin(VALUE_HANDLE(ctx->errinfo));
    if (ctx->views) views_release(ctx->views);
    memset(ctx, 0, sizeof(*ctx));
}
#else
void sp_cext_arena_context_save(sp_cext_arena_context *ctx) {
    ctx->entries = arena; ctx->length = arena_n;
    ctx->capacity = arena_cap; ctx->depth = arena_depth;ctx->block=sp_cext_current_block;ctx->errinfo=sp_cext_errinfo;
    ctx->lock = sp_cext_cxl_depth; ctx->views = sp_cext_views;
}
void sp_cext_arena_context_load(sp_cext_arena_context *ctx) {
    arena = ctx->entries; arena_n = ctx->length;
    arena_cap = ctx->capacity; arena_depth = ctx->depth;sp_cext_current_block=ctx->block;sp_cext_errinfo=ctx->errinfo?ctx->errinfo:Qnil;
    sp_cext_views = ctx->views; ctx->views = NULL;   /* (they are freed with their last call) */
#ifdef SP_THREADS
    sp_cext_cxl_depth = ctx->lock;
#endif
}
void sp_cext_arena_context_dispose(sp_cext_arena_context *ctx) {
    sp_cext_handle **entries = ctx->entries;
    for (size_t i = 0; i < ctx->length; ++i) handle_unpin(entries[i]);
    if (ctx->errinfo && !SPECIAL_CONST_P(ctx->errinfo)) handle_unpin((sp_cext_handle *)(uintptr_t)ctx->errinfo);
    if (ctx->views) views_release(ctx->views);
    free(entries); memset(ctx, 0, sizeof(*ctx));
}
#endif
/* Called after the mark drains, before the sweep can recycle an address.
 * Canonical handles of live objects survive even without
 * a C root; the table itself must never keep those objects alive. */
static int live(sp_cext_handle *h, int full) {
    sp_RbVal v = h->u.value;
    if (SP_ATOMIC_LOAD(&h->pins, __ATOMIC_RELAXED) || (v.tag == SP_TAG_CLASS && v.cls_id != SP_CLASS_BY_NAME)) return 1;
    if ((v.tag == SP_TAG_OBJ && v.cls_id != SP_BUILTIN_FOREIGN_PTR &&
        v.cls_id != SP_BUILTIN_REGEX && v.cls_id != SP_BUILTIN_ARGF && v.cls_id != SP_BUILTIN_ENV) || v.tag == SP_TAG_BIGINT) {
        if (!v.v.p) return 0;
        const sp_gc_hdr *hdr = (const sp_gc_hdr *)v.v.p - 1;
        return hdr->size == 0 || hdr->marked == sp_gc_mark_gen || (!full && hdr->old);   /* (a static header: never stamped, never freed) */
    }
    if (v.tag == SP_TAG_CLASS && v.cls_id == SP_CLASS_BY_NAME) {
        const char *s = v.v.s;
        if (!s) return 0;
        unsigned char tag = (unsigned char)s[-1];
        if (tag == SP_STR_MARKER_STATIC || tag == SP_STR_MARKER_STATIC_HDR || tag == SP_STR_MARKER_FROZEN) return 1; /* immortal */
        const sp_str_hdr *view = ((const sp_str_hdr *)(s - 1)) - 1;
        if (tag == SP_STR_MARKER_RETIRED) return !full || view->hash == (uint64_t)sp_gc_mark_gen;
        const void *owner;
        if (tag == SP_STR_MARKER_PAYLOAD) {
            owner = view->next;
            if (!owner) return 1;
        } else if ((tag | 0x04) == SP_STR_MARKER_HEAP) {
            owner = SP_STR_BORN_LINK(view);
            if (!owner || (const char *)owner + sizeof(struct sp_String_s) != (const char *)view)
                return !full;
        } else {
            return 1;   /* a plain C literal: no marker byte, no owner */
        }
        const sp_gc_hdr *hdr = (const sp_gc_hdr *)owner - 1;
        return hdr->size == 0 || hdr->marked == sp_gc_mark_gen || (!full && hdr->old);   /* (a static header: never stamped, never freed) */
    }
    /* Heap liveness above is authoritative even on a GC generation wrap;
       an old handle stamp must never retain a pointer the sweep will free.
       What is left names no collected object. A minor collection does not
       scan an old holder again (a write-barrier-protected data object), so
       there any mark since the last full collection, or by it, still counts. */
    return h->marked == sp_gc_mark_gen || (!full && h->marked);
}
void sp_cext_sweep_handles(int full) {
    if (!capacity) return;
    size_t before = count;
    /* Wait for a full collection that starts sparse: a large result just
       released may be replaced by another. Size for the starting count to
       leave headroom for the handles allocated between collections. */
    size_t target = capacity;
    if (full)
        while (target > 32 && before <= target / 8) target /= 2;
    if (!before && target == capacity) return;
    if (target != capacity) {
        for (size_t i = 0; i < capacity; ++i) if (table[i]) {
            sp_cext_handle *h = table[i];
            if (!live(h, full)) {
                if (SP_UNLIKELY(h->in_pinned)) pinned_remove_slow(h);
                handle_free(h);
                table[i] = NULL;
                --count;
            }
        }
        rehash(target);
        return;
    }
    /* In-place backward-shift deletion (Knuth Algorithm R). Start from an empty
     * slot so no probe cluster wraps across the sweep boundary and every live
     * handle is visited exactly once. */
    size_t mask = capacity - 1;
    size_t start = 0;
    while (table[start]) ++start;
    for (size_t step = 1; step < capacity; ) {
        size_t i = (start + step) & mask;
        sp_cext_handle *h = table[i];
        if (!h) { ++step; continue; }
        if (!live(h, full)) {
            if (SP_UNLIKELY(h->in_pinned)) pinned_remove_slow(h);
            handle_free(h);
            --count;
            delete_at(i);
        } else {
            ++step;
        }
    }
}

void sp_cext_data_scan(void *object) {
    sp_cext_data *wrapper = object;
    if (wrapper->cext_data && wrapper->cext_type && wrapper->cext_type->function.dmark)
        wrapper->cext_type->function.dmark(wrapper->cext_data);
}
void sp_cext_data_finalize(void *object) {
    sp_cext_data *wrapper = object;
    const rb_data_type_t *type = wrapper->cext_type;
    if (!type) return;
    RUBY_DATA_FUNC fn = type->function.dfree;
    if (!wrapper->cext_data) ;
    else if (fn == RUBY_TYPED_DEFAULT_FREE) free(wrapper->cext_data);
    else if (fn) fn(wrapper->cext_data);
    wrapper->cext_data = NULL;
    if (type->flags & SP_CEXT_TYPE_OWN) { wrapper->cext_type = NULL; free((void *)(uintptr_t)type); }
}
sp_cext_data *sp_cext_data_new(int cls_id, void *data, const rb_data_type_t *type) {
    /* No GC allocation is permitted between allocation and publication into
       the caller's arena/root. GC allocations may collect before allocating. */
    sp_cext_data *wrapper = sp_gc_alloc(sizeof(*wrapper), sp_cext_data_finalize, sp_cext_data_scan);
    wrapper->cls_id = cls_id; wrapper->cext_data = data; wrapper->cext_type = type;
    if (!type || !(type->flags & RUBY_TYPED_WB_PROTECTED)) sp_gc_pin_remembered(wrapper);
    return wrapper;
}
static void object_data_scan(void *object) {
    sp_Object_scan(object);
    sp_cext_data_scan(sp_cext_plain_object_tail(object));
}
static void object_data_finalize(void *object) { sp_cext_data_finalize(sp_cext_plain_object_tail(object)); }
sp_RbVal sp_cext_object_data_new(void) {
    return sp_cext_plain_object_sized(sizeof(sp_cext_data), object_data_finalize, object_data_scan);
}
sp_cext_data *sp_cext_object_data(sp_RbVal v) {
    if (v.tag != SP_TAG_OBJ || v.cls_id != SP_BUILTIN_OBJECT || !v.v.p) return NULL;
    return ((sp_gc_hdr *)v.v.p - 1)->finalize == object_data_finalize ? sp_cext_plain_object_tail(v.v.p) : NULL;
}
int sp_cext_data_is_kind_of(const sp_cext_data *object, const rb_data_type_t *type) {
    for (const rb_data_type_t *t = object->cext_type; t; t = t->parent)
        if (t == type) return 1;
    return 0;
}
#endif /* SP_CEXT: wildcard runtime/export builds compile an empty TU. */
