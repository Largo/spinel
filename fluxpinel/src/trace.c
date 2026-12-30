/* trace.c: the events of TracePoint (lib/fluxpinel/trace_point.rb).

   fx_tp_on holds the events that an enabled TracePoint asks for, 0 most of
   the time: each place in the walker that can give one tests it, and goes
   through a function here only when it is set. An event calls
   TracePoint.__fire__, which runs the blocks. While it runs, the fiber
   gives no event (FxFrameStack.in_tp).

   Code of a package or of lib/ of Fluxpinel gives none: for a program it is
   builtin, and a call of it is a c_call. The calls that builtin methods make
   of each other are not seen. */

static int fx_tp_state(void) { return fx_tp_on && !fx_fs()->in_tp ? fx_tp_on : 0; }

/* the def, block or class node of the event that runs now, and its frame
   (NULL where the frame has ended: a raise, or a builtin method) */
static const pm_node_t *fx_tp_scope;
static FxFrame *fx_tp_frame;

__attribute__((used)) void fx_tp_mask(sp_int bits) {
  if (!fx_tp_on) L.tp_again = 0;
  fx_tp_on = (int)bits;
  fx_jit_note(NULL, FX_NO_SYM);
}
__attribute__((used)) void fx_tp_enter(void) { fx_fs()->in_tp = 1; }
__attribute__((used)) void fx_tp_leave(void) { fx_fs()->in_tp = 0; }

__attribute__((used)) sp_RbVal fx_tp_scope_params(void) {
  if (fx_tp_scope && PM_NODE_TYPE_P(fx_tp_scope, PM_DEF_NODE))
    return fx_params_list(((const pm_def_node_t *)fx_tp_scope)->parameters);
  FxBlock b;
  memset(&b, 0, sizeof b);
  b.node = fx_tp_scope;
  return fx_block_params(&b);
}

__attribute__((used)) sp_RbVal fx_tp_scope_binding(void) {
  if (!fx_tp_frame) return sp_box_nil();
  const pm_node_t *at = fx_tp_frame->fs->tr[fx_tp_frame->depth].at;
  if (!at) at = fx_tp_scope;
  return fx_binding_new(fx_tp_frame, sp_re_home(), fx_source_of(at)->path, fx_line(at));
}

typedef struct {
  int ev;
  const char *path;
  int line;
  const FxMethod *m;
  sp_sym name;              /* a builtin method; FX_NO_SYM for the names of m */
  const pm_node_t *scope;
  FxFrame *f;
} FxTpEvent;

static void fx_tp_fire(FxTpEvent e, sp_RbVal self, sp_RbVal value) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(self);
  SP_GC_ROOT_RBVAL(value);
  sp_RbVal tp;
  if (!fx_const_lookup(L.object, sp_sym_intern("TracePoint"), &tp)) return;
  sp_RbVal argv[9];
  for (int i = 0; i < 9; i++) {
    argv[i] = sp_box_nil();
    _sp_gc_root_push((void **)((uintptr_t)&argv[i] | (uintptr_t)1));   /* SP_GC_ROOT_RBVAL ends with the loop */
  }
  argv[0] = sp_box_int(e.ev);
  argv[1] = fx_new_string((const uint8_t *)e.path, strlen(e.path));
  argv[2] = sp_box_int(e.line);
  if (e.name != FX_NO_SYM) {
    argv[3] = argv[4] = sp_box_sym(e.name);
  } else if (e.m) {
    argv[3] = sp_box_sym(e.m->orig != FX_NO_SYM ? e.m->orig : e.m->name);
    argv[4] = sp_box_sym(e.m->name);
  }
  if (e.m) argv[5] = fx_class_box(e.m->single ? fx_meta_of(e.m->owner) : e.m->owner);
  argv[6] = self;
  argv[7] = value;
  if (e.scope) argv[8] = sp_box_int(fx_line(e.scope));
  /* the block can call, return and jump by itself: what is under way here waits */
  const FxCtl ctl = L.ctl;
  sp_RbVal ctl_val = L.ctl_val;
  SP_GC_ROOT_RBVAL(ctl_val);
  const void *ctl_target = L.ctl_target, *kw = L.kwhash, *flagged = fx_flagged_kw;
  const pm_node_t *scope = fx_tp_scope;
  FxFrame *frame = fx_tp_frame;
  L.ctl = FX_CTL_NONE;
  L.kwhash = NULL;
  fx_flagged_kw = NULL;
  fx_tp_scope = e.scope;
  fx_tp_frame = e.f;
  fx_fs()->in_tp = 1;   /* __fire__ clears it, after a raise in a block too */
  fx_send(tp, "__fire__", 9, argv);
  fx_tp_scope = scope;
  fx_tp_frame = frame;
  L.ctl = ctl;
  L.ctl_val = ctl_val;
  L.ctl_target = ctl_target;
  L.kwhash = kw;
  fx_flagged_kw = flagged;
}

