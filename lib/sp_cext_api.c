/* The part of the C API that calls Ruby's own methods: what CRuby's function
 * is the body of, this one asks the receiver for. The same for a compiled
 * program and for the interpreter (Fluxpinel), which has functions of its own
 * for the ones marked weak here.
 *
 * tools/cext-record.rb reads this file: an extension that uses a function
 * gets a stub in the compiled program for every method the function sends,
 * and those of the functions it calls. So each send stands here as CALL0 to
 * CALL3 (value, "name", arguments), as CALLV with a count and a vector, or
 * with a B after it when it hands on a block, always with a literal name;
 * and code of Ruby's own as RUBY0("code"), or RUBY1 over a receiver r and an
 * argument a0. */
#ifdef SP_CEXT
#include "sp_cext.h"
#include "sp_string.h"
#include "sp_enum.h"
#include "sp_fiber.h"
#include "sp_sched.h"
#include "sp_core.h"
#include <ruby/thread.h>
#include <ruby/util.h>
#include <ruby/io.h>
#include <limits.h>
sp_Bigint *sp_bigint_new_str(const char *, int);

#define CALLV(v, name, argc, argv) sp_cext_send((v), (name), (argc), (argv), NULL)
#define CALLVB(v, name, argc, argv, block) sp_cext_send((v), (name), (argc), (argv), (block))
#define CALLVK(v, name, argc, argv) sp_cext_send_kw((v), (name), (argc), (argv))   /* the last is a Hash of keywords */
#define CALL0(v, name) sp_cext_send((v), (name), 0, NULL, NULL)
#define CALL1(v, name, a) sp_cext_send((v), (name), 1, (const VALUE[]){ (a) }, NULL)
#define CALL2(v, name, a, b) sp_cext_send((v), (name), 2, (const VALUE[]){ (a), (b) }, NULL)
#define CALL3(v, name, a, b, c) sp_cext_send((v), (name), 3, (const VALUE[]){ (a), (b), (c) }, NULL)
#define CALL0B(v, name, block) sp_cext_send((v), (name), 0, NULL, (block))
#define RUBY0(code) sp_cext_code((code), Qnil, 0, NULL)
#define RUBY1(code, r, a0) sp_cext_code((code), (r), 1, (const VALUE[]){ (a0) })
#define RUBY2(code, a, b) sp_cext_code((code), Qnil, 2, (const VALUE[]){ (a), (b) })
#define CLASS(name) rb_path2class(name)

static sp_Proc *current_block(void) { return sp_cext_block(); }
static sp_Proc *proc_of(VALUE v) {
  sp_RbVal r = sp_cext_rbval(v);
  return r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_PROC ? (sp_Proc *)r.v.p : NULL;
}
static sp_Proc *block_arg(VALUE v) {
  if (NIL_P(v)) return NULL;
  sp_Proc *p = proc_of(v);
  if (!p) rb_raise(rb_eTypeError, "wrong argument type %s (expected Proc)", rb_obj_classname(v));
  return p;
}
static const char *name_of(ID id) {
  const char *name = rb_id2name(id);
  if (!name) rb_raise(rb_eArgError, "unknown method ID");
  return name;
}

static VALUE inspect_list(VALUE list);

/* ---- calls ---- */

/* A call from outside, which reaches public methods alone: rb_funcall and rb_funcallv call any. A name the class says
 * nothing of goes on, to a method_missing. */
static void public_only(VALUE v, ID id, int argc, const VALUE *argv) {
  const VALUE k = rb_obj_class(v), name = ID2SYM(id);
  const int module = rb_type(v) == T_CLASS || rb_type(v) == T_MODULE;   /* (its own are a singleton class's) */
  const char *visibility = module ? ((rb_obj_respond_to)(v, id, 1) ? "private" : NULL)
    : RTEST(CALL1(k, "protected_method_defined?", name)) ? "protected"
    : RTEST(CALL1(k, "private_method_defined?", name)) ? "private" : NULL;
  if (visibility && !(rb_respond_to)(v, id))
    sp_cext_raise_hidden(visibility, name_of(id), sp_cext_rbval(v), sp_cext_rbval(rb_ary_new_from_values(argc, argv)));
}
SP_WEAK VALUE rb_funcallv_public(VALUE v, ID id, int argc, const VALUE *argv) {
  public_only(v, id, argc, argv);
  return rb_funcallv(v, id, argc, argv);
}
SP_WEAK VALUE rb_funcallv_kw(VALUE v, ID id, int argc, const VALUE *argv, int kw) {
  return kw && argc > 0 && rb_type(argv[argc - 1]) == T_HASH ? sp_cext_send_kw(v, name_of(id), argc, argv) : rb_funcallv(v, id, argc, argv);
}
SP_WEAK VALUE rb_funcall_with_block(VALUE v, ID id, int argc, const VALUE *argv, VALUE proc) {
  public_only(v, id, argc, argv);
  return sp_cext_send(v, name_of(id), argc, argv, block_arg(proc));
}
SP_WEAK VALUE rb_funcall_passing_block(VALUE v, ID id, int argc, const VALUE *argv) {
  public_only(v, id, argc, argv);
  return sp_cext_send(v, name_of(id), argc, argv, current_block());
}
VALUE rb_check_funcall(VALUE v, ID id, int argc, const VALUE *argv) {
  return (rb_obj_respond_to)(v, id, 1) ? rb_funcallv(v, id, argc, argv) : Qundef;
}
SP_WEAK void rb_obj_call_init(VALUE v, int argc, const VALUE *argv) { CALLVB(v, "initialize", argc, argv, current_block()); }
SP_WEAK void rb_obj_call_init_kw(VALUE v, int argc, const VALUE *argv, int kw) {
  if (!kw || argc < 1) { rb_obj_call_init(v, argc, argv); return; }
  if (current_block()) rb_raise(rb_eNotImpError, "initialize with keywords and a block is not supported");
  CALLVK(v, "initialize", argc, argv);
}
int rb_get_kwargs(VALUE hash, const ID *table, int required, int optional, VALUE *values) {
  const int rest = optional < 0;
  int found = 0;
  if (rest) optional = -1 - optional;
  VALUE missing = Qnil;
  if (values)
    for (int i = 0; i < required + optional; i++) values[i] = Qundef;
  for (int i = 0; i < required + optional; i++) {
    const VALUE key = ID2SYM(table[i]);
    const VALUE v = NIL_P(hash) ? Qundef : rb_hash_lookup2(hash, key, Qundef);
    if (v == Qundef) {
      if (i < required) {
        if (NIL_P(missing)) missing = rb_ary_new();
        rb_ary_push(missing, key);
      }
      continue;
    }
    found++;
    if (values) {
      values[i] = v;
      rb_hash_delete(hash, key);
    }
  }
  if (!NIL_P(missing))
    rb_raise(rb_eArgError, "missing keyword%s: %" PRIsVALUE, RARRAY_LEN(missing) > 1 ? "s" : "", inspect_list(missing));
  if (!rest && !NIL_P(hash) && (long)RHASH_SIZE(hash) > (values ? 0 : found)) {
    const VALUE unknown = rb_hash_keys(hash);
    if (!values)
      for (int i = 0; i < required + optional; i++) rb_ary_delete(unknown, ID2SYM(table[i]));
    rb_raise(rb_eArgError, "unknown keyword%s: %" PRIsVALUE, RARRAY_LEN(unknown) > 1 ? "s" : "", inspect_list(unknown));
  }
  return found;
}
VALUE rb_extract_keywords(VALUE *hash) {
  const VALUE all = *hash, syms = rb_hash_new(), rest = rb_hash_new(), keys = rb_hash_keys(all);
  for (long i = 0; i < RARRAY_LEN(keys); i++) {
    const VALUE k = rb_ary_entry(keys, i);
    rb_hash_aset(SYMBOL_P(k) ? syms : rest, k, rb_hash_aref(all, k));
  }
  *hash = RHASH_SIZE(rest) ? rest : 0;
  return RHASH_SIZE(syms) || !RHASH_SIZE(all) ? syms : 0;
}

SP_WEAK VALUE rb_proc_new(rb_block_call_func_t fn, VALUE data) {
  return sp_cext_value(sp_box_obj(sp_cext_callback_proc(fn, data), SP_BUILTIN_PROC));
}
VALUE rb_proc_call(VALUE proc, VALUE args) {
  const long n = RARRAY_LEN(args);
  return CALLV(proc, "call", (int)n, sp_cext_array_const_ptr(args));
}
SP_WEAK VALUE rb_proc_call_kw(VALUE proc, VALUE args, int kw) {
  const long n = RARRAY_LEN(args);
  if (!kw || !n || rb_type(rb_ary_entry(args, n - 1)) != T_HASH) return rb_proc_call(proc, args);
  return CALLVK(proc, "call", (int)n, sp_cext_array_const_ptr(args));
}
/* (tools/cext-record.rb NAMED_SENDS: the scan knows the count and the block of each call) */
SP_WEAK VALUE rb_class_new_instance(int argc, const VALUE *argv, VALUE klass) { return CALLV(klass, "new", argc, argv); }
VALUE rb_proc_call_with_block(VALUE proc, int argc, const VALUE *argv, VALUE block) {
  return CALLVB(proc, "call", argc, argv, block_arg(block));
}
SP_WEAK VALUE rb_obj_is_proc(VALUE v) { return RBOOL(proc_of(v) != NULL); }
VALUE rb_obj_method(VALUE v, VALUE name) { return CALL1(v, "method", name); }
VALUE rb_yield_splat(VALUE ary) { return rb_yield_values2((int)RARRAY_LEN(ary), sp_cext_array_const_ptr(ary)); }
VALUE rb_yield_block(RB_BLOCK_CALL_FUNC_ARGLIST(yielded_arg, callback_arg)) {
  (void)yielded_arg; (void)callback_arg; (void)blockarg;
  return rb_yield_values2(argc, argv);
}
void rb_need_block(void) {
  if (!rb_block_given_p()) rb_raise(rb_eLocalJumpError, "no block given");
}
VALUE rb_each(VALUE v) { return CALL0B(v, "each", current_block()); }
int (rb_obj_respond_to)(VALUE v, ID id, int priv) { return RTEST(CALL2(v, "respond_to?", ID2SYM(id), RBOOL(priv))); }
int (rb_respond_to)(VALUE v, ID id) { return RTEST(CALL1(v, "respond_to?", ID2SYM(id))); }
int rb_method_boundp(VALUE klass, ID id, int ex) {
  if (RTEST(CALL1(klass, "method_defined?", ID2SYM(id)))) return 1;
  return !(ex & 1) && RTEST(CALL1(klass, "private_method_defined?", ID2SYM(id)));
}
SP_WEAK VALUE rb_obj_instance_eval(int argc, const VALUE *argv, VALUE self) {
  return CALLVB(self, "instance_eval", argc, argv, current_block());
}
/* The name the running method was defined with, which the calls of an extension that asks for it bring along. */
SP_WEAK ID rb_frame_this_func(void) {
  const sp_cext_named *call = sp_cext_named_call();
  if (!call) rb_raise(rb_eNotImpError, "the name of the running C method is not known here");
  return rb_intern(call->name);
}
/* An Enumerator of a method the extension names: its generator calls the
 * method with the yielder's own Proc for a block. The scan declares those
 * calls (tools/cext-record.rb, Sends#enumerator). */
