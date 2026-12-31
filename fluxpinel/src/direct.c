/* direct.c -- the builtin methods that a call runs directly.

   A builtin method of Object, Kernel or Module on an object or a class of the
   program is at the end of a long chain (fx_call_self, fx_send_v and
   fx_builtin_call), which looks for a method of the program at each stage and
   compares names. The rows below name the C function of such a method. When
   the class of the receiver has no method and no undef of the name, the cache
   of a call node keeps the row (a FxMethod of the kind FX_M_DIRECT) as it
   keeps a method of the program, under the same class id and fx_lookup_gen.
   fx_send_v asks the rows too, for a send and for the calls from C.

   A function answers what the chain answers, or it answers 0 before it
   changed anything, and the chain takes the call. One that can raise or run
   code of the program makes the entry of the backtrace (FX_D_ENTER). */

/* where: the kinds of receivers of a row */
enum {
  FX_DW_OBJ = 1,       /* an object of a plain class: no builtin class but Object above it */
  FX_DW_STRUCT = 2,    /* an instance of a class of Struct.new */
  FX_DW_DATA = 4,      /* one of Data.define */
  FX_DW_OTHER = 8,     /* another object of the program that has the methods of Object */
  FX_DW_CLASS = 16,    /* a class or a module of the program itself */
  FX_DW_BUILTIN = 32,  /* a builtin class or module itself */
  FX_DW_RECCLS = 64,   /* a class of Struct.new or Data.define itself */
  FX_DW_EXCCLS = 128,  /* a class of exceptions itself */
  FX_DW_VALUE = 256,   /* a value of the builtin class `on` */
  FX_DW_EXC = 512      /* an exception */
};
#define FX_DW_RECORD (FX_DW_STRUCT | FX_DW_DATA)
#define FX_DW_CLASSES (FX_DW_CLASS | FX_DW_BUILTIN)
#define FX_DW_ANY (FX_DW_OBJ | FX_DW_RECORD | FX_DW_CLASSES)
#define FX_DW_SELF (FX_DW_OBJ | FX_DW_RECORD | FX_DW_OTHER | FX_DW_CLASS)

/* flags */
enum {
  FX_DF_PRIVATE = 1,   /* a function of Kernel: for a call with no receiver */
  FX_DF_FRAME = 2,     /* it reads the frame of the call, so a send does not reach it */
  FX_DF_BLOCK = 4,     /* it takes the block of the call; a call of another row with one goes to the chain */
  FX_DF_KW = 8,        /* the same for keywords */
  FX_DF_CMP = 16,      /* of Comparable: for a class that includes it */
  FX_DF_PURE = 32      /* no code of the program runs, and two answers are ==: FX_FAST_VERIFY compares them */
};

struct FxDirect;
typedef struct {
  FxFrame *f;                /* the frame of the call; NULL for a call from C and a send */
  const struct FxDirect *d;
  sp_RbVal r;
  sp_RbVal *argv;
  const FxBlock *blk;
  int argc;
  int named;                 /* the receiver is written in the call: the method is in the backtrace */
} FxDirectCall;
typedef int (*FxDirectFn)(const FxDirectCall *c, sp_RbVal *out);

typedef struct FxDirect {
  const char *name;
  FxDirectFn fn;
  const char *on;            /* the builtin class of FX_DW_BUILTIN and FX_DW_VALUE, or NULL */
  uint16_t where;
  uint8_t flags, op;
  int8_t min, max;           /* the counts of arguments; max -1: no limit */
} FxDirect;

static const FxClass *fx_d_comparable(void) {
  static const FxClass *k;
  return k ? k : (k = fx_builtin("Comparable"));
}

static int fx_d_enter(const FxDirectCall *c) {
  const char *name = c->d->name;
  if (fx_is_fx_object(c->r)) return fx_bt_builtin_enter(fx_bt_object_cls(c->r), name, 0);
  if (c->r.tag == SP_TAG_CLASS) {
    /* CRuby's name for a method of a class of the program has the class that defines it, and not Module */
    const FxClass *k = fx_class_value(c->r);
    return k->cls_id >= FX_CLS_BASE || k->anon ? -1 : fx_bt_builtin_enter(k->name, name, 1);
  }
  int singleton = 0;
  const char *cls = fx_bt_builtin_cls(c->r, name, &singleton);
  return cls ? fx_bt_builtin_enter(cls, name, singleton) : -1;
}
#define FX_D_ENTER(c) int d_ __attribute__((cleanup(fx_bt_builtin_exit), unused)) = (c)->named ? fx_d_enter(c) : -1
/* the entry of a function of Kernel in a call with no receiver */
#define FX_D_ENTER_KERNEL(c) \
  int d_ __attribute__((cleanup(fx_bt_builtin_exit), unused)) = fx_bt_builtin_enter("Kernel", (c)->d->name, 0)

/* ---- any receiver ---- */

static int fx_d_false(const FxDirectCall *c, sp_RbVal *out) { (void)c; *out = sp_box_bool(0); return 1; }
static int fx_d_itself(const FxDirectCall *c, sp_RbVal *out) { *out = c->r; return 1; }

static int fx_d_class(const FxDirectCall *c, sp_RbVal *out) {
  *out = fx_class_box(fx_class_of(c->r));
  return 1;
}

static int fx_d_frozen(const FxDirectCall *c, sp_RbVal *out) {
  const FxClass *k = fx_class_value(c->r);
  *out = sp_box_bool(k ? k->frozen : sp_gc_is_frozen(c->r.v.p));
  return 1;
}

static int fx_d_object_id(const FxDirectCall *c, sp_RbVal *out) {
  *out = sp_box_int((sp_int)(uintptr_t)sp_poly_identity_ptr(c->r));
  return 1;
}

static int fx_d_hash(const FxDirectCall *c, sp_RbVal *out) {
  *out = sp_box_int(sp_rbval_hash_key(c->r));
  return 1;
}

static int fx_d_is_a(const FxDirectCall *c, sp_RbVal *out) {
  const FxClass *k = fx_class_value(c->argv[0]);
  if (!k) return 0;
  *out = sp_box_bool(c->d->op ? fx_class_of(c->r) == k : fx_is_a(c->r, k));
  return 1;
}

static int fx_d_respond_to(const FxDirectCall *c, sp_RbVal *out) {
  const int all = c->argc == 2 && sp_poly_truthy(c->argv[1]);
  const FxClass *k = fx_class_value(c->r);
  if (c->argv[0].tag != SP_TAG_SYM) *out = fx_respond_to(c->r, c->argv[0], sp_box_bool(all));
  else *out = sp_box_bool(fx_responds_kept(k ? k : fx_lookup_class(c->r), k != NULL, c->r, (sp_sym)c->argv[0].v.i, all));
  return 1;
}

static int fx_d_tap(const FxDirectCall *c, sp_RbVal *out) {
  if (!c->blk) return 0;
  SP_GC_SAVE();
  sp_RbVal r = c->r;
  SP_GC_ROOT_RBVAL(r);
  FX_D_ENTER(c);
  *out = fx_yield(c->blk, 1, &r);
  if (c->d->op && L.ctl == FX_CTL_NONE) *out = r;
  return 1;
}

