#ifndef SP_CEXT_H
#define SP_CEXT_H
#include <ruby.h>
#include <ruby/spinel_direct.h>
#include "sp_gc.h"
#include "sp_alloc.h"
#include "sp_proc.h"
#include "sp_cext_kinds.h"
/* Direct mode: a VALUE that is not an immediate is the address of the Spinel
 * object itself, whose GC header carries a stamp naming its tag and class
 * (the low three bytes of sp_gc_hdr.guard, which only a 64-bit little-endian
 * header has to spare). The few kinds with no header of their own (a Regexp,
 * a foreign pointer, a class known by name only, an Integer past a Fixnum, a
 * Float no flonum holds) keep a canonical handle, told apart by the top bit.
 * -DSP_CEXT_NO_DIRECT, or any other target, keeps a handle for every object. */
#ifdef SP_CEXT_DIRECT_VALUES   /* include/ruby/spinel_direct.h: the encoding, shared with an extension's inline accessors */
#define SP_CEXT_DIRECT 1
#endif
sp_RbVal sp_cext_object_class(sp_RbVal);
int sp_cext_frozen(sp_RbVal);
sp_RbVal sp_cext_hash_new(void);
sp_int sp_cext_hash_len(sp_RbVal);
int sp_cext_hash_step(sp_RbVal, int, sp_RbVal *, sp_RbVal *);
int sp_cext_hash_find(sp_RbVal, sp_RbVal, sp_RbVal *);
void sp_cext_hash_empty(sp_RbVal);
void sp_cext_hash_drop(sp_RbVal, sp_RbVal);
sp_RbVal sp_cext_hash_copy(sp_RbVal);
sp_RbVal sp_cext_plain_object_new(void);
sp_RbVal sp_cext_plain_object_sized(size_t extra, void (*finalize)(void *), void (*scan)(void *));
void *sp_cext_plain_object_tail(void *object);
void sp_Object_scan(void *object);
void sp_cext_hash_set(sp_RbVal, sp_RbVal, sp_RbVal);
void sp_cext_raise_hidden(const char *, const char *, sp_RbVal, sp_RbVal) __attribute__((noreturn));
sp_int sp_cext_object_to_int(sp_RbVal);
sp_RbVal sp_cext_integer_part(sp_RbVal);
sp_RbVal sp_cext_str_to_inum(sp_RbVal, sp_int, int);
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
void sp_cext_hidden_put(sp_RbVal, sp_sym, sp_RbVal);
sp_RbVal sp_cext_freeze(sp_RbVal);
int sp_cext_ary_delete(sp_RbVal, sp_RbVal *);
/* an Array whose elements are of one kind, by its box (lib/sp_poly_cold.c) */
sp_int sp_cext_ary_len(sp_RbVal);
sp_RbVal sp_cext_ary_get(sp_RbVal, sp_int);
void sp_cext_ary_set(sp_RbVal, sp_int, sp_RbVal);
void sp_cext_ary_push(sp_RbVal, sp_RbVal);
sp_RbVal sp_cext_ary_pop(sp_RbVal);
void sp_cext_yield_last(sp_Proc *, int);
double sp_cext_num2dbl(sp_RbVal);
int sp_cext_integer_pack(sp_RbVal, void *, size_t, int);
void sp_cext_pack_check(size_t, size_t, size_t, int, int);
sp_RbVal sp_cext_sym2str(sp_sym);
struct sp_String_s *sp_cext_sym_name_handle(sp_sym);
sp_RbVal sp_cext_str_plus(sp_RbVal, sp_RbVal);
sp_RbVal sp_cext_widen_array(sp_RbVal);

/* Internal bridge. The compiler/recorder will use this only for opted-in
 * extensions; an ordinary generated translation unit never includes it. */
/* a method C defines when the program calls one of the extension's: `define` names the program's method that makes the
 * def, whose function is in `slot` */