typedef struct { sp_RbVal obj; const char *name; sp_PolyArray *args; } CextEnum;
static void cext_enum_scan(void *p) {
  CextEnum *call = p;
  sp_mark_rbval(call->obj);
  sp_gc_mark(call->args);
}
sp_RbVal sp_yielder_to_proc(sp_RbVal y);   /* lib/sp_poly_cold.c */
sp_Enumerator *sp_enum_mark_pair(sp_Enumerator *e);
sp_Enumerator *sp_Enumerator_new_gen(void (*gen)(sp_Fiber *), void *cap, sp_RbVal size);   /* lib/sp_cold.c */
sp_Enumerator *sp_enum_set_insp(sp_Enumerator *e, sp_RbVal src, const char *meth, sp_int nargs, sp_RbVal arg);
static void cext_enum_run(sp_Fiber *f) {
  CextEnum *call = f->user_data;
  SP_GC_ROOT(call);
  sp_Proc *block = (sp_Proc *)sp_yielder_to_proc(sp_box_obj(f, SP_BUILTIN_YIELDER)).v.p;
  SP_GC_ROOT(block);
  const sp_RbVal value = sp_cext_dispatch_fn(CEXT_SEND, call->name, call->obj, (int)call->args->len, call->args->data, block);
  f->yielded_value = value;
}
/* Enumerator#size: the extension's function over the receiver, the arguments (0: there are none) and the Enumerator */
static VALUE cext_enum_size(RB_BLOCK_CALL_FUNC_ARGLIST(yielded_arg, call)) {
  (void)yielded_arg; (void)argc; (void)argv; (void)blockarg;
  rb_enumerator_size_func *size = (rb_enumerator_size_func *)(uintptr_t)NUM2ULL(rb_ary_entry(call, 3));
  return size(rb_ary_entry(call, 0), rb_ary_entry(call, 1), rb_ary_entry(call, 2));
}
SP_WEAK VALUE rb_enumeratorize_with_size(VALUE obj, VALUE meth, int argc, const VALUE *argv, rb_enumerator_size_func *size) {
  if (sp_cext_live) return rb_enumeratorize(obj, meth, argc, argv);   /* (Fluxpinel's own) */
  const ID id = NIL_P(meth) ? rb_frame_this_func() : rb_to_id(meth);
  CextEnum *call = sp_gc_alloc(sizeof *call, NULL, cext_enum_scan); SP_GC_ROOT(call);
  call->obj = sp_cext_rbval(obj); call->name = rb_id2name(id); call->args = NULL;
  sp_PolyArray *args = sp_PolyArray_new(); SP_GC_ROOT(args);
  for (int i = 0; i < argc; i++) sp_PolyArray_push(args, sp_cext_rbval(argv[i]));
  sp_gc_wb(call); call->args = args;
  sp_Enumerator *e = sp_enum_mark_pair(sp_Enumerator_new_gen(cext_enum_run, call, sp_box_nil())); SP_GC_ROOT(e);
  sp_enum_set_insp(e, call->obj, call->name, argc, argc == 1 ? args->data[0] : argc ? sp_box_poly_array(args) : sp_box_nil());
  const VALUE made = sp_cext_value(sp_box_obj(e, SP_BUILTIN_ENUMERATOR));
  if (size) {
    const VALUE given = rb_ary_new3(4, obj, argc ? rb_ary_new_from_values(argc, argv) : (VALUE)0, made, ULL2NUM((uintptr_t)size));
    sp_Proc *count = sp_cext_callback_proc(cext_enum_size, given);
    sp_gc_wb(e); e->size = sp_box_obj(count, SP_BUILTIN_PROC);
  }
  return made;
}
SP_WEAK VALUE rb_enumeratorize(VALUE obj, VALUE meth, int argc, const VALUE *argv) {
  return rb_enumeratorize_with_size(obj, meth, argc, argv, NULL);
}

/* ---- classes and constants ---- */

/* (a singleton class answers with the variables of the class it belongs to: rb_cvar_get(CLASS_OF(self), id)) */
VALUE rb_cvar_get(VALUE k, ID id) { return CALL1(sp_cext_attached(k), "class_variable_get", ID2SYM(id)); }
void rb_cvar_set(VALUE k, ID id, VALUE v) { CALL2(sp_cext_attached(k), "class_variable_set", ID2SYM(id), v); }
VALUE rb_cvar_defined(VALUE k, ID id) { return CALL1(sp_cext_attached(k), "class_variable_defined?", ID2SYM(id)); }
VALUE rb_cv_get(VALUE k, const char *name) { return rb_cvar_get(k, rb_intern(name)); }
void rb_cv_set(VALUE k, const char *name, VALUE v) { rb_cvar_set(k, rb_intern(name), v); }
/* What Init requires, the declarations require ahead of it (tools/cext/recorder.c) */
SP_WEAK VALUE rb_require(const char *name) {
  if (!sp_cext_init_running()) rb_raise(rb_eNotImpError, "rb_require(\"%s\") outside Init", name);
  return Qfalse;
}
/* In Init only the order of the definitions counts, and the recorder kept which are a singleton class's. */
SP_WEAK VALUE rb_singleton_class(VALUE v) {
  if (!sp_cext_init_running()) rb_raise(rb_eNotImpError, "rb_singleton_class outside Init");
  return v;
}
/* What changes a class while the program runs: a compiled program's are fixed, so it raises where it is reached. */
VALUE rb_define_class_id(ID id, VALUE superclass) { (void)id; return rb_class_new(superclass); }
SP_WEAK VALUE rb_mod_remove_const(VALUE k, VALUE name) {
  (void)k; rb_raise(rb_eNotImpError, "rb_mod_remove_const(%+"PRIsVALUE") is not supported in a compiled program", name);
}
SP_WEAK VALUE rb_mod_module_eval(int argc, const VALUE *argv, VALUE k) {
  (void)argc; (void)argv; rb_raise(rb_eNotImpError, "rb_mod_module_eval on %+"PRIsVALUE" is not supported in a compiled program", k);
}
SP_WEAK VALUE rb_call_super(int argc, const VALUE *argv) {
  (void)argc; (void)argv; rb_raise(rb_eNotImpError, "rb_call_super: the method a C method overrides is not known here");
}
VALUE rb_class_superclass(VALUE k) { return CALL0(k, "superclass"); }
VALUE rb_mod_name(VALUE k) { return CALL0(k, "name"); }
VALUE rb_class_path(VALUE k) { return CALL0(k, "to_s"); }
VALUE rb_class_real(VALUE k) {
  const VALUE of = sp_cext_attached(k);
  return of == k ? k : rb_obj_class(of);
}
VALUE rb_class_name(VALUE k) { return rb_class_path(rb_class_real(k)); }
VALUE rb_mod_ancestors(VALUE k) { return CALL0(k, "ancestors"); }
VALUE rb_path_to_class(VALUE path) { return rb_path2class(sp_cext_string_value_cstr(&path)); }

/* ---- a C pointer in an object ---- */

/* the untyped data object: a type for each pair of functions */
typedef struct Untyped {
  rb_data_type_t type;
  struct Untyped *next;
} Untyped;
static Untyped *untyped;

VALUE rb_data_object_wrap(VALUE klass, void *data, RUBY_DATA_FUNC mark, RUBY_DATA_FUNC dfree) {
  Untyped *t = untyped;
  while (t && (t->type.function.dmark != mark || t->type.function.dfree != dfree)) t = t->next;
  if (!t) {
    t = calloc(1, sizeof *t);
    if (!t) rb_memerror();
    t->type.wrap_struct_name = NULL;   /* rb_check_typeddata names the class */
    t->type.function.dmark = mark;
    t->type.function.dfree = dfree;
    t->next = untyped;
    untyped = t;
  }
  return rb_data_typed_object_wrap(klass ? klass : rb_cObject, data, &t->type);
}
VALUE rb_data_object_zalloc(VALUE klass, size_t size, RUBY_DATA_FUNC mark, RUBY_DATA_FUNC dfree) {
  VALUE v = rb_data_object_wrap(klass, NULL, mark, dfree);
  DATA_PTR(v) = ruby_xcalloc(1, size);
  return v;
}
/* The object leaves the type it shares for one of its own, which its
 * finalizer frees, so that a function assigned here is for this object alone. */
struct RData *sp_cext_rdata(VALUE v) {
  sp_cext_data *d = sp_cext_data_of(v);
  if (!d || !d->cext_type || sp_cext_typeddata_p(v))
    rb_raise(rb_eTypeError, "RDATA of %s, which Data_Wrap_Struct did not make", rb_obj_classname(v));
  _Static_assert(offsetof(struct RData, dfree) == offsetof(rb_data_type_t, function.dfree) &&
                 offsetof(struct RData, dmark) == offsetof(rb_data_type_t, function.dmark) &&
                 offsetof(struct RData, data) == offsetof(rb_data_type_t, data), "struct RData is a view of an rb_data_type_t");
  if (!(d->cext_type->flags & SP_CEXT_TYPE_OWN)) {
    rb_data_type_t *own = malloc(sizeof *own);
    if (!own) rb_memerror();
    *own = *d->cext_type;
    own->flags |= SP_CEXT_TYPE_OWN;
    d->cext_type = own;
  }
  ((rb_data_type_t *)(uintptr_t)d->cext_type)->data = d->cext_data;
  return (struct RData *)(uintptr_t)d->cext_type;
}
int sp_cext_typeddata_p(VALUE v) {
  const sp_cext_data *d = sp_cext_data_of(v);
  if (!d || !d->cext_type || (d->cext_type->flags & SP_CEXT_TYPE_OWN)) return 0;
  for (const Untyped *t = untyped; t; t = t->next)
    if (d->cext_type == &t->type) return 0;
  return 1;
}
int rb_typeddata_is_kind_of(VALUE v, const rb_data_type_t *type) {
  const sp_cext_data *d = sp_cext_data_of(v);
  return d && sp_cext_data_is_kind_of(d, type);
}
void rb_gc(void) { rb_gc_start(); }
void rb_gc_mark_maybe(VALUE v) { rb_gc_mark(v); }
void rb_gc_adjust_memory_usage(ssize_t n) { (void)n; }
int rb_during_gc(void) { return 0; }

/* ---- objects ---- */