static int fx_d_method(const FxDirectCall *c, sp_RbVal *out) {
  FX_D_ENTER(c);
  *out = fx_object_method(c->r, c->argv[0], c->d->op);
  return 1;
}

/* send, __send__ and public_send of a method of the program, or of a row */
static int fx_d_send(const FxDirectCall *c, sp_RbVal *out) {
  const sp_RbVal n = c->argv[0];
  if (n.tag != SP_TAG_SYM) return 0;
  const sp_sym s = (sp_sym)n.v.i;
  const FxMethod *m;
  if (c->r.tag == SP_TAG_CLASS) {
    FxClass *k = fx_class_value(c->r);
    m = fx_find_smethod(k, s);
    if (!m) m = fx_direct_on_class(k, c->r, s, 0);
    else if (m->owner == fx_builtin("Module")) return 0;
  } else {
    FxClass *k = fx_lookup_class(c->r);
    m = fx_find_method(k, s);
    if (!m) m = fx_direct_on_object(k, s, 0);
  }
  if (!m || (c->d->op && m->vis != FX_VIS_PUBLIC)) return 0;
  if (m->kind == FX_M_DIRECT) return fx_direct_run(m, NULL, c->r, c->argc - 1, c->argv + 1, c->blk, 0, out);
  *out = fx_invoke_b(m, c->r, c->argc - 1, c->argv + 1, c->blk);
  return 1;
}

/* instance_eval and instance_exec with a block (fx_eval_block) */
static int fx_d_instance_eval(const FxDirectCall *c, sp_RbVal *out) {
  if (!c->blk || (!c->d->op && c->argc)) return 0;
  SP_GC_SAVE();
  sp_RbVal r = c->r;
  SP_GC_ROOT_RBVAL(r);
  const FxClass *k = fx_class_value(r);
  *out = c->d->op ? fx_yield_in(c->blk, c->argc, c->argv, 0, &r, k ? (FxClass *)k : fx_class_of(r), k ? 4 : 3, NULL, NULL)
                  : fx_yield_in(c->blk, 1, &r, 0, &r, k ? (FxClass *)k : fx_class_of(r), k ? 4 : 3, NULL, NULL);
  return 1;
}

static int fx_d_class_eval(const FxDirectCall *c, sp_RbVal *out) {
  return c->blk && fx_eval_block(c->r, c->d->name, c->argc, c->argv, c->blk, out);
}

static int fx_d_singleton(const FxDirectCall *c, sp_RbVal *out) {
  FX_D_ENTER(c);
  return fx_singleton_core(c->r, c->d->name, c->argc, c->argv, c->blk, out);
}

static int fx_d_object_core(const FxDirectCall *c, sp_RbVal *out) {
  FX_D_ENTER(c);
  return fx_object_core(c->r, c->d->name, c->argc, c->argv, out);
}

static int fx_d_to_enum(const FxDirectCall *c, sp_RbVal *out) {
  FX_D_ENTER(c);
  *out = fx_to_enum_b(c->r, c->argc, c->argv, c->blk);
  return 1;
}

/* ---- the ivars ---- */

/* The slot of the ivar that argv[0] names on an object, or -1 for none; *name is its name. A name with a
   slot has passed the checks of fx_ivar_name (a member of a Struct has a slot too, with no @). */
static int fx_d_ivar_slot(const FxDirectCall *c, sp_sym *name) {
  FxClass *k = fx_class_by_id(((FxObject *)c->r.v.p)->cls_id);
  const sp_RbVal n = c->argv[0];
  int slot = -1;
  if (n.tag == SP_TAG_SYM) {
    *name = (sp_sym)n.v.i;
    slot = fx_ivar_slot(k, *name, 0);
    if (slot >= 0 && sp_sym_to_s(*name)[0] == '@') return slot;
  }
  FX_D_ENTER(c);
  *name = fx_ivar_name(c->r, n);
  return fx_ivar_slot(k, *name, 0);
}

static int fx_d_ivar_get(const FxDirectCall *c, sp_RbVal *out) {
  if (!fx_is_fx_object(c->r)) {
    FX_D_ENTER(c);
    *out = fx_ivar_get(c->r, fx_ivar_name(c->r, c->argv[0]));
    return 1;
  }
  sp_sym name;
  const int slot = fx_d_ivar_slot(c, &name);
  const sp_RbVal *p = slot >= 0 ? fx_iv_ref((const FxObject *)c->r.v.p, (uint32_t)slot) : NULL;
  *out = !p || fx_ivar_gone(*p) ? sp_box_nil() : *p;
  return 1;
}

static int fx_d_ivar_defined(const FxDirectCall *c, sp_RbVal *out) {
  if (!fx_is_fx_object(c->r)) {
    FX_D_ENTER(c);
    *out = sp_box_bool(fx_ivar_defined(c->r, fx_ivar_name(c->r, c->argv[0])));
    return 1;
  }
  sp_sym name;
  const int slot = fx_d_ivar_slot(c, &name);
  const sp_RbVal *p = slot >= 0 ? fx_iv_ref((const FxObject *)c->r.v.p, (uint32_t)slot) : NULL;
  *out = sp_box_bool(p && !fx_ivar_gone(*p));
  return 1;
}

static int fx_d_ivar_set(const FxDirectCall *c, sp_RbVal *out) {
  if (!fx_is_fx_object(c->r)) {
    FX_D_ENTER(c);
    fx_ivar_set(c->r, fx_ivar_name(c->r, c->argv[0]), c->argv[1]);
  } else {
    sp_sym name;
    const int slot = fx_d_ivar_slot(c, &name);
    FxObject *o = (FxObject *)c->r.v.p;
    sp_RbVal *p = slot >= 0 ? fx_iv_ref(o, (uint32_t)slot) : NULL;
    if (p && !sp_gc_is_frozen(o) && !fx_ivar_gone(*p)) {
      sp_gc_wb(o);
      *p = c->argv[1];
    } else {
      FX_D_ENTER(c);
      fx_ivar_set(c->r, name, c->argv[1]);
    }
  }
  *out = c->argv[1];
  return 1;
}

/* ---- an object ---- */

static int fx_d_same(const FxDirectCall *c, sp_RbVal *out) {
  *out = sp_box_bool(fx_is_fx_object(c->argv[0]) && c->argv[0].v.p == c->r.v.p);
  return 1;
}

/* the same of a BasicObject.new and a Fiber */
static int fx_d_basic_same(const FxDirectCall *c, sp_RbVal *out) {
  *out = sp_box_bool(c->argv[0].tag == SP_TAG_OBJ && c->argv[0].v.p == c->r.v.p);
  return 1;
}

/* != (op 0), === (op 1) and <=> (op 2) of Object, from the == of the class: where it has none, that of a Struct and a
   Data, or identity */
