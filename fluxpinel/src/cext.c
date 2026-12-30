/* cext.c -- C extensions of gems, loaded at run time.

   A gem with a C part calls the C API of CRuby. spinel has a restricted
   version of that API (include/ruby.h and lib/sp_cext*.c), which it links
   into a compiled program: a recorder reads what the Init function defines,
   and the compiler makes the classes. Fluxpinel has live classes, so it
   takes the definitions as the Init function makes them. It installs a
   table (sp_cext_host) that the bridge of spinel calls for each one.

   - The library must be compiled with the headers of spinel: the macros of
     CRuby's headers read the layout of CRuby's objects. `xpin ext` builds
     the extension of a gem so (lib/fluxpinel/xpin/ext.rb). The headers put
     a mark in the library, and Fluxpinel opens no library without it.
   - A VALUE is a handle of the runtime (lib/sp_cext.c). A call of a C
     function pins the handles that it makes, and frees them when it ends.
     The handle of an object is the same one while the object lives.
   - A method of an extension is a FxMethod (FX_M_CEXT). An object that
     wraps a C pointer (TypedData) is a FxObject with the pointer after it,
     so that its ivars, its singleton class and its default inspect are
     those of any object of the program.
   - A break, a throw or a return out of a block that a C function yields to
     ends the C function: it leaves by a raise of a class of its own, which
     the call of the C function takes (fx_cext_invoke).

   The host build has no extension (FX_CEXT is 0): its runtime is the one
   that spinel links for the kernel. */

#if FX_CEXT
#include <dlfcn.h>
#include <sys/mman.h>
#include <ruby/encoding.h>
#include <ruby/spinel_dynamic.h>

/* ---- objects that wrap a C pointer ---- */

typedef struct {
  FxObject o;
  sp_RbVal iv[1];   /* its slots (fx_iv): the other ivars go to a second block */
  sp_cext_data d;
} FxCextObject;

static void fx_cext_scan(void *p) {
  fx_obj_scan(p);
  sp_cext_data_scan(&((FxCextObject *)p)->d);
}

static void fx_cext_fin(void *p) {
  sp_cext_data_finalize(&((FxCextObject *)p)->d);
  fx_obj_fin(p);
}

static sp_cext_data *fx_cext_data(sp_RbVal v) {
  if (!fx_is_fx_object(v)) return NULL;
  return ((const sp_gc_hdr *)v.v.p - 1)->scan == fx_cext_scan ? &((FxCextObject *)v.v.p)->d : NULL;
}

static sp_RbVal fx_cext_data_new(sp_RbVal kv) {
  FxClass *k = fx_class_value(kv);
  if (!k || k->is_module) sp_raise_cls("TypeError", "wrong argument type (expected Class)");
  /* an instance of a class under a builtin one has the parts of the builtin */
  for (const FxClass *s = k; s; s = s->super)
    if (s->cls_id < 0 && s != L.object && strcmp(s->name, "BasicObject"))
      sp_raise_cls("NotImplementedError", sp_sprintf("a C pointer in an instance of a subclass of %s", s->name));
  k->cext = 1;
  FxCextObject *o = (FxCextObject *)sp_gc_alloc(sizeof *o, fx_cext_fin, fx_cext_scan);
  o->o = (FxObject){ .cls_id = k->inst_id, .cap = 1 };
  o->iv[0] = fx_ivar_none();
  o->d = (sp_cext_data){ .cls_id = k->inst_id };
  return sp_box_obj(o, (int)k->inst_id);
}

/* The class of the ancestors whose allocator an instance of k takes, or
   NULL for the allocator of Object. */
static const FxClass *fx_cext_alloc_class(const FxClass *k) {
  for (; k; k = k->super)
    if (k->x->cext_alloc || k->cext_noalloc) return k;
  return NULL;
}

static sp_RbVal fx_cext_call(VALUE (*fn)(ANYARGS), int arity, const FxMethod *m, const FxEntry *at, sp_RbVal self,
                             int argc, sp_RbVal *argv, const FxBlock *blk);

