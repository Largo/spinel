#ifndef SP_CEXT_H
#define SP_CEXT_H
#include <ruby.h>
#include "sp_gc.h"
#include "sp_alloc.h"
#include "sp_proc.h"
/* Direct mode: a VALUE that is not an immediate is the address of the Spinel
 * object itself, whose GC header carries a stamp naming its tag and class
 * (the low three bytes of sp_gc_hdr.guard, which only a 64-bit little-endian
 * header has to spare). The few kinds with no header of their own (a Regexp,
 * a foreign pointer, a class known by name only, an Integer past a Fixnum, a
 * Float no flonum holds) keep a canonical handle, told apart by the top bit.
 * -DSP_CEXT_NO_DIRECT, or any other target, keeps a handle for every object. */
#if !defined(SP_CEXT_NO_DIRECT) && INTPTR_MAX == INT64_MAX && \
    defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define SP_CEXT_DIRECT 1
#endif
sp_RbVal sp_cext_object_class(sp_RbVal);
int sp_cext_frozen(sp_RbVal);
sp_RbVal sp_cext_hash_new(void);
sp_int sp_cext_hash_len(sp_RbVal);
void sp_cext_hash_entry(sp_RbVal, sp_int, sp_RbVal *, sp_RbVal *);
int sp_cext_hash_find(sp_RbVal, sp_RbVal, sp_RbVal *);
void sp_cext_hash_empty(sp_RbVal);
sp_RbVal sp_cext_hash_copy(sp_RbVal);
sp_RbVal sp_cext_plain_object_new(void);
void sp_cext_hash_set(sp_RbVal, sp_RbVal, sp_RbVal);
sp_int sp_cext_object_to_int(sp_RbVal);
sp_RbVal sp_cext_integer_part(sp_RbVal);
/* How NUM2LONG and its kin convert a Rational and a Complex: by the builtin's to_int, by the program's own, sent through
   its stub, not at all where the program undefines it (a TypeError), or, where the compiler cannot send the program's, with
   a NotImplementedError. The generated setup sets it. */
enum { SP_CEXT_TO_INT_BUILTIN, SP_CEXT_TO_INT_SENT, SP_CEXT_TO_INT_NONE, SP_CEXT_TO_INT_REFUSED };
extern int sp_cext_rational_to_int, sp_cext_complex_to_int;
int sp_cext_type(sp_RbVal, int (*)(int));
sp_RbVal sp_cext_hash_get(sp_RbVal, sp_RbVal);
int sp_cext_hidden_defined(sp_RbVal, sp_sym);
sp_RbVal sp_cext_hidden_get(sp_RbVal, sp_sym);
void sp_cext_hidden_set(sp_RbVal, sp_sym, sp_RbVal);
sp_RbVal sp_cext_freeze(sp_RbVal);
sp_RbVal sp_cext_ary_delete(sp_RbVal, sp_RbVal);
double sp_cext_num2dbl(sp_RbVal);
int sp_cext_integer_pack(sp_RbVal, void *, size_t, size_t);
sp_RbVal sp_cext_sym2str(sp_sym);
struct sp_String_s *sp_cext_sym_name_handle(sp_sym);
sp_RbVal sp_cext_str_plus(sp_RbVal, sp_RbVal);
sp_RbVal sp_cext_widen_array(sp_RbVal);

/* Internal bridge. The compiler/recorder will use this only for opted-in
 * extensions; an ordinary generated translation unit never includes it. */