static int fx_d_by_eq(const FxDirectCall *c, sp_RbVal *out) {
  int same = fx_is_fx_object(c->argv[0]) && c->argv[0].v.p == c->r.v.p;
  if (!same || !c->d->op) {
    const FxClass *k = fx_lookup_class(c->r);
    const FxMethod *m = fx_find_method(k, fx_ops.eq);
    if (!m && (fx_undef_in(k, fx_ops.eq, 0) || fx_is_a(c->r, fx_d_comparable()))) return 0;
    if (m) {
      FX_D_ENTER(c);
      same = sp_poly_truthy(fx_invoke(m, c->r, 1, c->argv));
    } else if (!same && fx_record_of(k)) {
      FX_D_ENTER(c);
      same = fx_record_eq(c->r, c->argv[0], fx_record_class(c->r), 0);
    }
  }
  *out = c->d->op == 0 ? sp_box_bool(!same) : c->d->op == 1 ? sp_box_bool(same) : same ? sp_box_int(0) : sp_box_nil();
  return 1;
}

static int fx_d_freeze(const FxDirectCall *c, sp_RbVal *out) {
  sp_gc_freeze(c->r.v.p);
  *out = c->r;
  return 1;
}

static int fx_d_copy(const FxDirectCall *c, sp_RbVal *out) {
  if (c->argc && !(fx_is_hash(c->argv[0]) && c->argv[0].v.p == L.kwhash)) return 0;
  FX_D_ENTER(c);
  *out = fx_object_copy(c->r, c->d->op, c->argc ? c->argv[0] : sp_box_nil());
  return 1;
}

static int fx_d_display(const FxDirectCall *c, sp_RbVal *out) {
  if (fx_main_like(c->r)) return 0;
  FX_D_ENTER(c);
  *out = fx_display_builtin(c->r, (char)c->d->op);
  return 1;
}

/* ---- Comparable, from the <=> of the program ---- */

/* The answer of r <=> a as a sign, for the operator op; 2 for nil after the raise that the operator makes of it
   (none for ==), 3 when a jump left the method. */
static int fx_d_sign(sp_RbVal r, const FxMethod *cmp, sp_RbVal a) {
  sp_RbVal v = fx_invoke(cmp, r, 1, &a);
  if (L.ctl != FX_CTL_NONE) return 3;
  v = fx_class_cmp_int(v);
  if (L.ctl != FX_CTL_NONE) return 3;
  if (v.tag == SP_TAG_NIL) fx_cmp_failed(r, a);
  return v.v.i < 0 ? -1 : v.v.i > 0;
}

static int fx_d_compare(const FxDirectCall *c, sp_RbVal *out) {
  const FxClass *k = fx_lookup_class(c->r);
  const FxMethod *cmp = fx_find_method(k, fx_ops.cmp);
  if (!cmp) return 0;
  const int op = c->d->op;
  if (op == '=') {
    if (fx_is_fx_object(c->argv[0]) && c->argv[0].v.p == c->r.v.p) { *out = sp_box_bool(1); return 1; }
    FX_D_ENTER(c);
    fx_comparable_eq(c->r, c->argv[0], out);
    return 1;
  }
  /* between? asks the operators, which the program can have of its own */
  if (op == 'b' && (fx_find_method(k, fx_ops.lt) || fx_find_method(k, fx_ops.gt) || fx_undef_in(k, fx_ops.lt, 0) ||
                    fx_undef_in(k, fx_ops.gt, 0))) return 0;
  SP_GC_SAVE();
  sp_RbVal r = c->r;
  SP_GC_ROOT_RBVAL(r);
  FX_D_ENTER(c);
  int n = fx_d_sign(r, cmp, c->argv[0]);
  if (n == 3) { *out = sp_box_nil(); return 1; }
  if (op == 'b') {
    int yes = n >= 0;
    if (yes) {
      n = fx_d_sign(r, cmp, c->argv[1]);
      if (n == 3) { *out = sp_box_nil(); return 1; }
      yes = n <= 0;
    }
    *out = sp_box_bool(yes);
    return 1;
  }
  *out = sp_box_bool(op == '<' ? n < 0 : op == 'l' ? n <= 0 : op == '>' ? n > 0 : n >= 0);
  return 1;
}

/* ---- a Struct or a Data ---- */

static int fx_d_record(const FxDirectCall *c, sp_RbVal *out) {
  FX_D_ENTER(c);
  return fx_record_core(c->r, c->d->name, c->argc, c->argv, c->blk, out);
}

/* s[key], s[key] = v, and == and eql? (op 1) of a Struct or a Data */
static int fx_d_rec_at(const FxDirectCall *c, sp_RbVal *out) {
  const FxClass *rk = fx_record_class(c->r);
  FX_D_ENTER(c);
  const int i = fx_record_key(rk, c->argv[0]);
  if (c->argc == 2) fx_rec_set(c->r, rk, i, c->argv[1]);
  *out = c->argc == 2 ? c->argv[1] : fx_rec_get(c->r, rk, i);
  return 1;
}
static int fx_d_rec_eq(const FxDirectCall *c, sp_RbVal *out) {
  FX_D_ENTER(c);
  *out = sp_box_bool(fx_record_eq(c->r, c->argv[0], fx_record_class(c->r), c->d->op));
  return 1;
}

/* ---- a class or a module ---- */

/* to_s (op 0), name (1: a frozen String) and inspect (2) */
static int fx_d_name(const FxDirectCall *c, sp_RbVal *out) {
  const FxClass *k = fx_class_value(c->r);
  if (k->anon || (c->d->op == 2 && k->record)) return 0;
  *out = sp_box_str_new(sp_str_dup(k->name));
  if (c->d->op == 1) *out = sp_poly_freeze(*out);
  return 1;
}

static int fx_d_class_same(const FxDirectCall *c, sp_RbVal *out) {
  const FxClass *k = fx_class_value(c->r);
  /* (!= asks the == of the program: one of the class itself, or of Class and Module) */
  if (c->d->op && (fx_find_smethod(k, fx_ops.eq) || fx_find_method(fx_lookup_class(c->r), fx_ops.eq))) return 0;
  *out = sp_box_bool((fx_class_value(c->argv[0]) == k) != c->d->op);
  return 1;
}

static int fx_d_class_order(const FxDirectCall *c, sp_RbVal *out) {
  const FxClass *k = fx_class_value(c->r), *o = fx_class_value(c->argv[0]);
  if (!o) return 0;
  const int op = c->d->op;
  const int below = o != k && fx_class_inherits(k, o), above = o != k && !below && fx_class_inherits(o, k);
  if (op == '=') *out = k == o ? sp_box_int(0) : below ? sp_box_int(-1) : above ? sp_box_int(1) : sp_box_nil();
  else if (k == o) *out = sp_box_bool(op == 'l' || op == 'g');
  else if (below || above) *out = sp_box_bool(op == '<' || op == 'l' ? below : above);
  else *out = sp_box_nil();
  return 1;
}

static int fx_d_superclass(const FxDirectCall *c, sp_RbVal *out) {
  const FxClass *k = fx_class_value(c->r);
  if (k->is_module) return 0;
  *out = k->super ? fx_class_box(k->super) : sp_box_nil();
  return 1;
}