VALUE rb_obj_dup(VALUE v) { return CALL0(v, "dup"); }
VALUE rb_obj_clone(VALUE v) { return CALL0(v, "clone"); }
VALUE rb_obj_id(VALUE v) { return CALL0(v, "object_id"); }
VALUE rb_obj_is_instance_of(VALUE v, VALUE k) { return CALL1(v, "instance_of?", k); }
VALUE rb_obj_instance_variables(VALUE v) { return CALL0(v, "instance_variables"); }
VALUE rb_obj_init_copy(VALUE v, VALUE orig) {
  if (v == orig) return v;
  rb_check_frozen(v);
  if (rb_obj_class(v) != rb_obj_class(orig)) rb_raise(rb_eTypeError, "initialize_copy should take same class object");
  return v;
}
VALUE rb_inspect(VALUE v) { return (rb_obj_as_string)(CALL0(v, "inspect")); }
VALUE rb_any_to_s(VALUE v) { return rb_sprintf("#<%s:%p>", rb_obj_classname(v), (void *)v); }
VALUE rb_hash(VALUE v) { return CALL0(v, "hash"); }
void rb_cmperr(VALUE a, VALUE b) {
  const int shown = SPECIAL_CONST_P(b) || rb_type(b) == T_FLOAT;
  rb_raise(rb_eArgError, "comparison of %s with %" PRIsVALUE " failed", rb_obj_classname(a), shown ? rb_inspect(b) : rb_obj_class(b));
}
int rb_cmpint(VALUE v, VALUE a, VALUE b) {
  if (NIL_P(v)) rb_cmperr(a, b);
  if (FIXNUM_P(v)) return FIX2LONG(v) > 0 ? 1 : FIX2LONG(v) < 0 ? -1 : 0;
  return RTEST(CALL1(v, ">", INT2FIX(0))) ? 1 : RTEST(CALL1(v, "<", INT2FIX(0))) ? -1 : 0;
}
static VALUE inspect_list(VALUE list) {
  VALUE text = rb_utf8_str_new_cstr("");
  for (long i = 0; i < RARRAY_LEN(list); i++) {
    if (i) rb_str_cat_cstr(text, ", ");
    rb_str_append(text, rb_inspect(rb_ary_entry(list, i)));
  }
  return text;
}
static const char *what(VALUE v) {
  return NIL_P(v) ? "nil" : v == Qtrue ? "true" : v == Qfalse ? "false" : rb_obj_classname(v);
}
/* The conversions CRuby's own functions name, each with its method; the one
 * whose method an extension names is a macro for a compiled program, whose
 * scan reads the name (ruby/spinel_record.h). */
static VALUE converted(VALUE v, int type, const char *tname, const char *method, VALUE result) {
  return sp_cext_check_convert(v, type, tname, method, result);
}
VALUE (rb_check_string_type)(VALUE v) {
  if (rb_type(v) == T_STRING) return v;
  return converted(v, T_STRING, "String", "to_str", (rb_obj_respond_to)(v, rb_intern("to_str"), 1) ? CALL0(v, "to_str") : Qnil);
}
VALUE rb_check_array_type(VALUE v) {
  if (rb_type(v) == T_ARRAY) return v;
  return converted(v, T_ARRAY, "Array", "to_ary", (rb_obj_respond_to)(v, rb_intern("to_ary"), 1) ? CALL0(v, "to_ary") : Qnil);
}
VALUE rb_check_hash_type(VALUE v) {
  if (rb_type(v) == T_HASH) return v;
  return converted(v, T_HASH, "Hash", "to_hash", (rb_obj_respond_to)(v, rb_intern("to_hash"), 1) ? CALL0(v, "to_hash") : Qnil);
}
/* rb_convert_type of what the check answered: nil is a TypeError */
VALUE sp_cext_convert_must(VALUE v, const char *tname, const char *method, VALUE result) {
  if (NIL_P(result))
    rb_raise(rb_eTypeError, !strncmp(method, "to_", 3) && strlen(method) == 4 ? "can't convert %s into %s" : "no implicit conversion of %s into %s",
             what(v), tname);
  return result;
}
VALUE (rb_obj_as_string)(VALUE v) { return rb_type(v) == T_STRING ? v : sp_cext_obj_as_string(v, CALL0(v, "to_s")); }
VALUE sp_cext_string_value(volatile VALUE *v) {
  const VALUE value = *v;
  if (rb_type(value) == T_STRING) return value;
  return *v = sp_cext_to_str(value, (rb_obj_respond_to)(value, rb_intern("to_str"), 1) ? CALL0(value, "to_str") : Qundef);
}
char *sp_cext_string_value_ptr(volatile VALUE *v) { return RSTRING_PTR(sp_cext_string_value(v)); }
char *sp_cext_string_value_cstr(volatile VALUE *v) { return sp_cext_string_cstr(sp_cext_string_value(v)); }
void rb_error_frozen_object(VALUE v) {
  rb_raise(rb_eFrozenError, "can't modify frozen %s: %" PRIsVALUE, rb_obj_classname(v), rb_inspect(v));
}
void rb_error_frozen(const char *what) { rb_raise(rb_eFrozenError, "can't modify frozen %s", what); }
void rb_check_frozen(VALUE v) {
  if (OBJ_FROZEN(v)) rb_error_frozen_object(v);
}
void rb_check_arity(int argc, int min, int max) {
  if (argc < min || (max != UNLIMITED_ARGUMENTS && argc > max)) rb_error_arity(argc, min, max);
}
VALUE rb_Integer(VALUE v) { return FIXNUM_P(v) ? v : CALL1(rb_mKernel, "Integer", v); }
VALUE rb_Float(VALUE v) { return CALL1(rb_mKernel, "Float", v); }
VALUE rb_String(VALUE v) { return CALL1(rb_mKernel, "String", v); }
VALUE rb_Array(VALUE v) { return CALL1(rb_mKernel, "Array", v); }
VALUE rb_Hash(VALUE v) { return CALL1(rb_mKernel, "Hash", v); }
VALUE rb_to_int(VALUE v) {
  if (RB_INTEGER_TYPE_P(v)) return v;
  if (!(rb_obj_respond_to)(v, rb_intern("to_int"), 1)) rb_raise(rb_eTypeError, "no implicit conversion of %s into Integer", what(v));
  const VALUE n = CALL0(v, "to_int");
  if (!RB_INTEGER_TYPE_P(n))
    rb_raise(rb_eTypeError, "can't convert %s to Integer (%s#to_int gives %s)", what(v), what(v), rb_obj_classname(n));
  return n;
}
/* nil for what has no such conversion, where rb_to_int and rb_to_float raise */
VALUE rb_check_to_int(VALUE v) {
  if (RB_INTEGER_TYPE_P(v)) return v;
  const VALUE n = (rb_obj_respond_to)(v, rb_intern("to_int"), 1) ? CALL0(v, "to_int") : Qnil;
  return RB_INTEGER_TYPE_P(n) ? n : Qnil;
}
VALUE rb_check_to_float(VALUE v) {
  if (rb_type(v) == T_FLOAT) return v;
  return RTEST(rb_obj_is_kind_of(v, rb_cNumeric)) ? CALL0(v, "to_f") : Qnil;
}
VALUE rb_to_float(VALUE v) {
  if (!RTEST(rb_obj_is_kind_of(v, rb_cNumeric))) rb_raise(rb_eTypeError, "can't convert %s into Float", what(v));
  return rb_check_to_float(v);
}
VALUE rb_to_symbol(VALUE v) {
  if (SYMBOL_P(v)) return v;
  const VALUE s = (rb_check_string_type)(v);
  if (NIL_P(s)) rb_raise(rb_eTypeError, "%" PRIsVALUE " is not a symbol nor a string", rb_inspect(v));
  return rb_str_intern(s);
}
ID rb_to_id(VALUE v) { return SYM2ID(rb_to_symbol(v)); }
ID rb_sym2id(VALUE v) {
  Check_Type(v, T_SYMBOL);
  return SYM2ID(v);
}
VALUE rb_id2sym(ID id) { return ID2SYM(id); }
VALUE rb_id2str(ID id) { return rb_sym2str(ID2SYM(id)); }
VALUE rb_sym_to_s(VALUE symbol) { return rb_str_dup(CALL0(symbol, "to_s")); }
/* What a name is the name of, as Ruby's parser tells: 0 for an operator and for `empty?` */
enum { NAME_OTHER, NAME_LOCAL, NAME_CONST, NAME_IVAR, NAME_CVAR, NAME_GVAR, NAME_ATTRSET };
static int name_kind(ID id) {
  const char *name = rb_id2name(id);
  if (!name) return NAME_OTHER;
  if (!strcmp(name, "[]=")) return NAME_ATTRSET;
  const int sigil = name[0] == '$' ? NAME_GVAR : name[0] == '@' ? (name[1] == '@' ? NAME_CVAR : NAME_IVAR) : 0;
  const char *p = name + (sigil == NAME_CVAR ? 2 : sigil ? 1 : 0), *start = p;
  while (*p == '_' || (*p & 0x80) || isalnum((unsigned char)*p)) p++;
  if (sigil == NAME_GVAR && *start == '-') return start[1] && !start[2] ? NAME_GVAR : NAME_OTHER;
  if (sigil == NAME_GVAR) return p[0] ? (p == start && !p[1] ? NAME_GVAR : NAME_OTHER) : p > start ? NAME_GVAR : NAME_OTHER;
  if (p == start || isdigit((unsigned char)*start)) return NAME_OTHER;
  if (sigil) return *p ? NAME_OTHER : sigil;
  if (*p == '=' && !p[1]) return NAME_ATTRSET;
  if (*p) return NAME_OTHER;
  return isupper((unsigned char)*start) ? NAME_CONST : NAME_LOCAL;
}
int rb_is_const_id(ID id) { return name_kind(id) == NAME_CONST; }
int rb_is_global_id(ID id) { return name_kind(id) == NAME_GVAR; }
int rb_is_instance_id(ID id) { return name_kind(id) == NAME_IVAR; }
int rb_is_class_id(ID id) { return name_kind(id) == NAME_CVAR; }
int rb_is_local_id(ID id) { return name_kind(id) == NAME_LOCAL; }
int rb_is_attrset_id(ID id) { return name_kind(id) == NAME_ATTRSET; }
ID rb_intern_str(VALUE v) { return SYM2ID(rb_str_intern(v)); }
ID rb_check_id(volatile VALUE *v) { return rb_to_id(*v); }
VALUE rb_uint2inum(uintptr_t n) { return ULL2NUM(n); }
VALUE rb_int2inum(intptr_t n) { return LL2NUM(n); }
VALUE rb_int2big(intptr_t n) { return LL2NUM(n); }
VALUE rb_uint2big(uintptr_t n) { return ULL2NUM(n); }
VALUE rb_big_norm(VALUE v) { return v; }
/* An Integer of any size, where to_i and Integer() of a program without promotion raise past 64 bits: here the value is a
   boxed one in any case. */
VALUE rb_str_to_inum(VALUE v, int base, int strict) {
  if (!sp_cext_live) return sp_cext_value(sp_cext_str_to_inum(sp_cext_rbval(rb_str_to_str(v)), base, strict));
  if (base < 0) base = base == -10 ? 0 : -base;   /* (which reads a prefix as to_i(0) does) */
  if (!strict) return CALL1(v, "to_i", INT2FIX(base));
  return CALL2(rb_mKernel, "Integer", v, INT2FIX(base));
}
/* (with a base of 0 or less CRuby, which has no length here, reads no prefix: 0x1f is 0, and 010 is 10) */
VALUE rb_cstr_to_inum(const char *s, int base, int strict) {
  if (base <= 0) {
    base = base < -1 ? -base : 10;
    const char *p = s;
    while (ISSPACE((unsigned char)*p)) p++;
    if (*p == '+' || *p == '-') p++;
    const char mark = base == 16 ? 'x' : base == 10 ? 'd' : base == 8 ? 'o' : base == 2 ? 'b' : 0;
    if (mark && *p == '0' && (p[1] | 0x20) == mark) {
      if (strict) rb_raise(rb_eArgError, "invalid value for Integer(): %+"PRIsVALUE, rb_utf8_str_new_cstr(s));
      return INT2FIX(0);
    }
  }
  return rb_str_to_inum(rb_utf8_str_new_cstr(s), base, strict);
}
VALUE rb_cstr2inum(const char *s, int base) { return rb_cstr_to_inum(s, base, base == 0); }
VALUE rb_dbl2big(double d) { return CALL0(DBL2NUM(d), "to_i"); }
VALUE rb_big2str(VALUE v, int base) { return CALL1(v, "to_s", INT2NUM(base)); }
VALUE rb_big_cmp(VALUE a, VALUE b) { return CALL1(a, "<=>", b); }
double rb_big2dbl(VALUE v) { return rb_num2dbl(v); }
double rb_float_value(VALUE v) { return rb_num2dbl(v); }