/* The new instance of k for new and allocate, before its initialize. */
static sp_RbVal fx_cext_allocate(FxClass *k) {
  const FxClass *a = fx_cext_alloc_class(k);
  if (!a) return fx_new_object(k);
  if (a->cext_noalloc) sp_raise_cls("TypeError", sp_sprintf("allocator undefined for %s", k->name));
  /* the keywords of `new` are for initialize, after this call */
  const void *kwhash = L.kwhash;
  sp_RbVal obj = fx_cext_call((VALUE (*)(ANYARGS))a->x->cext_alloc, 0, NULL, NULL, fx_class_box(k), 0, NULL, NULL);
  L.kwhash = kwhash;
  return obj;
}

/* ---- calls ---- */

/* A jump of the walker (L.ctl) that leaves a C function. It waits here
   while the raise of FX_CEXT_JUMP unwinds the C frames. */
#define FX_CEXT_JUMP "FluxpinelCextJump"
static struct { FxCtl ctl; sp_RbVal val; const void *target; } fx_cext_jump;

static void fx_cext_check_jump(void) {
  if (L.ctl == FX_CTL_NONE) return;
  fx_cext_jump.ctl = L.ctl;
  fx_cext_jump.val = L.ctl_val;
  fx_cext_jump.target = L.ctl_target;
  L.ctl = FX_CTL_NONE;
  sp_raise_cls(SPL(FX_CEXT_JUMP), SPL("a jump out of a C function"));
}

/* Calls the C function fn. m is the method it is the body of, or NULL for
   an allocator or an Init function; at is the entry of the ancestors where
   a super found it. The caller roots argv, as for each method. */
static sp_RbVal fx_cext_call(VALUE (*fn)(ANYARGS), int arity, const FxMethod *m, const FxEntry *at, sp_RbVal self,
                             int argc, sp_RbVal *argv, const FxBlock *blk) {
  if (arity >= 0 && argc != arity) fx_arity_error(argc, arity, 0, 0);
  const unsigned gen = fx_methods_gen;
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(self);
  int bt __attribute__((cleanup(fx_bt_builtin_exit))) =
      m ? fx_bt_builtin_enter(m->owner->name, sp_sym_to_s(m->name), self.tag == SP_TAG_CLASS) : -1;
  sp_Proc *proc = blk ? (sp_Proc *)fx_block_proc(blk).v.p : NULL;
  SP_GC_ROOT(proc);
  const int kw = argc > 0 && fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash;
  L.kwhash = NULL;
  FxFrameStack *fs = fx_fs();
  FxCextFrame fr = { .m = m, .at = at, .gen = gen, .self = self, .blk = blk, .kw = kw, .outer = fs->cext };
  fs->cext = &fr;
  if (sp_cext_errinfo != Qnil) sp_cext_set_errinfo(Qnil);
  void *const saved = sp_cext_current_block;
  const sp_cext_arena_mark mark = sp_cext_arena_enter();
  sp_cext_current_block = proc;
  const int depth = fs->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    VALUE few[16], *args = few, list = Qnil;
    if (arity == -2) {
      sp_PolyArray *a = sp_PolyArray_new();
      SP_GC_ROOT(a);
      for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
      list = sp_cext_value(sp_box_poly_array(a));
    } else {
      if (argc > 16) {
        args = (VALUE *)sp_gc_alloc(sizeof *args * (size_t)argc, NULL, NULL);
        _sp_gc_root_push((void **)&args);
      }
      for (int i = 0; i < argc; i++) args[i] = sp_cext_value(argv[i]);
    }
    VALUE v = sp_cext_apply(fn, arity, sp_cext_value(self), argc, args, list);
    sp_exc_top--;
    sp_RbVal r = v == Qundef ? sp_box_nil() : sp_cext_rbval(v);
    fs->cext = fr.outer;
    sp_cext_current_block = saved;
    sp_cext_arena_restore(mark);
    return r;
  }
  FX_TRY_LANDED(depth);
  fx_fs()->cext = fr.outer;
  sp_cext_current_block = saved;
  sp_cext_arena_restore(mark);
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  FxCaught c = fx_caught();
  if (fx_cext_jump.ctl != FX_CTL_NONE && !strcmp(c.cls, FX_CEXT_JUMP)) {
    L.ctl = fx_cext_jump.ctl;
    L.ctl_val = fx_cext_jump.val;
    L.ctl_target = fx_cext_jump.target;
    fx_cext_jump.ctl = FX_CTL_NONE;
    fx_cext_jump.val = sp_box_nil();
    return sp_box_nil();
  }
  fx_reraise(c);
}