static int fx_d_includes(const FxDirectCall *c, sp_RbVal *out) {
  const FxClass *k = fx_class_value(c->r), *m = fx_class_value(c->argv[0]);
  /* (the include? of an Enumerable that a module extends comes first) */
  if (!m || !m->is_module || fx_is_a(c->r, fx_builtin("Enumerable"))) return 0;
  *out = sp_box_bool(m != k && fx_class_inherits(k, m));
  return 1;
}

static int fx_d_method_defined(const FxDirectCall *c, sp_RbVal *out) {
  FX_D_ENTER(c);
  const int inherit = c->argc == 1 || sp_poly_truthy(c->argv[1]);
  *out = sp_box_bool(fx_method_defined(fx_class_value(c->r), c->d->op, fx_method_name_arg(c->argv[0], c->d->name), inherit));
  return 1;
}

static int fx_d_reflect(const FxDirectCall *c, sp_RbVal *out) {
  FxClass *k = fx_class_value(c->r);
  FX_D_ENTER(c);
  return fx_class_reflect(NULL, k, k, 0, 0, c->r, c->d->name, c->argc, c->argv, NULL, out);
}

/* allocate of a plain class; new of one is in fx_call_on_class */
static int fx_d_allocate(const FxDirectCall *c, sp_RbVal *out) {
  FxClass *k = fx_class_value(c->r);
  if (k->is_module || fx_direct_where(k) != FX_DW_OBJ || fx_is_set_class(k)) return 0;
  *out = fx_cext_allocate(k);
  return 1;
}

/* new of a class of records or of exceptions, and of Object */
static int fx_d_new_record(const FxDirectCall *c, sp_RbVal *out) {
  *out = fx_record_new(fx_class_value(c->r), c->argc, c->argv, c->blk);
  return 1;
}
static int fx_d_new_exc(const FxDirectCall *c, sp_RbVal *out) {
  *out = fx_exc_new(fx_class_value(c->r), c->argc, c->argv, c->blk);
  return 1;
}
static int fx_d_new_core(const FxDirectCall *c, sp_RbVal *out) {
  const char *k = c->d->on;
  return k[0] == 'S' ? !c->blk && fx_string_class(c->r, "new", c->argc, c->argv, out)
       : k[0] == 'A' ? fx_array_class(c->r, "new", c->argc, c->argv, c->blk, out)
                     : fx_hash_class(c->r, "new", c->argc, c->argv, c->blk, out);
}
static int fx_d_new_object(const FxDirectCall *c, sp_RbVal *out) {
  static sp_sym init = -1;
  if (init < 0) init = sp_sym_intern("initialize");
  if (fx_find_method(L.object, init)) return 0;
  *out = fx_cext_allocate(L.object);
  return 1;
}

/* ---- builtin classes and their values ---- */

static int fx_d_thread_current(const FxDirectCall *c, sp_RbVal *out) {
  (void)c;
  *out = fx_thread_box(sp_Thread_current());
  return 1;
}
static int fx_d_time_now(const FxDirectCall *c, sp_RbVal *out) {
  (void)c;
  *out = sp_box_time(sp_time_now());
  return 1;
}
static int fx_d_clock(const FxDirectCall *c, sp_RbVal *out) {
  if (c->argv[0].tag != SP_TAG_INT) return 0;
  FX_D_ENTER(c);
  *out = fx_clock(c->d->name, c->argc, c->argv);
  return 1;
}
static int fx_d_fiber_current(const FxDirectCall *c, sp_RbVal *out) {
  (void)c;
  *out = fx_fiber_box_current();
  return 1;
}
static int fx_d_fiber_get(const FxDirectCall *c, sp_RbVal *out) {
  if (c->argv[0].tag != SP_TAG_SYM) return 0;
  *out = sp_Fiber_storage_get(sp_fiber_current, (sp_sym)c->argv[0].v.i);
  return 1;
}

static int fx_d_exc(const FxDirectCall *c, sp_RbVal *out) {
  FX_D_ENTER(c);
  return fx_exc_core(c->r, c->d->name, c->argc, c->argv, out);
}

static int fx_d_synchronize(const FxDirectCall *c, sp_RbVal *out) {
  FX_D_ENTER(c);
  if (!c->blk && c->d->on[0] == 'T') sp_raise_cls("ThreadError", "must be called with a block");
  if (!c->blk) sp_raise_cls("LocalJumpError", "no block given (yield)");
  *out = fx_synchronize((sp_mutex *)c->r.v.p, c->blk);
  return 1;
}

/* a method that the generated table of the runtime's functions has (fx_bop_find) */
static int fx_d_bop(const FxDirectCall *c, sp_RbVal *out) {
  const fx_bop_fn fn = fx_bop_find(c->r, c->d->name, c->argc, c->argv);
  if (!fn) return 0;
  FX_D_ENTER(c);
  *out = fn(c->r, c->argv);
  fx_bop_mark();
  return 1;
}

/* ---- the functions of Kernel, on self ---- */

static int fx_d_block_given(const FxDirectCall *c, sp_RbVal *out) {
  *out = sp_box_bool(c->f->block != NULL);
  return 1;
}

static int fx_d_method_name(const FxDirectCall *c, sp_RbVal *out) {
  const FxMethod *m = fx_frame_method(c->f);
  *out = m ? sp_box_sym(m->orig != FX_NO_SYM ? m->orig : m->name) : sp_box_nil();
  return 1;
}

static int fx_d_kernel_frame(const FxDirectCall *c, sp_RbVal *out) {
  return fx_kernel_block(c->f, c->d->name, c->argc, c->argv, NULL, out);
}

/* raise, fail and throw: with no entry of their own for raise */
static int fx_d_raise(const FxDirectCall *c, sp_RbVal *out) { return fx_exc_kernel(c->d->name, c->argc, c->argv, out); }
static int fx_d_throw(const FxDirectCall *c, sp_RbVal *out) {
  FX_D_ENTER_KERNEL(c);
  return fx_exc_kernel(c->d->name, c->argc, c->argv, out);
}

static int fx_d_loop(const FxDirectCall *c, sp_RbVal *out) {
  if (!c->blk) return 0;
  FX_D_ENTER_KERNEL(c);
  *out = fx_loop(c->blk);
  return 1;
}

static int fx_d_catch(const FxDirectCall *c, sp_RbVal *out) {
  if (!c->blk) return 0;
  FX_D_ENTER_KERNEL(c);
  *out = fx_catch(c->argc, c->argv, c->blk);
  return 1;
}

static int fx_d_proc(const FxDirectCall *c, sp_RbVal *out) {
  if (!c->blk) return 0;
  FX_D_ENTER_KERNEL(c);
  return fx_kernel_block(c->f, c->d->name, 0, NULL, c->blk, out);
}

static int fx_d_kernel(const FxDirectCall *c, sp_RbVal *out) {
  FX_D_ENTER_KERNEL(c);
  return fx_kernel(c->d->name, c->argc, c->argv, out);
}

