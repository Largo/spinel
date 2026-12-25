#ifndef SP_CEXT_H
#define SP_CEXT_H
#include <ruby.h>
#include "sp_gc.h"
#include "sp_alloc.h"
#include "sp_proc.h"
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
typedef struct { size_t handles, depth; } sp_cext_arena_mark;
typedef struct { void *entries; size_t length, capacity, depth; void *block; VALUE errinfo; } sp_cext_arena_context;
void sp_cext_arena_context_save(sp_cext_arena_context *);
void sp_cext_arena_context_load(const sp_cext_arena_context *);
void sp_cext_arena_context_dispose(sp_cext_arena_context *);
sp_cext_arena_mark sp_cext_arena_enter(void);
sp_cext_arena_mark sp_cext_arena_snapshot(void);
void sp_cext_arena_restore(sp_cext_arena_mark mark);
int sp_cext_handle_p(VALUE);
size_t sp_cext_handle_count(void);
size_t sp_cext_handle_capacity(void);
void sp_cext_mark_roots(void);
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


#endif