/* ---- Strings and encodings ---- */

/* bytes, as CRuby's are, unless a VALUE's text (PRIsVALUE) goes in */
SP_WEAK VALUE rb_vsprintf(const char *fmt, va_list ap) {
  SP_GC_SAVE();
  const char *s = sp_cext_format(fmt, ap, NULL);
  SP_GC_ROOT_STR(s);
  const long n = (long)sp_str_byte_len(s);
  return strstr(fmt, RUBY_PRI_VALUE_MARK) ? rb_utf8_str_new(s, n) : rb_str_new(s, n);
}
#define FORMAT(var, fmt) va_list ap; va_start(ap, fmt); VALUE var = rb_vsprintf(fmt, ap); va_end(ap)
/* the text's bytes go in as they are, but for a VALUE's, whose encoding counts unless v holds bytes of no encoding */
static VALUE cat_formatted(VALUE v, VALUE s, const char *fmt) {
  const int bytes = !strstr(fmt, RUBY_PRI_VALUE_MARK) ||
    (rb_enc_get_index(v) == rb_ascii8bit_encindex() && !ENC_CODERANGE_ASCIIONLY(s) && !ENC_CODERANGE_ASCIIONLY(v));
  return bytes ? rb_str_cat(v, RSTRING_PTR(s), RSTRING_LEN(s)) : rb_str_append(v, s);
}
VALUE rb_str_vcatf(VALUE v, const char *fmt, va_list ap) { return cat_formatted(v, rb_vsprintf(fmt, ap), fmt); }
VALUE rb_str_catf(VALUE v, const char *fmt, ...) { FORMAT(s, fmt); return cat_formatted(v, s, fmt); }
VALUE rb_enc_sprintf(rb_encoding *enc, const char *fmt, ...) { FORMAT(s, fmt); return enc ? rb_enc_associate(s, enc) : s; }
VALUE rb_str_format(int argc, const VALUE *argv, VALUE fmt) { return CALL1(fmt, "%", rb_ary_new_from_values(argc, argv)); }
VALUE rb_str_append(VALUE v, VALUE s) {
  s = sp_cext_string_value(&s);
  /* the bytes go straight in where both are of one encoding, or the new ones are ASCII */
  const sp_RbVal to = sp_cext_rbval(v);
  if (v != s && to.tag == SP_TAG_OBJ && to.cls_id == SP_BUILTIN_STRBUF && (rb_enc_get_index(v) == rb_enc_get_index(s) || ENC_CODERANGE_ASCIIONLY(s)))
    return rb_str_cat(v, RSTRING_PTR(s), RSTRING_LEN(s));
  return CALL1(v, "<<", s);
}
VALUE rb_str_buf_append(VALUE v, VALUE s) { return rb_str_append(v, s); }
VALUE rb_str_concat(VALUE v, VALUE s) { return rb_type(s) == T_STRING ? rb_str_append(v, s) : CALL1(v, "<<", s); }
VALUE rb_str_split(VALUE v, const char *sep) { return CALL1(v, "split", rb_utf8_str_new_cstr(sep)); }
VALUE rb_str_times(VALUE v, VALUE n) { return CALL1(v, "*", n); }
VALUE rb_str_length(VALUE v) { return CALL0(v, "length"); }
long rb_str_strlen(VALUE v) { return NUM2LONG(rb_str_length(v)); }
long rb_str_offset(VALUE v, long pos) { return RSTRING_LEN(rb_str_substr(v, 0, pos)); }
VALUE rb_str_subseq(VALUE v, long at, long len) { return CALL2(v, "byteslice", LONG2NUM(at), LONG2NUM(len)); }
VALUE rb_str_new_shared(VALUE v) { return rb_str_dup(v); }
VALUE rb_str_new_static(const char *s, long n) { return rb_str_new(s, n); }
VALUE rb_str_inspect(VALUE v) { return CALL0(v, "inspect"); }
VALUE rb_str_dump(VALUE v) { return CALL0(v, "dump"); }
VALUE rb_str_equal(VALUE a, VALUE b) { return a == b ? Qtrue : CALL1(a, "==", b); }
int rb_str_cmp(VALUE a, VALUE b) { return FIX2INT(CALL1(a, "<=>", b)); }
VALUE rb_str_locktmp(VALUE v) { return v; }
VALUE rb_str_unlocktmp(VALUE v) { return v; }
VALUE rb_str_export(VALUE v) { return v; }
VALUE rb_str_export_locale(VALUE v) { return v; }
VALUE rb_str_scrub(VALUE v, VALUE repl) {
  if (RTEST(CALL0(v, "valid_encoding?"))) return Qnil;
  return NIL_P(repl) ? CALL0(v, "scrub") : CALL1(v, "scrub", repl);
}
VALUE rb_str_to_str(VALUE v) { return sp_cext_string_value(&v); }
VALUE rb_str_to_interned_str(VALUE v) { return rb_str_new_frozen(v); }
VALUE rb_interned_str(const char *s, long n) { return rb_enc_interned_str(s, n, rb_usascii_encoding()); }
static long cstr_len(const char *s) { if (!s) rb_raise(rb_eArgError, "NULL pointer given"); return (long)strlen(s); }
VALUE rb_interned_str_cstr(const char *s) { return rb_interned_str(s, cstr_len(s)); }

/* a String of an encoding that a String of spinel can lack: US-ASCII is
   UTF-8 when the bytes are ASCII, and binary when they are not */
static VALUE string_in(const char *s, long n, rb_encoding *enc) {
  if (enc == rb_usascii_encoding())
    for (long i = 0; s && i < n; i++)
      if ((unsigned char)s[i] >= 0x80) return rb_str_new(s, n);
  return rb_enc_str_new(s, n, enc);
}
VALUE rb_usascii_str_new(const char *s, long n) { return string_in(s, n, rb_usascii_encoding()); }
VALUE rb_usascii_str_new_cstr(const char *s) { return rb_usascii_str_new(s, cstr_len(s)); }
VALUE rb_external_str_new_with_enc(const char *s, long n, rb_encoding *enc) { return string_in(s, n, enc); }
VALUE rb_external_str_new(const char *s, long n) { return rb_utf8_str_new(s, n); }
VALUE rb_external_str_new_cstr(const char *s) { return rb_utf8_str_new_cstr(s); }
VALUE rb_locale_str_new(const char *s, long n) { return rb_utf8_str_new(s, n); }
VALUE rb_locale_str_new_cstr(const char *s) { return rb_utf8_str_new_cstr(s); }
VALUE rb_filesystem_str_new(const char *s, long n) { return rb_utf8_str_new(s, n); }
VALUE rb_filesystem_str_new_cstr(const char *s) { return rb_utf8_str_new_cstr(s); }
VALUE rb_enc_str_new_cstr(const char *s, rb_encoding *enc) { return string_in(s, cstr_len(s), enc); }
VALUE rb_enc_str_buf_cat(VALUE v, const char *s, long n, rb_encoding *enc) { return enc ? rb_str_append(v, rb_enc_str_new(s, n, enc)) : rb_str_cat(v, s, n); }
static VALUE encode_from(VALUE args) {
  const VALUE *a = (const VALUE *)args;
  return sp_cext_str_encode(a[0], (rb_encoding *)a[1], (rb_encoding *)a[2]);
}
/* v itself when there is nothing to convert, or no way to, as in CRuby */
VALUE rb_str_conv_enc(VALUE v, rb_encoding *from, rb_encoding *to) {
  if (!to) return v;
  if (!from) from = rb_enc_get(v);
  if (from == to) return v;
  const bool ascii = rb_enc_asciicompat(to) && rb_enc_asciicompat(from) && rb_enc_str_asciionly_p(v);
  if (ascii || to == rb_ascii8bit_encoding()) return rb_enc_get(v) == to ? v : rb_enc_associate(rb_str_dup(v), to);
  int state = 0;
  const VALUE args[] = { v, (VALUE)from, (VALUE)to };
  const VALUE out = rb_protect(encode_from, (VALUE)args, &state);
  if (!state) return out;
  rb_set_errinfo(Qnil);
  return v;
}
VALUE rb_str_export_to_enc(VALUE v, rb_encoding *to) { return rb_str_conv_enc(v, rb_enc_get(v), to); }
rb_encoding *rb_enc_find(const char *name) {
  const int i = rb_enc_find_index(name);
  return i < 0 ? NULL : rb_enc_from_index(i);
}
/* an Encoding prints its name; anything else is the name */
static VALUE encoding_name(VALUE v) {
  if (rb_type(v) == T_STRING) return v;
  return RTEST(rb_obj_is_kind_of(v, rb_cEncoding)) ? CALL0(v, "to_s") : sp_cext_string_value(&v);
}
int rb_to_encoding_index(VALUE v) { return rb_enc_find_index(sp_cext_string_cstr(encoding_name(v))); }
rb_encoding *rb_to_encoding(VALUE v) {
  const VALUE name = encoding_name(v);
  rb_encoding *enc = rb_enc_find(sp_cext_string_cstr(name));
  if (!enc) rb_raise(rb_eArgError, "unknown encoding name - %" PRIsVALUE, v);
  return enc;
}
rb_encoding *rb_default_external_encoding(void) { return rb_utf8_encoding(); }
rb_encoding *rb_locale_encoding(void) { return rb_utf8_encoding(); }
rb_encoding *rb_filesystem_encoding(void) { return rb_utf8_encoding(); }
VALUE rb_enc_default_external(void) { return rb_enc_from_encoding(rb_utf8_encoding()); }
VALUE rb_enc_default_internal(void) { return CALL0(rb_cEncoding, "default_internal"); }
int rb_enc_str_asciionly_p(VALUE v) { return rb_enc_str_asciicompat_p(v) && rb_enc_str_coderange(v) == ENC_CODERANGE_7BIT; }
int rb_enc_str_asciicompat_p(VALUE v) { return rb_enc_asciicompat(rb_enc_get(v)); }
int rb_enc_mbminlen(rb_encoding *enc) {
  const char *name = rb_enc_name(enc);
  const size_t n = strlen(name);
  if (strncmp(name, "UTF-", 4) || n != 8) return 1; /* the ones with a byte order: UTF-16LE */
  return name[4] == '1' ? 2 : 4;
}
/* of two Strings, as rb_enc_compatible chooses */
rb_encoding *rb_enc_compatible(VALUE a, VALUE b) {
  if (SYMBOL_P(a)) a = rb_sym2str(a);
  if (SYMBOL_P(b)) b = rb_sym2str(b);
  rb_encoding *ea = rb_enc_get(a), *eb = rb_enc_get(b);
  if (!ea || !eb || ea == eb) return ea == eb ? ea : NULL;
  if (RB_TYPE_P(b, T_STRING) && RSTRING_LEN(b) == 0) return ea;
  if (RB_TYPE_P(a, T_STRING) && RSTRING_LEN(a) == 0) return rb_enc_asciicompat(ea) && rb_enc_str_asciionly_p(b) ? ea : eb;
  if (!rb_enc_asciicompat(ea) || !rb_enc_asciicompat(eb)) return NULL;
  if (rb_enc_str_asciionly_p(b)) return ea;
  return rb_enc_str_asciionly_p(a) ? eb : NULL;
}
extern void sp_str_enc_incompatible_modes(int, int);
rb_encoding *rb_enc_check(VALUE a, VALUE b) {
  rb_encoding *enc = rb_enc_compatible(a, b);
  if (!rb_enc_get(a) || !rb_enc_get(b)) rb_raise(rb_eTypeError, "expected a String");
  if (!enc) sp_str_enc_incompatible_modes(sp_encoding_mode_of_name(rb_enc_name(rb_enc_get(a))), sp_encoding_mode_of_name(rb_enc_name(rb_enc_get(b))));
  return enc;
}
void rb_enc_copy(VALUE to, VALUE from) { rb_enc_associate(to, rb_enc_get(from)); }
VALUE rb_obj_encoding(VALUE v) { return RTEST(rb_obj_is_kind_of(v, rb_cEncoding)) ? v : CALL0(v, "encoding"); }
VALUE rb_enc_symname_p(const char *s, rb_encoding *enc) {
  (void)enc;
  const VALUE text = rb_inspect(ID2SYM(rb_intern(s)));
  return RBOOL(RSTRING_LEN(text) > 1 && RSTRING_PTR(text)[1] != '"');
}
ID rb_intern_enc_(const char *s, long n, rb_encoding *enc) { (void)enc; return rb_intern2(s, n); }
VALUE rb_check_symbol_cstr(const char *p, long len, rb_encoding *enc) { return ID2SYM(rb_intern_enc_(p, len, enc)); }
VALUE rb_get_path(VALUE v) {
  if (rb_type(v) != T_STRING && (rb_respond_to)(v, rb_intern("to_path"))) v = CALL0(v, "to_path");
  v = sp_cext_string_value(&v);
  if (memchr(RSTRING_PTR(v), 0, (size_t)RSTRING_LEN(v))) rb_raise(rb_eArgError, "path name contains null byte");
  return v;
}
VALUE rb_str_encode_ospath(VALUE path) { return path; }   /* a path as the system takes it: the String itself here */