/* Array(), Integer(), Float() and String() of a value of the kind that they answer */
static int fx_d_convert(const FxDirectCall *c, sp_RbVal *out) {
  const sp_RbVal a = c->argv[0];
  if (c->argc == 1 && a.tag == c->d->op) {
    if (a.tag != SP_TAG_OBJ) { *out = a; return 1; }
    if (a.v.p && c->d->name[0] == 'A' && a.cls_id == SP_BUILTIN_POLY_ARRAY && !fx_of_subclass(a)) { *out = a; return 1; }
  }
  return fx_d_kernel(c, out);
}

/* ---- the rows ---- */

#define ANY_ FX_DW_ANY
#define OBJ_ FX_DW_OBJ
#define REC_ FX_DW_RECORD
#define CLS_ FX_DW_CLASSES
#define PURE_ FX_DF_PURE
#define EXC_ FX_DW_EXC
#define VAL_ FX_DW_VALUE
/* The rows of one name are together: the first one whose where, on and flags fit the receiver counts. */
static const FxDirect fx_directs[] = {
  { "nil?", fx_d_false, NULL, ANY_ | EXC_, PURE_, 0, 0, 0 },
  { "!", fx_d_false, NULL, ANY_ | EXC_, PURE_, 0, 0, 0 },
  { "itself", fx_d_itself, NULL, ANY_ | EXC_, PURE_, 0, 0, 0 },
  { "class", fx_d_class, NULL, ANY_ | EXC_, PURE_, 0, 0, 0 },
  { "frozen?", fx_d_frozen, NULL, ANY_, PURE_, 0, 0, 0 },
  { "object_id", fx_d_object_id, NULL, ANY_, PURE_, 0, 0, 0 },
  { "__id__", fx_d_object_id, NULL, ANY_, PURE_, 0, 0, 0 },
  { "hash", fx_d_hash, NULL, OBJ_ | CLS_, PURE_, 0, 0, 0 },
  { "hash", fx_d_record, NULL, REC_, 0, 0, 0, 0 },
  { "is_a?", fx_d_is_a, NULL, ANY_ | EXC_, PURE_, 0, 1, 1 },
  { "kind_of?", fx_d_is_a, NULL, ANY_ | EXC_, PURE_, 0, 1, 1 },
  { "instance_of?", fx_d_is_a, NULL, ANY_ | EXC_, PURE_, 1, 1, 1 },
  { "respond_to?", fx_d_respond_to, NULL, ANY_, 0, 0, 1, 2 },
  { "tap", fx_d_tap, NULL, ANY_ | EXC_, FX_DF_BLOCK, 1, 0, 0 },
  { "then", fx_d_tap, NULL, ANY_ | EXC_, FX_DF_BLOCK, 0, 0, 0 },
  { "yield_self", fx_d_tap, NULL, ANY_ | EXC_, FX_DF_BLOCK, 0, 0, 0 },
  { "method", fx_d_method, NULL, ANY_, 0, 0, 1, 1 },
  { "public_method", fx_d_method, NULL, ANY_, 0, 1, 1, 1 },
  { "send", fx_d_send, NULL, ANY_, FX_DF_BLOCK | FX_DF_KW, 0, 1, -1 },
  { "__send__", fx_d_send, NULL, ANY_, FX_DF_BLOCK | FX_DF_KW, 0, 1, -1 },
  { "public_send", fx_d_send, NULL, ANY_, FX_DF_BLOCK | FX_DF_KW, 1, 1, -1 },
  { "instance_eval", fx_d_instance_eval, NULL, OBJ_ | REC_, FX_DF_BLOCK, 0, 0, 0 },
  { "instance_exec", fx_d_instance_eval, NULL, OBJ_ | REC_, FX_DF_BLOCK | FX_DF_KW, 1, 0, -1 },
  { "class_eval", fx_d_class_eval, NULL, CLS_, FX_DF_BLOCK, 0, 0, 0 },
  { "module_eval", fx_d_class_eval, NULL, CLS_, FX_DF_BLOCK, 0, 0, 0 },
  { "class_exec", fx_d_class_eval, NULL, CLS_, FX_DF_BLOCK, 0, 0, -1 },
  { "extend", fx_d_singleton, NULL, OBJ_ | REC_, 0, 0, 1, -1 },
  { "singleton_class", fx_d_singleton, NULL, OBJ_ | REC_ | CLS_, 0, 0, 0, 0 },
  { "singleton_methods", fx_d_singleton, NULL, OBJ_ | REC_, 0, 0, 0, 1 },
  { "define_singleton_method", fx_d_singleton, NULL, OBJ_ | REC_, FX_DF_BLOCK, 0, 1, 2 },
  { "to_enum", fx_d_to_enum, NULL, ANY_, FX_DF_BLOCK, 0, 0, -1 },
  { "enum_for", fx_d_to_enum, NULL, ANY_, FX_DF_BLOCK, 0, 0, -1 },
  { "instance_variable_get", fx_d_ivar_get, NULL, ANY_ | EXC_, 0, 0, 1, 1 },
  { "instance_variable_set", fx_d_ivar_set, NULL, ANY_ | EXC_, 0, 0, 2, 2 },
  { "instance_variable_defined?", fx_d_ivar_defined, NULL, ANY_ | EXC_, 0, 0, 1, 1 },
  { "instance_variables", fx_d_object_core, NULL, ANY_, PURE_, 0, 0, 0 },
  { "remove_instance_variable", fx_d_object_core, NULL, OBJ_ | REC_, 0, 0, 1, 1 },

  { "==", fx_d_compare, NULL, OBJ_, FX_DF_CMP, '=', 1, 1 },
  { "==", fx_d_same, NULL, OBJ_, PURE_, 0, 1, 1 },
  { "==", fx_d_rec_eq, NULL, REC_, 0, 0, 1, 1 },
  { "==", fx_d_basic_same, "BasicObject", VAL_, PURE_, 0, 1, 1 },
  { "==", fx_d_basic_same, "Fiber", VAL_, PURE_, 0, 1, 1 },
  { "==", fx_d_class_same, NULL, CLS_, PURE_, 0, 1, 1 },
  { "equal?", fx_d_same, NULL, OBJ_ | REC_, PURE_, 0, 1, 1 },
  { "equal?", fx_d_basic_same, "BasicObject", VAL_, PURE_, 0, 1, 1 },
  { "equal?", fx_d_basic_same, "Fiber", VAL_, PURE_, 0, 1, 1 },
  { "equal?", fx_d_class_same, NULL, CLS_, PURE_, 0, 1, 1 },
  { "eql?", fx_d_same, NULL, OBJ_, PURE_, 0, 1, 1 },
  { "eql?", fx_d_rec_eq, NULL, REC_, 0, 1, 1, 1 },
  { "eql?", fx_d_class_same, NULL, CLS_, PURE_, 0, 1, 1 },
  { "!=", fx_d_by_eq, NULL, OBJ_ | REC_, 0, 0, 1, 1 },
  { "!=", fx_d_class_same, NULL, CLS_, PURE_, 1, 1, 1 },
  { "===", fx_d_by_eq, NULL, OBJ_ | REC_, 0, 1, 1, 1 },
  { "<=>", fx_d_by_eq, NULL, OBJ_ | REC_, 0, 2, 1, 1 },
  { "<=>", fx_d_class_order, NULL, CLS_, PURE_, '=', 1, 1 },
  { "<", fx_d_compare, NULL, OBJ_, FX_DF_CMP, '<', 1, 1 },
  { "<", fx_d_class_order, NULL, CLS_, PURE_, '<', 1, 1 },
  { "<=", fx_d_compare, NULL, OBJ_, FX_DF_CMP, 'l', 1, 1 },
  { "<=", fx_d_class_order, NULL, CLS_, PURE_, 'l', 1, 1 },
  { ">", fx_d_compare, NULL, OBJ_, FX_DF_CMP, '>', 1, 1 },
  { ">", fx_d_class_order, NULL, CLS_, PURE_, '>', 1, 1 },
  { ">=", fx_d_compare, NULL, OBJ_, FX_DF_CMP, 'g', 1, 1 },
  { ">=", fx_d_class_order, NULL, CLS_, PURE_, 'g', 1, 1 },
  { "between?", fx_d_compare, NULL, OBJ_, FX_DF_CMP, 'b', 2, 2 },
  { "clamp", fx_d_object_core, NULL, OBJ_, FX_DF_CMP, 0, 1, 2 },
  { "freeze", fx_d_freeze, NULL, OBJ_ | REC_, 0, 0, 0, 0 },
  { "dup", fx_d_copy, NULL, OBJ_ | REC_, 0, 0, 0, 0 },
  { "clone", fx_d_copy, NULL, OBJ_ | REC_, FX_DF_KW, 1, 0, 1 },
  { "to_s", fx_d_display, NULL, OBJ_, 0, 't', 0, 0 },
  { "to_s", fx_d_record, NULL, REC_, 0, 0, 0, 0 },
  { "to_s", fx_d_exc, NULL, EXC_, 0, 0, 0, 0 },
  { "to_s", fx_d_name, NULL, CLS_, PURE_, 0, 0, 0 },
  { "inspect", fx_d_display, NULL, OBJ_, 0, 'i', 0, 0 },
  { "inspect", fx_d_record, NULL, REC_, 0, 0, 0, 0 },
  { "inspect", fx_d_name, NULL, CLS_, PURE_, 2, 0, 0 },

  { "[]", fx_d_rec_at, NULL, FX_DW_STRUCT, 0, 0, 1, 1 },
  { "[]", fx_d_fiber_get, "Fiber", FX_DW_BUILTIN, 0, 0, 1, 1 },
  { "[]=", fx_d_rec_at, NULL, FX_DW_STRUCT, 0, 0, 2, 2 },
  { "[]=", fx_d_bop, "Thread", VAL_, 0, 0, 2, 2 },
  { "to_a", fx_d_record, NULL, FX_DW_STRUCT, 0, 0, 0, 0 },
  { "values", fx_d_record, NULL, FX_DW_STRUCT, 0, 0, 0, 0 },
  { "size", fx_d_record, NULL, FX_DW_STRUCT, 0, 0, 0, 0 },
  { "length", fx_d_record, NULL, FX_DW_STRUCT, 0, 0, 0, 0 },
  { "members", fx_d_record, NULL, REC_, 0, 0, 0, 0 },
  { "to_h", fx_d_record, NULL, FX_DW_STRUCT, FX_DF_BLOCK, 0, 0, 0 },
  { "each", fx_d_record, NULL, FX_DW_STRUCT, FX_DF_BLOCK, 0, 0, 0 },
  { "each_pair", fx_d_record, NULL, FX_DW_STRUCT, FX_DF_BLOCK, 0, 0, 0 },
  { "deconstruct_keys", fx_d_record, NULL, REC_, 0, 0, 1, 1 },
  { "with", fx_d_record, NULL, FX_DW_DATA, FX_DF_KW, 0, 0, 1 },

  { "name", fx_d_name, NULL, CLS_, PURE_, 1, 0, 0 },
  { "superclass", fx_d_superclass, NULL, CLS_, PURE_, 0, 0, 0 },
  { "include?", fx_d_includes, NULL, CLS_, PURE_, 0, 1, 1 },
  { "method_defined?", fx_d_method_defined, NULL, CLS_, PURE_, 1 << FX_VIS_PUBLIC | 1 << FX_VIS_PROTECTED, 1, 2 },
  { "public_method_defined?", fx_d_method_defined, NULL, CLS_, PURE_, 1 << FX_VIS_PUBLIC, 1, 2 },
  { "private_method_defined?", fx_d_method_defined, NULL, CLS_, PURE_, 1 << FX_VIS_PRIVATE, 1, 2 },
  { "protected_method_defined?", fx_d_method_defined, NULL, CLS_, PURE_, 1 << FX_VIS_PROTECTED, 1, 2 },
  { "new", fx_d_new_record, NULL, FX_DW_RECCLS, FX_DF_KW | FX_DF_BLOCK, 0, 0, -1 },
  { "new", fx_d_new_exc, NULL, FX_DW_EXCCLS, FX_DF_KW | FX_DF_BLOCK, 0, 0, -1 },
  { "new", fx_d_new_object, "Object", FX_DW_BUILTIN, 0, 0, 0, 0 },
  { "new", fx_d_new_core, "String", FX_DW_BUILTIN, FX_DF_KW | FX_DF_BLOCK, 0, 0, -1 },
  { "new", fx_d_new_core, "Array", FX_DW_BUILTIN, FX_DF_KW | FX_DF_BLOCK, 0, 0, -1 },
  { "new", fx_d_new_core, "Hash", FX_DW_BUILTIN, FX_DF_KW | FX_DF_BLOCK, 0, 0, -1 },
  { "current", fx_d_thread_current, "Thread", FX_DW_BUILTIN, 0, 0, 0, 0 },
  { "current", fx_d_fiber_current, "Fiber", FX_DW_BUILTIN, 0, 0, 0, 0 },
  { "now", fx_d_time_now, "Time", FX_DW_BUILTIN, 0, 0, 0, 0 },
  { "clock_gettime", fx_d_clock, "Process", FX_DW_BUILTIN, 0, 0, 1, 2 },
  { "allocate", fx_d_allocate, NULL, CLS_, 0, 0, 0, 0 },
  { "ancestors", fx_d_reflect, NULL, CLS_, PURE_, 0, 0, 0 },
  { "instance_method", fx_d_reflect, NULL, CLS_, 0, 0, 1, 1 },
  { "public_instance_method", fx_d_reflect, NULL, CLS_, 0, 0, 1, 1 },
  { "instance_methods", fx_d_reflect, NULL, CLS_, PURE_, 0, 0, 1 },
  { "const_get", fx_d_reflect, NULL, CLS_, 0, 0, 1, 2 },
  { "const_defined?", fx_d_reflect, NULL, CLS_, 0, 0, 1, 2 },
  { "class_variable_get", fx_d_reflect, NULL, CLS_, 0, 0, 1, 1 },
  { "class_variable_defined?", fx_d_reflect, NULL, CLS_, 0, 0, 1, 1 },

  { "message", fx_d_exc, NULL, EXC_, 0, 0, 0, 0 },
  { "backtrace", fx_d_exc, NULL, EXC_, 0, 0, 0, 0 },
  { "backtrace_locations", fx_d_exc, NULL, EXC_, 0, 0, 0, 0 },
  { "synchronize", fx_d_synchronize, "Thread::Mutex", VAL_, FX_DF_BLOCK, 0, 0, 0 },
  { "synchronize", fx_d_synchronize, "Monitor", VAL_, FX_DF_BLOCK, 0, 0, 0 },
  { "mon_synchronize", fx_d_synchronize, "Monitor", VAL_, FX_DF_BLOCK, 0, 0, 0 },
  { "lock", fx_d_bop, "Thread::Mutex", VAL_, 0, 0, 0, 0 },
  { "unlock", fx_d_bop, "Thread::Mutex", VAL_, 0, 0, 0, 0 },
  { "try_lock", fx_d_bop, "Thread::Mutex", VAL_, 0, 0, 0, 0 },
  { "locked?", fx_d_bop, "Thread::Mutex", VAL_, 0, 0, 0, 0 },
  { "owned?", fx_d_bop, "Thread::Mutex", VAL_, 0, 0, 0, 0 },
  { "enter", fx_d_bop, "Monitor", VAL_, 0, 0, 0, 0 },
  { "exit", fx_d_bop, "Monitor", VAL_, 0, 0, 0, 0 },
  { "try_enter", fx_d_bop, "Monitor", VAL_, 0, 0, 0, 0 },
  { "mon_enter", fx_d_bop, "Monitor", VAL_, 0, 0, 0, 0 },
  { "mon_exit", fx_d_bop, "Monitor", VAL_, 0, 0, 0, 0 },
  { "mon_try_enter", fx_d_bop, "Monitor", VAL_, 0, 0, 0, 0 },
  { "mon_locked?", fx_d_bop, "Monitor", VAL_, 0, 0, 0, 0 },
  { "mon_owned?", fx_d_bop, "Monitor", VAL_, 0, 0, 0, 0 },
  { "key?", fx_d_bop, "Thread", VAL_, 0, 0, 1, 1 },

  { "block_given?", fx_d_block_given, NULL, FX_DW_SELF, FX_DF_PRIVATE | FX_DF_FRAME, 0, 0, 0 },
  { "__method__", fx_d_method_name, NULL, FX_DW_SELF, FX_DF_PRIVATE | FX_DF_FRAME, 0, 0, 0 },
  { "caller_locations", fx_d_kernel_frame, NULL, FX_DW_SELF, FX_DF_PRIVATE | FX_DF_FRAME, 0, 0, 2 },
  { "caller", fx_d_kernel_frame, NULL, FX_DW_SELF, FX_DF_PRIVATE | FX_DF_FRAME, 0, 0, 2 },
  { "raise", fx_d_raise, NULL, FX_DW_SELF, FX_DF_PRIVATE | FX_DF_KW, 0, 0, -1 },
  { "fail", fx_d_raise, NULL, FX_DW_SELF, FX_DF_PRIVATE | FX_DF_KW, 0, 0, -1 },
  { "throw", fx_d_throw, NULL, FX_DW_SELF, FX_DF_PRIVATE, 0, 1, 2 },
  { "catch", fx_d_catch, NULL, FX_DW_SELF, FX_DF_PRIVATE | FX_DF_BLOCK, 0, 0, 1 },
  { "loop", fx_d_loop, NULL, FX_DW_SELF, FX_DF_PRIVATE | FX_DF_BLOCK, 0, 0, 0 },
  { "proc", fx_d_proc, NULL, FX_DW_SELF, FX_DF_PRIVATE | FX_DF_BLOCK | FX_DF_FRAME, 0, 0, 0 },
  { "lambda", fx_d_proc, NULL, FX_DW_SELF, FX_DF_PRIVATE | FX_DF_BLOCK | FX_DF_FRAME, 0, 0, 0 },
  { "Array", fx_d_convert, NULL, FX_DW_SELF, FX_DF_PRIVATE, SP_TAG_OBJ, 1, 1 },
  { "Integer", fx_d_convert, NULL, FX_DW_SELF, FX_DF_PRIVATE | FX_DF_KW, SP_TAG_INT, 1, 3 },
  { "Float", fx_d_convert, NULL, FX_DW_SELF, FX_DF_PRIVATE | FX_DF_KW, SP_TAG_FLT, 1, 2 },
  { "String", fx_d_kernel, NULL, FX_DW_SELF, FX_DF_PRIVATE, 0, 1, 1 },
  { "format", fx_d_kernel, NULL, FX_DW_SELF, FX_DF_PRIVATE | FX_DF_KW, 0, 1, -1 },
  { "sprintf", fx_d_kernel, NULL, FX_DW_SELF, FX_DF_PRIVATE | FX_DF_KW, 0, 1, -1 },
};
#undef ANY_
#undef OBJ_
#undef REC_
#undef CLS_
#undef PURE_
#undef EXC_
#undef VAL_
#define FX_NDIRECTS ((int)(sizeof fx_directs / sizeof *fx_directs))