static void fx_tp_at(int ev, FxFrame *f, const pm_node_t *scope, int line, sp_RbVal value) {
  fx_tp_fire((FxTpEvent){ .ev = ev, .path = fx_source_of(scope)->path, .line = line, .m = f->method, .name = FX_NO_SYM,
                          .scope = scope, .f = f }, f->self, value);
}

/* The body of a def, a block or a class, whose node is scope, in its frame
   f, with the event in before it and out after it, however it ends. A
   method that define_method made gives those of a method around those of
   its block. (`class << x` gives none, as in CRuby.) */
static FX_TP_COLD sp_RbVal fx_tp_eval(FxFrame *f, const pm_node_t *scope, const pm_node_t *body, int in, int out) {
  const int on = fx_tp_state();
  const int inner = in == FX_TP_CALL && !PM_NODE_TYPE_P(scope, PM_DEF_NODE);
#define FX_TP_BODY() (inner ? fx_tp_eval(f, scope, body, FX_TP_B_CALL, FX_TP_B_RETURN) : body ? fx_eval(f, body) : sp_box_nil())
  if (!(on & (in | out)) || fx_library_code(scope)) return FX_TP_BODY();
  SP_GC_SAVE();
  if (on & in) fx_tp_at(in, f, scope, fx_line(scope), sp_box_nil());
  if (!(on & out)) return FX_TP_BODY();
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = FX_TP_BODY();
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    const int kind = sp_unwind_kind, target = sp_unwind_target, exc_top = sp_unwind_exc_top;
    __typeof__(sp_unwind_home) const home = sp_unwind_home;
    const pm_node_t *at = f->fs->tr[f->depth].at;
    L.ctl = FX_CTL_NONE;
    sp_unwind_kind = SP_UNWIND_NONE;
    if (fx_tp_state() & out) fx_tp_at(out, f, scope, fx_line(at ? at : scope), sp_box_nil());
    if (kind != SP_UNWIND_NONE) {
      sp_unwind_kind = kind;
      sp_unwind_target = target;
      sp_unwind_exc_top = exc_top;
      sp_unwind_home = home;
      sp_unwind_resume();
    }
    fx_reraise(fx_caught());
  }
  if (!(fx_tp_state() & out)) return v;
  const int ret = L.ctl == FX_CTL_RETURN && L.ctl_target == f, next = L.ctl == FX_CTL_NEXT;
  const pm_node_t *at = f->fs->tr[f->depth].at;
  /* the line of a `return`, or of the end of the scope */
  const int line = ret && at ? fx_line(at) : fx_line_at(scope->location.end - 1);
  fx_tp_at(out, f, scope, line, out == FX_TP_END ? sp_box_nil() : ret || next ? L.ctl_val : L.ctl == FX_CTL_NONE ? v : sp_box_nil());
  return v;
#undef FX_TP_BODY
}

/* fx_eval_stmts from the statement at from on, with a line event for each statement. One on the line of
   the statement around it (`x = 1 if y`) or before it gives none. L.tp_self
   is the self of the statement that runs, for the raise event. */