/* ---- Arrays, Hashes, Ranges and other values ---- */

/* RARRAY_PTR: the running call's buffer (lib/sp_cext.c), or for an interpreter a copy */
VALUE *sp_cext_array_ptr(VALUE v, int writes) {
  VALUE *view = sp_cext_array_view(v, writes);
  if (view) return view;
  const long n = RARRAY_LEN(v);
  VALUE hold;
  VALUE *p = (VALUE *)sp_cext_allocv(&hold, sizeof *p, (size_t)n + 1);
  for (long i = 0; i < n; i++) p[i] = rb_ary_entry(v, i);
  return p;
}
const VALUE *sp_cext_array_const_ptr(VALUE v) { return sp_cext_array_ptr(v, 0); }
VALUE rb_assoc_new(VALUE a, VALUE b) { return rb_ary_new_from_args(2, a, b); }
VALUE rb_ary_cat(VALUE v, const VALUE *items, long n) {
  for (long i = 0; i < n; i++) rb_ary_push(v, items[i]);
  return v;
}
VALUE rb_ary_clear(VALUE v) { return CALL0(v, "clear"); }
VALUE rb_ary_concat(VALUE v, VALUE w) { return CALL1(v, "concat", w); }
VALUE rb_ary_plus(VALUE v, VALUE w) { return CALL1(v, "+", w); }
VALUE rb_ary_delete_at(VALUE v, long i) { return CALL1(v, "delete_at", LONG2NUM(i)); }
VALUE rb_ary_aref(int argc, const VALUE *argv, VALUE v) {
  rb_check_arity(argc, 1, 2);
  return CALLV(v, "[]", argc, argv);
}
VALUE rb_ary_dup(VALUE v) { return rb_ary_subseq(v, 0, RARRAY_LEN(v)); }
VALUE rb_ary_each(VALUE v) {
  for (long i = 0; i < RARRAY_LEN(v); i++) rb_yield(rb_ary_entry(v, i));
  return v;
}
VALUE rb_ary_freeze(VALUE v) { return rb_obj_freeze(v); }
VALUE rb_ary_includes(VALUE v, VALUE x) { return CALL1(v, "include?", x); }
VALUE rb_ary_join(VALUE v, VALUE sep) { return CALL1(v, "join", NIL_P(sep) ? sep : sp_cext_string_value(&sep)); }
VALUE rb_ary_reverse(VALUE v) { return CALL0(v, "reverse!"); }
VALUE rb_ary_shift(VALUE v) { return CALL0(v, "shift"); }
VALUE rb_ary_unshift(VALUE v, VALUE x) { return CALL1(v, "unshift", x); }
VALUE rb_ary_sort(VALUE v) { return CALL0(v, "sort"); }
VALUE rb_ary_sort_bang(VALUE v) { return CALL0(v, "sort!"); }
VALUE rb_ary_to_ary(VALUE v) {
  const VALUE a = rb_check_array_type(v);
  return NIL_P(a) ? rb_ary_new_from_args(1, v) : a;
}
VALUE rb_ary_to_s(VALUE v) { return CALL0(v, "to_s"); }
VALUE rb_ary_replace(VALUE v, VALUE w) { return CALL1(v, "replace", w); }
VALUE rb_ary_resize(VALUE v, long n) {
  const long len = RARRAY_LEN(v);
  if (n > len) rb_ary_store(v, n - 1, Qnil);
  else if (n < len) CALL2(v, "slice!", LONG2NUM(n), LONG2NUM(len - n));
  return v;
}
VALUE rb_hash_delete(VALUE h, VALUE k) { return CALL1(h, "delete", k); }
VALUE rb_hash_delete_if(VALUE h) { return CALL0B(h, "delete_if", current_block()); }
VALUE rb_hash_fetch(VALUE h, VALUE k) { return CALL1(h, "fetch", k); }
VALUE rb_hash_has_key(VALUE h, VALUE k) { return RBOOL(rb_hash_lookup2(h, k, Qundef) != Qundef); }
static int key_step(VALUE k, VALUE v, VALUE list) { (void)v; rb_ary_push(list, k); return ST_CONTINUE; }
static int value_step(VALUE k, VALUE v, VALUE list) { (void)k; rb_ary_push(list, v); return ST_CONTINUE; }
VALUE rb_hash_keys(VALUE h) {
  VALUE list = rb_ary_new_capa((long)RHASH_SIZE(h));
  rb_hash_foreach(h, key_step, list);
  return list;
}
VALUE rb_hash_values(VALUE h) {
  VALUE list = rb_ary_new_capa((long)RHASH_SIZE(h));
  rb_hash_foreach(h, value_step, list);
  return list;
}
VALUE rb_hash_size(VALUE h) { return SIZET2NUM(RHASH_SIZE(h)); }
size_t rb_hash_size_num(VALUE h) { return RHASH_SIZE(h); }
VALUE rb_hash_update_by(VALUE h, VALUE other, void *fn) {
  VALUE (*merge)(VALUE, VALUE, VALUE) = (VALUE (*)(VALUE, VALUE, VALUE))fn;
  if (!merge) return CALL1(h, "update", other);
  const VALUE keys = rb_hash_keys(other);
  for (long i = 0; i < RARRAY_LEN(keys); i++) {
    const VALUE k = rb_ary_entry(keys, i), v = rb_hash_aref(other, k);
    rb_hash_aset(h, k, RTEST(rb_hash_has_key(h, k)) ? merge(k, rb_hash_aref(h, k), v) : v);
  }
  return h;
}
VALUE rb_hash_set_ifnone(VALUE h, VALUE v) {
  CALL1(h, "default=", v);
  return h;
}
void rb_hash_bulk_insert(long n, const VALUE *argv, VALUE h) {
  for (long i = 0; i + 1 < n; i += 2) rb_hash_aset(h, argv[i], argv[i + 1]);
}
VALUE rb_ident_hash_new(void) { return CALL0(rb_hash_new(), "compare_by_identity"); }
VALUE rb_range_new(VALUE a, VALUE b, int excl) { return CALL3(rb_cRange, "new", a, b, RBOOL(excl)); }
int rb_range_values(VALUE r, VALUE *beg, VALUE *end, int *excl) {
  if (!RTEST(rb_obj_is_kind_of(r, rb_cRange))) return 0;
  *beg = CALL0(r, "begin");
  *end = CALL0(r, "end");
  *excl = RTEST(CALL0(r, "exclude_end?"));
  return 1;
}
int rb_arithmetic_sequence_extract(VALUE value, rb_arithmetic_sequence_components_t *parts) {
  parts->step = INT2FIX(1);
  return rb_range_values(value, &parts->begin, &parts->end, &parts->exclude_end) || sp_cext_sequence_parts(value, parts);
}
/* CRuby's: err 0 or 2 lets the end pass len, and 1 or 2 raises */
VALUE rb_range_beg_len(VALUE r, long *begp, long *lenp, long len, int err) {
  VALUE b, e;
  int excl;
  if (!rb_range_values(r, &b, &e, &excl)) return Qfalse;
  long beg = NIL_P(b) ? 0 : NUM2LONG(b), end = NIL_P(e) ? -1 : NUM2LONG(e);
  if (NIL_P(e)) excl = 0;
  if (beg < 0 && (beg += len) < 0) goto out;
  if (end < 0) end += len;
  if (!excl) end++;
  if (err == 0 || err == 2) {
    if (beg > len) goto out;
    if (end > len) end = len;
  }
  *begp = beg;
  *lenp = end > beg ? end - beg : 0;
  return Qtrue;
out:
  if (err) rb_raise(rb_eRangeError, "%+" PRIsVALUE " out of range", r);
  return Qnil;
}
/* A Range is a Struct of three to C alone: its two ends and whether it leaves out the last. */
VALUE rb_struct_aref(VALUE s, VALUE i) {
  if (!FIXNUM_P(i) || !RTEST(rb_obj_is_kind_of(s, rb_cRange))) return CALL1(s, "[]", i);
  long at = FIX2LONG(i);
  if (at < -3 || at > 2)
    rb_raise(rb_eIndexError, "offset %ld too %s for struct(size:3)", at, at < 0 ? "small" : "large");
  if (at < 0) at += 3;
  return at == 0 ? CALL0(s, "begin") : at == 1 ? CALL0(s, "end") : CALL0(s, "exclude_end?");
}
VALUE sp_cext_struct_get(VALUE s, int i) { return rb_struct_aref(s, INT2FIX(i)); }
VALUE rb_struct_aset(VALUE s, VALUE i, VALUE v) { return CALL2(s, "[]=", i, v); }
VALUE rb_struct_getmember(VALUE s, ID id) { return CALL1(s, "[]", ID2SYM(id)); }
VALUE rb_struct_s_members(VALUE klass) { return CALL0(klass, "members"); }
VALUE rb_struct_members(VALUE s) { return CALL0(s, "members"); }
VALUE rb_struct_size(VALUE s) { return RTEST(rb_obj_is_kind_of(s, rb_cRange)) ? INT2FIX(3) : CALL0(s, "size"); }
VALUE rb_struct_alloc(VALUE klass, VALUE values) { return CALLV(klass, "new", (int)RARRAY_LEN(values), sp_cext_array_const_ptr(values)); }
VALUE rb_reg_new_str(VALUE s, int opts) { return CALL2(rb_cRegexp, "new", s, INT2FIX(opts)); }
VALUE rb_reg_regcomp(VALUE s) { return rb_reg_new_str(s, 0); }
VALUE rb_reg_match(VALUE re, VALUE s) { return CALL1(re, "=~", s); }
VALUE rb_reg_nth_match(int n, VALUE m) { return NIL_P(m) ? Qnil : CALL1(m, "[]", INT2FIX(n)); }
VALUE rb_reg_last_match(VALUE m) { return rb_reg_nth_match(0, m); }
VALUE rb_reg_match_pre(VALUE m) { return NIL_P(m) ? Qnil : CALL0(m, "pre_match"); }
VALUE rb_reg_match_post(VALUE m) { return NIL_P(m) ? Qnil : CALL0(m, "post_match"); }
VALUE rb_reg_match_last(VALUE m) {   /* the last group that took part */
  const VALUE groups = NIL_P(m) ? rb_ary_new() : CALL0(m, "captures");
  for (long i = RARRAY_LEN(groups); i-- > 0;)
    if (!NIL_P(rb_ary_entry(groups, i))) return rb_ary_entry(groups, i);
  return Qnil;
}
VALUE rb_reg_quote(VALUE s) { return CALL1(rb_cRegexp, "escape", s); }
int rb_reg_options(VALUE re) { return NUM2INT(CALL0(re, "options")); }
VALUE rb_time_new(time_t sec, long usec) { return CALL2(rb_cTime, "at", LL2NUM(sec), LONG2NUM(usec)); }
VALUE rb_time_nano_new(time_t sec, long nsec) {
  return CALL3(rb_cTime, "at", LL2NUM(sec), LONG2NUM(nsec), ID2SYM(rb_intern("nsec")));
}
VALUE rb_time_num_new(VALUE v, VALUE off) {
  const VALUE t = CALL1(rb_cTime, "at", v);
  return NIL_P(off) ? t : CALL1(t, "localtime", off);
}
/* offset: seconds east of UTC, INT_MAX for the local zone, INT_MAX - 1 for UTC */
VALUE rb_time_timespec_new(const struct timespec *ts, int offset) {
  const VALUE t = rb_time_nano_new(ts->tv_sec, ts->tv_nsec);
  if (offset == INT_MAX - 1) return CALL0(t, "utc");
  if (offset == INT_MAX) return t;
  if (offset <= -86400 || offset >= 86400) rb_raise(rb_eArgError, "utc_offset out of range");
  return CALL1(t, "localtime", INT2NUM(offset));
}
static struct timespec time_timespec(VALUE v, int interval) {
  struct timespec t = {0};
  if (!FIXNUM_P(v) && rb_type(v) == T_FLOAT) {
    const double d = RFLOAT_VALUE(v);
    double sec, part = modf(d, &sec);
    if (interval && d < 0) rb_raise(rb_eArgError, "time interval must not be negative");
    if (part >= 0) {
      if ((t.tv_nsec = (long)(part * 1e9 + 0.5)) >= 1000000000) { t.tv_nsec -= 1000000000; sec += 1; }
    } else if ((t.tv_nsec = (long)(-part * 1e9 + 0.5)) > 0) { t.tv_nsec = 1000000000 - t.tv_nsec; sec -= 1; }
    if (!(sec >= -9223372036854775808.0 && sec < 9223372036854775808.0)) rb_raise(rb_eRangeError, "%f out of Time range", d);
    t.tv_sec = (time_t)sec;
  } else if (RB_INTEGER_TYPE_P(v)) {
    t.tv_sec = (time_t)NUM2LONG(v);
  } else {
    if (NIL_P(v) || !RTEST(rb_obj_is_kind_of(v, rb_cNumeric)))
      rb_raise(rb_eTypeError, "can't convert %s into %s", rb_obj_classname(v), interval ? "time interval" : "time");
    const VALUE parts = CALL1(v, "divmod", INT2FIX(1));
    t.tv_sec = (time_t)NUM2LONG(rb_ary_entry(parts, 0));
    t.tv_nsec = NUM2LONG(CALL1(rb_ary_entry(parts, 1), "*", INT2FIX(1000000000)));
  }
  if (interval && t.tv_sec < 0) rb_raise(rb_eArgError, "time interval must not be negative");
  return t;
}
static struct timeval as_timeval(struct timespec t) {
  return (struct timeval){ .tv_sec = t.tv_sec, .tv_usec = t.tv_nsec / 1000 };
}
struct timespec rb_time_timespec(VALUE v) {
  if (!RTEST(rb_obj_is_kind_of(v, rb_cTime))) return time_timespec(v, 0);
  return (struct timespec){ .tv_sec = (time_t)NUM2LL(CALL0(v, "to_i")), .tv_nsec = NUM2LONG(CALL0(v, "nsec")) };
}
struct timespec rb_time_timespec_interval(VALUE v) { return time_timespec(v, 1); }
struct timeval rb_time_timeval(VALUE v) { return as_timeval(rb_time_timespec(v)); }
struct timeval rb_time_interval(VALUE v) { return as_timeval(time_timespec(v, 1)); }
VALUE rb_time_utc_offset(VALUE v) { return CALL0(v, "utc_offset"); }
void rb_timespec_now(struct timespec *ts) { if (clock_gettime(CLOCK_REALTIME, ts)) rb_sys_fail("clock_gettime"); }
VALUE rb_Rational(VALUE a, VALUE b) { return CALL2(rb_mKernel, "Rational", a, b); }
VALUE rb_rational_num(VALUE v) { return CALL0(v, "numerator"); }
VALUE rb_rational_den(VALUE v) { return CALL0(v, "denominator"); }
VALUE rb_complex_new(VALUE r, VALUE i) { return CALL2(rb_mKernel, "Complex", r, i); }
VALUE rb_complex_real(VALUE c) { return CALL0(c, "real"); }
VALUE rb_complex_imag(VALUE c) { return CALL0(c, "imaginary"); }
VALUE rb_marshal_dump(VALUE v, VALUE io) {
  const VALUE bytes = CALL1(CLASS("Marshal"), "dump", v);
  if (NIL_P(io)) return bytes;
  if (!(rb_respond_to)(io, rb_intern("write"))) rb_raise(rb_eTypeError, "instance of IO needed");
  if ((rb_respond_to)(io, rb_intern("binmode"))) CALL0(io, "binmode");
  CALL1(io, "write", bytes);
  return io;
}
VALUE rb_marshal_load(VALUE v) { return CALL1(CLASS("Marshal"), "load", v); }