/* ---- the lookup ---- */

/* The Symbol of each row, the FxMethod that a cache keeps for it, made at its first use, and the index of the
   first row of a name plus 1 by the Symbol. */
static struct {
  int ready;
  sp_sym sym[FX_NDIRECTS];
  FxMethod *m[FX_NDIRECTS];
  uint8_t at[512];
} fx_dt;
_Static_assert(FX_NDIRECTS < 256, "a row has an index of a byte");

static SP_NOINLINE void fx_direct_init(void) {
  if (!fx_ops.ready) fx_ops_init();
  for (int i = 0; i < FX_NDIRECTS; i++) {
    const sp_sym s = fx_dt.sym[i] = sp_sym_intern(fx_directs[i].name);
    if (i && fx_dt.sym[i - 1] == s) continue;
    unsigned h = (unsigned)s * 2654435761u >> 23;
    while (fx_dt.at[h]) h = (h + 1) & 511;
    fx_dt.at[h] = (uint8_t)(i + 1);
  }
  fx_dt.ready = 1;
}

/* The row for the name s on a receiver of the kind where, which is k or an instance of k: as a method, or NULL.
   bare: the call has no receiver. */
static FxMethod *fx_direct_find(int where, const FxClass *k, sp_sym s, int bare) {
  if (SP_UNLIKELY(!fx_dt.ready)) fx_direct_init();
  unsigned h = (unsigned)s * 2654435761u >> 23;
  while (fx_dt.at[h] && fx_dt.sym[fx_dt.at[h] - 1] != s) h = (h + 1) & 511;
  if (!fx_dt.at[h]) return NULL;
  for (int i = fx_dt.at[h] - 1; i < FX_NDIRECTS && fx_dt.sym[i] == s; i++) {
    const FxDirect *d = &fx_directs[i];
    if (!(d->where & where) || ((d->flags & FX_DF_PRIVATE) && !bare) || (d->on && strcmp(d->on, k->name)) ||
        ((d->flags & FX_DF_CMP) && !fx_class_inherits(k, fx_d_comparable()))) continue;
    if (!fx_dt.m[i]) {
      fx_dt.m[i] = calloc(1, sizeof *fx_dt.m[i]);
      if (!fx_dt.m[i]) sp_oom_die();
      *fx_dt.m[i] = (FxMethod){ .kind = FX_M_DIRECT, .name = s, .vis = d->flags & FX_DF_PRIVATE ? FX_VIS_PRIVATE : FX_VIS_PUBLIC,
                                .builtin = FX_NO_SYM, .orig = FX_NO_SYM, .cfn = (void *)d };
    }
    return fx_dt.m[i];
  }
  return NULL;
}