static sp_RbVal fx_cext_invoke(const FxMethod *m, const FxEntry *at, sp_RbVal self, int argc, sp_RbVal *argv,
                               const FxBlock *blk) {
  return fx_cext_call((VALUE (*)(ANYARGS))m->cfn, m->argc, m, at, self, argc, argv, blk);
}

/* A Proc that C made (rb_block_call, rb_proc_new) as a block of the
   walker. It runs under the walker lock, as the C function that made it. */
static sp_RbVal fx_cext_block_step(void *ctx, int argc, sp_RbVal *argv) {
  sp_Proc *p = (sp_Proc *)ctx;
  SP_GC_ROOT(p);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
  L.kwhash = NULL;
  sp_proc_call_spread(p, sp_box_poly_array(a), 1);
  return _sp_proc_poly_ret;
}

/* The block of the walker for the block of a call that C makes. */
static const FxBlock *fx_cext_block(sp_Proc *p, FxBlock *b) {
  if (!p) return NULL;
  if (p->fn == (void *)fx_proc_fn) return &((FxProc *)p->cap)->b;
  *b = (FxBlock){ .cfn = fx_cext_block_step, .ctx = p, .lambda = p->lambda_p ? 1 : 0 };
  return b;
}

static sp_RbVal fx_cext_yield(sp_Proc *p, int argc, const sp_RbVal *argv) {
  sp_RbVal r;
  if (p->fn == (void *)fx_proc_fn) {
    FX_HOOKED(r = fx_yield_x(&((FxProc *)p->cap)->b, argc, (sp_RbVal *)argv, 0));
    SP_GC_ROOT_RBVAL(r);
    fx_cext_check_jump();
    return r;
  }
  return fx_cext_block_step(p, argc, (sp_RbVal *)argv);
}

/* What a C function asks of Ruby (lib/sp_cext_bridge.c, dispatch): 0 a
   call, 1 and 2 an ivar, 3 a constant, 4 an eval, 6 a call with the
   elements of an Array as its arguments, 8 a call with its last argument as
   the keywords, 9 allocate, sent as a call. */
static int fx_cext_send_kw;   /* the last argument of the next call is its keywords */
static sp_RbVal fx_cext_dispatch_u(int kind, const char *key, sp_RbVal recv, int argc, const sp_RbVal *argv, sp_Proc *p) {
  sp_RbVal *av = (sp_RbVal *)argv;
  switch (kind) {
  case 1: return fx_ivar_get(recv, sp_sym_intern(key));
  case 2: fx_ivar_set(recv, sp_sym_intern(key), av[0]); return av[0];
  case 3: {
    sp_RbVal name = sp_box_sym(sp_sym_intern(key));
    return fx_send(recv, "const_get", 1, &name);
  }
  case 4: {
    sp_RbVal code = sp_box_str_new(sp_str_dup_external(key));
    SP_GC_ROOT_RBVAL(code);
    return fx_send(L.main, "instance_eval", 1, &code);
  }
  case 6: {
    sp_PolyArray *a = sp_poly_to_poly_array(av[0]);
    SP_GC_ROOT(a);
    argc = (int)a->len;
    av = a->data;
    break;
  }
  case 8: fx_cext_send_kw = 1; break;
  default: break;
  }
  FxBlock b;
  const FxBlock *blk = fx_cext_block(p, &b);
  L.kwhash = fx_cext_send_kw && argc > 0 && fx_is_hash(av[argc - 1]) ? av[argc - 1].v.p : NULL;
  fx_cext_send_kw = 0;
  return fx_send_b(recv, key, argc, av, blk);
}

static sp_RbVal fx_cext_dispatch(int kind, const char *key, sp_RbVal recv, int argc, const sp_RbVal *argv, sp_Proc *p) {
  sp_RbVal r;
  SP_GC_ROOT_RBVAL(recv);
  FX_HOOKED(r = fx_cext_dispatch_u(kind, key, recv, argc, argv, p));
  SP_GC_ROOT_RBVAL(r);
  fx_cext_check_jump();
  return r;
}

/* rb_catch and rb_iter_break: a catch of the runtime around a C body, as
   spinel emits it (src/codegen.c, emit_cext_runtime). */
