/* cext_api.c -- the part of the C API that needs the interpreter's own frames
   and class tables: the functions of include/ruby/spinel_dynamic.h, and its
   own in place of the weak ones of lib/sp_cext_api.c, which has the rest
   (cext.c includes this file). */

#define FX_API __attribute__((visibility("default")))
#define FX_CALL0(v, name) rb_funcall((v), rb_intern(name), 0)
#define FX_CALL1(v, name, a) rb_funcall((v), rb_intern(name), 1, (a))
#define FX_CALL2(v, name, a, b) rb_funcall((v), rb_intern(name), 2, (a), (b))

/* (macros of spinel_api.h, and functions an extension built before has) */
#undef rb_const_get_from
#undef rb_attr_get
FX_API VALUE rb_stdout, rb_stderr, rb_stdin;

/* The functions of the runtime that no code of the interpreter calls: the
   link takes the members of the archive that something names. */
__attribute__((used)) static void *const fx_cext_keep[] = { (void *)rb_thread_call_without_gvl,
                                                            (void *)rb_thread_fd_select, (void *)st_init_table };

static void fx_cext_api_init(void) {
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
FX_API VALUE rb_class_new_instance(int argc, const VALUE *argv, VALUE klass) {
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
  FxMethod base = { .kind = FX_M_BUILTIN, .name = (int32_t)sp_sym_intern(name), .orig = FX_NO_SYM,
                    .builtin = FX_NO_SYM, .owner = m->owner };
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

/* A Proc of a C function is a Proc of the walker, whose block is the Proc
   of the runtime. */
FX_API VALUE rb_proc_new(rb_block_call_func_t fn, VALUE data) {
  SP_GC_SAVE();
  sp_Proc *p = sp_cext_callback_proc(fn, data);
  SP_GC_ROOT(p);
  FxBlock b = { .cfn = fx_cext_block_step, .ctx = p, .lambda = 1 };
  return sp_cext_value(fx_block_proc(&b));
}
FX_API VALUE rb_proc_call_kw(VALUE proc, VALUE args, int kw) {
  long n = RARRAY_LEN(args);
  VALUE *av = ALLOCA_N(VALUE, n + 1);
  for (long i = 0; i < n; i++) av[i] = rb_ary_entry(args, i);
  return fx_cext_callv(proc, rb_intern("call"), (int)n, av, NULL, fx_cext_pass_kw(kw));
}
FX_API VALUE rb_obj_is_proc(VALUE v) { return RBOOL(fx_is_rt_proc(sp_cext_rbval(v))); }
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

FX_API void (rb_define_global_function)(const char *name, VALUE (*fn)(ANYARGS), int arity) {
  rb_define_module_function(rb_mKernel, name, fn, arity);
}
FX_API void (rb_define_global_const)(const char *name, VALUE v) { rb_define_const(rb_cObject, name, v); }
FX_API VALUE (rb_define_class_id_under)(VALUE outer, ID id, VALUE super) { return rb_define_class_under(outer, rb_id2name(id), super); }
FX_API VALUE (rb_define_module_id_under)(VALUE outer, ID id) { return rb_define_module_under(outer, rb_id2name(id)); }
FX_API VALUE rb_module_new(void) { return FX_CALL0(rb_cModule, "new"); }
FX_API void rb_prepend_module(VALUE k, VALUE m) { FX_CALL1(k, "prepend", m); }
FX_API VALUE rb_singleton_class(VALUE v) { return FX_CALL0(v, "singleton_class"); }
FX_API void (rb_alias)(VALUE k, ID to, ID from) { rb_define_alias(k, rb_id2name(to), rb_id2name(from)); }
FX_API void (rb_undef)(VALUE k, ID id) { FX_CALL1(k, "undef_method", ID2SYM(id)); }
FX_API void (rb_const_set)(VALUE k, ID id, VALUE v) { FX_CALL2(k, "const_set", ID2SYM(id), v); }
FX_API VALUE rb_const_get_from(VALUE k, ID id) { return rb_const_get(k, id); }
static const char *fx_api_gvar(const char *name) { return name[0] == '$' ? name : sp_sprintf("$%s", name); }
FX_API VALUE rb_gv_get(const char *name) { return sp_cext_value(fx_gvar_get(fx_api_gvar(name))); }
FX_API VALUE rb_gv_set(const char *name, VALUE v) {
  fx_gvar_set(fx_api_gvar(name), sp_cext_rbval(v));
  return v;
}
FX_API VALUE rb_attr_get(VALUE v, ID id) { return rb_ivar_get(v, id); }
FX_API VALUE rb_require(const char *name) { return FX_CALL1(sp_cext_value(L.main), "require", rb_utf8_str_new_cstr(name)); }

/* ---- objects ---- */

FX_API VALUE (rb_check_convert_type)(VALUE v, int type, const char *tname, const char *method) {
  if (rb_type(v) == type && type != T_DATA) return v;
  ID id = rb_intern(method);
  return sp_cext_check_convert(v, type, tname, method, rb_obj_respond_to(v, id, 1) ? rb_funcall(v, id, 0) : Qnil);
}
FX_API VALUE rb_convert_type(VALUE v, int type, const char *tname, const char *method) {
  return sp_cext_convert_must(v, tname, method, rb_check_convert_type(v, type, tname, method));
}

/* ---- Strings and encodings ---- */

FX_API VALUE rb_vsprintf(const char *fmt, va_list ap) {
  SP_GC_SAVE();
  const char *s = sp_cext_format(fmt, ap, NULL);
  SP_GC_ROOT_STR(s);
  return rb_utf8_str_new(s, (long)sp_str_byte_len(s));
}
FX_API VALUE rb_sprintf(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  VALUE s = rb_vsprintf(fmt, ap);
  va_end(ap);
  return s;
}

/* ---- exceptions and threads ---- */

FX_API void rb_notimplement(void) {
  const FxCextFrame *fr = fx_fs()->cext;
  rb_raise(rb_eNotImpError, "%s() function is unimplemented on this machine", fr && fr->m ? sp_sym_to_s(fr->m->name) : "?");
}
FX_API void rb_thread_check_ints(void) { fx_poll(); }
FX_API VALUE rb_thread_current(void) { return FX_CALL0(rb_cThread, "current"); }
FX_API void rb_thread_schedule(void) { FX_UNLOCKED(sp_Thread_pass()); }