/* The kind of an instance of k, the class of an object of the program: FX_DW_OBJ and its kin, or 0. */
static int fx_direct_where(FxClass *k) {
  if (k->direct_gen == fx_lookup_gen) return k->direct_where;
  int where = 0;
  const FxClass *s = k;
  while (s && s->cls_id >= FX_CLS_BASE && s != L.object && !s->native && !s->record) s = s->super;
  if (s == L.object) where = FX_DW_OBJ;
  else if (s && s->record) where = s->record == FX_REC_DATA ? FX_DW_DATA : FX_DW_STRUCT;
  else if (!k->native && fx_has_kernel(k)) where = FX_DW_OTHER;
  if (where && fx_queue_kind(k) != 1) where = 0;
  k->direct_where = (uint16_t)where;
  k->direct_gen = fx_lookup_gen;
  return where;
}

/* The row for the name s on an instance of k, which has no method of the program for it. */
static FxMethod *fx_direct_on_object(FxClass *k, sp_sym s, int bare) {
  if (fx_undef_in(k, s, 0)) return NULL;
  const int where = fx_direct_where(k);
  return where ? fx_direct_find(where, k, s, bare) : NULL;
}

/* The same for the value r of the class k that is no object of the program. */
static FxMethod *fx_direct_on_value(const FxClass *k, sp_RbVal r, sp_sym s) {
  return fx_undef_hides(r, s) ? NULL : fx_direct_find(fx_is_exc(r) ? FX_DW_EXC : FX_DW_VALUE, k, s, 0);
}