static sp_RbVal fx_cext_catch(sp_RbVal tag, sp_RbVal (*body)(void *), void *ctx) {
  unsigned char kind;
  const char *name = sp_catch_tag_of(tag, &kind);
  sp_catch_check_depth();
  sp_catch_tag[sp_catch_top] = name;
  sp_catch_tag_kind[sp_catch_top] = kind;
  sp_catch_val[sp_catch_top] = sp_box_nil();
  sp_catch_exc_top[sp_catch_top] = sp_exc_top;
  sp_catch_rootmark[sp_catch_top] = sp_gc_nroots;
  sp_proc_home *const ret_head = sp_proc_ret_head;
  const int depth = fx_fs()->depth, lock = fx_lock_depth();
  FxCextFrame *const frame = fx_fs()->cext;
  const int rescues = sp_rescue_sp;
  void *const cause = sp_inflight_cause;
  sp_catch_top++;
  if (setjmp(sp_catch_stack[sp_catch_top - 1]) == 0) {
    sp_RbVal r = body(ctx);
    sp_catch_top--;
    return r;
  }
  sp_catch_top--;
  sp_gc_nroots = sp_catch_rootmark[sp_catch_top];
  sp_proc_ret_head = ret_head;
  sp_rescue_sp = rescues;
  sp_inflight_cause = cause;
  sp_RbVal r = sp_catch_val[sp_catch_top];
  SP_GC_ROOT_RBVAL(r);
  fx_lock_set_depth(lock);
  fx_fs()->depth = depth;
  fx_fs()->cext = frame;
  return r;
}

static void fx_cext_throw(sp_RbVal tag, sp_RbVal value) { sp_throw_boxed(tag, value); }

/* ---- definitions ---- */

static FxClass *fx_cext_class(VALUE v) {
  FxClass *k = fx_class_value(sp_cext_rbval(v));
  if (!k) sp_raise_cls("TypeError", "class or module expected");
  return k;
}

/* The class whose table takes a method of owner: the methods of the
   singleton class of a class are the class methods of the class. */
static FxClass *fx_cext_owner(VALUE owner, int *singleton) {
  sp_RbVal v = sp_cext_rbval(owner);
  FxClass *k = fx_class_value(v);
  if (!k) {
    if (!*singleton) sp_raise_cls("TypeError", "class or module expected");
    k = fx_singleton_of(v, 1);   /* rb_define_singleton_method of an object */
    if (!k) sp_raise_cls("TypeError", "can't define singleton");
    *singleton = 0;
    return k;
  }
  if (!k->attached) return k;
  if (*singleton) return k;
  *singleton = 1;
  return k->attached;
}

static VALUE fx_cext_define_class(VALUE outer, const char *name, VALUE superclass, int is_module) {
  FxClass *scope = fx_cext_class(outer);
  sp_sym sym = sp_sym_intern(name);
  FxConst *own = fx_const_find(scope, sym, 1);
  FxClass *k = own ? fx_class_value(own->value) : fx_builtin_in(scope, sym);
  if (own && !k) sp_raise_cls("TypeError", sp_sprintf("%s is not a %s", name, is_module ? "module" : "class"));
  if (k) {
    if (!k->is_module != !is_module) sp_raise_cls("TypeError", sp_sprintf("%s is not a %s", name, is_module ? "module" : "class"));
    /* a class of the runtime that no require has named yet (JSON::NestingError before json) keeps its
       superclass, and becomes a constant here */
    if (own && !is_module && RTEST(superclass) && k->super && fx_class_real(k->super) != fx_cext_class(superclass))
      sp_raise_cls("TypeError", sp_sprintf("superclass mismatch for class %s", name));
    if (!own) fx_const_set(scope, sym, fx_class_box(k));
    return sp_cext_value(fx_class_box(k));
  }
  FxClass *super = is_module ? NULL : RTEST(superclass) ? fx_cext_class(superclass) : L.object;
  const char *full = scope == L.object ? name : sp_sprintf("%s::%s", scope->name, name);
  k = fx_class_new(fx_name_dup(full), is_module, super, scope);
  sp_RbVal kv = fx_class_box(k);
  fx_const_set(scope, sym, kv);
  FxMethod *hook = super ? fx_find_smethod(super, sp_sym_intern("inherited")) : NULL;
  if (hook) fx_invoke(hook, fx_class_box(super), 1, &kv);
  return sp_cext_value(kv);
}