/* ---- exceptions, threads and output ---- */

VALUE rb_exc_new_str(VALUE k, VALUE s) { return CALL1(k, "new", sp_cext_string_value(&s)); }
#define RAISE(klass, fmt) do { FORMAT(s_, fmt); rb_exc_raise(rb_exc_new_str((klass), s_)); } while (0)
void rb_enc_raise(rb_encoding *enc, VALUE k, const char *fmt, ...) {
  FORMAT(s, fmt);
  rb_exc_raise(rb_exc_new_str(k, enc ? rb_enc_associate(s, enc) : s));
}
void rb_memerror(void) { rb_raise(rb_eNoMemError, "failed to allocate memory"); }
SP_WEAK void rb_notimplement(void) { rb_raise(rb_eNotImpError, "function is unimplemented on this machine"); }
VALUE rb_f_notimplement(int argc, const VALUE *argv, VALUE self, VALUE marker) {
  (void)argc; (void)argv; (void)self; (void)marker;
  rb_notimplement();
}
void rb_name_error(ID id, const char *fmt, ...) {
  FORMAT(s, fmt);
  rb_exc_raise(CALL2(rb_eNameError, "new", s, ID2SYM(id)));
}
void rb_loaderror(const char *fmt, ...) { RAISE(rb_eLoadError, fmt); }
void rb_eof_error(void) { rb_raise(rb_eEOFError, "end of file reached"); }
void rb_syserr_fail(int e, const char *msg) {
  errno = e;
  rb_sys_fail(msg);
}
VALUE rb_syserr_new_str(int e, VALUE msg) { return CALL2(rb_eSystemCallError, "new", msg, INT2FIX(e)); }
VALUE rb_syserr_new(int e, const char *msg) { return rb_syserr_new_str(e, msg ? rb_utf8_str_new_cstr(msg) : Qnil); }
void rb_syserr_fail_str(int e, VALUE msg) { rb_exc_raise(rb_syserr_new_str(e, msg)); }
void rb_sys_fail_str(VALUE msg) { rb_syserr_fail_str(errno, msg); }
void rb_exit(int status) {
  CALL1(rb_mKernel, "exit", INT2FIX(status));
  abort();
}
VALUE rb_make_exception(int argc, const VALUE *argv) {
  rb_check_arity(argc, 0, 3);
  if (!argc) return Qnil;
  if (argc == 1 && rb_type(argv[0]) == T_STRING) return rb_exc_new_str(rb_eRuntimeError, argv[0]);
  if (!(rb_obj_respond_to)(argv[0], rb_intern("exception"), 1)) rb_raise(rb_eTypeError, "exception class/object expected");
  const VALUE e = argc > 1 ? CALL1(argv[0], "exception", argv[1]) : CALL0(argv[0], "exception");
  if (!RTEST(rb_obj_is_kind_of(e, rb_eException))) rb_raise(rb_eTypeError, "exception object expected");
  if (argc > 2) CALL1(e, "set_backtrace", argv[2]);
  return e;
}
VALUE rb_make_backtrace(void) { return CALL1(rb_mKernel, "caller", INT2FIX(0)); }
/* As Kernel#warn: to $stderr whatever it is, and not while $VERBOSE is nil.
   Without CRuby's "file:line: " prefix: the Ruby frame that called the
   extension is not known here. */