static FX_TP_COLD sp_RbVal fx_tp_stmts(FxFrame *f, const pm_statements_node_t *s, size_t from) {
  SP_GC_SAVE();
  /* the statement around it, by its place: after a raise its node can be gone (fx_defs_rest) */
  typedef struct { const FxFrame *f; pm_location_t loc; const uint8_t *place; } FxAround;
  static FxAround around;
  const FxAround outer = around;
  sp_RbVal self = L.tp_self, v = sp_box_nil();
  SP_GC_ROOT_RBVAL(self);
  const FxFrameStack *self_fs = L.tp_fs;
  int last = 0;
  if (outer.f == f && outer.loc.start <= s->base.location.start && s->base.location.end <= outer.loc.end)
    last = fx_line_at(outer.place);
  const int own = fx_library_code((const pm_node_t *)s);
  for (size_t i = from; i < s->body.size; i++) {
    const pm_node_t *n = s->body.nodes[i];
    f->fs->tr[f->depth].at = n;
    L.tp_self = f->self;
    L.tp_fs = f->fs;
    if (!own && fx_tp_state() & FX_TP_LINE && !PM_NODE_TYPE_P(n, PM_BEGIN_NODE) && !PM_NODE_TYPE_P(n, PM_PARENTHESES_NODE)) {
      const int line = fx_line(n);
      if (line != last) {
        const pm_node_t *scope = f->fs->tr[f->depth].body;
        fx_tp_at(FX_TP_LINE, f, scope ? scope : n, line, sp_box_nil());
      }
      last = line;
    }
    around = (FxAround){ f, n->location, fx_line_place(n) };
    v = fx_eval(f, n);
    if (L.ctl != FX_CTL_NONE) break;
  }
  around = outer;
  L.tp_self = self;
  L.tp_fs = self_fs;
  return v;
}

/* The raise event of the exception that landed first in the handler of the
   caller, before its frames are cut. */
static FX_TP_COLD void fx_tp_landed(FxCaught *c, sp_Exception **obj) {
  const int again = L.tp_again;
  L.tp_again = 0;
  if (again || !(fx_tp_state() & FX_TP_RAISE) || sp_unwind_kind != SP_UNWIND_NONE || !strcmp(c->cls, "FiberKillSignal")) return;
  const FxFrameStack *s = fx_fs();
  for (int d = s->depth - 1; d >= 0; d--) {
    const FxTrace *t = &s->tr[d];
    const pm_node_t *at = t->at ? t->at : t->body;
    if (!at || t->kind == FX_TR_BUILTIN || fx_library_code(at)) continue;
    *obj = fx_caught_obj(c);
    fx_tp_fire((FxTpEvent){ .ev = FX_TP_RAISE, .path = fx_source_of(at)->path, .line = fx_line(at), .m = t->method,
                            .name = FX_NO_SYM, .scope = t->body }, L.tp_fs == s ? L.tp_self : sp_box_nil(), fx_exc_box(*obj));
    return;
  }
}

/* Whether the call of sym is one of a builtin method for the program: not of
   a def, which has a call event, and not of TracePoint itself. */
static int fx_tp_builtin_call(const pm_node_t *n, sp_RbVal self, sp_sym sym) {
  if (fx_library_code(n)) return 0;
  FxClass *k = fx_class_value(self);
  const FxMethod *m = k ? fx_find_smethod(k, sym) : fx_find_method(fx_lookup_class(self), sym);
  if (!strcmp(k ? k->name : fx_class_of(self)->name, "TracePoint")) return 0;
  if (!m) return 1;   /* a miss gives no event: __fire__ finds no method */
  return m->kind != FX_M_PROC && (m->kind != FX_M_DEF || fx_library_def(m->def));
}

static FX_TP_COLD sp_RbVal fx_tp_call(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_sym sym, const char *name, sp_RbVal recv,
                           int argc, sp_RbVal *argv, const void *kw, const FxBlock *blk) {
  const sp_RbVal self = c->receiver ? recv : f->self;
  const pm_node_t *n = (const pm_node_t *)c;
  if (!fx_tp_state() || !fx_tp_builtin_call(n, self, sym)) return fx_call_run(f, c, cc, sym, name, recv, argc, argv, kw, blk, 0);
  SP_GC_SAVE();
  FxTpEvent e = { .ev = FX_TP_C_CALL, .path = fx_source_of(n)->path, .line = fx_line(n), .name = sym };
  if (fx_tp_on & FX_TP_C_CALL) fx_tp_fire(e, self, sp_box_nil());
  e.ev = FX_TP_C_RETURN;
  if (!(fx_tp_on & FX_TP_C_RETURN)) return fx_call_run(f, c, cc, sym, name, recv, argc, argv, kw, blk, 0);
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = fx_call_run(f, c, cc, sym, name, recv, argc, argv, kw, blk, 0);
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    if (fx_tp_state() & FX_TP_C_RETURN) fx_tp_fire(e, self, sp_box_nil());
    fx_reraise(fx_caught());
  }
  if (fx_tp_state() & FX_TP_C_RETURN) fx_tp_fire(e, self, v);
  return v;
}