typedef struct {
    void (*init)(void);
    VALUE (**functions)(ANYARGS);
    size_t count;
    int initialized;
    VALUE *constants;
    size_t constant_count;
    const char *name;   /* the extension's name: its Class.new classes are named by it */
} sp_cext_extension;
void sp_cext_init(sp_cext_extension *);
void sp_cext_lock(void);
void sp_cext_unlock(void);
unsigned sp_cext_lock_depth(void);
/* how many times this thread holds the lock; nothing is held without threads */
#ifdef SP_THREADS
extern SP_TLS unsigned sp_cext_cxl_depth;   /* lib/sp_cext_thread.c */
#else
#define sp_cext_cxl_depth 0u
#endif
unsigned sp_cext_lock_suspend(void);
void sp_cext_lock_resume(unsigned);
int sp_cext_register_address(VALUE *);
int sp_cext_unwinding(void);
void sp_cext_resume_unwind(void);
extern SP_TLS void *sp_cext_current_block;
extern SP_TLS VALUE sp_cext_errinfo;
void sp_cext_set_errinfo(VALUE);
/* Operation kinds: send, ivar read/write, constant read, literal eval. */
extern sp_RbVal (*sp_cext_dispatch_fn)(int, const char *, sp_RbVal, int, const sp_RbVal *, sp_Proc *);
sp_RbVal sp_cext_invoke(sp_cext_extension *, int, int, sp_RbVal, sp_PolyArray *, sp_Proc *);
void *sp_cext_allocate(sp_cext_extension *, int, int);
sp_RbVal sp_cext_duplicate(sp_RbVal, int);
extern void *(*sp_cext_class_alloc_fn)(int);
extern sp_RbVal (*sp_cext_class_lookup_fn)(const char *);
extern void *(*sp_cext_object_alloc_fn)(int);
extern int (*sp_cext_data_class_fn)(int);
/* catch and throw over the generated unit's catch stack (rb_catch, rb_throw,
 * rb_iter_break) */
extern sp_RbVal (*sp_cext_catch_fn)(sp_RbVal, sp_RbVal (*)(void *), void *);
extern void (*sp_cext_throw_fn)(sp_RbVal, sp_RbVal);

/* Layout prefix for the compiler's future data classes. The compiler adds
 * Ruby ivars after this prefix and calls these helpers from its scan/finalize
 * functions. The standalone wrapper tests the same lifecycle today. */
typedef struct {
    sp_int cls_id;
    void *cext_data;
    const rb_data_type_t *cext_type;
} sp_cext_data;
/* An interpreter that loads an extension at run time (Fluxpinel) has no recorded
 * definitions to bind: it installs this table before the extension's Init_*, and
 * each definition goes to its live class tables. NULL in a compiled program. */
typedef struct {
    VALUE (*define_class)(VALUE outer, const char *name, VALUE superclass, int is_module);
    VALUE (*class_new)(VALUE superclass);
    void (*define_method)(VALUE owner, const char *name, VALUE (*fn)(ANYARGS), int arity, int singleton, int visibility);
    void (*define_alloc)(VALUE owner, VALUE (*fn)(VALUE));   /* NULL: rb_undef_alloc_func */
    void (*define_alias)(VALUE owner, const char *name, const char *original);
    void (*define_attr)(VALUE owner, const char *name, int read, int write);
    void (*include_module)(VALUE owner, VALUE module, int extend);
    void (*undef_method)(VALUE owner, const char *name);
    void (*const_set)(VALUE owner, const char *name, VALUE value);
    int (*const_defined)(VALUE owner, const char *name);
    int (*ivar_defined)(sp_RbVal object, const char *name);
    VALUE (*obj_alloc)(VALUE klass);
    sp_RbVal (*data_new)(sp_RbVal klass);
    sp_cext_data *(*data)(sp_RbVal object);                  /* NULL: not a TypedData object */
    sp_RbVal (*class_of)(sp_RbVal object);
    sp_RbVal (*class_value)(sp_RbVal klass);                 /* the one box of a class */
    sp_RbVal (*yield)(sp_Proc *block, int argc, const sp_RbVal *argv);
} sp_cext_host;
extern const sp_cext_host *sp_cext_live;
enum { SP_CEXT_PUBLIC, SP_CEXT_PRIVATE, SP_CEXT_PROTECTED };
/* the classes of rb_c* and rb_e*, once */
void sp_cext_builtins_init(void);
/* calls the C function of a method: argv has argc values, list is the Array of
 * them for the arity -2. The caller checked the count for a fixed arity. */
