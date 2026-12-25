/* cext_api.c -- the functions of include/ruby/spinel_dynamic.h: the part of
   the C API that only an extension loaded at run time has (cext.c includes
   this file). Most of them call the method that CRuby's function is the
   body of. */

#define FX_API __attribute__((visibility("default")))
#define FX_CALL0(v, name) rb_funcall((v), rb_intern(name), 0)
#define FX_CALL1(v, name, a) rb_funcall((v), rb_intern(name), 1, (a))
#define FX_CALL2(v, name, a, b) rb_funcall((v), rb_intern(name), 2, (a), (b))

/* ---- classes by name ---- */

#define FX_API_CLASSES(X)                                                                             \
  X(rb_cEncoding, "Encoding") X(rb_cNilClass, "NilClass") X(rb_cTrueClass, "TrueClass")               \
  X(rb_cFalseClass, "FalseClass") X(rb_cProc, "Proc") X(rb_cRange, "Range") X(rb_cRegexp, "Regexp")   \
  X(rb_cStruct, "Struct") X(rb_cThread, "Thread") X(rb_cTime, "Time") X(rb_cMethod, "Method")         \
  X(rb_cRational, "Rational") X(rb_cComplex, "Complex")                                             \
  X(rb_mComparable, "Comparable") X(rb_mEnumerable, "Enumerable") X(rb_mGC, "GC")                     \
  X(rb_mProcess, "Process") X(rb_eIndexError, "IndexError") X(rb_eKeyError, "KeyError")               \
  X(rb_eIOError, "IOError") X(rb_eNameError, "NameError") X(rb_eNoMethodError, "NoMethodError")       \
  X(rb_eLoadError, "LoadError") X(rb_eScriptError, "ScriptError") X(rb_eSecurityError, "SecurityError") \
  X(rb_eInterrupt, "Interrupt") X(rb_eSignal, "SignalException") X(rb_eFatal, "Exception")            \
  X(rb_eZeroDivError, "ZeroDivisionError") X(rb_eFloatDomainError, "FloatDomainError")                \
  X(rb_eThreadError, "ThreadError") X(rb_eEncodingError, "EncodingError")                             \
  X(rb_eEncCompatError, "Encoding::CompatibilityError") X(rb_eStopIteration, "StopIteration")         \
  X(rb_eRegexpError, "RegexpError") X(rb_eSyntaxError, "SyntaxError")                                 \
  X(rb_eLocalJumpError, "LocalJumpError") X(rb_eSysStackError, "SystemStackError")                    \
  X(rb_eMathDomainError, "Math::DomainError") X(rb_cFile, "File") X(rb_cRandom, "Random")            \
  X(rb_cDir, "Dir") X(rb_cBinding, "Binding") X(rb_mMath, "Math")
#define X(var, name) FX_API VALUE var;
FX_API_CLASSES(X)
#undef X
FX_API VALUE rb_stdout, rb_stderr, rb_stdin;

/* The functions of the runtime that no code of the interpreter calls: the
   link takes the members of the archive that something names. */
__attribute__((used)) static void *const fx_cext_keep[] = { (void *)rb_thread_call_without_gvl,
                                                            (void *)rb_thread_fd_select };

static void fx_cext_api_init(void) {
#define X(var, name) var = sp_cext_value(fx_cext_class_lookup(name)); rb_gc_register_address(&var);
  FX_API_CLASSES(X)
#undef X
  rb_stdout = sp_cext_value(fx_gvar_get("$stdout"));
  rb_stderr = sp_cext_value(fx_gvar_get("$stderr"));
  rb_stdin = sp_cext_value(fx_gvar_get("$stdin"));
  rb_gc_register_address(&rb_stdout);
  rb_gc_register_address(&rb_stderr);
  rb_gc_register_address(&rb_stdin);
}

/* ---- calls ---- */

/* A call of a method by its id with the block p and, for kw, the last
   argument as the keywords. */
static VALUE fx_cext_callv(VALUE recv, ID id, int argc, const VALUE *argv, sp_Proc *p, int kw) {
  SP_GC_SAVE();
  SP_GC_ROOT(p);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, sp_cext_rbval(argv[i]));
  fx_cext_send_kw = kw;
  return sp_cext_value(fx_cext_dispatch(0, sp_sym_to_s((sp_sym)id), sp_cext_rbval(recv), argc, a->data, p));
}
static sp_Proc *fx_cext_cur_block(void) { return (sp_Proc *)sp_cext_current_block; }
static sp_Proc *fx_cext_proc_arg(VALUE v) {
  if (NIL_P(v)) return NULL;
  sp_RbVal r = sp_cext_rbval(v);
  if (!fx_is_rt_proc(r)) rb_raise(rb_eTypeError, "wrong argument type %s (expected Proc)", rb_obj_classname(v));
  return (sp_Proc *)r.v.p;
}
static int fx_cext_pass_kw(int kw) { return kw == RB_PASS_CALLED_KEYWORDS ? rb_keyword_given_p() : kw; }

/* a new instance takes the block of the running method, as in CRuby */
FX_API VALUE rb_class_new_instance_kw(int argc, const VALUE *argv, VALUE klass, int kw);
FX_API VALUE (rb_class_new_instance)(int argc, const VALUE *argv, VALUE klass) {
  return rb_class_new_instance_kw(argc, argv, klass, RB_NO_KEYWORDS);
}
FX_API VALUE rb_class_new_instance_kw(int argc, const VALUE *argv, VALUE klass, int kw) {
  /* an instance of a class of the runtime, or of a class under one (an exception), is made by its new */
  FxClass *k = fx_class_value(sp_cext_rbval(klass));
  if (k && (k->cls_id < FX_CLS_BASE || fx_is_exc_class(k) || fx_is_bsub_class(k)))
    return fx_cext_callv(klass, rb_intern("new"), argc, argv, fx_cext_cur_block(), fx_cext_pass_kw(kw));
  VALUE v = rb_obj_alloc(klass);
  rb_obj_call_init_kw(v, argc, argv, kw);
  return v;
}
FX_API void rb_obj_call_init_kw(VALUE v, int argc, const VALUE *argv, int kw) {
  FxClass *k = fx_class_of(sp_cext_rbval(v));
  /* the initialize of Object takes no argument here */
  if (!fx_find_method(k, sp_sym_intern("initialize")) && fx_is_fx_object(sp_cext_rbval(v))) {
    if (argc) rb_error_arity(argc, 0, 0);
    return;
  }
  fx_cext_callv(v, rb_intern("initialize"), argc, argv, fx_cext_cur_block(), fx_cext_pass_kw(kw));
}
FX_API void rb_obj_call_init(VALUE v, int argc, const VALUE *argv) { rb_obj_call_init_kw(v, argc, argv, RB_NO_KEYWORDS); }
FX_API VALUE rb_funcallv_public(VALUE recv, ID id, int argc, const VALUE *argv) {
  VALUE all[17], *av = argc < 17 ? all : ALLOCA_N(VALUE, argc + 1);
  av[0] = ID2SYM(id);
  if (argc) memcpy(av + 1, argv, sizeof *av * (size_t)argc);
  return rb_funcallv(recv, rb_intern("public_send"), argc + 1, av);
}
FX_API VALUE rb_funcallv_kw(VALUE recv, ID id, int argc, const VALUE *argv, int kw) {
  return fx_cext_callv(recv, id, argc, argv, NULL, fx_cext_pass_kw(kw));
}
FX_API VALUE rb_funcall_with_block(VALUE recv, ID id, int argc, const VALUE *argv, VALUE proc) {
  return fx_cext_callv(recv, id, argc, argv, fx_cext_proc_arg(proc), 0);
}
FX_API VALUE rb_funcall_passing_block(VALUE recv, ID id, int argc, const VALUE *argv) {
  return fx_cext_callv(recv, id, argc, argv, fx_cext_cur_block(), 0);
}
FX_API VALUE rb_check_funcall(VALUE recv, ID id, int argc, const VALUE *argv) {
  return rb_obj_respond_to(recv, id, 1) ? rb_funcallv(recv, id, argc, argv) : Qundef;
}