static VALUE fx_cext_class_new(VALUE superclass) {
  sp_RbVal super = sp_cext_rbval(superclass);
  return sp_cext_value(fx_send(fx_class_box(fx_builtin("Class")), "new", 1, &super));
}

static void fx_cext_define_method(VALUE owner, const char *name, VALUE (*fn)(ANYARGS), int arity, int singleton, int vis) {
  FxClass *k = fx_cext_owner(owner, &singleton);
  FxMethod *m = fx_method_new(FX_M_CEXT, sp_sym_intern(name), NULL, 0, k);
  m->cfn = (void *)fn;
  m->argc = arity;
  m->vis = vis == SP_CEXT_PRIVATE ? FX_VIS_PRIVATE : vis == SP_CEXT_PROTECTED ? FX_VIS_PROTECTED : FX_VIS_PUBLIC;
  fx_define_method(k, m, singleton);
}

static void fx_cext_define_alloc(VALUE owner, VALUE (*fn)(VALUE)) {
  int singleton = 0;
  FxClass *k = fx_cext_owner(owner, &singleton);
  fx_class_more(k)->cext_alloc = (void *)fn;
  k->cext_noalloc = fn == NULL;
}

static void fx_cext_define_alias(VALUE owner, const char *name, const char *original) {
  int singleton = 0;
  FxClass *k = fx_cext_owner(owner, &singleton);
  fx_alias(k, singleton, sp_sym_intern(name), sp_sym_intern(original));
}

static void fx_cext_define_attr(VALUE owner, const char *name, int read, int write) {
  int singleton = 0;
  FxClass *k = fx_cext_owner(owner, &singleton);
  sp_RbVal n = sp_box_sym(sp_sym_intern(name));
  fx_attr(k, read, write, singleton, FX_VIS_PUBLIC, 1, &n);
}

static void fx_cext_include_module(VALUE owner, VALUE module, int extend) {
  sp_RbVal m = sp_cext_rbval(module);
  fx_send(sp_cext_rbval(owner), extend ? "extend" : "include", 1, &m);
}

static void fx_cext_undef_method(VALUE owner, const char *name) {
  int singleton = 0;
  FxClass *k = fx_cext_owner(owner, &singleton);
  sp_sym sym = sp_sym_intern(name);
  /* rb_undef_method hides a name that the class does not have, too */
  FxMethod *m = fx_method_new(FX_M_UNDEF, sym, NULL, 0, k);
  m->single = singleton != 0;
  fx_table_put(k, singleton, m);
  fx_undef_mark(sym);
  if (fx_fast_name(sym)) fx_fast_dirty = 1;
}

static void fx_cext_const_set(VALUE owner, const char *name, VALUE value) {
  fx_const_set(fx_cext_class(owner), sp_sym_intern(name), sp_cext_rbval(value));
}

static int fx_cext_const_defined(VALUE owner, const char *name) {
  sp_RbVal n = sp_box_sym(sp_sym_intern(name));
  return sp_poly_truthy(fx_send(sp_cext_rbval(owner), "const_defined?", 1, &n));
}

static int fx_cext_ivar_defined(sp_RbVal v, const char *name) { return fx_ivar_defined(v, sp_sym_intern(name)); }

static VALUE fx_cext_obj_alloc(VALUE klass) {
  return sp_cext_value(fx_send(sp_cext_rbval(klass), "allocate", 0, NULL));
}

static sp_RbVal fx_cext_class_of(sp_RbVal v) { return fx_class_box(fx_class_of(v)); }

static sp_RbVal fx_cext_class_value(sp_RbVal v) {
  FxClass *k = fx_class_value(v);
  return k ? fx_class_box(k) : v;
}

static int fx_cext_is_data_class(int cls_id) {
  const FxClass *k = cls_id >= FX_CLS_BASE ? fx_class_by_id(cls_id) : NULL;
  return k && k->cext;
}