/* The same for the class or module k itself, the value r, which has no singleton method of the name. */
static FxMethod *fx_direct_on_class(FxClass *k, sp_RbVal r, sp_sym s, int bare) {
  if (k->singleton || (bare && k->cls_id < FX_CLS_BASE)) return NULL;
  int where = k->cls_id >= FX_CLS_BASE ? FX_DW_CLASS : FX_DW_BUILTIN;
  if (s == fx_ops.newm && !k->is_module) {
    if (where == FX_DW_CLASS && (fx_direct_where(k) & FX_DW_RECORD)) where |= FX_DW_RECCLS;
    else if (fx_is_exc_class(k)) where |= FX_DW_EXCCLS;
  }
  FxMethod *m = fx_direct_find(where, k, s, bare);
  if (!m || fx_undef_hides(r, s) || fx_undef_in(fx_class_of(r), s, 0) || fx_find_method(fx_lookup_class(r), s)) return NULL;
  return m;
}

#ifdef FX_FAST_VERIFY
static void fx_direct_check(const FxDirect *d, sp_RbVal r, int argc, sp_RbVal *argv, sp_RbVal out);
#endif
/* Runs the row that m stands for. Answers 0 when the chain has to take the call. */
static int fx_direct_run(const FxMethod *m, FxFrame *f, sp_RbVal r, int argc, sp_RbVal *argv, const FxBlock *blk, int named,
                         sp_RbVal *out) {
  const FxDirect *d = (const FxDirect *)m->cfn;
  if (argc < d->min || (argc > d->max && d->max >= 0) || (blk && !(d->flags & FX_DF_BLOCK)) || fx_flagged_kw) return 0;
  if (argc && !(d->flags & FX_DF_KW) && L.kwhash && argv[argc - 1].tag == SP_TAG_OBJ && argv[argc - 1].v.p == L.kwhash) return 0;
  if (!f && (d->flags & FX_DF_FRAME)) return 0;
  if (SP_UNLIKELY(r.tag == SP_TAG_OBJ && r.v.p == fx_env.v.p)) return 0;   /* an Object whose methods are those of a Hash */
  const FxDirectCall c = { f, d, r, argv, blk, argc, named };
#ifdef FX_FAST_VERIFY
  if (fx_fast_verifying) return 0;
  if (!d->fn(&c, out)) return 0;
  if (d->flags & FX_DF_PURE) fx_direct_check(d, r, argc, argv, *out);
  return 1;
#else
  return d->fn(&c, out);
#endif
}

/* The row for the name s on the value r, past the methods that the program has for it: for a super, and for an entry
   that has only a name or a visibility (FX_M_BUILTIN). */
static int fx_direct_past(sp_RbVal r, sp_sym s, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (r.tag == SP_TAG_CLASS) return 0;
  FxClass *k = fx_lookup_class(r);
  const int where = fx_is_fx_object(r) ? fx_direct_where(k) : fx_is_exc(r) ? FX_DW_EXC : FX_DW_VALUE;
  const FxMethod *m = where ? fx_direct_find(where, k, s, 0) : NULL;
  return m && fx_direct_run(m, NULL, r, argc, argv, blk, 0, out);
}

/* Raises for a call that the chain has no answer for, where the method is there and does not take so many
   arguments, or needs a block. */
static void fx_direct_arity(sp_RbVal r, sp_sym s, int argc, int bare) {
  FxMethod *m = NULL;
  if (fx_is_fx_object(r)) m = fx_direct_on_object(fx_lookup_class(r), s, bare);
  else if (r.tag == SP_TAG_CLASS && fx_class_value(r)) m = fx_direct_on_class(fx_class_value(r), r, s, bare);
  if (!m) return;
  const FxDirect *d = (const FxDirect *)m->cfn;
  const FxDirectCall c = { .d = d, .r = r, .named = 1 };
  FX_D_ENTER(&c);
  if (d->fn == fx_d_send && !argc) sp_raise_cls("ArgumentError", "no method name given");
  if (d->fn == fx_d_tap && !argc) sp_raise_cls("LocalJumpError", "no block given (yield)");
  if (argc < d->min || (argc > d->max && d->max >= 0)) fx_arity_error(argc, d->min, d->max < 0 ? 0 : d->max - d->min, d->max < 0);
}

#ifdef FX_FAST_VERIFY
static void fx_direct_check(const FxDirect *d, sp_RbVal r, int argc, sp_RbVal *argv, sp_RbVal out) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(out);
  fx_fast_verifying = d->name;
  sp_RbVal slow = fx_send_v(r, d->name, argc, argv, NULL, 1, NULL);
  fx_fast_verifying = NULL;
  if (slow.tag == out.tag && sp_poly_truthy(sp_poly_eq_value(slow, out, 0))) return;
  fprintf(stderr, "FX_FAST_VERIFY: the row of %s on %s, argc %d: the answers differ\n", d->name, sp_poly_inspect(r), argc);
  fflush(stderr);
  _exit(97);
}
#endif