static sp_RbVal fx_cext_super(const FxCextFrame *fr, int argc, sp_RbVal *argv, sp_Proc *p) {
  const FxMethod *m = fr->m;
  sp_RbVal self = fr->self;
  SP_GC_ROOT_RBVAL(self);
  const FxClass *self_k = self.tag == SP_TAG_CLASS ? fx_class_value(self) : NULL;
  const FxClass *start = self_k ? fx_meta_of((FxClass *)self_k) : fx_lookup_class(self);
  const FxEntry *at = NULL;
  const FxMethod *s = fx_find_super(start, m, fr->at, fr->gen, &at);
  FxBlock b;
  const FxBlock *blk = fx_cext_block(p, &b);
  if (s) return fx_invoke_at(s, at, self, argc, argv, blk);
  const char *name = sp_sym_to_s(m->orig != FX_NO_SYM ? m->orig : m->name);
  if (!strcmp(name, "initialize") && fx_is_fx_object(self)) return sp_box_nil();
  if (!strcmp(name, "respond_to_missing?")) return sp_box_bool(0);
  /* the builtin method of the name, as an alias of it calls */
  FxMethod base = { .kind = FX_M_BUILTIN, .name = sp_sym_intern(name), .orig = FX_NO_SYM, .builtin = FX_NO_SYM, .owner = m->owner };
  return fx_invoke_at(&base, NULL, self, argc, argv, blk);
}
FX_API VALUE rb_call_super(int argc, const VALUE *argv) {
  const FxCextFrame *fr = fx_fs()->cext;
  if (!fr || !fr->m) rb_raise(rb_eRuntimeError, "super called outside of method");
  SP_GC_SAVE();
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, sp_cext_rbval(argv[i]));
  L.kwhash = fr->kw && argc > 0 && fx_is_hash(a->data[argc - 1]) ? a->data[argc - 1].v.p : NULL;
  sp_RbVal r = fx_cext_super(fr, argc, a->data, fx_cext_cur_block());
  SP_GC_ROOT_RBVAL(r);
  fx_cext_check_jump();
  return sp_cext_value(r);
}