static sp_RbVal fx_cext_class_lookup(const char *path) {
  sp_RbVal at = fx_class_box(L.object);
  for (const char *p = path; *p;) {
    const char *end = strstr(p, "::");
    size_t n = end ? (size_t)(end - p) : strlen(p);
    if (!fx_const_path(fx_class_value(at), sp_sym_intern_n(p, n), &at)) {
      FxClass *b = fx_builtin(path);
      if (b) return fx_class_box(b);
      sp_raise_cls("ArgumentError", sp_sprintf("undefined class/module %.*s", (int)(p + n - path), path));
    }
    if (!fx_class_value(at)) sp_raise_cls("TypeError", sp_sprintf("%.*s does not refer to class/module", (int)(p + n - path), path));
    p += n + (end ? 2 : 0);
  }
  return at;
}

/* An exception of a class of the program that C raises by its class. */
static sp_RbVal fx_cext_exception_new(const char *name, const char *message) {
  FxClass *k = fx_class_named_any(name);
  if (!k) sp_raise_cls("TypeError", sp_sprintf("unknown exception class %s", name));
  sp_RbVal msg = sp_box_str_new(message ? message : sp_str_empty);
  SP_GC_ROOT_RBVAL(msg);
  return fx_send(fx_class_box(k), "new", 1, &msg);
}

static const sp_cext_host fx_cext_host = {
  .define_class = fx_cext_define_class,
  .class_new = fx_cext_class_new,
  .define_method = fx_cext_define_method,
  .define_alloc = fx_cext_define_alloc,
  .define_alias = fx_cext_define_alias,
  .define_attr = fx_cext_define_attr,
  .include_module = fx_cext_include_module,
  .undef_method = fx_cext_undef_method,
  .const_set = fx_cext_const_set,
  .const_defined = fx_cext_const_defined,
  .ivar_defined = fx_cext_ivar_defined,
  .obj_alloc = fx_cext_obj_alloc,
  .data_new = fx_cext_data_new,
  .data = fx_cext_data,
  .class_of = fx_cext_class_of,
  .class_value = fx_cext_class_value,
  .yield = fx_cext_yield,
};

static void fx_cext_mark(void) { sp_mark_rbval(fx_cext_jump.val); }

#include "cext_api.c"

static void fx_cext_setup(void) {
  if (sp_cext_live) return;
  sp_cext_live = &fx_cext_host;
  sp_cext_dispatch_fn = fx_cext_dispatch;
  sp_cext_catch_fn = fx_cext_catch;
  sp_cext_throw_fn = fx_cext_throw;
  sp_cext_exception_new_fn = fx_cext_exception_new;
  sp_cext_class_lookup_fn = fx_cext_class_lookup;
  sp_cext_data_class_fn = fx_cext_is_data_class;
  const sp_cext_arena_mark mark = sp_cext_arena_enter();
  sp_cext_builtins_init();
  fx_cext_api_init();
  sp_cext_arena_restore(mark);
}

/* ---- the stack of a thread that an extension starts ---- */

/* The thread-local variables of the runtime are at the top of the stack of each thread, and they are large
   (the exception and catch stacks). glibc takes them out of the size that pthread_attr_setstacksize asks
   for, so a thread of an extension that asks for the stack its code needs (V8 in mini_racer: 2 MiB, of
   which it takes 1 MiB for JavaScript) would have less. The binary has this function in its dynamic
   symbols, before the one of libc: a size that is asked for is the size without those variables. */
#ifdef __linux__
#include <link.h>
#endif
#ifdef __linux__
static int fx_cext_tls_phdr(struct dl_phdr_info *info, size_t size, void *data) {
  (void)size;
  for (int i = 0; i < info->dlpi_phnum; i++)
    if (info->dlpi_phdr[i].p_type == PT_TLS) *(size_t *)data += info->dlpi_phdr[i].p_memsz;
  return 0;
}
__attribute__((visibility("default"))) int pthread_attr_setstacksize(pthread_attr_t *attr, size_t size) {
  static int (*real)(pthread_attr_t *, size_t);
  static size_t tls;
  if (!real) {
    size_t n = 0;
    dl_iterate_phdr(fx_cext_tls_phdr, &n);
    tls = (n + 0xffff) & ~(size_t)0xffff;
    real = (int (*)(pthread_attr_t *, size_t))dlsym(RTLD_NEXT, "pthread_attr_setstacksize");
  }
  return real ? real(attr, size + tls) : EINVAL;
}
#endif

/* ---- the library of a require ---- */

/* The name of the directory of an ABI of the headers, beside the ones that
   RubyGems makes for each version of CRuby (ROOT/extensions/ARCH/3.4.0). */