void rb_warn(const char *fmt, ...) {
  FORMAT(s, fmt);
  VALUE text = rb_utf8_str_new_cstr("warning: ");
  rb_str_cat(text, RSTRING_PTR(s), RSTRING_LEN(s));
  CALL1(rb_mKernel, "warn", text);
}
int rb_warning_category_enabled_p(rb_warning_category_t c) {
  const char *name = c == RB_WARN_CATEGORY_DEPRECATED ? "deprecated" : c == RB_WARN_CATEGORY_EXPERIMENTAL ? "experimental"
                     : c == RB_WARN_CATEGORY_PERFORMANCE ? "performance" : NULL;
  return !name || RTEST(CALL1(CLASS("Warning"), "[]", ID2SYM(rb_intern(name))));
}
void rb_category_warn(rb_warning_category_t c, const char *fmt, ...) {
  if (!rb_warning_category_enabled_p(c)) return;
  FORMAT(s, fmt);
  rb_warn("%" PRIsVALUE, s);
}
/* (code and not a send to rb_cThread, which would make the program a threaded one: it is one where a thread is made) */
SP_WEAK VALUE rb_thread_current(void) { return RUBY0("Thread.current"); }
VALUE rb_thread_local_aref(VALUE t, ID id) { return CALL1(t, "[]", ID2SYM(id)); }
VALUE rb_thread_local_aset(VALUE t, ID id, VALUE v) { return CALL2(t, "[]=", ID2SYM(id), v); }
/* the C function of a Thread or an at_exit block, and what it takes */
typedef struct { VALUE (*thread)(void *); void *arg; void (*end)(VALUE); VALUE data; } Later;
static VALUE later_body(RB_BLOCK_CALL_FUNC_ARGLIST(yielded_arg, callback_arg)) {
  (void)yielded_arg; (void)argc; (void)argv; (void)blockarg;
  Later later = *(Later *)callback_arg;
  if (later.thread) {
    free((void *)callback_arg);
    return later.thread(later.arg);
  }
  later.end(later.data);
  return Qnil;
}
static sp_Proc *later_block(Later later) {
  Later *kept = ruby_xmalloc(sizeof *kept);
  *kept = later;
  return sp_cext_callback_proc(later_body, (VALUE)kept);
}
VALUE rb_thread_create(VALUE (*fn)(void *), void *arg) { return CALL0B(rb_cThread, "new", later_block((Later){ .thread = fn, .arg = arg })); }
void rb_set_end_proc(void (*fn)(VALUE), VALUE data) {
  rb_gc_register_mark_object(data);
  CALL0B(rb_mKernel, "at_exit", later_block((Later){ .end = fn, .data = data }));
}
SP_WEAK void rb_thread_check_ints(void) { sp_cext_check_ints(); }
static void pass_turn(void *unused) { (void)unused; sp_Thread_pass(); }
SP_WEAK void rb_thread_schedule(void) { sp_cext_unlocked(pass_turn, NULL); }
VALUE rb_mutex_new(void) { return CALL0(CLASS("Thread::Mutex"), "new"); }
VALUE rb_mutex_locked_p(VALUE m) { return CALL0(m, "locked?"); }
VALUE rb_mutex_trylock(VALUE m) { return CALL0(m, "try_lock"); }
VALUE rb_mutex_sleep(VALUE m, VALUE timeout) { return CALL1(m, "sleep", timeout); }
VALUE rb_mutex_lock(VALUE m) { return CALL0(m, "lock"); }
VALUE rb_mutex_unlock(VALUE m) { return CALL0(m, "unlock"); }
VALUE rb_mutex_synchronize(VALUE m, VALUE (*fn)(VALUE), VALUE arg) {
  rb_mutex_lock(m);
  return rb_ensure(fn, arg, rb_mutex_unlock, m);
}
/* (tools/cext-record.rb scan: the name is a literal, and there is a stub for each) */
SP_WEAK VALUE rb_gv_get(const char *name) {
  char code[128];
  snprintf(code, sizeof code, "$%s", name + (*name == '$'));
  return sp_cext_code(code, Qnil, 0, NULL);
}
SP_WEAK VALUE rb_gv_set(const char *name, VALUE v) {
  char code[128];
  snprintf(code, sizeof code, "$%s = a0", name + (*name == '$'));
  return sp_cext_code(code, Qnil, 1, &v);
}
VALUE sp_cext_stdio(int fd) { return fd == 0 ? RUBY0("$stdin") : fd == 1 ? RUBY0("$stdout") : RUBY0("$stderr"); }
VALUE rb_io_write(VALUE io, VALUE s) { return CALL1(io, "write", s); }
/* What an extension gives a class of its own that has a write (zstd-ruby's
 * StreamingCompress), as well as calls: they write to any object. */
static void io_writev(VALUE io, int argc, const VALUE *argv) {
  if (argc > 1 && RUBY1("r.method(:write).arity", io, Qnil) == INT2FIX(1)) {
    for (int i = 0; i < argc; i++) rb_io_write(io, argv[i]);
    return;
  }
  CALLV(io, "write", argc, argv);
}
struct puts_outer { VALUE list; const struct puts_outer *next; };
static void puts_each(int argc, const VALUE *argv, VALUE io, const struct puts_outer *outer) {
  for (int i = 0; i < argc; i++) {
    const VALUE list = RB_TYPE_P(argv[i], T_STRING) ? Qnil : rb_check_array_type(argv[i]);
    VALUE line[2] = {argv[i], rb_str_new_cstr("\n")};
    if (!NIL_P(list)) {
      const struct puts_outer *at = outer;
      while (at && !RTEST(CALL1(at->list, "equal?", list))) at = at->next;
      if (!at) {
        const struct puts_outer here = {list, outer};
        for (long k = 0; k < RARRAY_LEN(list); k++) {
          const VALUE each = rb_ary_entry(list, k);
          puts_each(1, &each, io, &here);
        }
        continue;
      }
      line[0] = rb_str_new_cstr("[...]");
    } else line[0] = (rb_obj_as_string)(argv[i]);
    const long n = RSTRING_LEN(line[0]);
    if (n == 0) rb_io_write(io, line[1]);
    else io_writev(io, RSTRING_PTR(line[0])[n - 1] == '\n' ? 1 : 2, line);
  }
}
VALUE rb_io_puts(int argc, const VALUE *argv, VALUE io) {
  if (argc == 0) rb_io_write(io, rb_str_new_cstr("\n"));
  puts_each(argc, argv, io, NULL);
  return Qnil;
}
VALUE rb_io_addstr(VALUE io, VALUE s) { rb_io_write(io, s); return io; }
VALUE rb_io_print(int argc, const VALUE *argv, VALUE io) {
  if (argc == 0) rb_raise(rb_eNotImpError, "rb_io_print: $_ of the caller is not known to C");
  const VALUE between = RUBY0("$,"), after = RUBY0("$\\");
  for (int i = 0; i < argc; i++) {
    if (i && !NIL_P(between)) rb_io_write(io, between);
    rb_io_write(io, argv[i]);
  }
  if (!NIL_P(after)) rb_io_write(io, after);
  return Qnil;
}
VALUE rb_io_printf(int argc, const VALUE *argv, VALUE io) {
  if (argc == 0) rb_raise(rb_eArgError, "too few arguments");
  rb_io_write(io, rb_str_format(argc - 1, argv + 1, argv[0]));
  return Qnil;
}
VALUE rb_io_flush(VALUE io) {
  CALL0(io, "flush");
  return io;
}
VALUE rb_io_close(VALUE io) { return CALL0(io, "close"); }
VALUE rb_io_gets(VALUE io) { return CALL0(io, "gets"); }
VALUE rb_io_getbyte(VALUE io) { return CALL0(io, "getbyte"); }
VALUE rb_io_ungetc(VALUE io, VALUE c) { return CALL1(io, "ungetc", c); }
VALUE rb_io_ungetbyte(VALUE io, VALUE b) { return CALL1(io, "ungetbyte", b); }
VALUE rb_io_eof(VALUE io) { return CALL0(io, "eof?"); }
VALUE rb_io_binmode(VALUE io) { return CALL0(io, "binmode"); }
VALUE rb_io_ascii8bit_binmode(VALUE io) { return CALL0(io, "binmode"); }
VALUE rb_file_open_str(VALUE path, const char *mode) { return RUBY2("File.open(a0, a1)", path, rb_utf8_str_new_cstr(mode)); }
VALUE rb_file_open(const char *path, const char *mode) { return rb_file_open_str(rb_utf8_str_new_cstr(path), mode); }
VALUE rb_io_check_io(VALUE v) {
  if (rb_type(v) == T_FILE) return v;
  return converted(v, T_FILE, "IO", "to_io", (rb_obj_respond_to)(v, rb_intern("to_io"), 1) ? CALL0(v, "to_io") : Qnil);
}
VALUE rb_io_get_io(VALUE v) { return sp_cext_convert_must(v, "IO", "to_io", rb_io_check_io(v)); }
VALUE rb_io_set_timeout(VALUE io, VALUE timeout) { CALL1(io, "timeout=", timeout); return io; }
int rb_io_descriptor(VALUE io) {
  if (rb_type(io) == T_FILE) {
    rb_io_t *file = sp_cext_open_file(io);
    rb_io_check_closed(file);
    return file->fd;
  }
  if (!(rb_obj_respond_to)(io, rb_intern("fileno"), 1)) rb_raise(rb_eTypeError, "expected IO or #fileno, %s given", rb_obj_classname(io));
  return NUM2INT(CALL0(io, "fileno"));
}
void rb_p(VALUE v) { CALL1(rb_mKernel, "p", v); }
VALUE rb_gc_enable(void) { return RBOOL(sp_gc_set_disabled(0)); }
VALUE rb_gc_disable(void) { return RBOOL(sp_gc_set_disabled(1)); }
void *rb_nogvl(void *(*fn)(void *), void *data, rb_unblock_function_t *ubf, void *ubf_data, int flags) {
  (void)flags;
  return rb_thread_call_without_gvl(fn, data, ubf, ubf_data);
}
/* a green thread stays on the native thread that runs it while a C function runs */
bool rb_thread_lock_native_thread(void) { return false; }
int ruby_native_thread_p(void) { return 1; }

/* ---- st tables ---- */

struct sp_st_entry { st_index_t hash; st_data_t key, val; int live; };

int st_numcmp(st_data_t a, st_data_t b) { return a != b; }
st_index_t st_numhash(st_data_t n) { return st_hash_uint(0, n) * 0x9E3779B1u; }
static int st_str_compare(st_data_t a, st_data_t b) { return strcmp((const char *)a, (const char *)b); }
static st_index_t st_str_hash(st_data_t s) { return st_hash((const char *)s, strlen((const char *)s), (st_index_t)0xcbf29ce484222325u); }
static const struct st_hash_type st_num_type = { st_numcmp, st_numhash }, st_str_type = { st_str_compare, st_str_hash };

int st_strcasecmp(const char *a, const char *b) {
  for (;; a++, b++) {
    int d = rb_tolower((unsigned char)*a) - rb_tolower((unsigned char)*b);
    if (d || !*a) return d;
  }
}
int st_strncasecmp(const char *a, const char *b, size_t n) {
  for (; n; a++, b++, n--) {
    int d = rb_tolower((unsigned char)*a) - rb_tolower((unsigned char)*b);
    if (d || !*a) return d;
  }
  return 0;
}

/* Fits the arrays to at least cap entries: the live ones move to the start. */
static void st_fit(st_table *t, st_index_t cap) {
  st_index_t size = 8;
  while (size < cap) size *= 2;
  struct sp_st_entry *e = ruby_xmalloc2(size, sizeof *e);
  st_index_t *buckets = ruby_xcalloc(size * 2, sizeof *buckets);
  st_index_t n = 0;
  for (st_index_t i = 0; i < t->used; i++) {
    if (!t->entries[i].live) continue;
    e[n] = t->entries[i];
    st_index_t b = e[n].hash & (size * 2 - 1);
    while (buckets[b]) b = (b + 1) & (size * 2 - 1);
    buckets[b] = ++n;
  }
  free(t->entries);
  free(t->buckets);
  t->entries = e;
  t->buckets = buckets;
  t->used = n;
  t->capacity = size;
  t->bucket_mask = size * 2 - 1;
}
/* A deleted entry stays in its bucket, so a search goes on past it. */
static struct sp_st_entry *st_find(const st_table *t, st_data_t key, st_index_t hash) {
  if (!t->num_entries) return NULL;
  for (st_index_t b = hash & t->bucket_mask; t->buckets[b]; b = (b + 1) & t->bucket_mask) {
    struct sp_st_entry *e = &t->entries[t->buckets[b] - 1];
    if (e->live && e->hash == hash && (e->key == key || !t->type->compare(key, e->key))) return e;
  }
  return NULL;
}
static void st_append(st_table *t, st_data_t key, st_data_t val, st_index_t hash) {
  if (t->used == t->capacity) st_fit(t, t->num_entries * 2 + 1);
  t->entries[t->used] = (struct sp_st_entry){ hash, key, val, 1 };
  st_index_t b = hash & t->bucket_mask;
  while (t->buckets[b]) b = (b + 1) & t->bucket_mask;
  t->buckets[b] = ++t->used;
  t->num_entries++;
}