VALUE sp_cext_apply(VALUE (*fn)(ANYARGS), int arity, VALUE self, int argc, VALUE *argv, VALUE list);

VALUE sp_cext_value(sp_RbVal value);
sp_RbVal sp_cext_rbval(VALUE value);
/* A checkpoint of what a C call changes and an unwind must put back: the
 * arena's pins and depth, the block the C frame was called with, and the
 * depth of the extension lock. */
typedef struct { size_t handles, depth; void *block; unsigned lock; } sp_cext_arena_mark;
/* handles of a checkpoint that leaves the pins where they are (rb_protect) */
#define SP_CEXT_KEEP_PINS ((size_t)-1)
/* The same of a context that is not running, with its arena. The lock's depth
 * goes with it: a thread that waits inside Ruby code C called with the lock
 * held (a to_int, a Hash's default block) leaves its worker to other threads,
 * and what those take and give back must not be counted as its own. */
typedef struct { void *entries; size_t length, capacity, depth; void *block; VALUE errinfo; unsigned lock; } sp_cext_arena_context;
void sp_cext_arena_context_save(sp_cext_arena_context *);
void sp_cext_arena_context_load(const sp_cext_arena_context *);
void sp_cext_arena_context_dispose(sp_cext_arena_context *);
sp_cext_arena_mark sp_cext_arena_enter(void);
sp_cext_arena_mark sp_cext_arena_snapshot(void);
void sp_cext_arena_restore(sp_cext_arena_mark mark);
size_t sp_cext_handle_count(void);
size_t sp_cext_handle_capacity(void);
void sp_cext_mark_roots(void);
/* A word C passes through the runtime as a VALUE and gets back, which may be
 * a pointer of its own (rb_block_call's data): is it a handle; may it be a
 * pointer (an object the slab does not hold answers yes too); and the mark
 * for one that is no handle. */
int sp_cext_handle_p(VALUE word);
int sp_cext_foreign_p(VALUE word);
void sp_cext_mark_maybe(VALUE word);
void sp_cext_sweep_handles(int full);

void sp_cext_data_scan(void *object);
void sp_cext_data_finalize(void *object);
sp_cext_data *sp_cext_data_new(int cls_id, void *data, const rb_data_type_t *type);
int sp_cext_data_is_kind_of(const sp_cext_data *object, const rb_data_type_t *type);

void sp_cext_exceptions_init(void);
/* rb_raise's format, PRIsVALUE too. With a place for the length it takes only
   the conversions rb_sprintf supports. */
const char *sp_cext_format(const char *, va_list, size_t *);
/* Installed by the future compiler bridge for exception classes carrying
 * Ruby ivars. It must allocate the complete generated struct and scan it. */
extern sp_RbVal (*sp_cext_exception_new_fn)(const char *, const char *);

/* ---- Direct values and the compiled call (no bridge function between a
 * Ruby call site and the C function it names) ---- */
#ifdef SP_CEXT_DIRECT
#define SP_CEXT_HANDLE_BIT ((VALUE)1 << 63)
#define SP_CEXT_CLASS_FLAG ((VALUE)0x1c)   /* a class by its id: (id << 8) | 0x1c */
#define SP_CEXT_STAMP_MASK 0xffffffu
#define SP_CEXT_STAMP_OBJ 1u
#define SP_CEXT_STAMP_BIGINT 2u
#define SP_CEXT_FLONUM_ZERO ((VALUE)0x8000000000000002)
static inline uint32_t *sp_cext_stamp_word(const void *object) {
    return &((sp_gc_hdr *)(uintptr_t)object - 1)->guard;
}
/* tag and class of an sp_RbVal the header can name: kind in bits 0..3, the
 * class id (20 bits, signed) above it */