#define FX_CEXT_DIR "fluxpinel-1"

/* Whether the library at path was built with the headers of spinel. */
static int fx_cext_ours(const char *path) {
  int fd = open(path, O_RDONLY | O_CLOEXEC);
  struct stat st;
  if (fd < 0) return 0;
  int ours = 0;
  if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size > 0) {
    void *m = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (m != MAP_FAILED) {
      ours = memmem(m, (size_t)st.st_size, SP_CEXT_ABI_MARK, sizeof SP_CEXT_ABI_MARK - 1) != NULL;
      munmap(m, (size_t)st.st_size);
    }
  }
  close(fd);
  return ours;
}

/* The library of the feature name in the directory dir of $LOAD_PATH: the
   one that `xpin ext` built, when dir is in a gem (ROOT/gems/GEM/...), else
   a file of dir. *foreign is set for a library that is not ours. */
static char *fx_cext_in_dir(const char *dir, const char *name, int *foreign) {
  char file[PATH_MAX];
  const char *gems = NULL;
  for (const char *p = dir; (p = strstr(p, "/gems/")) != NULL; p++) gems = p;
  if (gems) {
    const char *gem = gems + 6;
    if ((size_t)snprintf(file, sizeof file, "%.*s/extensions/" FX_CEXT_DIR "/%.*s/%s.so", (int)(gems - dir), dir,
                         (int)strcspn(gem, "/"), gem, name) < sizeof file && !access(file, R_OK)) {
      if (fx_cext_ours(file)) return realpath(file, NULL);
      *foreign = 1;
    }
  }
  if ((size_t)snprintf(file, sizeof file, "%s/%s.so", dir, name) < sizeof file && !access(file, R_OK)) {
    if (fx_cext_ours(file)) return realpath(file, NULL);
    *foreign = 1;
  }
  return NULL;
}

static void (*fx_cext_init_fn)(void);
static VALUE fx_cext_run_init(VALUE self) {
  fx_cext_init_fn();
  return self;
}

static char **fx_cext_loaded;
static int fx_ncext_loaded;

/* Opens the library real (a malloc path, freed) and runs its Init
   function: 0 when a require did so before. */
static int fx_cext_open(char *real) {
  for (int i = 0; i < fx_ncext_loaded; i++)
    if (!strcmp(fx_cext_loaded[i], real)) { free(real); return 0; }
  fx_cext_setup();
  void *lib = dlopen(real, RTLD_NOW | RTLD_LOCAL);
  if (!lib) {
    const char *why = dlerror();
    const char *msg = sp_sprintf("%s - %s", why ? why : "dlopen failed", real);
    free(real);
    sp_raise_cls("LoadError", msg);
  }
  const char *base = strrchr(real, '/');
  base = base ? base + 1 : real;
  char init[256];
  snprintf(init, sizeof init, "Init_%.*s", (int)strcspn(base, "."), base);
  void *fn = dlsym(lib, init);
  if (!fn) {
    const char *msg = sp_sprintf("dlsym: undefined symbol: %s - %s", init, real);
    dlclose(lib);
    free(real);
    sp_raise_cls("LoadError", msg);
  }
  fx_cext_loaded = realloc(fx_cext_loaded, sizeof *fx_cext_loaded * (size_t)(fx_ncext_loaded + 1));
  fx_cext_loaded[fx_ncext_loaded++] = real;
  /* the list has the library while Init runs: a require of it in a file
     that Init loads runs nothing. A raise takes it out again. */
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    fx_cext_init_fn = (void (*)(void))fn;
    fx_cext_call((VALUE (*)(ANYARGS))fx_cext_run_init, 0, NULL, NULL, L.main, 0, NULL, NULL);
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    for (int i = 0; i < fx_ncext_loaded; i++)
      if (fx_cext_loaded[i] == real) { fx_cext_loaded[i] = fx_cext_loaded[--fx_ncext_loaded]; break; }
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  sp_StrArray *feats = sp_get_loaded_features();
  if (!feats->frozen) {
    fx_strs_push(feats, sp_str_dup_external(real));
    fx_feats_seen(feats);
  }
  return 1;
}

/* The library of `xpin ext` for a feature that Fluxpinel also has a
   stand-in for (lib/msgpack/msgpack.rb): whoever built the extension gets it.
   Answers as fx_cext_require, with -1 also where only a library for CRuby is
   there. mini_racer_extension.rb is no stand-in: it opens the library itself. */