st_table *st_init_table_with_size(const struct st_hash_type *type, st_index_t n) {
  st_table *t = ruby_xcalloc(1, sizeof *t);
  t->type = type;
  st_fit(t, n);
  return t;
}
st_table *st_init_table(const struct st_hash_type *type) { return st_init_table_with_size(type, 0); }
st_table *st_init_numtable(void) { return st_init_table(&st_num_type); }
st_table *st_init_numtable_with_size(st_index_t n) { return st_init_table_with_size(&st_num_type, n); }
st_table *st_init_strtable(void) { return st_init_table(&st_str_type); }
st_table *st_init_strtable_with_size(st_index_t n) { return st_init_table_with_size(&st_str_type, n); }
int st_insert(st_table *t, st_data_t key, st_data_t val) {
  st_index_t hash = t->type->hash(key);
  struct sp_st_entry *e = st_find(t, key, hash);
  if (e) {
    e->val = val;
    return 1;
  }
  st_append(t, key, val, hash);
  return 0;
}
void st_add_direct(st_table *t, st_data_t key, st_data_t val) { st_append(t, key, val, t->type->hash(key)); }
int st_lookup(st_table *t, st_data_t key, st_data_t *val) {
  const struct sp_st_entry *e = st_find(t, key, t->type->hash(key));
  if (e && val) *val = e->val;
  return e != NULL;
}
int st_delete(st_table *t, st_data_t *key, st_data_t *val) {
  struct sp_st_entry *e = st_find(t, *key, t->type->hash(*key));
  if (!e) {
    if (val) *val = 0;
    return 0;
  }
  *key = e->key;
  if (val) *val = e->val;
  e->live = 0;
  t->num_entries--;
  return 1;
}
/* fn can insert into the table, which moves the entries, or delete from
   it: an index stays valid as long as the live entries do not move up. */
int st_foreach(st_table *t, st_foreach_callback_func *fn, st_data_t arg) {
  for (st_index_t i = 0; i < t->used; i++) {
    if (!t->entries[i].live) continue;
    const st_data_t key = t->entries[i].key;
    const struct sp_st_entry *before = t->entries;
    int r = fn(key, t->entries[i].val, arg);
    if (t->entries != before) {
      const struct sp_st_entry *e = st_find(t, key, t->type->hash(key));
      if (!e) rb_raise(rb_eRuntimeError, "st table modified during iteration");
      i = (st_index_t)(e - t->entries);
    }
    if (r == ST_STOP) return 0;
    /* (still there: fn can have deleted it, or cleared the table) */
    if (r == ST_DELETE && i < t->used && t->entries[i].live && t->entries[i].key == key) {
      t->entries[i].live = 0;
      t->num_entries--;
    }
  }
  return 0;
}
int st_foreach_safe(st_table *t, st_foreach_callback_func *fn, st_data_t arg) { return st_foreach(t, fn, arg); }
void st_clear(st_table *t) {
  t->used = t->num_entries = 0;
  memset(t->buckets, 0, sizeof *t->buckets * (t->bucket_mask + 1));
}
void st_free_table(st_table *t) {
  free(t->entries);
  free(t->buckets);
  free(t);
}
size_t st_memsize(const st_table *t) {
  return sizeof *t + t->capacity * sizeof *t->entries + (t->bucket_mask + 1) * sizeof *t->buckets;
}
st_table *st_copy(st_table *t) {
  st_table *c = st_init_table_with_size(t->type, t->num_entries);
  for (st_index_t i = 0; i < t->used; i++)
    if (t->entries[i].live) st_append(c, t->entries[i].key, t->entries[i].val, t->entries[i].hash);
  return c;
}

/* ---- instance variables, arities and numbers ---- */

/* (the recorder names the methods the C asks about where it can: ARITY in tools/cext-record.rb) */
int rb_obj_method_arity(VALUE obj, ID id) { return NUM2INT(RUBY1("r.method(a0).arity", obj, ID2SYM(id))); }
int rb_mod_method_arity(VALUE mod, ID id) { return NUM2INT(RUBY1("r.instance_method(a0).arity", mod, ID2SYM(id))); }
void rb_ivar_foreach(VALUE obj, int (*fn)(ID, VALUE, st_data_t), st_data_t arg) {
  const VALUE names = rb_obj_instance_variables(obj);
  for (long i = 0; i < RARRAY_LEN(names); i++) {
    const VALUE name = rb_ary_entry(names, i);
    if (fn(SYM2ID(name), CALL1(obj, "instance_variable_get", name), arg) == ST_STOP) break;
  }
}
st_index_t rb_ivar_count(VALUE obj) { return (st_index_t)RARRAY_LEN(rb_obj_instance_variables(obj)); }
double rb_cstr_to_dbl(const char *p, int badcheck) {
  const VALUE s = rb_utf8_str_new_cstr(p);
  return RFLOAT_VALUE(badcheck ? rb_Float(s) : CALL0(s, "to_f"));
}
st_index_t rb_memhash(const void *p, long len) {
  uint64_t h = 14695981039346656037ull;
  for (long i = 0; i < len; i++) h = (h ^ ((const unsigned char *)p)[i]) * 1099511628211ull;
  return (st_index_t)h;
}
void ruby_malloc_size_overflow(size_t count, size_t elsize) {
  rb_raise(rb_eArgError, "malloc: possible integer overflow (%zu*%zu)", count, elsize);
}

/* whether a recursion of the extension's own is about to run out of stack */
int ruby_stack_check(void) { return sp_stack_headroom_low(); }

/* ---- ruby/util.h: digits ---- */

const char ruby_hexdigits[] = SP_CEXT_HEXDIGITS;
const signed char ruby_digit36_to_number_table[] = SP_CEXT_DIGITS;
_Static_assert(sizeof ruby_digit36_to_number_table == 256, "one entry for each byte");
unsigned long ruby_scan_digits(const char *p, ssize_t len, int base, size_t *retlen, int *overflow) {
  const char *const start = p;
  unsigned long n = 0;
  *overflow = 0;
  for (; len; p++) {
    const int d = ruby_digit36_to_number_table[(unsigned char)*p];
    if (d < 0 || d >= base) break;
    if (__builtin_mul_overflow(n, (unsigned long)base, &n)) *overflow = 1;
    if (__builtin_add_overflow(n, (unsigned long)d, &n)) *overflow = 1;
    if (len > 0) len--;
  }
  *retlen = (size_t)(p - start);
  return n;
}
static unsigned long scan_bits(const char *p, size_t len, int bits, size_t *retlen) {
  const char *const start = p;
  unsigned long n = 0;
  for (; len; p++, len--) {
    const int d = ruby_digit36_to_number_table[(unsigned char)*p];
    if (d < 0 || d >= 1 << bits) break;
    n = n << bits | (unsigned long)d;
  }
  *retlen = (size_t)(p - start);
  return n;
}
unsigned long ruby_scan_oct(const char *p, size_t len, size_t *retlen) { return scan_bits(p, len, 3, retlen); }
unsigned long ruby_scan_hex(const char *p, size_t len, size_t *retlen) { return scan_bits(p, len, 4, retlen); }
/* libc's, but a number starts with a digit: not "nan" or "infinity" */
double ruby_strtod(const char *p, char **end) {
  const char *s = p;
  while (rb_isspace(*s)) s++;
  if (*s == '+' || *s == '-') s++;
  if (rb_isdigit(s[*s == '.'])) return (strtod)(p, end);
  if (end) *end = (char *)(uintptr_t)p;
  return 0.0;
}

/* where the byte of this place (the lowest 0) stands among the words */
static size_t word_byte(size_t place, size_t numwords, size_t wordsize, int flags) {
  const size_t word = place / wordsize, byte = place % wordsize;
  const int low_word = !(flags & INTEGER_PACK_MSWORD_FIRST), native = (flags & INTEGER_PACK_NATIVE_BYTE_ORDER) != 0;
  const int low_byte = native ? *(const char *)&(const int){ 1 } : !(flags & INTEGER_PACK_MSBYTE_FIRST);
  return (low_word ? word : numwords - 1 - word) * wordsize + (low_byte ? byte : wordsize - 1 - byte);
}
/* Read as INTEGER_PACK_2COMP's two's complement, whose top bit, or INTEGER_PACK_NEGATIVE, says that the bits above are
   ones; else as a magnitude, with INTEGER_PACK_NEGATIVE for its sign. */
VALUE rb_integer_unpack(const void *words, size_t numwords, size_t wordsize, size_t nails, int flags) {
  sp_cext_pack_check(numwords, wordsize, nails, flags, 0x7f3);
  if (nails) rb_raise(rb_eNotImpError, "rb_integer_unpack does not support nail bits");
  const unsigned char *const in = words;
  const size_t total = numwords * wordsize;
#define BYTE(place) in[word_byte((place), numwords, wordsize, flags)]
  const int two = (flags & INTEGER_PACK_2COMP) != 0;
  const int negative = (flags & INTEGER_PACK_NEGATIVE) || (two && total && BYTE(total - 1) & 0x80);
  int carry = two && negative;
  char *const text = malloc(2 * total + 3);   /* a sign, the 1 of a carry, the digits */
  if (!text) rb_raise(rb_eNoMemError, "failed to allocate memory");
  char *p = text + 2 * total + 2;
  *p = 0;
  for (size_t i = 0; i < total; i++) {
    int b = BYTE(i);
    if (two && negative) { b = (b ^ 0xff) + carry; carry = b >> 8; }
    *--p = ruby_hexdigits[b & 15];
    *--p = ruby_hexdigits[b >> 4 & 15];
  }
#undef BYTE
  if (carry) *--p = '1';
  while (*p == '0') p++;
  VALUE v;
  const unsigned long long low = strlen(p) <= 16 ? strtoull(p, NULL, 16) : 0;
  if (strlen(p) <= 16 && !negative) v = ULL2NUM(low);
  else if (strlen(p) <= 16 && low <= 1ull << 63) v = LL2NUM((long long)(0 - low));
  else {
    if (negative) *--p = '-';
    v = sp_cext_value(sp_box_bigint(sp_bigint_new_str(p, 16)));
  }
  free(text);
  return v;
}
size_t rb_absint_numwords(VALUE v, size_t word_numbits, size_t *nlz_bits_ret) {
  int top;   /* the leading zeros of the first byte */
  const size_t size = rb_absint_size(v, &top), bits = size * 8 - (size_t)top;
  const size_t n = (bits + word_numbits - 1) / word_numbits;
  if (nlz_bits_ret) *nlz_bits_ret = n * word_numbits - bits;
  return n;
}
#endif