FX_API int rb_keyword_given_p(void) {
  const FxCextFrame *fr = fx_fs()->cext;
  return fr && fr->kw;
}
FX_API int rb_get_kwargs(VALUE hash, const ID *table, int required, int optional, VALUE *values) {
  int rest = optional < 0, found = 0;
  if (rest) optional = -1 - optional;
  VALUE missing = Qnil;
  if (values)
    for (int i = 0; i < required + optional; i++) values[i] = Qundef;
  for (int i = 0; i < required + optional; i++) {
    VALUE key = ID2SYM(table[i]);
    VALUE v = NIL_P(hash) ? Qundef : rb_hash_lookup2(hash, key, Qundef);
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
    rb_raise(rb_eArgError, "missing keyword%s: %" PRIsVALUE, RARRAY_LEN(missing) > 1 ? "s" : "",
             rb_ary_join(FX_CALL1(missing, "map", rb_eval_string(":inspect.to_proc")), rb_str_new_cstr(", ")));
  if (!rest && !NIL_P(hash) && (long)RHASH_SIZE(hash) > (values ? 0 : found)) {
    VALUE unknown = rb_hash_keys(hash);
    if (!values)
      for (int i = 0; i < required + optional; i++) FX_CALL1(unknown, "delete", ID2SYM(table[i]));
    VALUE text = rb_str_new_cstr("");
    for (long i = 0; i < RARRAY_LEN(unknown); i++) {
      if (i) rb_str_cat_cstr(text, ", ");
      rb_str_append(text, rb_inspect(rb_ary_entry(unknown, i)));
    }
    rb_raise(rb_eArgError, "unknown keyword%s: %" PRIsVALUE, RARRAY_LEN(unknown) > 1 ? "s" : "", text);
  }
  return found;
}
FX_API VALUE rb_extract_keywords(VALUE *hash) {
  VALUE all = *hash, syms = rb_hash_new(), rest = rb_hash_new();
  VALUE keys = rb_hash_keys(all);
  for (long i = 0; i < RARRAY_LEN(keys); i++) {
    VALUE k = rb_ary_entry(keys, i);
    rb_hash_aset(SYMBOL_P(k) ? syms : rest, k, rb_hash_aref(all, k));
  }
  *hash = RHASH_SIZE(rest) ? rest : 0;
  return RHASH_SIZE(syms) ? syms : 0;
}

/* A Proc of a C function is a Proc of the walker, whose block is the Proc
   of the runtime. */
FX_API VALUE rb_proc_new(rb_block_call_func_t fn, VALUE data) {
  SP_GC_SAVE();
  sp_Proc *p = sp_cext_callback_proc(fn, data);
  SP_GC_ROOT(p);
  FxBlock b = { .cfn = fx_cext_block_step, .ctx = p, .lambda = 1 };
  return sp_cext_value(fx_block_proc(&b));
}
FX_API VALUE rb_proc_call(VALUE proc, VALUE args) { return rb_apply(proc, rb_intern("call"), args); }
FX_API VALUE rb_proc_call_kw(VALUE proc, VALUE args, int kw) {
  long n = RARRAY_LEN(args);
  VALUE *av = ALLOCA_N(VALUE, n + 1);
  for (long i = 0; i < n; i++) av[i] = rb_ary_entry(args, i);
  return fx_cext_callv(proc, rb_intern("call"), (int)n, av, NULL, fx_cext_pass_kw(kw));
}
FX_API VALUE rb_obj_is_proc(VALUE v) { return RBOOL(fx_is_rt_proc(sp_cext_rbval(v))); }
FX_API VALUE rb_obj_method(VALUE v, VALUE name) { return FX_CALL1(v, "method", name); }
FX_API VALUE rb_yield_splat(VALUE ary) {
  long n = RARRAY_LEN(ary);
  VALUE *av = ALLOCA_N(VALUE, n + 1);
  for (long i = 0; i < n; i++) av[i] = rb_ary_entry(ary, i);
  return rb_yield_values2((int)n, av);
}
FX_API VALUE rb_yield_block(RB_BLOCK_CALL_FUNC_ARGLIST(yielded_arg, callback_arg)) {
  (void)yielded_arg; (void)callback_arg; (void)blockarg;
  return rb_yield_values2(argc, argv);
}
FX_API void rb_need_block(void) {
  if (!rb_block_given_p()) rb_raise(rb_eLocalJumpError, "no block given (yield)");
}
FX_API VALUE rb_each(VALUE v) { return FX_CALL0(v, "each"); }
FX_API int (rb_obj_respond_to)(VALUE v, ID id, int priv) { return RTEST(FX_CALL2(v, "respond_to?", ID2SYM(id), RBOOL(priv))); }
FX_API int (rb_respond_to)(VALUE v, ID id) { return rb_obj_respond_to(v, id, 0); }
FX_API int rb_method_boundp(VALUE klass, ID id, int ex) {
  if (RTEST(FX_CALL1(klass, "method_defined?", ID2SYM(id)))) return 1;
  return !(ex & 1) && RTEST(FX_CALL1(klass, "private_method_defined?", ID2SYM(id)));
}
static VALUE fx_api_eval(VALUE code) { return rb_eval_string((const char *)code); }
FX_API VALUE rb_eval_string_protect(const char *code, int *state) { return rb_protect(fx_api_eval, (VALUE)code, state); }
FX_API VALUE rb_obj_instance_eval(int argc, const VALUE *argv, VALUE self) {
  return fx_cext_callv(self, rb_intern("instance_eval"), argc, argv, fx_cext_cur_block(), 0);
}
FX_API VALUE rb_enumeratorize(VALUE obj, VALUE meth, int argc, const VALUE *argv) {
  VALUE *av = ALLOCA_N(VALUE, argc + 1);
  const FxCextFrame *fr = fx_fs()->cext;
  av[0] = !NIL_P(meth) ? meth : fr && fr->m ? ID2SYM((ID)fr->m->name) : ID2SYM(rb_intern("each"));
  if (argc) memcpy(av + 1, argv, sizeof *av * (size_t)argc);
  return rb_funcallv(obj, rb_intern("enum_for"), argc + 1, av);
}

/* ---- definitions ---- */

FX_API void rb_define_protected_method(VALUE k, const char *name, VALUE (*fn)(ANYARGS), int arity) {
  sp_cext_live->define_method(k, name, fn, arity, 0, SP_CEXT_PROTECTED);
}
FX_API void rb_define_global_function(const char *name, VALUE (*fn)(ANYARGS), int arity) {
  rb_define_module_function(rb_mKernel, name, fn, arity);
}
FX_API void rb_define_global_const(const char *name, VALUE v) { rb_define_const(rb_cObject, name, v); }
FX_API VALUE rb_define_class_id_under(VALUE outer, ID id, VALUE super) { return rb_define_class_under(outer, rb_id2name(id), super); }
FX_API VALUE rb_define_module_id_under(VALUE outer, ID id) { return rb_define_module_under(outer, rb_id2name(id)); }
FX_API VALUE rb_module_new(void) { return FX_CALL0(rb_cModule, "new"); }
FX_API void rb_prepend_module(VALUE k, VALUE m) { FX_CALL1(k, "prepend", m); }
FX_API VALUE rb_singleton_class(VALUE v) { return FX_CALL0(v, "singleton_class"); }
FX_API void rb_alias(VALUE k, ID to, ID from) { rb_define_alias(k, rb_id2name(to), rb_id2name(from)); }
FX_API void rb_undef(VALUE k, ID id) { FX_CALL1(k, "undef_method", ID2SYM(id)); }
FX_API void rb_const_set(VALUE k, ID id, VALUE v) { FX_CALL2(k, "const_set", ID2SYM(id), v); }
FX_API int rb_const_defined_at(VALUE k, ID id) { return RTEST(FX_CALL2(k, "const_defined?", ID2SYM(id), Qfalse)); }
FX_API VALUE rb_const_get_from(VALUE k, ID id) { return rb_const_get(k, id); }
FX_API VALUE rb_cvar_get(VALUE k, ID id) { return FX_CALL1(k, "class_variable_get", ID2SYM(id)); }
FX_API void rb_cvar_set(VALUE k, ID id, VALUE v) { FX_CALL2(k, "class_variable_set", ID2SYM(id), v); }
FX_API VALUE rb_cvar_defined(VALUE k, ID id) { return FX_CALL1(k, "class_variable_defined?", ID2SYM(id)); }
FX_API VALUE rb_cv_get(VALUE k, const char *name) { return rb_cvar_get(k, rb_intern(name)); }
FX_API void rb_cv_set(VALUE k, const char *name, VALUE v) { rb_cvar_set(k, rb_intern(name), v); }
static const char *fx_api_gvar(const char *name) { return name[0] == '$' ? name : sp_sprintf("$%s", name); }
FX_API VALUE rb_gv_get(const char *name) { return sp_cext_value(fx_gvar_get(fx_api_gvar(name))); }
FX_API VALUE rb_gv_set(const char *name, VALUE v) {
  fx_gvar_set(fx_api_gvar(name), sp_cext_rbval(v));
  return v;
}
FX_API VALUE rb_attr_get(VALUE v, ID id) { return rb_ivar_get(v, id); }
FX_API VALUE rb_class_superclass(VALUE k) { return FX_CALL0(k, "superclass"); }
FX_API VALUE rb_mod_name(VALUE k) { return FX_CALL0(k, "name"); }
FX_API VALUE rb_class_path(VALUE k) { return FX_CALL0(k, "to_s"); }
FX_API VALUE rb_class_name(VALUE k) { return rb_class_path(k); }
FX_API VALUE rb_mod_ancestors(VALUE k) { return FX_CALL0(k, "ancestors"); }
FX_API VALUE rb_path_to_class(VALUE path) { return rb_path2class(StringValueCStr(path)); }
FX_API VALUE rb_require(const char *name) { return FX_CALL1(sp_cext_value(L.main), "require", rb_utf8_str_new_cstr(name)); }

/* ---- a C pointer in an object ---- */

/* the untyped data object: a type for each pair of functions */
typedef struct FxUntyped {
  rb_data_type_t type;
  struct FxUntyped *next;
} FxUntyped;
static FxUntyped *fx_cext_untyped;

FX_API VALUE rb_data_object_wrap(VALUE klass, void *data, RUBY_DATA_FUNC mark, RUBY_DATA_FUNC dfree) {
  FxUntyped *t = fx_cext_untyped;
  while (t && (t->type.function.dmark != mark || t->type.function.dfree != dfree)) t = t->next;
  if (!t) {
    t = calloc(1, sizeof *t);
    if (!t) rb_memerror();
    t->type.wrap_struct_name = "Data";
    t->type.function.dmark = mark;
    t->type.function.dfree = dfree;
    t->next = fx_cext_untyped;
    fx_cext_untyped = t;
  }
  return rb_data_typed_object_wrap(klass ? klass : rb_cObject, data, &t->type);
}
FX_API VALUE rb_data_object_zalloc(VALUE klass, size_t size, RUBY_DATA_FUNC mark, RUBY_DATA_FUNC dfree) {
  VALUE v = rb_data_object_wrap(klass, NULL, mark, dfree);
  DATA_PTR(v) = ruby_xcalloc(1, size);
  return v;
}
FX_API void **sp_cext_data_slot(VALUE v) {
  sp_cext_data *d = fx_cext_data(sp_cext_rbval(v));
  if (!d) rb_raise(rb_eTypeError, "wrong argument type %s (expected T_DATA)", rb_obj_classname(v));
  return &d->cext_data;
}
FX_API int sp_cext_typeddata_p(VALUE v) {
  const sp_cext_data *d = SPECIAL_CONST_P(v) ? NULL : fx_cext_data(sp_cext_rbval(v));
  if (!d || !d->cext_type) return 0;
  for (const FxUntyped *t = fx_cext_untyped; t; t = t->next)
    if (d->cext_type == &t->type) return 0;
  return 1;
}
FX_API int rb_typeddata_is_kind_of(VALUE v, const rb_data_type_t *type) {
  const sp_cext_data *d = SPECIAL_CONST_P(v) ? NULL : fx_cext_data(sp_cext_rbval(v));
  return d && sp_cext_data_is_kind_of(d, type);
}
FX_API void rb_gc(void) { rb_gc_start(); }
FX_API void rb_gc_mark_maybe(VALUE v) { rb_gc_mark(v); }
FX_API void rb_gc_adjust_memory_usage(ssize_t n) { (void)n; }
FX_API int rb_during_gc(void) { return 0; }

/* ---- objects ---- */

FX_API VALUE rb_obj_dup(VALUE v) { return FX_CALL0(v, "dup"); }
FX_API VALUE rb_obj_clone(VALUE v) { return FX_CALL0(v, "clone"); }
FX_API VALUE rb_obj_id(VALUE v) { return FX_CALL0(v, "object_id"); }
FX_API VALUE rb_obj_is_instance_of(VALUE v, VALUE k) { return FX_CALL1(v, "instance_of?", k); }
FX_API VALUE rb_obj_instance_variables(VALUE v) { return FX_CALL0(v, "instance_variables"); }
FX_API VALUE rb_obj_init_copy(VALUE v, VALUE orig) {
  if (v == orig) return v;
  rb_check_frozen(v);
  if (rb_obj_class(v) != rb_obj_class(orig)) rb_raise(rb_eTypeError, "initialize_copy should take same class object");
  return v;
}
FX_API VALUE rb_inspect(VALUE v) { return rb_obj_as_string(FX_CALL0(v, "inspect")); }
FX_API VALUE rb_any_to_s(VALUE v) { return rb_sprintf("#<%s:%p>", rb_obj_classname(v), (void *)v); }
FX_API VALUE rb_hash(VALUE v) { return FX_CALL0(v, "hash"); }
FX_API int rb_cmpint(VALUE v, VALUE a, VALUE b) {
  if (NIL_P(v)) rb_raise(rb_eArgError, "comparison of %s with %s failed", rb_obj_classname(a), rb_obj_classname(b));
  if (FIXNUM_P(v)) return FIX2LONG(v) > 0 ? 1 : FIX2LONG(v) < 0 ? -1 : 0;
  return RTEST(FX_CALL1(v, ">", INT2FIX(0))) ? 1 : RTEST(FX_CALL1(v, "<", INT2FIX(0))) ? -1 : 0;
}
static const char *fx_api_what(VALUE v) {
  return NIL_P(v) ? "nil" : v == Qtrue ? "true" : v == Qfalse ? "false" : rb_obj_classname(v);
}
FX_API VALUE (rb_check_convert_type)(VALUE v, int type, const char *tname, const char *method) {
  if (rb_type(v) == type && type != T_DATA) return v;
  ID id = rb_intern(method);
  return sp_cext_check_convert(v, type, tname, method, rb_obj_respond_to(v, id, 1) ? rb_funcall(v, id, 0) : Qnil);
}
FX_API VALUE rb_convert_type(VALUE v, int type, const char *tname, const char *method) {
  VALUE r = rb_check_convert_type(v, type, tname, method);
  if (NIL_P(r))
    rb_raise(rb_eTypeError, strncmp(method, "to_", 3) || strlen(method) != 4 ? "no implicit conversion of %s into %s" : "can't convert %s into %s",
             fx_api_what(v), tname);
  return r;
}
FX_API VALUE (rb_check_string_type)(VALUE v) { return rb_check_convert_type(v, T_STRING, "String", "to_str"); }
FX_API VALUE rb_check_array_type(VALUE v) { return rb_check_convert_type(v, T_ARRAY, "Array", "to_ary"); }
FX_API VALUE rb_check_hash_type(VALUE v) { return rb_check_convert_type(v, T_HASH, "Hash", "to_hash"); }
FX_API VALUE (rb_obj_as_string)(VALUE v) {
  return rb_type(v) == T_STRING ? v : sp_cext_obj_as_string(v, FX_CALL0(v, "to_s"));
}
FX_API VALUE sp_cext_string_value(VALUE *v) {
  if (rb_type(*v) != T_STRING)
    *v = sp_cext_to_str(*v, rb_obj_respond_to(*v, rb_intern("to_str"), 1) ? FX_CALL0(*v, "to_str") : Qundef);
  return *v;
}
FX_API char *sp_cext_string_value_ptr(VALUE *v) { return RSTRING_PTR(sp_cext_string_value(v)); }
FX_API char *sp_cext_string_value_cstr(VALUE *v) { return sp_cext_string_cstr(sp_cext_string_value(v)); }
FX_API void rb_error_frozen_object(VALUE v) {
  rb_raise(rb_eFrozenError, "can't modify frozen %s: %" PRIsVALUE, rb_obj_classname(v), rb_inspect(v));
}
FX_API void rb_check_frozen(VALUE v) {
  if (OBJ_FROZEN(v)) rb_error_frozen_object(v);
}
FX_API void rb_check_arity(int argc, int min, int max) {
  if (argc < min || (max != UNLIMITED_ARGUMENTS && argc > max)) rb_error_arity(argc, min, max);
}
FX_API VALUE rb_Integer(VALUE v) { return FIXNUM_P(v) ? v : FX_CALL1(rb_mKernel, "Integer", v); }
FX_API VALUE rb_Float(VALUE v) { return FX_CALL1(rb_mKernel, "Float", v); }
FX_API VALUE rb_String(VALUE v) { return FX_CALL1(rb_mKernel, "String", v); }
FX_API VALUE rb_Array(VALUE v) { return FX_CALL1(rb_mKernel, "Array", v); }
FX_API VALUE rb_Hash(VALUE v) { return FX_CALL1(rb_mKernel, "Hash", v); }
FX_API VALUE rb_to_int(VALUE v) {
  return RB_INTEGER_TYPE_P(v) ? v : rb_convert_type(v, FIXNUM_P(FX_CALL0(v, "to_int")) ? T_FIXNUM : T_BIGNUM, "Integer", "to_int");
}
FX_API VALUE rb_to_float(VALUE v) { return rb_float_new(rb_num2dbl(v)); }
FX_API VALUE rb_to_symbol(VALUE v) {
  if (SYMBOL_P(v)) return v;
  VALUE s = rb_check_string_type(v);
  if (NIL_P(s)) rb_raise(rb_eTypeError, "%" PRIsVALUE " is not a symbol nor a string", rb_inspect(v));
  return rb_str_intern(s);
}
FX_API ID rb_to_id(VALUE v) { return SYM2ID(rb_to_symbol(v)); }
FX_API ID rb_sym2id(VALUE v) { return SYM2ID(v); }
FX_API VALUE rb_id2sym(ID id) { return ID2SYM(id); }
FX_API VALUE rb_id2str(ID id) { return rb_sym2str(ID2SYM(id)); }
FX_API ID rb_intern_str(VALUE v) { return SYM2ID(rb_str_intern(v)); }
FX_API ID rb_check_id(volatile VALUE *v) { return rb_to_id(*v); }
FX_API VALUE rb_uint2inum(uintptr_t n) { return ULL2NUM(n); }
FX_API VALUE rb_int2inum(intptr_t n) { return LL2NUM(n); }
FX_API VALUE rb_int2big(intptr_t n) { return LL2NUM(n); }
FX_API VALUE rb_uint2big(uintptr_t n) { return ULL2NUM(n); }
FX_API VALUE rb_str_to_inum(VALUE v, int base, int strict) {
  if (!strict) return FX_CALL1(v, "to_i", INT2FIX(base < 0 ? -base : base));
  return FX_CALL2(rb_mKernel, "Integer", v, INT2FIX(base));
}
FX_API VALUE rb_cstr_to_inum(const char *s, int base, int strict) { return rb_str_to_inum(rb_utf8_str_new_cstr(s), base, strict); }
FX_API VALUE rb_cstr2inum(const char *s, int base) { return rb_cstr_to_inum(s, base, base == 2); }
FX_API VALUE rb_dbl2big(double d) { return FX_CALL0(DBL2NUM(d), "to_i"); }
FX_API double rb_float_value(VALUE v) { return rb_num2dbl(v); }

/* ---- Strings and encodings ---- */

FX_API VALUE rb_vsprintf(const char *fmt, va_list ap) {
  SP_GC_SAVE();
  const char *s = sp_cext_format(fmt, ap, NULL);
  SP_GC_ROOT_STR(s);
  return rb_utf8_str_new(s, (long)sp_str_byte_len(s));
}
#define FX_API_FORMAT(var, fmt) va_list ap; va_start(ap, fmt); VALUE var = rb_vsprintf(fmt, ap); va_end(ap)
FX_API VALUE rb_sprintf(const char *fmt, ...) { FX_API_FORMAT(s, fmt); return s; }
FX_API VALUE rb_str_vcatf(VALUE v, const char *fmt, va_list ap) { return rb_str_append(v, rb_vsprintf(fmt, ap)); }
FX_API VALUE rb_str_catf(VALUE v, const char *fmt, ...) { FX_API_FORMAT(s, fmt); return rb_str_append(v, s); }
FX_API VALUE rb_enc_sprintf(rb_encoding *enc, const char *fmt, ...) { FX_API_FORMAT(s, fmt); return enc ? rb_enc_associate(s, enc) : s; }
FX_API VALUE rb_str_format(int argc, const VALUE *argv, VALUE fmt) { return FX_CALL1(fmt, "%", rb_ary_new_from_values(argc, argv)); }
FX_API VALUE rb_str_append(VALUE v, VALUE s) { return FX_CALL1(v, "<<", StringValue(s)); }
FX_API VALUE rb_str_buf_append(VALUE v, VALUE s) { return rb_str_append(v, s); }
FX_API VALUE rb_str_concat(VALUE v, VALUE s) { return FX_CALL1(v, "<<", s); }
FX_API VALUE rb_str_split(VALUE v, const char *sep) { return FX_CALL1(v, "split", rb_utf8_str_new_cstr(sep)); }
FX_API VALUE rb_str_times(VALUE v, VALUE n) { return FX_CALL1(v, "*", n); }
FX_API VALUE rb_str_length(VALUE v) { return FX_CALL0(v, "length"); }
FX_API long rb_str_strlen(VALUE v) { return NUM2LONG(rb_str_length(v)); }
FX_API long rb_str_offset(VALUE v, long pos) { return NUM2LONG(FX_CALL0(rb_str_substr(v, 0, pos), "bytesize")); }
FX_API VALUE rb_str_subseq(VALUE v, long at, long len) { return FX_CALL2(v, "byteslice", LONG2NUM(at), LONG2NUM(len)); }
FX_API VALUE rb_str_new_shared(VALUE v) { return rb_str_dup(v); }
FX_API VALUE rb_str_new_static(const char *s, long n) { return rb_str_new(s, n); }
FX_API VALUE rb_str_inspect(VALUE v) { return FX_CALL0(v, "inspect"); }
FX_API VALUE rb_str_dump(VALUE v) { return FX_CALL0(v, "dump"); }
FX_API VALUE rb_str_equal(VALUE a, VALUE b) { return a == b ? Qtrue : FX_CALL1(a, "==", b); }
FX_API int rb_str_cmp(VALUE a, VALUE b) { return FIX2INT(FX_CALL1(a, "<=>", b)); }
FX_API VALUE rb_str_locktmp(VALUE v) { return v; }
FX_API VALUE rb_str_unlocktmp(VALUE v) { return v; }
FX_API VALUE rb_str_export(VALUE v) { return v; }
FX_API VALUE rb_str_export_locale(VALUE v) { return v; }
FX_API VALUE rb_str_scrub(VALUE v, VALUE repl) {
  if (RTEST(FX_CALL0(v, "valid_encoding?"))) return Qnil;
  return NIL_P(repl) ? FX_CALL0(v, "scrub") : FX_CALL1(v, "scrub", repl);
}
FX_API VALUE rb_str_to_str(VALUE v) { return StringValue(v); }
FX_API VALUE rb_str_to_interned_str(VALUE v) { return FX_CALL0(v, "-@"); }
FX_API VALUE rb_interned_str(const char *s, long n) { return rb_enc_interned_str(s, n, rb_usascii_encoding()); }
FX_API VALUE rb_interned_str_cstr(const char *s) { return rb_interned_str(s, (long)strlen(s)); }

/* a String of an encoding that a String of spinel can lack: US-ASCII is
   UTF-8 when the bytes are ASCII, and binary when they are not */
static VALUE fx_api_str(const char *s, long n, rb_encoding *enc) {
  if (enc == rb_usascii_encoding())
    for (long i = 0; s && i < n; i++)
      if ((unsigned char)s[i] >= 0x80) return rb_str_new(s, n);
  return rb_enc_str_new(s, n, enc);
}
FX_API VALUE rb_usascii_str_new(const char *s, long n) { return fx_api_str(s, n, rb_usascii_encoding()); }
FX_API VALUE rb_usascii_str_new_cstr(const char *s) { return rb_usascii_str_new(s, (long)strlen(s)); }
FX_API VALUE rb_external_str_new_with_enc(const char *s, long n, rb_encoding *enc) { return fx_api_str(s, n, enc); }
FX_API VALUE rb_external_str_new(const char *s, long n) { return rb_utf8_str_new(s, n); }
FX_API VALUE rb_external_str_new_cstr(const char *s) { return rb_utf8_str_new_cstr(s); }
FX_API VALUE rb_locale_str_new(const char *s, long n) { return rb_utf8_str_new(s, n); }
FX_API VALUE rb_locale_str_new_cstr(const char *s) { return rb_utf8_str_new_cstr(s); }
FX_API VALUE rb_filesystem_str_new(const char *s, long n) { return rb_utf8_str_new(s, n); }
FX_API VALUE rb_filesystem_str_new_cstr(const char *s) { return rb_utf8_str_new_cstr(s); }
FX_API VALUE rb_enc_str_new_cstr(const char *s, rb_encoding *enc) { return fx_api_str(s, (long)strlen(s), enc); }
FX_API VALUE rb_enc_str_buf_cat(VALUE v, const char *s, long n, rb_encoding *enc) { (void)enc; return rb_str_cat(v, s, n); }
/* v itself when there is nothing to convert, or no way to, as in CRuby */
FX_API VALUE rb_str_conv_enc(VALUE v, rb_encoding *from, rb_encoding *to) {
  (void)from;
  if (!to || rb_enc_get(v) == to) return v;
  if (to == rb_ascii8bit_encoding() || (to == rb_utf8_encoding() && rb_enc_str_asciionly_p(v)))
    return rb_enc_associate(rb_str_dup(v), to);
  return v;
}
FX_API rb_encoding *rb_enc_find(const char *name) {
  int i = rb_enc_find_index(name);
  return i < 0 ? NULL : rb_enc_from_index(i);
}
FX_API int rb_to_encoding_index(VALUE v) { return rb_enc_find_index(StringValueCStr(((VALUE[]){ FX_CALL0(v, "to_s") })[0])); }
FX_API rb_encoding *rb_to_encoding(VALUE v) {
  VALUE name = FX_CALL0(v, "to_s");
  rb_encoding *enc = rb_enc_find(StringValueCStr(name));
  if (!enc) rb_raise(rb_eArgError, "unknown encoding name - %" PRIsVALUE, name);
  return enc;
}
FX_API rb_encoding *rb_default_external_encoding(void) { return rb_utf8_encoding(); }
FX_API rb_encoding *rb_locale_encoding(void) { return rb_utf8_encoding(); }
FX_API rb_encoding *rb_filesystem_encoding(void) { return rb_utf8_encoding(); }
FX_API VALUE rb_enc_default_external(void) { return rb_enc_from_encoding(rb_utf8_encoding()); }
FX_API VALUE rb_enc_default_internal(void) { return FX_CALL0(rb_cEncoding, "default_internal"); }
FX_API int rb_enc_str_asciionly_p(VALUE v) { return RTEST(FX_CALL0(v, "ascii_only?")); }
FX_API int rb_enc_str_asciicompat_p(VALUE v) { (void)v; return 1; }
FX_API int rb_enc_mbminlen(rb_encoding *enc) { return strncmp(rb_enc_name(enc), "UTF-16", 6) ? 1 : 2; }
FX_API rb_encoding *rb_enc_compatible(VALUE a, VALUE b) {
  rb_encoding *ea = rb_enc_get(a), *eb = rb_enc_get(b);
  if (ea == eb || rb_enc_str_asciionly_p(b)) return ea;
  return rb_enc_str_asciionly_p(a) ? eb : NULL;
}
FX_API rb_encoding *rb_enc_check(VALUE a, VALUE b) {
  rb_encoding *enc = rb_enc_compatible(a, b);
  if (!enc)
    rb_raise(rb_eEncCompatError, "incompatible character encodings: %s and %s", rb_enc_name(rb_enc_get(a)), rb_enc_name(rb_enc_get(b)));
  return enc;
}
FX_API void rb_enc_copy(VALUE to, VALUE from) { rb_enc_associate(to, rb_enc_get(from)); }
FX_API VALUE rb_obj_encoding(VALUE v) { return FX_CALL0(v, "encoding"); }
FX_API VALUE rb_enc_symname_p(const char *s, rb_encoding *enc) {
  (void)enc;
  VALUE text = rb_inspect(ID2SYM(rb_intern(s)));
  return RBOOL(RSTRING_LEN(text) > 1 && RSTRING_PTR(text)[1] != '"');
}
FX_API ID rb_intern_enc_(const char *s, long n, rb_encoding *enc) { (void)enc; return rb_intern2(s, n); }
FX_API VALUE rb_get_path(VALUE v) {
  if (rb_type(v) != T_STRING && rb_respond_to(v, rb_intern("to_path"))) v = FX_CALL0(v, "to_path");
  return StringValue(v);
}

/* ---- Arrays, Hashes, Ranges and other values ---- */

FX_API const VALUE *sp_cext_array_const_ptr(VALUE v) {
  long n = RARRAY_LEN(v);
  VALUE hold;
  VALUE *p = (VALUE *)sp_cext_allocv(&hold, sizeof *p, (size_t)n + 1);
  for (long i = 0; i < n; i++) p[i] = rb_ary_entry(v, i);
  return p;
}
FX_API VALUE rb_assoc_new(VALUE a, VALUE b) { return rb_ary_new_from_args(2, a, b); }
FX_API VALUE rb_ary_cat(VALUE v, const VALUE *items, long n) {
  for (long i = 0; i < n; i++) rb_ary_push(v, items[i]);
  return v;
}
FX_API VALUE rb_ary_clear(VALUE v) { return FX_CALL0(v, "clear"); }
FX_API VALUE rb_ary_concat(VALUE v, VALUE w) { return FX_CALL1(v, "concat", w); }
FX_API VALUE rb_ary_plus(VALUE v, VALUE w) { return FX_CALL1(v, "+", w); }
FX_API VALUE rb_ary_delete_at(VALUE v, long i) { return FX_CALL1(v, "delete_at", LONG2NUM(i)); }
FX_API VALUE rb_ary_dup(VALUE v) { return rb_ary_subseq(v, 0, RARRAY_LEN(v)); }
FX_API VALUE rb_ary_each(VALUE v) {
  for (long i = 0; i < RARRAY_LEN(v); i++) rb_yield(rb_ary_entry(v, i));
  return v;
}
FX_API VALUE rb_ary_freeze(VALUE v) { return rb_obj_freeze(v); }
FX_API VALUE rb_ary_includes(VALUE v, VALUE x) { return FX_CALL1(v, "include?", x); }
FX_API VALUE rb_ary_join(VALUE v, VALUE sep) { return FX_CALL1(v, "join", sep); }
FX_API VALUE rb_ary_reverse(VALUE v) { return FX_CALL0(v, "reverse!"); }
FX_API VALUE rb_ary_shift(VALUE v) { return FX_CALL0(v, "shift"); }
FX_API VALUE rb_ary_unshift(VALUE v, VALUE x) { return FX_CALL1(v, "unshift", x); }
FX_API VALUE rb_ary_sort(VALUE v) { return FX_CALL0(v, "sort"); }
FX_API VALUE rb_ary_sort_bang(VALUE v) { return FX_CALL0(v, "sort!"); }
FX_API VALUE rb_ary_to_ary(VALUE v) {
  VALUE a = rb_check_array_type(v);
  return NIL_P(a) ? rb_ary_new_from_args(1, v) : a;
}
FX_API VALUE rb_ary_to_s(VALUE v) { return FX_CALL0(v, "to_s"); }
FX_API VALUE rb_ary_replace(VALUE v, VALUE w) { return FX_CALL1(v, "replace", w); }
FX_API VALUE rb_ary_resize(VALUE v, long n) {
  long len = RARRAY_LEN(v);
  if (n > len) rb_ary_store(v, n - 1, Qnil);
  else if (n < len) FX_CALL2(v, "slice!", LONG2NUM(n), LONG2NUM(len - n));
  return v;
}
FX_API VALUE rb_hash_delete(VALUE h, VALUE k) { return FX_CALL1(h, "delete", k); }
FX_API VALUE rb_hash_delete_if(VALUE h) { return fx_cext_callv(h, rb_intern("delete_if"), 0, NULL, fx_cext_cur_block(), 0); }
FX_API VALUE rb_hash_fetch(VALUE h, VALUE k) { return FX_CALL1(h, "fetch", k); }
FX_API VALUE rb_hash_has_key(VALUE h, VALUE k) { return FX_CALL1(h, "key?", k); }
FX_API VALUE rb_hash_keys(VALUE h) { return FX_CALL0(h, "keys"); }
FX_API VALUE rb_hash_values(VALUE h) { return FX_CALL0(h, "values"); }
FX_API VALUE rb_hash_size(VALUE h) { return SIZET2NUM(RHASH_SIZE(h)); }
FX_API size_t rb_hash_size_num(VALUE h) { return RHASH_SIZE(h); }
FX_API VALUE rb_hash_update_by(VALUE h, VALUE other, void *fn) {
  VALUE (*merge)(VALUE, VALUE, VALUE) = (VALUE (*)(VALUE, VALUE, VALUE))fn;
  if (!merge) return FX_CALL1(h, "update", other);
  VALUE keys = rb_hash_keys(other);
  for (long i = 0; i < RARRAY_LEN(keys); i++) {
    VALUE k = rb_ary_entry(keys, i), v = rb_hash_aref(other, k);
    rb_hash_aset(h, k, RTEST(rb_hash_has_key(h, k)) ? merge(k, rb_hash_aref(h, k), v) : v);
  }
  return h;
}
FX_API VALUE rb_hash_set_ifnone(VALUE h, VALUE v) {
  FX_CALL1(h, "default=", v);
  return h;
}
FX_API VALUE rb_ident_hash_new(void) { return FX_CALL0(rb_hash_new(), "compare_by_identity"); }
FX_API VALUE rb_range_new(VALUE a, VALUE b, int excl) { return rb_funcall(rb_cRange, rb_intern("new"), 3, a, b, RBOOL(excl)); }
FX_API int rb_range_values(VALUE r, VALUE *beg, VALUE *end, int *excl) {
  if (!RTEST(rb_obj_is_kind_of(r, rb_cRange))) return 0;
  *beg = FX_CALL0(r, "begin");
  *end = FX_CALL0(r, "end");
  *excl = RTEST(FX_CALL0(r, "exclude_end?"));
  return 1;
}
/* CRuby's: err 0 or 2 lets the end pass len, and 1 or 2 raises */
FX_API VALUE rb_range_beg_len(VALUE r, long *begp, long *lenp, long len, int err) {
  VALUE b, e;
  int excl;
  if (!rb_range_values(r, &b, &e, &excl)) return Qfalse;
  long beg = NIL_P(b) ? 0 : NUM2LONG(b), end = NIL_P(e) ? -1 : NUM2LONG(e);
  if (NIL_P(e)) excl = 0;
  const long beg0 = beg, end0 = end;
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
  if (err & 1) rb_raise(rb_eRangeError, "%ld..%s%ld out of range", beg0, excl ? "." : "", end0);
  return Qnil;
}
FX_API VALUE rb_struct_aref(VALUE s, VALUE i) { return FX_CALL1(s, "[]", i); }
FX_API VALUE rb_struct_aset(VALUE s, VALUE i, VALUE v) { return FX_CALL2(s, "[]=", i, v); }
FX_API VALUE rb_struct_getmember(VALUE s, ID id) { return rb_funcall(s, id, 0); }
FX_API VALUE rb_reg_new_str(VALUE s, int opts) { return FX_CALL2(rb_cRegexp, "new", s, INT2FIX(opts)); }
FX_API VALUE rb_reg_regcomp(VALUE s) { return rb_reg_new_str(s, 0); }
FX_API VALUE rb_reg_match(VALUE re, VALUE s) { return FX_CALL1(re, "=~", s); }
FX_API VALUE rb_reg_nth_match(int n, VALUE m) { return NIL_P(m) ? Qnil : FX_CALL1(m, "[]", INT2FIX(n)); }
FX_API VALUE rb_time_new(time_t sec, long usec) { return FX_CALL2(rb_cTime, "at", LL2NUM(sec), LONG2NUM(usec)); }
FX_API VALUE rb_time_nano_new(time_t sec, long nsec) {
  return rb_funcall(rb_cTime, rb_intern("at"), 3, LL2NUM(sec), LONG2NUM(nsec), ID2SYM(rb_intern("nsec")));
}
FX_API VALUE rb_time_num_new(VALUE v, VALUE off) {
  VALUE t = FX_CALL1(rb_cTime, "at", v);
  return NIL_P(off) ? t : FX_CALL1(t, "localtime", off);
}
FX_API struct timespec rb_time_timespec(VALUE v) {
  struct timespec t;
  if (RTEST(rb_obj_is_kind_of(v, rb_cTime))) {
    t.tv_sec = (time_t)NUM2LL(FX_CALL0(v, "to_i"));
    t.tv_nsec = NUM2LONG(FX_CALL0(v, "nsec"));
  } else {
    double d = NUM2DBL(v);
    if (d < 0) rb_raise(rb_eArgError, "time interval must not be negative");
    t.tv_sec = (time_t)d;
    t.tv_nsec = (long)((d - (double)t.tv_sec) * 1e9);
  }
  return t;
}
FX_API struct timeval rb_time_timeval(VALUE v) {
  struct timespec t = rb_time_timespec(v);
  return (struct timeval){ .tv_sec = t.tv_sec, .tv_usec = t.tv_nsec / 1000 };
}
FX_API VALUE rb_Rational(VALUE a, VALUE b) { return FX_CALL2(rb_mKernel, "Rational", a, b); }
FX_API VALUE rb_rational_num(VALUE v) { return FX_CALL0(v, "numerator"); }
FX_API VALUE rb_rational_den(VALUE v) { return FX_CALL0(v, "denominator"); }
FX_API VALUE rb_marshal_dump(VALUE v, VALUE io) {
  VALUE m = rb_path2class("Marshal");
  return NIL_P(io) ? FX_CALL1(m, "dump", v) : FX_CALL2(m, "dump", v, io);
}
FX_API VALUE rb_marshal_load(VALUE v) { return FX_CALL1(rb_path2class("Marshal"), "load", v); }

/* ---- exceptions, threads and output ---- */

FX_API VALUE rb_exc_new_str(VALUE k, VALUE s) { return FX_CALL1(k, "new", StringValue(s)); }
#define FX_API_RAISE(klass, fmt) do { FX_API_FORMAT(s_, fmt); rb_exc_raise(rb_exc_new_str((klass), s_)); } while (0)
FX_API void rb_enc_raise(rb_encoding *enc, VALUE k, const char *fmt, ...) { (void)enc; FX_API_RAISE(k, fmt); }
FX_API void rb_memerror(void) { rb_raise(rb_eNoMemError, "failed to allocate memory"); }
FX_API void rb_notimplement(void) {
  const FxCextFrame *fr = fx_fs()->cext;
  rb_raise(rb_eNotImpError, "%s() function is unimplemented on this machine", fr && fr->m ? sp_sym_to_s(fr->m->name) : "?");
}
FX_API VALUE rb_f_notimplement(int argc, const VALUE *argv, VALUE self, VALUE marker) {
  (void)argc; (void)argv; (void)self; (void)marker;
  rb_notimplement();
}
FX_API void rb_name_error(ID id, const char *fmt, ...) {
  FX_API_FORMAT(s, fmt);
  rb_exc_raise(FX_CALL2(rb_eNameError, "new", s, ID2SYM(id)));
}
FX_API void rb_loaderror(const char *fmt, ...) { FX_API_RAISE(rb_eLoadError, fmt); }
FX_API void rb_syserr_fail(int e, const char *msg) {
  errno = e;
  rb_sys_fail(msg);
}
FX_API void rb_exit(int status) {
  FX_CALL1(rb_mKernel, "exit", INT2FIX(status));
  abort();
}
FX_API VALUE rb_make_exception(int argc, const VALUE *argv) {
  if (!argc || NIL_P(argv[0])) return Qnil;
  if (rb_type(argv[0]) == T_STRING) return rb_exc_new_str(rb_eRuntimeError, argv[0]);
  VALUE e = rb_funcallv(argv[0], rb_intern("exception"), argc > 1 ? 1 : 0, argv + 1);
  if (argc > 2) FX_CALL1(e, "set_backtrace", argv[2]);
  return e;
}
FX_API VALUE rb_make_backtrace(void) { return FX_CALL1(rb_mKernel, "caller", INT2FIX(0)); }
FX_API int rb_warning_category_enabled_p(rb_warning_category_t c) {
  const char *name = c == RB_WARN_CATEGORY_DEPRECATED ? "deprecated" : c == RB_WARN_CATEGORY_EXPERIMENTAL ? "experimental"
                     : c == RB_WARN_CATEGORY_PERFORMANCE ? "performance" : NULL;
  return !name || RTEST(FX_CALL1(rb_path2class("Warning"), "[]", ID2SYM(rb_intern(name))));
}
FX_API void rb_category_warn(rb_warning_category_t c, const char *fmt, ...) {
  if (!rb_warning_category_enabled_p(c)) return;
  FX_API_FORMAT(s, fmt);
  rb_warn("%" PRIsVALUE, s);
}
FX_API VALUE rb_thread_current(void) { return FX_CALL0(rb_cThread, "current"); }
FX_API VALUE rb_thread_local_aref(VALUE t, ID id) { return FX_CALL1(t, "[]", ID2SYM(id)); }
FX_API VALUE rb_thread_local_aset(VALUE t, ID id, VALUE v) { return FX_CALL2(t, "[]=", ID2SYM(id), v); }
typedef struct { VALUE (*fn)(void *); void *arg; } FxThreadStart;
static VALUE fx_api_thread_body(RB_BLOCK_CALL_FUNC_ARGLIST(yielded_arg, callback_arg)) {
  (void)yielded_arg; (void)argc; (void)argv; (void)blockarg;
  FxThreadStart s = *(FxThreadStart *)DATA_PTR(callback_arg);
  return s.fn(s.arg);
}
/* The class of the objects that keep a C pointer of this file alive. Not
   Object: a class with such an instance counts as a data class for rb_type. */
static VALUE fx_api_hold_class(void) {
  static VALUE k;
  if (!k) {
    k = rb_define_class("FluxpinelCextHold", rb_cObject);
    rb_gc_register_mark_object(k);
  }
  return k;
}
FX_API VALUE rb_thread_create(VALUE (*fn)(void *), void *arg) {
  FxThreadStart *s = ALLOC(FxThreadStart);
  *s = (FxThreadStart){ fn, arg };
  VALUE hold = rb_data_object_wrap(fx_api_hold_class(), s, NULL, ruby_xfree);
  return rb_funcall_with_block(rb_cThread, rb_intern("new"), 0, NULL, rb_proc_new(fx_api_thread_body, hold));
}
FX_API void rb_thread_check_ints(void) { fx_poll(); }
FX_API void rb_thread_schedule(void) { FX_CALL0(rb_cThread, "pass"); }
FX_API VALUE rb_mutex_new(void) { return FX_CALL0(rb_path2class("Thread::Mutex"), "new"); }
FX_API VALUE rb_mutex_lock(VALUE m) { return FX_CALL0(m, "lock"); }
FX_API VALUE rb_mutex_unlock(VALUE m) { return FX_CALL0(m, "unlock"); }
FX_API VALUE rb_mutex_synchronize(VALUE m, VALUE (*fn)(VALUE), VALUE arg) {
  rb_mutex_lock(m);
  return rb_ensure(fn, arg, rb_mutex_unlock, m);
}
FX_API VALUE rb_io_write(VALUE io, VALUE s) { return FX_CALL1(io, "write", s); }
FX_API VALUE rb_io_puts(int argc, const VALUE *argv, VALUE io) { return rb_funcallv(io, rb_intern("puts"), argc, argv); }
FX_API VALUE rb_io_flush(VALUE io) { return FX_CALL0(io, "flush"); }
FX_API void rb_p(VALUE v) { FX_CALL1(rb_mKernel, "p", v); }
typedef struct { void (*fn)(VALUE); } FxEndProc;
static VALUE fx_api_end_body(RB_BLOCK_CALL_FUNC_ARGLIST(yielded_arg, callback_arg)) {
  (void)yielded_arg; (void)argc; (void)argv; (void)blockarg;
  VALUE holder = rb_ary_entry(callback_arg, 0);
  ((FxEndProc *)DATA_PTR(holder))->fn(rb_ary_entry(callback_arg, 1));
  return Qnil;
}
FX_API void rb_set_end_proc(void (*fn)(VALUE), VALUE data) {
  FxEndProc *e = ALLOC(FxEndProc);
  e->fn = fn;
  VALUE pair = rb_assoc_new(rb_data_object_wrap(fx_api_hold_class(), e, NULL, ruby_xfree), data);
  rb_funcall_with_block(rb_mKernel, rb_intern("at_exit"), 0, NULL, rb_proc_new(fx_api_end_body, pair));
}

/* ---- st tables ---- */

struct sp_st_entry { st_index_t hash; st_data_t key, val; int live; };

FX_API int st_numcmp(st_data_t a, st_data_t b) { return a != b; }
FX_API st_index_t st_numhash(st_data_t n) { return st_hash_uint(0, n) * 0x9E3779B1u; }
static int fx_st_strcmp(st_data_t a, st_data_t b) { return strcmp((const char *)a, (const char *)b); }
static st_index_t fx_st_strhash(st_data_t s) { return st_hash((const char *)s, strlen((const char *)s), 0xcbf29ce484222325u); }
static const struct st_hash_type fx_st_num = { st_numcmp, st_numhash }, fx_st_str = { fx_st_strcmp, fx_st_strhash };

FX_API int st_strcasecmp(const char *a, const char *b) {
  for (;; a++, b++) {
    int d = rb_tolower((unsigned char)*a) - rb_tolower((unsigned char)*b);
    if (d || !*a) return d;
  }
}
FX_API int st_strncasecmp(const char *a, const char *b, size_t n) {
  for (; n; a++, b++, n--) {
    int d = rb_tolower((unsigned char)*a) - rb_tolower((unsigned char)*b);
    if (d || !*a) return d;
  }
  return 0;
}

/* Fits the arrays to at least cap entries: the live ones move to the start. */
static void fx_st_fit(st_table *t, st_index_t cap) {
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
static struct sp_st_entry *fx_st_find(const st_table *t, st_data_t key, st_index_t hash) {
  if (!t->num_entries) return NULL;
  for (st_index_t b = hash & t->bucket_mask; t->buckets[b]; b = (b + 1) & t->bucket_mask) {
    struct sp_st_entry *e = &t->entries[t->buckets[b] - 1];
    if (e->live && e->hash == hash && (e->key == key || !t->type->compare(key, e->key))) return e;
  }
  return NULL;
}
static void fx_st_append(st_table *t, st_data_t key, st_data_t val, st_index_t hash) {
  if (t->used == t->capacity) fx_st_fit(t, t->num_entries * 2 + 1);
  t->entries[t->used] = (struct sp_st_entry){ hash, key, val, 1 };
  st_index_t b = hash & t->bucket_mask;
  while (t->buckets[b]) b = (b + 1) & t->bucket_mask;
  t->buckets[b] = ++t->used;
  t->num_entries++;
}

FX_API st_table *st_init_table_with_size(const struct st_hash_type *type, st_index_t n) {
  st_table *t = ruby_xcalloc(1, sizeof *t);
  t->type = type;
  fx_st_fit(t, n);
  return t;
}
FX_API st_table *st_init_table(const struct st_hash_type *type) { return st_init_table_with_size(type, 0); }
FX_API st_table *st_init_numtable(void) { return st_init_table(&fx_st_num); }
FX_API st_table *st_init_numtable_with_size(st_index_t n) { return st_init_table_with_size(&fx_st_num, n); }
FX_API st_table *st_init_strtable(void) { return st_init_table(&fx_st_str); }
FX_API st_table *st_init_strtable_with_size(st_index_t n) { return st_init_table_with_size(&fx_st_str, n); }
FX_API int st_insert(st_table *t, st_data_t key, st_data_t val) {
  st_index_t hash = t->type->hash(key);
  struct sp_st_entry *e = fx_st_find(t, key, hash);
  if (e) {
    e->val = val;
    return 1;
  }
  fx_st_append(t, key, val, hash);
  return 0;
}
FX_API void st_add_direct(st_table *t, st_data_t key, st_data_t val) { fx_st_append(t, key, val, t->type->hash(key)); }
FX_API int st_lookup(st_table *t, st_data_t key, st_data_t *val) {
  const struct sp_st_entry *e = fx_st_find(t, key, t->type->hash(key));
  if (e && val) *val = e->val;
  return e != NULL;
}
FX_API int st_delete(st_table *t, st_data_t *key, st_data_t *val) {
  struct sp_st_entry *e = fx_st_find(t, *key, t->type->hash(*key));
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
FX_API int st_foreach(st_table *t, st_foreach_callback_func *fn, st_data_t arg) {
  for (st_index_t i = 0; i < t->used; i++) {
    if (!t->entries[i].live) continue;
    const st_data_t key = t->entries[i].key;
    const struct sp_st_entry *before = t->entries;
    int r = fn(key, t->entries[i].val, arg);
    if (t->entries != before) {
      const struct sp_st_entry *e = fx_st_find(t, key, t->type->hash(key));
      if (!e) rb_raise(rb_eRuntimeError, "st table modified during iteration");
      i = (st_index_t)(e - t->entries);
    }
    if (r == ST_STOP) return 0;
    if (r == ST_DELETE && t->entries[i].live) {
      t->entries[i].live = 0;
      t->num_entries--;
    }
  }
  return 0;
}
FX_API int st_foreach_safe(st_table *t, st_foreach_callback_func *fn, st_data_t arg) { return st_foreach(t, fn, arg); }
FX_API void st_clear(st_table *t) {
  t->used = t->num_entries = 0;
  memset(t->buckets, 0, sizeof *t->buckets * (t->bucket_mask + 1));
}
FX_API void st_free_table(st_table *t) {
  free(t->entries);
  free(t->buckets);
  free(t);
}
FX_API size_t st_memsize(const st_table *t) {
  return sizeof *t + t->capacity * sizeof *t->entries + (t->bucket_mask + 1) * sizeof *t->buckets;
}
FX_API st_table *st_copy(st_table *t) {
  st_table *c = st_init_table_with_size(t->type, t->num_entries);
  for (st_index_t i = 0; i < t->used; i++)
    if (t->entries[i].live) fx_st_append(c, t->entries[i].key, t->entries[i].val, t->entries[i].hash);
  return c;
}

/* ---- what oj and its kin read ---- */

FX_API int rb_obj_method_arity(VALUE obj, ID id) { return NUM2INT(FX_CALL0(rb_obj_method(obj, ID2SYM(id)), "arity")); }
FX_API int rb_mod_method_arity(VALUE mod, ID id) {
  return NUM2INT(FX_CALL0(FX_CALL1(mod, "instance_method", ID2SYM(id)), "arity"));
}
FX_API VALUE rb_struct_s_members(VALUE klass) { return FX_CALL0(klass, "members"); }
FX_API VALUE rb_struct_members(VALUE s) { return FX_CALL0(s, "members"); }
FX_API VALUE rb_struct_size(VALUE s) { return FX_CALL0(s, "size"); }
FX_API VALUE rb_proc_call_with_block(VALUE proc, int argc, const VALUE *argv, VALUE blk) {
  return rb_funcall_with_block(proc, rb_intern("call"), argc, argv, blk);
}
FX_API void rb_ivar_foreach(VALUE obj, int (*fn)(ID, VALUE, st_data_t), st_data_t arg) {
  VALUE names = rb_obj_instance_variables(obj);
  for (long i = 0; i < RARRAY_LEN(names); i++) {
    ID id = SYM2ID(rb_ary_entry(names, i));
    if (fn(id, rb_ivar_get(obj, id), arg) == ST_STOP) break;
  }
}
FX_API st_index_t rb_ivar_count(VALUE obj) { return (st_index_t)RARRAY_LEN(rb_obj_instance_variables(obj)); }
FX_API void rb_hash_bulk_insert(long n, const VALUE *argv, VALUE h) {
  for (long i = 0; i + 1 < n; i += 2) rb_hash_aset(h, argv[i], argv[i + 1]);
}
/* offset: seconds east of UTC, INT_MAX for the local zone, INT_MAX - 1 for UTC */
FX_API VALUE rb_time_timespec_new(const struct timespec *ts, int offset) {
  VALUE t = rb_time_nano_new(ts->tv_sec, ts->tv_nsec);
  if (offset == INT_MAX - 1) return FX_CALL0(t, "utc");
  if (-86400 < offset && offset < 86400) return FX_CALL1(t, "localtime", INT2NUM(offset));
  return t;
}
FX_API VALUE rb_gc_enable(void) { return FX_CALL0(rb_mGC, "enable"); }
FX_API VALUE rb_gc_disable(void) { return FX_CALL0(rb_mGC, "disable"); }
FX_API VALUE rb_check_symbol_cstr(const char *p, long len, rb_encoding *enc) { return ID2SYM(rb_intern3(p, len, enc)); }
FX_API VALUE rb_big2str(VALUE v, int base) { return FX_CALL1(v, "to_s", INT2NUM(base)); }
FX_API st_index_t rb_memhash(const void *p, long len) {
  st_index_t h = 14695981039346656037ull;
  for (long i = 0; i < len; i++) h = (h ^ ((const unsigned char *)p)[i]) * 1099511628211ull;
  return h;
}
FX_API double rb_cstr_to_dbl(const char *p, int badcheck) {
  char *end;
  double d = strtod(p, &end);
  if (badcheck && (end == p || *end)) rb_raise(rb_eArgError, "invalid value for Float(): \"%s\"", p);
  return d;
}
FX_API VALUE rb_complex_new(VALUE r, VALUE i) { return FX_CALL2(rb_mKernel, "Complex", r, i); }
FX_API VALUE rb_complex_real(VALUE c) { return FX_CALL0(c, "real"); }
FX_API VALUE rb_complex_imag(VALUE c) { return FX_CALL0(c, "imaginary"); }

/* ---- what mini_racer and its kin read ---- */

FX_API void *rb_nogvl(void *(*fn)(void *), void *data, rb_unblock_function_t *ubf, void *ubf_data, int flags) {
  (void)flags;
  return rb_thread_call_without_gvl(fn, data, ubf, ubf_data);
}
/* a green thread stays on the native thread that runs it while a C function runs */
FX_API bool rb_thread_lock_native_thread(void) { return false; }
FX_API int ruby_native_thread_p(void) { return 1; }
/* words of wordsize bytes with the low word and the low byte first; INTEGER_PACK_NEGATIVE
   gives the sign of a magnitude, INTEGER_PACK_2COMP reads a two's complement */
FX_API VALUE rb_integer_unpack(const void *words, size_t numwords, size_t wordsize, size_t nails, int flags) {
  if (nails || (flags & (INTEGER_PACK_MSWORD_FIRST | INTEGER_PACK_MSBYTE_FIRST)))
    rb_raise(rb_eNotImpError, "rb_integer_unpack supports the little endian order only");
  const unsigned char *in = words;
  size_t total = numwords * wordsize;
  VALUE v = INT2FIX(0), shift = INT2FIX(8);
  for (size_t i = total; i-- > 0;) v = FX_CALL1(FX_CALL1(v, "<<", shift), "|", INT2FIX(in[i]));
  if ((flags & INTEGER_PACK_2COMP) && total && (in[total - 1] & 0x80))
    v = FX_CALL1(v, "-", FX_CALL1(INT2FIX(1), "<<", SIZET2NUM(total * 8)));
  else if (flags & INTEGER_PACK_NEGATIVE) v = FX_CALL0(v, "-@");
  return v;
}
FX_API size_t rb_absint_numwords(VALUE v, size_t word_numbits, size_t *nlz_bits_ret) {
  size_t bits = NUM2SIZET(FX_CALL0(FX_CALL0(v, "abs"), "bit_length"));
  size_t n = (bits + word_numbits - 1) / word_numbits;
  if (nlz_bits_ret) *nlz_bits_ret = n * word_numbits - bits;
  return n;
}
/* a path as the system takes it: the String itself here */
FX_API VALUE rb_str_encode_ospath(VALUE path) { return path; }