static int fx_cext_require_built(const char *name) {
  size_t n = strlen(name);
  char base[PATH_MAX];
  if (n > 3 && !strcmp(name + n - 3, ".so")) n -= 3;
  if (name[0] == '/' || n >= sizeof base) return -1;
  memcpy(base, name, n);
  base[n] = 0;
  if (!strcmp(base, "mini_racer_extension")) return -1;
  int foreign = 0;
  char *real = NULL;
  sp_StrArray *lp = sp_get_load_path();
  for (sp_int i = 0; !real && i < lp->len; i++) {
    const char *dir = sp_StrArray_get(lp, i);
    if (dir) real = fx_cext_in_dir(dir, base, &foreign);
  }
  return real ? fx_cext_open(real) : -1;
}

/* require name for a C extension: name is a feature of $LOAD_PATH, or with
   a path the file itself. Answers -1 for no such library, else what the
   require answers. A library for CRuby alone is a LoadError, which tells
   how to build one. */
static int fx_cext_require(const char *name, int is_path) {
  size_t n = strlen(name);
  if (n > 3 && !strcmp(name + n - 3, ".rb")) return -1;
  if (n > 3 && !strcmp(name + n - 3, ".so")) n -= 3;
  char base[PATH_MAX];
  if (n >= sizeof base) return -1;
  memcpy(base, name, n);
  base[n] = 0;
  int foreign = 0;
  char *real = NULL;
  if (is_path) {
    char *dir = fx_dirname(base);
    const char *leaf = strrchr(base, '/');
    /* no library of `xpin ext` for a path: a gem asks for the one of a
       version of CRuby so (lib/nokogiri/3.4/nokogiri.so) */
    char file[PATH_MAX];
    if (leaf && (size_t)snprintf(file, sizeof file, "%s.so", base) < sizeof file && !access(file, R_OK)) {
      if (fx_cext_ours(file)) real = realpath(file, NULL);
      else foreign = 1;
    }
    /* require_relative from the gem's lib: the library of `xpin ext` for the
       same name under a directory of $LOAD_PATH */
    sp_StrArray *lp = sp_get_load_path();
    for (sp_int i = 0; !real && i < lp->len; i++) {
      const char *d = sp_StrArray_get(lp, i);
      size_t dn = d ? strlen(d) : 0;
      while (dn > 1 && d[dn - 1] == '/') dn--;
      if (dn && !strncmp(base, d, dn) && base[dn] == '/') {
        real = fx_cext_in_dir(d, base + dn + 1, &foreign);
      }
    }
    free(dir);
  } else {
    sp_StrArray *lp = sp_get_load_path();
    for (sp_int i = 0; !real && i < lp->len; i++) {
      const char *dir = sp_StrArray_get(lp, i);
      if (dir) real = fx_cext_in_dir(dir, base, &foreign);
    }
  }
  if (real) return fx_cext_open(real);
  if (foreign) {
    const char *f = sp_sprintf("%s", name);
    SP_GC_ROOT_STR(f);
    sp_exc_stage_key(sp_box_str_new(f));
    sp_raise_cls("LoadError", sp_sprintf("cannot load such file -- %s (the C extension of the gem is built for CRuby; "
                                         "`xpin ext GEM` builds it for Fluxpinel)", f));
  }
  return -1;
}
#else
static sp_RbVal fx_cext_invoke(const FxMethod *m, const FxEntry *at, sp_RbVal self, int argc, sp_RbVal *argv,
                               const FxBlock *blk) {
  (void)at; (void)self; (void)argc; (void)argv; (void)blk;
  fx_gap(sp_sprintf("the C function of %s", sp_sym_to_s(m->name)));
  return sp_box_nil();
}
static sp_RbVal fx_cext_allocate(FxClass *k) { return fx_new_object(k); }
static int fx_cext_require(const char *name, int is_path) { (void)name; (void)is_path; return -1; }
static int fx_cext_require_built(const char *name) { (void)name; return -1; }
static void fx_cext_mark(void) {}
static sp_RbVal fx_cext_block_step(void *ctx, int argc, sp_RbVal *argv) {
  (void)ctx; (void)argc; (void)argv;
  return sp_box_nil();
}
#endif