static inline uint32_t sp_cext_stamp_of(uint32_t kind, int cls_id) {
    return kind | (((uint32_t)cls_id & 0xfffffu) << 4);
}
static inline int sp_cext_stamp_cls(uint32_t stamp) { return (int32_t)(stamp << 8) >> 12; }
/* a value whose object has a header to stamp: every object but the ones the
 * collector does not trace by address, with a class id the stamp holds. An
 * Enumerator::Yielder is its generator's Fiber under a second class: the
 * address is the Fiber's, so the Yielder keeps a handle. */
static inline int sp_cext_direct_obj_p(sp_RbVal v) {
    return v.v.p && v.cls_id != SP_BUILTIN_FOREIGN_PTR && v.cls_id != SP_BUILTIN_REGEX && v.cls_id != SP_BUILTIN_YIELDER &&
           (unsigned)(v.cls_id + 0x80000) < 0x100000u;
}
/* a VALUE that is an object's address */
static inline int sp_cext_direct_value_p(VALUE v) { return (v & 7) == 0 && (intptr_t)v > (intptr_t)Qnil; }
/* CRuby's flonum: the doubles whose exponent's top three bits are 011 or 100,
 * rotated so the low bits read 10, and +0.0 */
static inline int sp_cext_flonum_of(double d, VALUE *out) {
    union { double d; VALUE v; } t; t.d = d;
    int bits = (int)((t.v >> 60) & 0x7);
    if (t.v != (VALUE)0x3000000000000000 && !((bits - 3) & ~0x01)) {
        t.v = (t.v << 3) | (t.v >> 61);
        *out = (t.v & ~(VALUE)0x01) | 0x02; return 1;
    }
    if (t.v == 0) { *out = SP_CEXT_FLONUM_ZERO; return 1; }
    return 0;
}
static inline double sp_cext_flonum_value(VALUE v) {
    if (v == SP_CEXT_FLONUM_ZERO) return 0.0;
    union { double d; VALUE v; } t;
    VALUE x = (2 - (v >> 63)) | (v & ~(VALUE)0x03);
    t.v = (x >> 3) | (x << 61);
    return t.d;
}
typedef struct sp_cext_arena_blk {
    struct sp_cext_arena_blk *next, *prev;   /* every context's arena, for the collector */
    VALUE *entries; size_t n, cap;
    VALUE errinfo;                           /* the context's rb_errinfo() when it is an object's address */
} sp_cext_arena_blk;
extern SP_TLS sp_cext_arena_blk *sp_cext_arena_cur;
extern SP_TLS size_t sp_cext_arena_depth;
#endif

/* The VALUE of a value its caller keeps alive across the call (an argument, the
 * receiver): nothing is pinned for it. */
VALUE sp_cext_value_lent(sp_RbVal v);
static inline VALUE sp_cext_value_borrowed(sp_RbVal v) {
#ifdef SP_CEXT_DIRECT
    switch (v.tag) {
    case SP_TAG_INT:
        if (SP_LIKELY(v.v.i >= RUBY_FIXNUM_MIN && v.v.i <= RUBY_FIXNUM_MAX)) return LONG2FIX(v.v.i);
        break;
    case SP_TAG_OBJ:
        if (SP_LIKELY(sp_cext_direct_obj_p(v)) &&
            SP_LIKELY((*sp_cext_stamp_word(v.v.p) & SP_CEXT_STAMP_MASK) == sp_cext_stamp_of(SP_CEXT_STAMP_OBJ, v.cls_id)))
            return (VALUE)(uintptr_t)v.v.p;
        break;
    case SP_TAG_NIL: return Qnil;
    case SP_TAG_BOOL: return v.v.b ? Qtrue : Qfalse;
    case SP_TAG_SYM: return ID2SYM(v.v.i);
    case SP_TAG_FLT: { VALUE f; if (SP_LIKELY(sp_cext_flonum_of((double)v.v.f, &f))) return f; break; }
    case SP_TAG_CLASS:
        if (v.cls_id != SP_CLASS_BY_NAME && (sp_int)v.cls_id == v.v.i && !sp_cext_live)
            return ((VALUE)(uint32_t)v.cls_id << 8) | SP_CEXT_CLASS_FLAG;
        break;
    default: break;
    }
#endif
    return sp_cext_value_lent(v);
}
static inline sp_RbVal sp_cext_rbval_fast(VALUE v) {
#ifdef SP_CEXT_DIRECT
    sp_RbVal r;
    if (v & 1) { r.tag = SP_TAG_INT; r.cls_id = 0; r.v.i = FIX2LONG(v); return r; }
    if (sp_cext_direct_value_p(v)) {
        uint32_t stamp = *sp_cext_stamp_word((void *)(uintptr_t)v) & SP_CEXT_STAMP_MASK;
        if (SP_LIKELY((stamp & 15) == SP_CEXT_STAMP_OBJ)) {
            r.tag = SP_TAG_OBJ; r.cls_id = sp_cext_stamp_cls(stamp); r.v.p = (void *)(uintptr_t)v; return r;
        }
    } else if ((v & 3) == 2) {
        r.tag = SP_TAG_FLT; r.cls_id = 0; r.v.f = (sp_float)sp_cext_flonum_value(v); return r;
    } else if (v == Qnil) { r.tag = SP_TAG_NIL; r.cls_id = 0; r.v.i = 0; return r; }
#endif
    return sp_cext_rbval(v);
}