typedef struct { const char *owner, *name, *define; int singleton, arity, slot; } sp_cext_late;
typedef struct sp_cext_extension {
    void (*init)(void);
    VALUE (**functions)(ANYARGS);
    size_t count;
    int initialized;
    VALUE *constants;
    size_t constant_count;
    const char *name;   /* the extension's name: its Class.new classes are named by it */
    const char *const *function_names, *const *constant_names;   /* as recorded; NULL for an allocator, or for the whole list where none was recorded */
    const sp_cext_late *late;
    size_t late_count;
    struct sp_cext_extension *next_late;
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
void sp_cext_unlocked(void (*)(void *), void *);
void sp_cext_check_ints(void);
int sp_cext_wait_fd(int, int, const struct timeval *, const unsigned char *);
int sp_cext_register_address(VALUE *);
int sp_cext_unwinding(void);
void sp_cext_resume_unwind(void);
typedef struct { int kind, target, exc_top; void *home; } sp_cext_unwind;
sp_cext_unwind sp_cext_unwind_take(void);
void sp_cext_unwind_go_on(sp_cext_unwind) __attribute__((noreturn));
/* the running C method's block, NULL for none; or, its low bit set, the sp_cext_named of a call of an extension that
   asks a method's name (rb_frame_this_func, RETURN_ENUMERATOR), which has both */
extern SP_TLS void *sp_cext_current_block;
typedef struct { const char *name; sp_Proc *block; } sp_cext_named;
#define SP_CEXT_NAMED(call) ((sp_Proc *)((uintptr_t)(call) | 1))
static inline const sp_cext_named *sp_cext_named_call(void) {
    const uintptr_t at = (uintptr_t)sp_cext_current_block;
    return at & 1 ? (const sp_cext_named *)(at - 1) : NULL;
}
static inline sp_Proc *sp_cext_block(void) {
    const sp_cext_named *call = sp_cext_named_call();
    return call ? call->block : (sp_Proc *)sp_cext_current_block;
}
extern SP_TLS VALUE sp_cext_errinfo;
void sp_cext_set_errinfo(VALUE);
/* Operation kinds: send, ivar read/write, constant read, literal eval. */
extern sp_RbVal (*sp_cext_dispatch_fn)(int, const char *, sp_RbVal, int, const sp_RbVal *, sp_Proc *);
/* what the API functions of lib/sp_cext_api.c ask the bridge for: a send by a literal name, one whose last argument is
   the keywords, Ruby code over r and a0..., the C pointer of an object (NULL: it has none), what the running Init knows
   of a constant (-1: none runs), and the Proc of a C callback and its data */
int sp_cext_sequence_parts(VALUE, rb_arithmetic_sequence_components_t *);
VALUE sp_cext_send(VALUE, const char *, int, const VALUE *, sp_Proc *);
VALUE sp_cext_send_kw(VALUE, const char *, int, const VALUE *);
VALUE sp_cext_code(const char *, VALUE, int, const VALUE *);
int sp_cext_const_defined_in_init(VALUE, const char *);
int sp_cext_init_running(void);
VALUE sp_cext_attached(VALUE);
sp_Proc *sp_cext_callback_proc(rb_block_call_func_t, VALUE);
sp_RbVal sp_cext_invoke(sp_cext_extension *, int, int, sp_RbVal, sp_PolyArray *, sp_Proc *);
sp_RbVal sp_cext_invoke_named(sp_cext_extension *, int, int, sp_RbVal, sp_PolyArray *, sp_Proc *, const char *);
/* the NoMethodError of a call of a method the extension defines later on, reached before it did */
void sp_cext_undefined(const sp_cext_extension *, int, sp_RbVal, int, sp_RbVal *);
void *sp_cext_allocate(sp_cext_extension *, int, int);
sp_RbVal sp_cext_duplicate(sp_RbVal, int);
extern void *(*sp_cext_class_alloc_fn)(int);
extern sp_RbVal (*sp_cext_class_lookup_fn)(const char *);
extern void *(*sp_cext_object_alloc_fn)(int);
extern int (*sp_cext_data_class_fn)(int);
/* is class id a class of a bundled package's Ruby whose instances are T_DATA in CRuby? */
extern int (*sp_cext_c_class_fn)(int);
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
/* a flag of the type that one object has to itself (sp_cext_rdata) */
#define SP_CEXT_TYPE_OWN ((VALUE)1 << (sizeof(VALUE) * 8 - 1))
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
sp_cext_data *sp_cext_data_of(VALUE);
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
typedef struct {
    void *entries; size_t length, capacity, depth; void *block; VALUE errinfo; unsigned lock;
    struct sp_cext_views *views;
} sp_cext_arena_context;
void sp_cext_arena_context_save(sp_cext_arena_context *);
void sp_cext_arena_context_load(sp_cext_arena_context *);
void sp_cext_arena_context_dispose(sp_cext_arena_context *);
sp_cext_arena_mark sp_cext_arena_enter(void);
sp_cext_arena_mark sp_cext_arena_snapshot(void);
void sp_cext_arena_restore(sp_cext_arena_mark mark);
void sp_cext_arena_leave(sp_cext_arena_mark mark);
/* The buffers RARRAY_PTR gave the C calls of this context (lib/sp_cext.c),
 * NULL while there are none. sp_cext_views_sync stands wherever something
 * besides C may change an Array or read it whole. */
extern SP_TLS struct sp_cext_views *sp_cext_views;
void sp_cext_views_turn(void);
static inline void sp_cext_views_sync(void) {
    if (SP_UNLIKELY(sp_cext_views != NULL)) sp_cext_views_turn();
}
void sp_cext_view_read(VALUE ary, long i);
void sp_cext_view_stored(VALUE ary, long i, VALUE item);
VALUE *sp_cext_array_view(VALUE ary, int writes);   /* NULL: an interpreter's, or outside a C call */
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
/* TypedData of class Object, which has no layout of its own: a plain Object that ends in an sp_cext_data */
sp_RbVal sp_cext_object_data_new(void);
sp_cext_data *sp_cext_object_data(sp_RbVal object);   /* NULL: another object */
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
static inline uint32_t *sp_cext_stamp_word(const void *object) {
    return &((sp_gc_hdr *)(uintptr_t)object - 1)->guard;
}
/* a value whose object has a header to stamp: every object but the ones the
 * collector does not trace by address, with a class id the stamp holds. An
 * Enumerator::Yielder is its generator's Fiber under a second class: the
 * address is the Fiber's, so the Yielder keeps a handle. */
static inline int sp_cext_direct_obj_p(sp_RbVal v) {
    return v.v.p && v.cls_id != SP_BUILTIN_FOREIGN_PTR && v.cls_id != SP_BUILTIN_REGEX && v.cls_id != SP_BUILTIN_YIELDER &&
           (unsigned)(v.cls_id + 0x80000) < 0x100000u;
}
typedef struct sp_cext_arena_blk {
    struct sp_cext_arena_blk *next, *prev;   /* every context's arena, for the collector */
    VALUE *entries; size_t n, cap;
    VALUE errinfo;                           /* the context's rb_errinfo() when it is an object's address */
} sp_cext_arena_blk;
extern SP_TLS sp_cext_arena_blk *sp_cext_arena_cur;
extern SP_TLS size_t sp_cext_arena_depth;
#endif

/* An argument a compiled call keeps for the collector while C runs: a value
 * that names something on the heap as it is, and nil in place of one that
 * holds itself (an Integer, a Float, a Symbol, nil, true, false). */
static inline int sp_cext_traced_p(sp_RbVal v) {
    const unsigned held = 1u << SP_TAG_INT | 1u << SP_TAG_FLT | 1u << SP_TAG_BOOL | 1u << SP_TAG_NIL | 1u << SP_TAG_SYM;
    return !((held >> v.tag) & 1);
}
static inline sp_RbVal sp_cext_traced(sp_RbVal v) {
    if (!sp_cext_traced_p(v)) return sp_box_nil();
#if defined(__GNUC__) && UINTPTR_MAX > UINT32_MAX
    /* The payload goes through a register: a copy of the value as one load of sixteen bytes waits for the two stores of
     * eight that wrote it, where it is the result of the call before (sp_cext_rbval_word). */
    __asm__("" : "+r"(v.v.p));
#endif
    return v;
}
/* The VALUE of a value its caller keeps alive across the call (an argument, the
 * receiver): nothing is pinned for it. */
VALUE sp_cext_value_lent(sp_RbVal v);
/* nil, true, false, a Symbol, and what the arms of sp_cext_value_borrowed do not take */
static inline VALUE sp_cext_value_borrowed_rest(sp_RbVal v) {
#ifdef SP_CEXT_DIRECT
    if (v.tag == SP_TAG_NIL) return Qnil;
    if (v.tag == SP_TAG_BOOL) return v.v.b ? Qtrue : Qfalse;
    if (v.tag == SP_TAG_SYM) return ID2SYM(v.v.i);
#endif
    return sp_cext_value_lent(v);
}
/* Always inline: a class for a receiver is then a constant, and an Integer or a Float two tests. */
static inline SP_ALWAYS_INLINE VALUE sp_cext_value_borrowed(sp_RbVal v) {
#ifdef SP_CEXT_DIRECT
    if (v.tag == SP_TAG_INT) {
        if (SP_LIKELY(v.v.i >= RUBY_FIXNUM_MIN && v.v.i <= RUBY_FIXNUM_MAX)) return LONG2FIX(v.v.i);
    } else if (v.tag == SP_TAG_OBJ) {
        if (SP_LIKELY(sp_cext_direct_obj_p(v)) &&
            SP_LIKELY((*sp_cext_stamp_word(v.v.p) & SP_CEXT_STAMP_MASK) == sp_cext_stamp_of(SP_CEXT_STAMP_OBJ, v.cls_id)))
            return (VALUE)(uintptr_t)v.v.p;
    } else if (v.tag == SP_TAG_FLT) {
        VALUE f;
        if (SP_LIKELY(sp_cext_flonum_of((double)v.v.f, &f))) return f;
    } else if (v.tag == SP_TAG_CLASS) {
        if (v.cls_id != SP_CLASS_BY_NAME && (sp_int)v.cls_id == v.v.i && !sp_cext_live)
            return ((VALUE)(uint32_t)v.cls_id << 8) | SP_CEXT_CLASS_FLAG;
    }
#endif
    return sp_cext_value_borrowed_rest(v);
}
#ifdef SP_CEXT_DIRECT
/* An sp_RbVal with its tag and class id written as one word. A caller that
 * keeps the result in memory reads the two back as one, and a load of eight
 * bytes that two stores of four wrote waits until both have left the core. */
static inline sp_RbVal sp_cext_rbval_word(int tag, int cls_id, uint64_t payload) {
    const uint64_t word[2] = {(uint64_t)(uint32_t)tag | (uint64_t)(uint32_t)cls_id << 32, payload};
    sp_RbVal r;
    memcpy(&r, word, sizeof r);
    return r;
}
#endif
static inline sp_RbVal sp_cext_rbval_fast(VALUE v) {
#ifdef SP_CEXT_DIRECT
    if (v & 1) return sp_cext_rbval_word(SP_TAG_INT, 0, (uint64_t)FIX2LONG(v));
    if (sp_cext_direct_value_p(v)) {
        uint32_t stamp = *sp_cext_stamp_word((void *)(uintptr_t)v) & SP_CEXT_STAMP_MASK;
        if (SP_LIKELY((stamp & 15) == SP_CEXT_STAMP_OBJ)) return sp_cext_rbval_word(SP_TAG_OBJ, sp_cext_stamp_cls(stamp), v);
    } else if ((v & 3) == 2) {
        /* (an sp_float is a C float in an SP_USE_FLOAT32 runtime) */
        union { uint64_t word; sp_float f; } f = {0}; f.f = (sp_float)sp_cext_flonum_value(v);
        return sp_cext_rbval_word(SP_TAG_FLT, 0, f.word);
    } else if (v == Qnil) return sp_cext_rbval_word(SP_TAG_NIL, 0, 0);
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
    } else {   /* (by its fields: passed whole, the mark would be stored in memory on the path above too) */
        sp_cext_arena_mark mark = {call->mark.handles, call->mark.depth, call->mark.block, call->mark.lock};
        sp_cext_arena_leave(mark);
    }
#else
    sp_cext_arena_leave(call->mark);
#endif
#ifdef SP_THREADS
    sp_cext_unlock();
#endif
}


#endif