/* The checkpoint an unwind target records where it is armed (a break scope, a
 * catch, a proc's home method), and its return at the landing: a break, a
 * throw or a proc's return that leaves C calls behind runs none of their
 * exits, as a raise does not (sp_exc_cextmark is the rescue's). */
static inline sp_cext_arena_mark sp_cext_arena_now(void) {
#ifdef SP_CEXT_DIRECT
    sp_cext_arena_mark mark = {sp_cext_arena_cur->n, sp_cext_arena_depth, sp_cext_current_block, sp_cext_cxl_depth};
    return mark;
#else
    return sp_cext_arena_snapshot();
#endif
}
static inline void sp_cext_arena_back(sp_cext_arena_mark mark) {
#ifdef SP_CEXT_DIRECT
    if (SP_LIKELY(sp_cext_arena_cur->n == mark.handles && sp_cext_arena_depth == mark.depth &&
                  sp_cext_current_block == mark.block && sp_cext_cxl_depth == mark.lock)) return;
#endif
    sp_cext_arena_restore(mark);
}

/* A compiled Ruby call of a C method: what sp_cext_invoke does around the
 * function, without its argument Array, its exception frame (the handler a
 * raise lands in puts the checkpoint back, sp_poly_recur_unwind) or a call
 * into the runtime when nothing was pinned. */
typedef struct { sp_cext_arena_mark mark; } sp_cext_call;
static inline void sp_cext_call_enter(sp_cext_extension *ext, sp_cext_call *call, sp_Proc *block) {
#ifdef SP_THREADS
    sp_cext_lock();
#endif
    if (SP_UNLIKELY(sp_cext_errinfo != Qnil)) sp_cext_set_errinfo(Qnil);
    if (SP_UNLIKELY(!ext->initialized)) sp_cext_init(ext);
#ifdef SP_CEXT_DIRECT
    call->mark.handles = sp_cext_arena_cur->n; call->mark.depth = sp_cext_arena_depth;
    call->mark.block = sp_cext_current_block;
    call->mark.lock = sp_cext_cxl_depth;
    sp_cext_arena_depth = call->mark.depth + 1;
#else
    call->mark = sp_cext_arena_enter();
#endif
    sp_cext_current_block = block;
}
static inline void sp_cext_call_leave(sp_cext_call *call) {
#ifdef SP_CEXT_DIRECT
    if (SP_LIKELY(sp_cext_arena_cur->n == call->mark.handles)) {
        sp_cext_arena_depth = call->mark.depth;
        sp_cext_current_block = call->mark.block;
    } else sp_cext_arena_restore(call->mark);
#else
    sp_cext_arena_restore(call->mark);
#endif
#ifdef SP_THREADS
    sp_cext_unlock();
#endif
}


#endif
