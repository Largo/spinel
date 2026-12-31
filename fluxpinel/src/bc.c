/* Fluxpinel: bytecode for the bodies of methods, blocks, loops and begins
   that run often. A body becomes a list of instructions over registers: the
   locals of the frame, temporaries, and constants. A node with no instruction
   of its own runs in the tree walker (BC_EVAL), so any body can be translated,
   and frames, blocks and GC roots are those of the walker.

   The walker runs everything while a refinement or a TracePoint is on. A
   TracePoint that starts while a translated body runs misses the line events
   of the rest of that body, so a body that names `enable` or `trace` is not
   translated. docs/development.md has the environment variables. */

enum {
  BC_MOVE, BC_GETUP, BC_SETUP, BC_SELF, BC_IVGET, BC_IVSET,
  BC_ADD, BC_SUB, BC_MUL, BC_DIV, BC_MOD, BC_LT, BC_LE, BC_GT, BC_GE, BC_EQ, BC_NE, BC_AND, BC_OR, BC_XOR, BC_SHL, BC_SHR,
  BC_AREF, BC_ASET, BC_JMP, BC_LOOP, BC_JT, BC_JF, BC_JLT, BC_JLE, BC_JGT, BC_JGE, BC_JEQ, BC_JNE,
  BC_CALL, BC_CALLB, BC_YIELD, BC_JNIL, BC_WHEN, BC_CONSTANT, BC_CPATH, BC_ARRAY, BC_EVAL, BC_AT, BC_RET,
  BC_SUPER, BC_STRING, BC_REGEXP, BC_SPREAD, BC_DEFIV, BC_UNPACK, BC_LEAVE, BC_HASH, BC_HADD, BC_TOS, BC_STRCAT, BC_CALLV, BC_COUNT
};

/* An operand is an index and one of three spaces: a local of the frame, a
   temporary, a constant of the code. */
#define BC_LOCAL(i) ((i) << 2)
#define BC_TEMP(i)  ((i) << 2 | 1)
#define BC_CONST(i) ((i) << 2 | 2)
#define BC_MAX_OPERAND 16000

typedef struct {
  uint8_t op, x;      /* x: the count of the arguments, the depth of a local, or the outcome a jump waits for. An operator
                         has the place of bc_spare in x, and in a when it jumps. */
  uint16_t a, b, c;
  union { int32_t j; uint32_t name; };   /* a jump, or the name of an operator or a local */
  const pm_node_t *n;
} FxInsn;

typedef struct FxCode {
  const pm_constant_id_list_t *names;   /* of the frame that it was made for */
  int n, ntemps, nconsts;
  uint8_t kind;                         /* FX_BC_* */
  int16_t hot;                          /* the runs of it, or of its loops, on the way to machine code */
  struct FxJit *jit;                    /* jit.c */
  sp_RbVal *consts;                     /* numbers, true, false, nil: no GC roots */
  FxInsn in[];
} FxCode;

static int fx_bc_stat, fx_bc_on = 1, fx_bc_after = 16;   /* the runs of a body until it is translated (FX_BC_AFTER) */
static size_t fx_bc_nodes, fx_bc_kinds[256];   /* the runs of BC_EVAL by the type of the node */
static bool bc_count_visit(const pm_node_t *n, void *p) { (void)n; ++*(size_t *)p; return true; }
static size_t fx_bc_bytes, fx_bc_codes, fx_bc_insns, fx_bc_evals;   /* for FX_BC_STAT */

/* ---- translation ---- */

typedef struct FxBcLoop {
  struct FxBcLoop *up;
  int brk, next;      /* the chains of jumps that wait for the two places */
  int dst;
} FxBcLoop;

enum { FX_BC_DEF, FX_BC_BLOCK, FX_BC_WHILE, FX_BC_PART };   /* a part: the statements of a begin, where a jump goes to L.ctl */

typedef struct {
  FxFrame *f;
  int kind, n, cap, nt, maxt, nk, kcap, bad, evals;
  FxInsn *in;
  sp_RbVal *k;
  FxBcLoop *loop;
} FxBc;

#define BC_ANY  (-1)   /* the value, wherever it is */
#define BC_VOID (-2)   /* no value */
#define BC_LIST 255    /* x of a BC_ARRAY: the `[]` of a local variable (fx_bc_array); x of a BC_TOS: the value of a splat */
#define BC_PAIRS 254   /* x of a BC_TOS: the value of a `**h` */

static int bc_emit(FxBc *b, int op, int a, int x, int y, const pm_node_t *n) {
  if (b->n == b->cap) b->in = realloc(b->in, sizeof *b->in * (size_t)(b->cap = b->cap ? b->cap * 2 : 32));
  b->in[b->n] = (FxInsn){ .op = (uint8_t)op, .a = (uint16_t)a, .b = (uint16_t)x, .c = (uint16_t)y, .n = n };
  return b->n++;
}
static void bc_emit_x(FxBc *b, int op, int a, int x, int count, const pm_node_t *n) {
  const int at = bc_emit(b, op, a, x, 0, n);   /* (which can move b->in) */
  b->in[at].x = (uint8_t)count;
}
static int bc_temp(FxBc *b) {
  if (b->nt >= BC_MAX_OPERAND) b->bad = 1;
  if (b->nt + 1 > b->maxt) b->maxt = b->nt + 1;
  return BC_TEMP(b->nt++);
}
static int bc_const(FxBc *b, sp_RbVal v) {
  for (int i = 0; i < b->nk; i++)
    if (b->k[i].tag == v.tag && b->k[i].v.i == v.v.i) return BC_CONST(i);
  if (b->nk >= BC_MAX_OPERAND) b->bad = 1;
  if (b->nk == b->kcap) b->k = realloc(b->k, sizeof *b->k * (size_t)(b->kcap = b->kcap ? b->kcap * 2 : 8));
  b->k[b->nk] = v;
  return BC_CONST(b->nk++);
}
/* A constant with a place of its own, after the one that was added before. */
static void bc_const_next(FxBc *b, sp_RbVal v) {
  if (b->nk >= BC_MAX_OPERAND) b->bad = 1;
  if (b->nk == b->kcap) b->k = realloc(b->k, sizeof *b->k * (size_t)(b->kcap = b->kcap ? b->kcap * 2 : 8));
  b->k[b->nk++] = v;
}
static int bc_out(FxBc *b, int dst) { return dst >= 0 ? dst : bc_temp(b); }
/* A value that is at r already. */
static int bc_put(FxBc *b, int r, int dst) {
  if (dst < 0 || dst == r) return r;
  bc_emit(b, BC_MOVE, dst, r, 0, NULL);
  return dst;
}
/* Jumps to one place are a chain through j until the place is known. */
static void bc_jump(FxBc *b, int at, int *chain) { b->in[at].j = *chain; *chain = at; }
static void bc_here(FxBc *b, int chain) {
  while (chain >= 0) { int next = b->in[chain].j; b->in[chain].j = b->n; chain = next; }
}

static int bc_expr(FxBc *b, const pm_node_t *n, int dst);

static int bc_slot(FxBc *b, pm_constant_id_t name, uint32_t depth) {
  const FxFrame *g = b->f;
  while (depth-- && g) g = g->parent;
  if (!g) return -1;
  for (size_t i = 0; i < g->names->size && i < BC_MAX_OPERAND; i++) if (g->names->ids[i] == name) return (int)i;
  return -1;
}

typedef struct { int hit; } FxBcScan;
static bool bc_scan_visit(const pm_node_t *n, void *p) {
  switch (PM_NODE_TYPE(n)) {
  case PM_BREAK_NODE: case PM_NEXT_NODE: case PM_REDO_NODE: ((FxBcScan *)p)->hit = 1; return false;
  case PM_DEF_NODE: case PM_BLOCK_NODE: case PM_LAMBDA_NODE: case PM_WHILE_NODE: case PM_UNTIL_NODE: return false;
  default: return true;
  }
}

/* The walker evaluates n: one that jumps out of a translated loop would leave
   the jump in L.ctl, which the loop does not read. */
static void bc_walked(FxBc *b, const pm_node_t *n) {
  if (!b->loop) return;
  FxBcScan s = { 0 };
  pm_visit_node(n, bc_scan_visit, &s);
  if (s.hit) b->bad = 1;
}

static int bc_eval(FxBc *b, const pm_node_t *n, int dst) {
  bc_walked(b, n);
  int d = bc_out(b, dst);
  bc_emit(b, BC_EVAL, d, 0, 0, n);
  b->evals++;
  return d;
}

/* A body that can start a TracePoint stays in the tree walker: the events of the rest of it come from there. */
static bool bc_trace_visit(const pm_node_t *n, void *p) {
  if (PM_NODE_TYPE_P(n, PM_CALL_NODE)) {
    const char *name = sp_sym_to_s(fx_sym(((const pm_call_node_t *)n)->name));
    if (!strcmp(name, "enable") || !strcmp(name, "trace") || !strcmp(name, "set_trace_func")) *(int *)p = 1;
  }
  return !*(int *)p;
}

static FxCallCache *bc_call_of(const pm_node_t *n) {
  FxCallCache *cc = &fx_side(n)->call;
  if (!cc->ready) fx_call_prep((const pm_call_node_t *)n, cc);
  return cc;
}

/* Whether the evaluation of n writes no local variable (an operator that the
   program answers and that writes one through a Proc is not seen). */
static int bc_quiet(const pm_node_t *n) {
  switch (PM_NODE_TYPE(n)) {
  case PM_LOCAL_VARIABLE_READ_NODE: case PM_INTEGER_NODE: case PM_FLOAT_NODE: case PM_SELF_NODE: case PM_NIL_NODE:
  case PM_TRUE_NODE: case PM_FALSE_NODE: case PM_INSTANCE_VARIABLE_READ_NODE: case PM_SYMBOL_NODE: case PM_STRING_NODE:
  case PM_CONSTANT_READ_NODE: return 1;
  case PM_CONSTANT_PATH_NODE: {
    const pm_node_t *p = ((const pm_constant_path_node_t *)n)->parent;
    return !p || bc_quiet(p);
  }
  case PM_PARENTHESES_NODE: {
    const pm_node_t *p = ((const pm_parentheses_node_t *)n)->body;
    return !p || bc_quiet(p);
  }
  case PM_STATEMENTS_NODE: {
    const pm_statements_node_t *s = (const pm_statements_node_t *)n;
    return s->body.size == 1 && bc_quiet(s->body.nodes[0]);
  }
  case PM_CALL_NODE: {
    const pm_call_node_t *c = (const pm_call_node_t *)n;
    return bc_call_of(n)->op && bc_quiet(c->receiver) && bc_quiet(c->arguments->arguments.nodes[0]);
  }
  default: return 0;
  }
}

/* Whether the evaluation of n changes nothing that the program can see, with the same exception. (A constant that is not
   there yet can run const_missing, or a file.) */
static int bc_still(const FxBc *b, const pm_node_t *n) {
  if (PM_NODE_TYPE_P(n, PM_ARRAY_NODE)) {
    const pm_node_list_t *e = &((const pm_array_node_t *)n)->elements;
    for (size_t i = 0; i < e->size; i++) if (!bc_still(b, e->nodes[i])) return 0;
    return 1;
  }
  if (PM_NODE_TYPE_P(n, PM_CONSTANT_READ_NODE) || PM_NODE_TYPE_P(n, PM_CONSTANT_PATH_NODE)) {
    const FxFrame *f = b->f;
    sp_RbVal v;
    return f->cref ? fx_const_now(fx_frame_nest(f), f->cref, n, &v) : f->method && fx_re_const(f->method, n, &v);
  }
  return !PM_NODE_TYPE_P(n, PM_CALL_NODE) && !PM_NODE_TYPE_P(n, PM_PARENTHESES_NODE) && bc_quiet(n);
}
/* Whether nothing can change the value of n. */
static int bc_literal(const pm_node_t *n) {
  switch (PM_NODE_TYPE(n)) {
  case PM_INTEGER_NODE: case PM_FLOAT_NODE: case PM_SELF_NODE: case PM_NIL_NODE: case PM_TRUE_NODE: case PM_FALSE_NODE:
  case PM_SYMBOL_NODE: case PM_STRING_NODE: return 1;
  default: return 0;
  }
}

/* `a, @b = x, y` and `a, b = x`, with names of local and instance variables only. */
static int bc_multi(FxBc *b, const pm_multi_write_node_t *w, int dst) {
  const pm_node_t *n = (const pm_node_t *)w;
  const int nl = (int)w->lefts.size, mark = b->nt;
  int ok = nl <= 16 && !w->rights.size && (!w->rest || PM_NODE_TYPE_P(w->rest, PM_IMPLICIT_REST_NODE));
  for (int i = 0; ok && i < nl; i++) {
    const pm_node_t *t = w->lefts.nodes[i];
    const pm_local_variable_target_node_t *l = (const pm_local_variable_target_node_t *)t;
    if (PM_NODE_TYPE_P(t, PM_LOCAL_VARIABLE_TARGET_NODE)) ok = l->depth <= 255 && bc_slot(b, l->name, l->depth) >= 0;
    else ok = PM_NODE_TYPE_P(t, PM_INSTANCE_VARIABLE_TARGET_NODE);
  }
  const pm_node_list_t *e = PM_NODE_TYPE_P(w->value, PM_ARRAY_NODE) ? &((const pm_array_node_t *)w->value)->elements : NULL;
  const int m = e ? (int)e->size : nl;
  ok = ok && m <= 32;
  for (int i = 0; ok && e && i < m; i++) ok = !PM_NODE_TYPE_P(e->nodes[i], PM_SPLAT_NODE);
  if (!ok) return bc_eval(b, n, dst);
  int out = dst == BC_VOID ? 0 : bc_temp(b);   /* (dst can be one of the names) */
  const int base = b->nt;
  if (e) {
    for (int i = 0; i < m; i++) {
      const int t = bc_temp(b), top = b->nt;
      bc_expr(b, e->nodes[i], t);
      b->nt = top;
    }
    if (dst != BC_VOID) bc_emit_x(b, BC_ARRAY, out, base, m, w->value);
  } else {
    if (dst == BC_VOID) out = bc_temp(b);
    bc_expr(b, w->value, out);
    b->nt = base;
    for (int i = 0; i < m; i++) bc_temp(b);
    if (m) bc_emit_x(b, BC_UNPACK, BC_TEMP(base), out, m, n);
  }
  for (int i = 0; i < nl; i++) {
    const pm_node_t *t = w->lefts.nodes[i];
    const int from = i < m ? BC_TEMP(base + i) : bc_const(b, sp_box_nil());
    if (PM_NODE_TYPE_P(t, PM_INSTANCE_VARIABLE_TARGET_NODE)) {
      const int at = bc_emit(b, BC_IVSET, 0, from, 0, t);
      b->in[at].name = ((const pm_instance_variable_target_node_t *)t)->name;
      continue;
    }
    const pm_local_variable_target_node_t *l = (const pm_local_variable_target_node_t *)t;
    const int s = bc_slot(b, l->name, l->depth);
    if (!l->depth) {
      bc_put(b, from, BC_LOCAL(s));
    } else {
      const int at = bc_emit(b, BC_SETUP, 0, from, s, t);
      b->in[at].x = (uint8_t)l->depth;
      b->in[at].name = l->name;
    }
  }
  b->nt = mark;
  if (dst == BC_VOID) return 0;
  if (dst == BC_ANY) return bc_temp(b);   /* (out) */
  return bc_put(b, out, dst);
}

/* The value of n, which stays while then runs. */
static int bc_held(FxBc *b, const pm_node_t *n, const pm_node_t *then) {
  int r = bc_expr(b, n, BC_ANY);
  if ((r & 3) == 0 && !bc_quiet(then)) r = bc_put(b, r, bc_temp(b));
  return r;
}

static int bc_stmts(FxBc *b, const pm_statements_node_t *s, int dst) {
  if (!s || !s->body.size) return dst == BC_VOID ? 0 : bc_put(b, bc_const(b, sp_box_nil()), dst);
  for (size_t i = 0; i + 1 < s->body.size; i++) {
    const int mark = b->nt;
    bc_expr(b, s->body.nodes[i], BC_VOID);
    b->nt = mark;
  }
  return bc_expr(b, s->body.nodes[s->body.size - 1], dst);
}

/* The first of two temporaries that are free at an operator, plus 1, or 0: compiled code calls a method of the program for
   it from there. */
static int bc_spare(FxBc *b, const pm_node_t *n, int l, int r, int d) {
  int t = b->nt;
  if ((l & 3) == 1 && l >> 2 >= t) t = (l >> 2) + 1;
  if ((r & 3) == 1 && r >> 2 >= t) t = (r >> 2) + 1;
  if ((d & 3) == 1 && d >> 2 >= t) t = (d >> 2) + 1;
  if (t > 40 || !PM_NODE_TYPE_P(n, PM_CALL_NODE)) return 0;
  if (t + 2 > b->maxt) b->maxt = t + 2;
  return t + 1;
}

/* Jumps to the place of chain when the truth of n is want, and goes on when not. */
static void bc_cond(FxBc *b, const pm_node_t *n, int want, int *chain) {
  const int mark = b->nt;
  switch (PM_NODE_TYPE(n)) {
  case PM_PARENTHESES_NODE: {
    const pm_node_t *p = ((const pm_parentheses_node_t *)n)->body;
    if (p && PM_NODE_TYPE_P(p, PM_STATEMENTS_NODE) && ((const pm_statements_node_t *)p)->body.size == 1) {
      bc_cond(b, ((const pm_statements_node_t *)p)->body.nodes[0], want, chain);
      return;
    }
    break;
  }
  case PM_AND_NODE: case PM_OR_NODE: {
    const int is_or = PM_NODE_TYPE_P(n, PM_OR_NODE);
    const pm_node_t *l = is_or ? ((const pm_or_node_t *)n)->left : ((const pm_and_node_t *)n)->left;
    const pm_node_t *r = is_or ? ((const pm_or_node_t *)n)->right : ((const pm_and_node_t *)n)->right;
    if (want == is_or) {
      bc_cond(b, l, want, chain);
      bc_cond(b, r, want, chain);
    } else {
      int skip = -1;
      bc_cond(b, l, !want, &skip);
      bc_cond(b, r, want, chain);
      bc_here(b, skip);
    }
    return;
  }
  case PM_CALL_NODE: {
    const pm_call_node_t *c = (const pm_call_node_t *)n;
    const int op = bc_call_of(n)->op;
    if (op < FX_OP_LT || op > FX_OP_NE) break;
    int l = bc_held(b, c->receiver, c->arguments->arguments.nodes[0]);
    int r = bc_expr(b, c->arguments->arguments.nodes[0], BC_ANY);
    int at = bc_emit(b, BC_JLT + (op - FX_OP_LT), bc_spare(b, n, l, r, 0), l, r, n);
    b->in[at].x = (uint8_t)want;
    bc_jump(b, at, chain);
    b->nt = mark;
    return;
  }
  default: break;
  }
  int r = bc_expr(b, n, BC_ANY);
  bc_jump(b, bc_emit(b, want ? BC_JT : BC_JF, 0, r, 0, n), chain);
  b->nt = mark;
}

static int bc_if(FxBc *b, const pm_node_t *pred, const pm_statements_node_t *yes, const pm_node_t *no, int sense, int dst) {
  int other = -1, end = -1;
  if (dst == BC_ANY) dst = bc_temp(b);
  bc_cond(b, pred, !sense, &other);
  bc_stmts(b, yes, dst);
  if (dst == BC_VOID && !no) { bc_here(b, other); return 0; }
  bc_jump(b, bc_emit(b, BC_JMP, 0, 0, 0, NULL), &end);
  bc_here(b, other);
  if (!no) bc_put(b, bc_const(b, sp_box_nil()), dst);
  else if (PM_NODE_TYPE_P(no, PM_ELSE_NODE)) bc_stmts(b, ((const pm_else_node_t *)no)->statements, dst);
  else bc_expr(b, no, dst);
  bc_here(b, end);
  return dst < 0 ? 0 : dst;
}

static int bc_while(FxBc *b, const pm_node_t *n, const pm_node_t *pred, const pm_statements_node_t *body, int until, int dst) {
  if (PM_NODE_FLAG_P(n, PM_LOOP_FLAGS_BEGIN_MODIFIER)) return bc_eval(b, n, dst);
  if (dst == BC_ANY) dst = bc_temp(b);
  const int mark = b->nt;
  FxBcLoop lp = { b->loop, -1, -1, dst };
  int out = -1, head = -1, top;
  bc_jump(b, bc_emit(b, BC_JMP, 0, 0, 0, NULL), &head);
  /* the test is at the end, so that a run of the body takes one jump */
  top = b->n;
  b->loop = &lp;
  bc_stmts(b, body, BC_VOID);
  b->nt = mark;
  bc_here(b, lp.next);
  bc_here(b, head);
  bc_emit(b, BC_LOOP, 0, 0, 0, pred);
  /* (a break in the test itself is not translated) */
  bc_cond(b, pred, !until, &out);
  while (out >= 0) { int next = b->in[out].j; b->in[out].j = top; out = next; }
  b->loop = lp.up;
  if (dst != BC_VOID) bc_put(b, bc_const(b, sp_box_nil()), dst);
  bc_here(b, lp.brk);
  return dst < 0 ? 0 : dst;
}

static int bc_binary(FxBc *b, int op, int l, int r, int d, const pm_node_t *n, uint32_t name) {
  int at = bc_emit(b, op == FX_OP_AREF ? BC_AREF : BC_ADD + (op - FX_OP_ADD), d, l, r, n);
  b->in[at].name = name;
  b->in[at].x = (uint8_t)bc_spare(b, n, l, r, d);
  return d;
}

static int bc_args_plain(const pm_arguments_node_t *a, size_t n) { return a && a->arguments.size == n; }

/* The arguments go to the temporaries that follow. */
static void bc_args(FxBc *b, const pm_arguments_node_t *a, int argc) {
  for (int i = 0; i < argc; i++) {
    const int t = bc_temp(b), mark = b->nt;
    bc_expr(b, a->arguments.nodes[i], t);
    b->nt = mark;
  }
}

/* The arguments of a call with plain keywords, whose values follow the others (fx_call_kw), after gap free slots.
   Answers the count. */
static int bc_args_kw(FxBc *b, const pm_arguments_node_t *a, int gap) {
  const int npos = (int)a->arguments.size - 1;
  const pm_keyword_hash_node_t *k = (const pm_keyword_hash_node_t *)a->arguments.nodes[npos];
  bc_args(b, a, npos);
  while (gap-- > 0) bc_temp(b);
  for (int i = 0; i < (int)k->elements.size; i++) {
    const int t = bc_temp(b), mark = b->nt;
    bc_expr(b, fx_kw_value(k, i), t);
    b->nt = mark;
  }
  return npos + (int)k->elements.size;
}

/* expr of the block `&expr` of a call, or NULL. */
static inline const pm_node_t *bc_block_value(const pm_node_t *block) {
  return block && PM_NODE_TYPE_P(block, PM_BLOCK_ARGUMENT_NODE) ? ((const pm_block_argument_node_t *)block)->expression : NULL;
}

static inline const pm_node_list_t *bc_hash_elements(const pm_node_t *n) {
  return PM_NODE_TYPE_P(n, PM_HASH_NODE) ? &((const pm_hash_node_t *)n)->elements : &((const pm_keyword_hash_node_t *)n)->elements;
}

/* A Hash literal, or the keywords of a call in one: the pairs before the first `**h` go into it at once, the others one by one. */
static int bc_hash(FxBc *b, const pm_node_t *n, int dst) {
  const pm_node_list_t *e = bc_hash_elements(n);
  const int size = (int)e->size, mark = b->nt;
  int plain = 0, named = 1;   /* named: the keys are Symbols and Strings, which are constants */
  if (size > 32) return bc_eval(b, n, dst);
  for (; plain < size && PM_NODE_TYPE_P(e->nodes[plain], PM_ASSOC_NODE); plain++) {
    const pm_node_t *k = ((const pm_assoc_node_t *)e->nodes[plain])->key;
    if (!PM_NODE_TYPE_P(k, PM_SYMBOL_NODE) && !(PM_NODE_TYPE_P(k, PM_STRING_NODE) && !fx_lit_binary(k))) named = 0;
  }
  for (int i = plain; i < size; i++)
    if (PM_NODE_TYPE_P(e->nodes[i], PM_ASSOC_SPLAT_NODE) && !((const pm_assoc_splat_node_t *)e->nodes[i])->value) return bc_eval(b, n, dst);
  const int base = b->nt;
  for (int i = 0; i < plain; i++) {
    const pm_assoc_node_t *a = (const pm_assoc_node_t *)e->nodes[i];
    if (!named) {
      const int k = bc_temp(b), m = b->nt;
      bc_expr(b, a->key, k);
      b->nt = m;
    }
    const int v = bc_temp(b), m = b->nt;
    bc_expr(b, fx_assoc_value(a), v);
    b->nt = m;
  }
  const int keys = b->nk;
  for (int i = 0; named && i < plain; i++) {
    const pm_node_t *k = ((const pm_assoc_node_t *)e->nodes[i])->key;
    const pm_string_t *s = &((const pm_string_node_t *)k)->unescaped;
    bc_const_next(b, PM_NODE_TYPE_P(k, PM_SYMBOL_NODE) ? fx_eval(b->f, k) : fx_frozen_literal(pm_string_source(s), pm_string_length(s)));
  }
  b->nt = mark;
  const int h = plain < size ? bc_temp(b) : bc_out(b, dst), at = bc_emit(b, BC_HASH, h, base, keys, n);
  b->in[at].x = (uint8_t)plain;
  b->in[at].j = named;
  if (plain == size) return h;
  const int held = b->nt;
  for (int i = plain; i < size; i++) {
    const int splat = PM_NODE_TYPE_P(e->nodes[i], PM_ASSOC_SPLAT_NODE), k = bc_temp(b), m = b->nt;
    const pm_assoc_node_t *a = (const pm_assoc_node_t *)e->nodes[i];
    bc_expr(b, splat ? ((const pm_assoc_splat_node_t *)e->nodes[i])->value : a->key, k);
    b->nt = m;
    int v = k;
    if (!splat) bc_expr(b, fx_assoc_value(a), v = bc_temp(b));
    const int to = bc_emit(b, BC_HADD, h, k, v, n);
    b->in[to].x = (uint8_t)splat;
    b->nt = held;
  }
  if (dst < 0) return h;
  b->nt = mark;
  return bc_put(b, h, dst);
}

static inline const pm_node_list_t *bc_interp_parts(const pm_node_t *n) {
  return PM_NODE_TYPE_P(n, PM_INTERPOLATED_SYMBOL_NODE) ? &((const pm_interpolated_symbol_node_t *)n)->parts
                                                        : &((const pm_interpolated_string_node_t *)n)->parts;
}

/* "a#{b}" and :"a#{b}": each part that is no text of the literal gets a temporary, and becomes a String there at once. */
static int bc_interp(FxBc *b, const pm_node_t *n, int dst) {
  const pm_node_list_t *p = bc_interp_parts(n);
  int ok = p->size <= FX_INTERP_PARTS && !(PM_NODE_TYPE_P(n, PM_INTERPOLATED_STRING_NODE) && fx_lit_frozen_p(n, PM_INTERPOLATED_STRING_NODE_FLAGS_FROZEN));
  for (size_t i = 0; ok && i < p->size; i++) {
    const pm_node_t *a = p->nodes[i];
    ok = PM_NODE_TYPE_P(a, PM_STRING_NODE) ? !fx_lit_binary(a)
         : PM_NODE_TYPE_P(a, PM_EMBEDDED_STATEMENTS_NODE) || PM_NODE_TYPE_P(a, PM_EMBEDDED_VARIABLE_NODE) || PM_NODE_TYPE_P(a, PM_INTERPOLATED_STRING_NODE);
  }
  if (!ok) return bc_eval(b, n, dst);
  const int mark = b->nt, base = b->nt;
  for (size_t i = 0; i < p->size; i++) {
    const pm_node_t *a = p->nodes[i];
    if (PM_NODE_TYPE_P(a, PM_STRING_NODE)) continue;
    const int t = bc_temp(b), m = b->nt;
    if (PM_NODE_TYPE_P(a, PM_EMBEDDED_STATEMENTS_NODE)) bc_stmts(b, ((const pm_embedded_statements_node_t *)a)->statements, t);
    else bc_expr(b, PM_NODE_TYPE_P(a, PM_EMBEDDED_VARIABLE_NODE) ? ((const pm_embedded_variable_node_t *)a)->variable : a, t);
    b->nt = m;
    if (!PM_NODE_TYPE_P(a, PM_INTERPOLATED_STRING_NODE)) bc_emit(b, BC_TOS, t, 0, 0, a);
  }
  const int count = b->nt - base;
  b->nt = mark;
  const int d = bc_out(b, dst), at = bc_emit(b, BC_STRCAT, d, base, 0, n);
  b->in[at].x = (uint8_t)count;
  return d;
}

/* The values that the arguments of a call evaluate, into v, with their kinds: PM_ARGUMENTS_NODE is a plain one. Answers their
   count, or -1 for more than 60, or for a key whose hash the program can have, which is asked ahead of the next value. */
static int bc_gather_list(const pm_arguments_node_t *args, const pm_node_t **v, enum pm_node_type *kind) {
  const pm_node_list_t *a = &args->arguments;
  int n = 0, hashed = 0;
  for (size_t i = 0; i < a->size; i++) {
    const pm_node_t *x = a->nodes[i];
    if (n > 60) return -1;
    if (PM_NODE_TYPE_P(x, PM_SPLAT_NODE)) {
      if ((v[n] = ((const pm_splat_node_t *)x)->expression)) kind[n++] = PM_SPLAT_NODE;
    } else if (PM_NODE_TYPE_P(x, PM_KEYWORD_HASH_NODE)) {
      const pm_node_list_t *e = &((const pm_keyword_hash_node_t *)x)->elements;
      for (size_t j = 0; j < e->size; j++) {
        if (n > 60 || hashed) return -1;
        if (PM_NODE_TYPE_P(e->nodes[j], PM_ASSOC_SPLAT_NODE)) {
          if ((v[n] = ((const pm_assoc_splat_node_t *)e->nodes[j])->value)) kind[n++] = PM_ASSOC_SPLAT_NODE;
          continue;
        }
        const pm_assoc_node_t *p = (const pm_assoc_node_t *)e->nodes[j];
        if (!PM_NODE_TYPE_P(p->key, PM_SYMBOL_NODE)) {
          v[n] = p->key;
          kind[n++] = PM_ARGUMENTS_NODE;
          hashed = !bc_literal(p->key);
        }
        v[n] = fx_assoc_value(p);
        kind[n++] = PM_ARGUMENTS_NODE;
      }
    } else if (!PM_NODE_TYPE_P(x, PM_FORWARDING_ARGUMENTS_NODE)) {
      v[n] = x;
      kind[n++] = PM_ARGUMENTS_NODE;
    }
  }
  return n;
}

/* The arguments of the call c whose count is known at run time only, each in a temporary of its own (fx_gather takes them),
   then the one of `&block`. A splat takes the elements of its Array now, and a `**h` those of its Hash, when something after
   it can change them (after[i] is 2). When that only reads what to_a or to_hash of the value can change (1), a BC_TOS asks
   them now, and copies what the ones ahead have. Answers the count of the values. */
static int bc_gather_args(FxBc *b, const pm_node_t *c, const pm_arguments_node_t *args, const pm_node_t *block) {
  const pm_node_t *v[64];
  enum pm_node_type kind[64];
  uint8_t after[64];
  const int n = bc_gather_list(args, v, kind), base = b->nt;
  int later = !block || bc_literal(block) ? 0 : bc_still(b, block) ? 1 : 2;
  for (int i = n - 1; i >= 0; i--) {
    const int own = !bc_still(b, v[i]) ? 2 : kind[i] != PM_ARGUMENTS_NODE || !bc_literal(v[i]);
    after[i] = (uint8_t)later;
    if (own > later) later = own;
  }
  for (int i = 0; i < n; i++) {
    const int t = bc_temp(b), m = b->nt, splat = kind[i] == PM_SPLAT_NODE;
    if (kind[i] != PM_ARGUMENTS_NODE && after[i] == 2) {
      const int x = bc_temp(b), at = bc_emit(b, splat ? BC_ARRAY : BC_HASH, t, 0, 0, c);
      if (splat) b->in[at].x = BC_LIST;
      bc_expr(b, v[i], x);
      bc_emit_x(b, splat ? BC_SPREAD : BC_HADD, t, x, 1, c);
    } else {
      bc_expr(b, v[i], t);
      if (kind[i] != PM_ARGUMENTS_NODE && after[i]) bc_emit_x(b, BC_TOS, t, i, splat ? BC_LIST : BC_PAIRS, c);
    }
    b->nt = m;
  }
  return b->nt - base;
}

static int bc_case(FxBc *b, const pm_case_node_t *c, int dst) {
  for (size_t i = 0; i < c->conditions.size; i++) {
    const pm_when_node_t *w = (const pm_when_node_t *)c->conditions.nodes[i];
    for (size_t j = 0; j < w->conditions.size; j++)
      if (PM_NODE_TYPE_P(w->conditions.nodes[j], PM_SPLAT_NODE)) return bc_eval(b, (const pm_node_t *)c, dst);
  }
  if (dst == BC_ANY) dst = bc_temp(b);
  const int mark = b->nt;
  int end = -1, subject = 0;
  /* (a body can write to dst and to the locals, so the subject has a place of its own) */
  if (c->predicate) { subject = bc_temp(b); bc_expr(b, c->predicate, subject); }
  const int held = b->nt;
  for (size_t i = 0; i < c->conditions.size; i++) {
    const pm_when_node_t *w = (const pm_when_node_t *)c->conditions.nodes[i];
    int body = -1, next = -1;
    for (size_t j = 0; j < w->conditions.size; j++) {
      const pm_node_t *cn = w->conditions.nodes[j];
      if (c->predicate) {
        int v = bc_expr(b, cn, BC_ANY);
        bc_jump(b, bc_emit(b, BC_WHEN, subject, v, 0, cn), &body);
      } else {
        bc_cond(b, cn, 1, &body);
      }
      b->nt = held;
    }
    bc_jump(b, bc_emit(b, BC_JMP, 0, 0, 0, NULL), &next);
    bc_here(b, body);
    bc_stmts(b, w->statements, dst);
    b->nt = held;
    bc_jump(b, bc_emit(b, BC_JMP, 0, 0, 0, NULL), &end);
    bc_here(b, next);
  }
  b->nt = mark;
  if (c->else_clause) bc_stmts(b, c->else_clause->statements, dst);
  else if (dst != BC_VOID) bc_put(b, bc_const(b, sp_box_nil()), dst);
  bc_here(b, end);
  return dst < 0 ? 0 : dst;
}

/* a ||= v and a &&= v of a local or an instance variable */
static int bc_or_write(FxBc *b, const pm_node_t *n, pm_constant_id_t name, int64_t depth, const pm_node_t *value, int is_or, int dst) {
  const int s = depth < 0 ? 0 : bc_slot(b, name, (uint32_t)depth);
  if (s < 0 || depth > 255) return bc_eval(b, n, dst);
  int end = -1, t = depth ? bc_temp(b) : BC_LOCAL(s), at;
  if (depth) {
    at = bc_emit(b, depth < 0 ? BC_IVGET : BC_GETUP, t, 0, s, n);
    b->in[at].x = depth < 0 ? 0 : (uint8_t)depth;
    b->in[at].name = name;
  }
  bc_jump(b, bc_emit(b, is_or ? BC_JT : BC_JF, 0, t, 0, n), &end);
  bc_expr(b, value, t);
  if (depth) {
    at = bc_emit(b, depth < 0 ? BC_IVSET : BC_SETUP, 0, t, s, n);
    b->in[at].x = depth < 0 ? 0 : (uint8_t)depth;
    b->in[at].name = name;
  }
  bc_here(b, end);
  return dst == BC_VOID ? 0 : bc_put(b, t, dst);
}

static int bc_index_or_write(FxBc *b, const pm_node_t *n, const pm_node_t *recv, const pm_arguments_node_t *a, const pm_node_t *value,
                             int is_or, int dst) {
  if (!recv || !bc_args_plain(a, 1) || PM_NODE_TYPE_P(a->arguments.nodes[0], PM_SPLAT_NODE) ||
      PM_NODE_TYPE_P(a->arguments.nodes[0], PM_KEYWORD_HASH_NODE)) return bc_eval(b, n, dst);
  int end = -1;
  const int l = bc_temp(b), i = bc_temp(b), t = bc_temp(b);
  bc_expr(b, recv, l);
  bc_expr(b, a->arguments.nodes[0], i);
  bc_binary(b, FX_OP_AREF, l, i, t, n, 0);
  bc_jump(b, bc_emit(b, is_or ? BC_JT : BC_JF, 0, t, 0, n), &end);
  bc_expr(b, value, t);
  bc_emit(b, BC_ASET, l, i, t, n);
  bc_here(b, end);
  return dst == BC_VOID ? 0 : bc_put(b, t, dst);
}

static int bc_expr(FxBc *b, const pm_node_t *n, int dst) {
  const int mark = b->nt;
  switch (PM_NODE_TYPE(n)) {
  case PM_STATEMENTS_NODE: return bc_stmts(b, (const pm_statements_node_t *)n, dst);
  case PM_PARENTHESES_NODE: {
    const pm_node_t *p = ((const pm_parentheses_node_t *)n)->body;
    return p ? bc_expr(b, p, dst) : bc_put(b, bc_const(b, sp_box_nil()), dst);
  }
  case PM_INTEGER_NODE: {
    const pm_integer_t *iv = &((const pm_integer_node_t *)n)->value;
    if (iv->values) return bc_eval(b, n, dst);
    return bc_put(b, bc_const(b, sp_box_int(iv->negative ? -(sp_int)iv->value : (sp_int)iv->value)), dst);
  }
  case PM_FLOAT_NODE: return bc_put(b, bc_const(b, sp_box_float(((const pm_float_node_t *)n)->value)), dst);
  case PM_NIL_NODE: return bc_put(b, bc_const(b, sp_box_nil()), dst);
  case PM_TRUE_NODE: return bc_put(b, bc_const(b, sp_box_bool(1)), dst);
  case PM_FALSE_NODE: return bc_put(b, bc_const(b, sp_box_bool(0)), dst);
  case PM_SYMBOL_NODE: return bc_put(b, bc_const(b, fx_eval(b->f, n)), dst);
  case PM_CONSTANT_READ_NODE: { int d = bc_out(b, dst); bc_emit(b, BC_CONSTANT, d, 0, 0, n); return d; }
  case PM_CONSTANT_PATH_NODE: { bc_walked(b, n); int d = bc_out(b, dst); bc_emit(b, BC_CPATH, d, 0, 0, n); return d; }
  case PM_CASE_NODE: return bc_case(b, (const pm_case_node_t *)n, dst);
  case PM_LOCAL_VARIABLE_OR_WRITE_NODE: {
    const pm_local_variable_or_write_node_t *w = (const pm_local_variable_or_write_node_t *)n;
    return bc_or_write(b, n, w->name, w->depth, w->value, 1, dst);
  }
  case PM_LOCAL_VARIABLE_AND_WRITE_NODE: {
    const pm_local_variable_and_write_node_t *w = (const pm_local_variable_and_write_node_t *)n;
    return bc_or_write(b, n, w->name, w->depth, w->value, 0, dst);
  }
  case PM_INSTANCE_VARIABLE_OR_WRITE_NODE: {
    const pm_instance_variable_or_write_node_t *w = (const pm_instance_variable_or_write_node_t *)n;
    return bc_or_write(b, n, w->name, -1, w->value, 1, dst);
  }
  case PM_INSTANCE_VARIABLE_AND_WRITE_NODE: {
    const pm_instance_variable_and_write_node_t *w = (const pm_instance_variable_and_write_node_t *)n;
    return bc_or_write(b, n, w->name, -1, w->value, 0, dst);
  }
  case PM_INDEX_OR_WRITE_NODE: {
    const pm_index_or_write_node_t *w = (const pm_index_or_write_node_t *)n;
    return w->block ? bc_eval(b, n, dst) : bc_index_or_write(b, n, w->receiver, w->arguments, w->value, 1, dst);
  }
  case PM_INDEX_AND_WRITE_NODE: {
    const pm_index_and_write_node_t *w = (const pm_index_and_write_node_t *)n;
    return w->block ? bc_eval(b, n, dst) : bc_index_or_write(b, n, w->receiver, w->arguments, w->value, 0, dst);
  }
  case PM_ARRAY_NODE: {
    const pm_node_list_t *e = &((const pm_array_node_t *)n)->elements;
    if (e->size > 32) return bc_eval(b, n, dst);
    size_t plain = 0;   /* the elements before the first splat */
    while (plain < e->size && !PM_NODE_TYPE_P(e->nodes[plain], PM_SPLAT_NODE)) plain++;
    for (size_t i = plain; i < e->size; i++)
      if (PM_NODE_TYPE_P(e->nodes[i], PM_SPLAT_NODE) && !((const pm_splat_node_t *)e->nodes[i])->expression) return bc_eval(b, n, dst);
    const int base = b->nt;
    for (size_t i = 0; i < plain; i++) {
      const int t = bc_temp(b), m = b->nt;
      bc_expr(b, e->nodes[i], t);
      b->nt = m;
    }
    b->nt = mark;
    if (plain < e->size) {   /* then the Array gets the others one by one, as in fx_array */
      const int a = bc_temp(b), at = bc_emit(b, BC_ARRAY, a, base, 0, n);
      b->in[at].x = plain ? (uint8_t)plain : BC_LIST;
      for (size_t i = plain; i < e->size; i++) {
        const int splat = PM_NODE_TYPE_P(e->nodes[i], PM_SPLAT_NODE), t = bc_temp(b);
        bc_expr(b, splat ? ((const pm_splat_node_t *)e->nodes[i])->expression : e->nodes[i], t);
        const int to = bc_emit(b, BC_SPREAD, a, t, 0, n);
        b->in[to].x = (uint8_t)splat;
        b->nt = mark + 1;
      }
      if (dst < 0) return a;
      b->nt = mark;
      return bc_put(b, a, dst);
    }
    int d = bc_out(b, dst), at = bc_emit(b, BC_ARRAY, d, base, 0, n);
    b->in[at].x = (uint8_t)e->size;
    return d;
  }
  case PM_HASH_NODE: case PM_KEYWORD_HASH_NODE: return bc_hash(b, n, dst);
  case PM_INTERPOLATED_STRING_NODE: case PM_INTERPOLATED_SYMBOL_NODE: return bc_interp(b, n, dst);
  case PM_YIELD_NODE: {
    const pm_arguments_node_t *a = ((const pm_yield_node_t *)n)->arguments;
    const int argc = a ? (int)a->arguments.size : 0;
    if (argc > 32 || fx_args_dynamic(a) || fx_yields_kw(a)) return bc_eval(b, n, dst);
    const int base = b->nt;
    bc_args(b, a, argc);
    b->nt = mark;
    int d = bc_out(b, dst), at = bc_emit(b, BC_YIELD, d, base, 0, n);
    b->in[at].x = (uint8_t)argc;
    return d;
  }
  case PM_SUPER_NODE: {
    const pm_super_node_t *u = (const pm_super_node_t *)n;
    const int argc = u->arguments ? (int)u->arguments->arguments.size : 0;
    if (u->block || argc > 32 || fx_args_dynamic(u->arguments) || !b->f->method) return bc_eval(b, n, dst);
    const pm_node_t *last = argc ? u->arguments->arguments.nodes[argc - 1] : NULL;
    const int base = b->nt, nkw = last && PM_NODE_TYPE_P(last, PM_KEYWORD_HASH_NODE) && fx_kw_flat((const pm_keyword_hash_node_t *)last)
                                  ? (int)((const pm_keyword_hash_node_t *)last)->elements.size : 0;
    if (nkw) bc_args_kw(b, u->arguments, 1);
    else bc_args(b, u->arguments, argc);
    b->nt = mark;
    const int d = bc_out(b, dst), at = bc_emit(b, BC_SUPER, d, base, nkw, n);
    b->in[at].x = (uint8_t)(nkw ? argc - 1 : argc);
    return d;
  }
  case PM_FORWARDING_SUPER_NODE: {
    /* the parameters of the def, when each has a slot of its own (fx_super_values) */
    const FxMethod *m = b->f->method;
    const pm_def_node_t *def = m && m->kind == FX_M_DEF ? fx_def_node(m->def) : NULL;
    if (((const pm_forwarding_super_node_t *)n)->block || b->kind != FX_BC_DEF || !def || &def->locals != b->f->names)
      return bc_eval(b, n, dst);
    const FxShape *sh = def->parameters ? fx_shape_of(def->parameters, &def->locals) : NULL;
    const int argc = sh ? (int)(sh->npre + sh->nopt + sh->npost) : 0, nkw = sh ? (int)sh->nkw : 0, base = b->nt;
    int flat = !sh || (!sh->any && sh->kwrest == FX_NO_SLOT && argc + nkw <= 32 && nkw <= FX_KW_MAX);
    for (int i = 0; flat && i < argc + nkw; i++) flat = sh->p[i].slot != FX_NO_SLOT;
    if (!flat) return bc_eval(b, n, dst);
    for (int i = 0; i < argc + nkw; i++) {
      if (i == argc) bc_temp(b);
      bc_put(b, BC_LOCAL((int)sh->p[i].slot), bc_temp(b));
    }
    b->nt = mark;
    const int d = bc_out(b, dst), at = bc_emit(b, BC_SUPER, d, base, nkw, n);
    b->in[at].x = (uint8_t)argc;
    return d;
  }
  case PM_STRING_NODE: {
    if (fx_lit_binary(n)) return bc_eval(b, n, dst);
    const int d = bc_out(b, dst), at = bc_emit(b, BC_STRING, d, 0, 0, n);
    b->in[at].x = fx_lit_frozen_p(n, PM_STRING_FLAGS_FROZEN) != 0;
    return d;
  }
  case PM_REGULAR_EXPRESSION_NODE: { const int d = bc_out(b, dst); bc_emit(b, BC_REGEXP, d, 0, 0, n); return d; }
  case PM_SELF_NODE: { int d = bc_out(b, dst); bc_emit(b, BC_SELF, d, 0, 0, n); return d; }
  case PM_LOCAL_VARIABLE_READ_NODE: {
    const pm_local_variable_read_node_t *r = (const pm_local_variable_read_node_t *)n;
    const int s = bc_slot(b, r->name, r->depth);
    if (s < 0 || r->depth > 255) return bc_eval(b, n, dst);
    if (!r->depth) return bc_put(b, BC_LOCAL(s), dst);
    int d = bc_out(b, dst), at = bc_emit(b, BC_GETUP, d, 0, s, n);
    b->in[at].x = (uint8_t)r->depth;
    b->in[at].name = r->name;
    return d;
  }
  case PM_LOCAL_VARIABLE_WRITE_NODE: {
    const pm_local_variable_write_node_t *w = (const pm_local_variable_write_node_t *)n;
    const int s = bc_slot(b, w->name, w->depth);
    if (s < 0 || w->depth > 255) return bc_eval(b, n, dst);
    if (!w->depth) {
      bc_expr(b, w->value, BC_LOCAL(s));
      /* `list = []`: most methods fill it, and few keep it */
      if (PM_NODE_TYPE_P(w->value, PM_ARRAY_NODE) && b->in[b->n - 1].op == BC_ARRAY && !b->in[b->n - 1].x)
        b->in[b->n - 1].x = BC_LIST;
      b->nt = mark;
      return bc_put(b, BC_LOCAL(s), dst);
    }
    int r = bc_expr(b, w->value, dst == BC_VOID ? BC_ANY : dst), at = bc_emit(b, BC_SETUP, 0, r, s, n);
    b->in[at].x = (uint8_t)w->depth;
    b->in[at].name = w->name;
    return r;
  }
  case PM_MULTI_WRITE_NODE: return bc_multi(b, (const pm_multi_write_node_t *)n, dst);
  case PM_LOCAL_VARIABLE_OPERATOR_WRITE_NODE: {
    const pm_local_variable_operator_write_node_t *w = (const pm_local_variable_operator_write_node_t *)n;
    const int s = bc_slot(b, w->name, w->depth), op = fx_op_of(&fx_side(n)->local_op, w->binary_operator);
    if (s < 0 || w->depth > 255 || op >= FX_OP_AREF) return bc_eval(b, n, dst);
    int l = BC_LOCAL(s);
    if (w->depth) {
      l = bc_temp(b);
      int at = bc_emit(b, BC_GETUP, l, 0, s, n);
      b->in[at].x = (uint8_t)w->depth;
      b->in[at].name = w->name;
    } else if (!bc_quiet(w->value)) {
      l = bc_put(b, l, bc_temp(b));
    }
    int r = bc_expr(b, w->value, BC_ANY);
    b->nt = mark;
    if (!w->depth) {
      bc_binary(b, op, l, r, BC_LOCAL(s), n, w->binary_operator);
      return bc_put(b, BC_LOCAL(s), dst);
    }
    int d = bc_binary(b, op, l, r, bc_out(b, dst), n, w->binary_operator), at = bc_emit(b, BC_SETUP, 0, d, s, n);
    b->in[at].x = (uint8_t)w->depth;
    b->in[at].name = w->name;
    return d;
  }
  case PM_INSTANCE_VARIABLE_READ_NODE: {
    int d = bc_out(b, dst), at = bc_emit(b, BC_IVGET, d, 0, 0, n);
    b->in[at].name = ((const pm_instance_variable_read_node_t *)n)->name;
    return d;
  }
  case PM_DEFINED_NODE: {
    const pm_node_t *v = ((const pm_defined_node_t *)n)->value;
    if (!PM_NODE_TYPE_P(v, PM_INSTANCE_VARIABLE_READ_NODE)) return bc_eval(b, n, dst);
    int d = bc_out(b, dst), at = bc_emit(b, BC_DEFIV, d, 0, 0, n);
    b->in[at].name = ((const pm_instance_variable_read_node_t *)v)->name;
    return d;
  }
  case PM_INSTANCE_VARIABLE_WRITE_NODE: {
    int r = bc_expr(b, ((const pm_instance_variable_write_node_t *)n)->value, dst == BC_VOID ? BC_ANY : dst);
    int at = bc_emit(b, BC_IVSET, 0, r, 0, n);
    b->in[at].name = ((const pm_instance_variable_write_node_t *)n)->name;
    return r;
  }
  case PM_INSTANCE_VARIABLE_OPERATOR_WRITE_NODE: {
    const pm_instance_variable_operator_write_node_t *w = (const pm_instance_variable_operator_write_node_t *)n;
    const int op = fx_op_of(&fx_side(n)->ivar_op, w->binary_operator);
    if (op >= FX_OP_AREF) return bc_eval(b, n, dst);
    int l = bc_temp(b);
    { int g = bc_emit(b, BC_IVGET, l, 0, 0, n); b->in[g].name = w->name; }
    int r = bc_expr(b, w->value, BC_ANY);
    b->nt = mark;
    int d = bc_binary(b, op, l, r, bc_out(b, dst), n, w->binary_operator), at = bc_emit(b, BC_IVSET, 0, d, 0, n);
    b->in[at].name = w->name;
    return d;
  }
  case PM_INDEX_OPERATOR_WRITE_NODE: {
    const pm_index_operator_write_node_t *w = (const pm_index_operator_write_node_t *)n;
    const int op = fx_op_of(&fx_side(n)->index_op, w->binary_operator);
    if (w->block || !bc_args_plain(w->arguments, 1) || !bc_quiet(w->arguments->arguments.nodes[0]) || !bc_quiet(w->receiver) ||
        op >= FX_OP_AREF) return bc_eval(b, n, dst);
    /* ([] and the operator can be the program's, and write the locals through a Proc) */
    int l = bc_expr(b, w->receiver, BC_ANY);
    if ((l & 3) == 0) l = bc_put(b, l, bc_temp(b));
    int i = bc_expr(b, w->arguments->arguments.nodes[0], BC_ANY);
    if ((i & 3) == 0) i = bc_put(b, i, bc_temp(b));
    const int t = bc_temp(b);
    bc_binary(b, FX_OP_AREF, l, i, t, n, w->binary_operator);
    int r = bc_expr(b, w->value, BC_ANY);
    bc_binary(b, op, t, r, t, n, w->binary_operator);
    bc_emit(b, BC_ASET, l, i, t, n);
    if (dst >= 0) return bc_put(b, t, dst);
    return t;
  }
  case PM_AND_NODE: case PM_OR_NODE: {
    const int is_or = PM_NODE_TYPE_P(n, PM_OR_NODE);
    const pm_node_t *l = is_or ? ((const pm_or_node_t *)n)->left : ((const pm_and_node_t *)n)->left;
    const pm_node_t *r = is_or ? ((const pm_or_node_t *)n)->right : ((const pm_and_node_t *)n)->right;
    int end = -1;
    if (dst == BC_VOID) {
      bc_cond(b, l, is_or, &end);
      bc_expr(b, r, BC_VOID);
      bc_here(b, end);
      return 0;
    }
    /* (the right side can read the local that the value goes to) */
    int t = bc_temp(b);
    bc_expr(b, l, t);
    bc_jump(b, bc_emit(b, is_or ? BC_JT : BC_JF, 0, t, 0, n), &end);
    bc_expr(b, r, t);
    bc_here(b, end);
    return bc_put(b, t, dst);
  }
  case PM_IF_NODE: {
    const pm_if_node_t *i = (const pm_if_node_t *)n;
    return bc_if(b, i->predicate, i->statements, i->subsequent, 1, dst);
  }
  case PM_UNLESS_NODE: {
    const pm_unless_node_t *u = (const pm_unless_node_t *)n;
    return bc_if(b, u->predicate, u->statements, (const pm_node_t *)u->else_clause, 0, dst);
  }
  case PM_WHILE_NODE: {
    const pm_while_node_t *w = (const pm_while_node_t *)n;
    return bc_while(b, n, w->predicate, w->statements, 0, dst);
  }
  case PM_UNTIL_NODE: {
    const pm_until_node_t *w = (const pm_until_node_t *)n;
    return bc_while(b, n, w->predicate, w->statements, 1, dst);
  }
  case PM_BREAK_NODE: case PM_NEXT_NODE: case PM_RETURN_NODE: {
    const pm_arguments_node_t *a = PM_NODE_TYPE_P(n, PM_BREAK_NODE)  ? ((const pm_break_node_t *)n)->arguments
                                   : PM_NODE_TYPE_P(n, PM_NEXT_NODE) ? ((const pm_next_node_t *)n)->arguments
                                                                     : ((const pm_return_node_t *)n)->arguments;
    const int ret = PM_NODE_TYPE_P(n, PM_RETURN_NODE) ? b->kind == FX_BC_DEF
                    : PM_NODE_TYPE_P(n, PM_NEXT_NODE) && !b->loop && b->kind == FX_BC_BLOCK;
    if (a && (a->arguments.size != 1 || PM_NODE_TYPE_P(a->arguments.nodes[0], PM_SPLAT_NODE) ||
              PM_NODE_TYPE_P(a->arguments.nodes[0], PM_KEYWORD_HASH_NODE))) return bc_eval(b, n, dst);
    const pm_node_t *v = a ? a->arguments.nodes[0] : NULL;
    if (ret) {
      bc_emit(b, BC_RET, 0, v ? bc_expr(b, v, BC_ANY) : bc_const(b, sp_box_nil()), 0, NULL);
    } else if (b->loop && !PM_NODE_TYPE_P(n, PM_RETURN_NODE)) {
      const int brk = PM_NODE_TYPE_P(n, PM_BREAK_NODE), to = brk ? b->loop->dst : BC_VOID;
      if (v) bc_expr(b, v, to);
      else if (to >= 0) bc_put(b, bc_const(b, sp_box_nil()), to);
      bc_jump(b, bc_emit(b, BC_JMP, 0, 0, 0, NULL), brk ? &b->loop->brk : &b->loop->next);
    } else {
      const int r = v ? bc_expr(b, v, BC_ANY) : bc_const(b, sp_box_nil());
      bc_emit_x(b, BC_LEAVE, 0, r, PM_NODE_TYPE_P(n, PM_RETURN_NODE)  ? FX_CTL_RETURN
                                   : PM_NODE_TYPE_P(n, PM_BREAK_NODE) ? FX_CTL_BREAK
                                                                      : FX_CTL_NEXT, n);
    }
    b->nt = mark;
    return dst >= 0 ? dst : bc_const(b, sp_box_nil());
  }
  case PM_CALL_NODE: {
    const pm_call_node_t *c = (const pm_call_node_t *)n;
    const FxCallCache *cc = bc_call_of(n);
    const int argc = c->arguments ? (int)c->arguments->arguments.size : 0;
    if (cc->op) {
      const pm_node_t *arg = c->arguments->arguments.nodes[0];
      int l = bc_held(b, c->receiver, arg), r = bc_expr(b, arg, BC_ANY);
      b->nt = mark;
      return bc_binary(b, cc->op, l, r, bc_out(b, dst), n, 0);
    }
    if (!cc->lean) {
      if (!cc->dyn && (cc->fwd || argc > 32)) return bc_eval(b, n, dst);
      if (cc->dyn) {
        const pm_node_t *v[64];
        enum pm_node_type kind[64];
        if (bc_gather_list(c->arguments, v, kind) < 0) return bc_eval(b, n, dst);
      }
      /* a block, keywords or &. : what fx_call_full does after the arguments. &. on nil is nil, with no
         arguments evaluated */
      const int base = bc_temp(b), m = b->nt;
      int nil = -1, end = -1;
      if (c->receiver) bc_expr(b, c->receiver, base);
      b->nt = m;
      if (PM_NODE_FLAG_P(n, PM_CALL_NODE_FLAGS_SAFE_NAVIGATION)) bc_jump(b, bc_emit(b, BC_JNIL, 0, base, 0, n), &nil);
      int given = argc;
      if (cc->dyn) {
        const pm_node_t *e = bc_block_value(c->block);
        given = bc_gather_args(b, n, c->arguments, e);
        if (e) bc_expr(b, e, bc_temp(b));
        b->nt = mark;
        const int d = bc_out(b, dst), at = bc_emit(b, BC_CALLV, d, base >> 2, given, n);
        b->in[at].x = e != NULL;
        if (nil < 0) return d;
        bc_jump(b, bc_emit(b, BC_JMP, 0, 0, 0, NULL), &end);
        bc_here(b, nil);
        bc_put(b, bc_const(b, sp_box_nil()), d);
        bc_here(b, end);
        return d;
      }
      if (cc->kwf) given = bc_args_kw(b, c->arguments, 0);
      else bc_args(b, c->arguments, argc);
      const pm_node_t *e = bc_block_value(c->block);
      if (e) bc_expr(b, e, bc_temp(b));   /* (after the arguments) */
      else if (c->block) (void)bc_temp(b);   /* (the holder of the Proc of a block literal, in compiled code) */
      b->nt = mark;
      const int d = bc_out(b, dst), at = bc_emit(b, BC_CALLB, d, base >> 2, 0, n);
      b->in[at].x = (uint8_t)given;
      if (nil < 0) return d;
      bc_jump(b, bc_emit(b, BC_JMP, 0, 0, 0, NULL), &end);
      bc_here(b, nil);
      bc_put(b, bc_const(b, sp_box_nil()), d);
      bc_here(b, end);
      return d;
    }
    const int assign = PM_NODE_FLAG_P(n, PM_CALL_NODE_FLAGS_ATTRIBUTE_WRITE) && c->receiver && argc;
    if (assign && argc == 2 && fx_sym(c->name) == fx_ops.aset) {
      const pm_node_t *i = c->arguments->arguments.nodes[0], *v = c->arguments->arguments.nodes[1];
      int l = bc_expr(b, c->receiver, BC_ANY);
      if ((l & 3) == 0 && !(bc_quiet(i) && bc_quiet(v))) l = bc_put(b, l, bc_temp(b));
      int ix = bc_held(b, i, v), r = bc_expr(b, v, BC_ANY);
      if (dst != BC_VOID && (r & 3) == 0) r = bc_put(b, r, bc_temp(b));   /* ([]= can write the local) */
      bc_emit(b, BC_ASET, l, ix, r, n);
      return bc_put(b, r, dst);
    }
    int base = bc_temp(b);
    int m2 = b->nt;
    if (c->receiver) bc_expr(b, c->receiver, base);
    b->nt = m2;   /* the arguments follow the receiver */
    for (int i = 0; i < argc; i++) {
      int t = bc_temp(b);
      m2 = b->nt;
      bc_expr(b, c->arguments->arguments.nodes[i], t);
      b->nt = m2;
    }
    b->nt = mark;
    int d = assign ? base : bc_out(b, dst), at = bc_emit(b, BC_CALL, d, base >> 2, 0, n);
    b->in[at].x = (uint8_t)argc;
    /* `obj.x = v` answers v, whatever x= returns */
    return !assign ? d : dst == BC_VOID ? 0 : bc_put(b, base + argc * 4, bc_out(b, dst));
  }
  default: return bc_eval(b, n, dst);
  }
}

static FxCode *fx_bc_make(FxFrame *f, const pm_node_t *n, int kind) {
  FxBc b = { .f = f, .kind = kind };
  if (!fx_ops.ready) fx_ops_init();
  int traces = 0;
  pm_visit_node(n, bc_trace_visit, &traces);
  if (traces) return NULL;
  fx_bc_busy++;
  int r = bc_expr(&b, n, BC_ANY);
  fx_bc_busy--;
  bc_emit(&b, BC_RET, 0, r, 0, NULL);
  FxCode *k = NULL;
  /* a body that is all tree gains nothing by itself, but compiled code calls the body of a method or a block at once */
  if (!b.bad && (kind <= FX_BC_BLOCK || b.n > 2 * b.evals)) {
    k = malloc(sizeof *k + sizeof *b.in * (size_t)b.n);
    *k = (FxCode){ .names = f->names, .n = b.n, .ntemps = b.maxt, .nconsts = b.nk, .kind = (uint8_t)kind, .consts = b.k };
    memcpy(k->in, b.in, sizeof *b.in * (size_t)b.n);
    fx_bc_bytes += sizeof *k + sizeof *b.in * (size_t)b.n + sizeof *b.k * (size_t)b.nk;
    fx_bc_codes++;
    if (fx_bc_stat) pm_visit_node(n, bc_count_visit, &fx_bc_nodes);
    fx_bc_insns += (size_t)b.n;
    fx_bc_evals += (size_t)b.evals;
  } else {
    free(b.k);
  }
  free(b.in);
  return k;
}

/* ---- execution ---- */

static SP_NOINLINE sp_RbVal fx_bc_slow_op(FxFrame *f, const FxInsn *in, sp_RbVal l, sp_RbVal r) {
  if (PM_NODE_TYPE_P(in->n, PM_CALL_NODE))
    return fx_call_lean(f, (const pm_call_node_t *)in->n, &fx_side(in->n)->call, 2, l, r);
  f->at = in->n;
  if (in->op == BC_AREF) {
    sp_RbVal v;
    SP_GC_ROOT_RBVAL(l);
    SP_GC_ROOT_RBVAL(r);
    if ((fx_is_fx_object(l) || l.tag == SP_TAG_CLASS) && !L.nusing) {   /* (`cache[k] ||= v` on an object of the program) */
      const FxMethod *m = l.tag == SP_TAG_CLASS ? fx_find_smethod(fx_class_value(l), fx_ops.aref) : fx_find_method(fx_lookup_class(l), fx_ops.aref);
      if (m && (m->kind == FX_M_DEF || m->kind == FX_M_PROC) && m->vis == FX_VIS_PUBLIC) {
        L.kwhash = NULL;
        return fx_invoke_b(m, l, 1, &r, NULL);
      }
    }
    return fx_fast_call(l, fx_ops.aref, 1, &r, &v) ? v : fx_send_for(f, in->n, l, "[]", 1, &r);
  }
  return fx_op(l, in->name, r);
}

static SP_NOINLINE void fx_bc_slow_aset(FxFrame *f, const FxInsn *in, sp_RbVal l, sp_RbVal i, sp_RbVal v) {
  sp_RbVal s[3] = { l, i, v };
  SP_GC_ROOT_RBVAL(s[0]);
  SP_GC_ROOT_RBVAL(s[1]);
  SP_GC_ROOT_RBVAL(s[2]);
  f->at = in->n;
  sp_RbVal out;
  if (!(fx_tp_on & (FX_TP_C_CALL | FX_TP_C_RETURN)) && fx_fast_call(l, fx_ops.aset, 2, s + 1, &out)) return;
  if (PM_NODE_TYPE_P(in->n, PM_CALL_NODE)) {
    fx_call_dispatch(f, (const pm_call_node_t *)in->n, &fx_side(in->n)->call, fx_ops.aset, "[]=", l, 2, s + 1, NULL, NULL, 1);
    L.kwhash = NULL;
  } else {
    fx_send_for(f, in->n, l, "[]=", 2, s + 1);
  }
}

static sp_RbVal fx_bc_run(FxFrame *f, const FxCode *k, sp_RbVal *temps, int pc);

/* ---- machine code (jit.c) ---- */

static int fx_jit_run(FxFrame *f, FxCode *k, sp_RbVal *temps, int pc, sp_RbVal *out);
static int fx_jit_after = 30;

static inline sp_RbVal fx_bc_go(FxFrame *f, const FxCode *k, sp_RbVal *temps) {
  sp_RbVal v;
  if (k->hot >= fx_jit_after) {
    if (fx_jit_run(f, (FxCode *)k, temps, 0, &v)) return v;
  } else {
    ((FxCode *)k)->hot++;
  }
  return fx_bc_run(f, k, temps, 0);
}

/* The bytecode of a body that has run often enough for machine code, or NULL. */
static SP_INLINE const FxCode *fx_bc_hot(const pm_node_t *body) {
  if (!fx_is_body(body)) return NULL;
  const FxCode *k = fx_side(body)->bc.code;
  return k && k->hot >= fx_jit_after && k->jit ? k : NULL;
}

/* The bytecode of a body that runs in a frame with these names now, or NULL: the frame has room for its temporaries. */
static SP_INLINE const FxCode *fx_bc_ready(const pm_node_t *body, const pm_constant_id_list_t *names, int *ntemps) {
  *ntemps = 0;
  if (SP_UNLIKELY(fx_tp_on || L.nusing || fx_fill) || !fx_is_body(body)) return NULL;
  const FxCode *k = fx_side(body)->bc.code;
  if (!k || SP_UNLIKELY(k->names != names)) return NULL;
  *ntemps = k->ntemps;
  return k;
}

/* fx_invoke_at for a def with plain parameters whose body has bytecode: one
   root frame for the locals and the temporaries. self and argv are rooted by
   the caller. */
static SP_NOINLINE sp_RbVal fx_bc_invoke(const FxMethod *m, const FxCode *k, sp_RbVal self, int argc, const sp_RbVal *argv) {
  const unsigned gen = fx_methods_gen;
  const pm_def_node_t *def = (const pm_def_node_t *)m->def->tree;
  sp_RbVal made;
  if (k->hot >= fx_jit_after && k->jit && fx_jit_invoke(k, m, NULL, self, argc, (sp_RbVal *)argv, NULL, &made)) return made;
  SP_GC_SAVE();
  /* (while another thread runs, no frame says that the def is in use, so it can go: fx_defs_rest) */
  if (SP_UNLIKELY(fx_poll())) return fx_invoke_def_late(m, self, argc, (sp_RbVal *)argv, gen);
  const int nl = (int)def->locals.size + 3, total = nl + k->ntemps;
  sp_RbVal buf[total + 1], *slots = &buf[1];
  sp_gc_frame_hdr *hdr = (sp_gc_frame_hdr *)((char *)slots - sizeof(sp_gc_frame_hdr));
  hdr->nv = total;
  hdr->np = 0;
  for (int i = 0; i < argc; i++) slots[i] = argv[i];
  for (int i = argc; i < total; i++) slots[i] = sp_box_nil();
  SP_GC_ROOT_FRAME(*hdr);
  FxFrame f __attribute__((cleanup(fx_frame_exit)));
  fx_frame_init(&f, slots, &def->locals, self, m->lexical ? m->lexical : m->owner, sp_gc_nroots - 1);
  _sp_gc_root_push((void **)&f.env);
  f.nest = m->nest;
  f.method = m;
  f.gen = gen;
  fx_frame_tag(&f, FX_TR_METHOD, m, NULL, (const pm_node_t *)def, self.tag == SP_TAG_CLASS, 0);
  L.kwhash = NULL;
  fx_flagged_kw = NULL;
  sp_RbVal v = fx_bc_go(&f, k, slots + nl);
  if (SP_UNLIKELY(L.ctl != FX_CTL_NONE) && L.ctl == FX_CTL_RETURN && L.ctl_target == &f) { v = L.ctl_val; L.ctl = FX_CTL_NONE; }
  return v;
}

/* The bytecode of the body of m, when fx_bc_invoke can take the call. */
static inline const FxCode *fx_bc_of_method(const FxMethod *m, int argc) {
  if (m->plain_params != 1) return NULL;   /* (else it is no def) */
  const FxDef *r = m->def;
  if (r->matches != 1 || r->gvar_gen != (fx_gvar_alias_gen & FX_GVAR_GEN_MASK) || (r->tree & FX_DEF_RESTS)) return NULL;
  const pm_def_node_t *d = (const pm_def_node_t *)r->tree;
  if ((size_t)argc != (d->parameters ? d->parameters->requireds.size : 0) || !fx_is_body(d->body) || !fx_bc_on) return NULL;
  return fx_side(d->body)->bc.code;
}

/* Whether a call c with no receiver, in a method of the builtin value r, can be one of its own methods (fx_call_run). */
static inline int fx_bc_own(const pm_call_node_t *c, const FxCallCache *cc, sp_RbVal r) {
  return !cc->special && r.tag != SP_TAG_CLASS && !fx_is_fx_object(r) && fx_sym(c->name) != fx_ops.blockp;
}
static SP_NOINLINE sp_RbVal fx_bc_call_slow(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, int argc, sp_RbVal *s) {
  const sp_sym sym = fx_sym(c->name);
  sp_RbVal v;
  int tried = 0;
  if (SP_UNLIKELY(fx_tp_on & (FX_TP_C_CALL | FX_TP_C_RETURN)) || (!c->receiver && !fx_bc_own(c, cc, f->self)) ||
      !(tried = 1, fx_fast_call(c->receiver ? s[0] : f->self, sym, argc, s + 1, &v)))
    v = fx_call_dispatch(f, c, cc, sym, sp_sym_to_s(sym), s[0], argc, s + 1, NULL, NULL, tried);
  L.kwhash = NULL;
  return v;
}

/* s: the receiver, or a free slot when the call has none, then the arguments. */
static sp_RbVal fx_bc_call(FxFrame *f, const pm_node_t *n, int argc, sp_RbVal *s) {
  const pm_call_node_t *c = (const pm_call_node_t *)n;
  FxCallCache *cc = &fx_side(n)->call;
  L.kwhash = NULL;
  f->at = n;
  if (!c->receiver) s[0] = sp_box_nil();
  const sp_RbVal self = c->receiver ? s[0] : f->self;
  if (SP_LIKELY(cc->gen == fx_lookup_gen && cc->m && !cc->on_class && fx_is_fx_object(self) && cc->cls_id == self.cls_id &&
                (!c->receiver || cc->m->vis == FX_VIS_PUBLIC) && !fx_tp_on && !(fx_nweak && fx_singleton_of(self, 0)) && !L.nusing)) {
    if (cc->m->kind == FX_M_DEF) {
      const FxCode *k = fx_bc_of_method(cc->m, argc);
      return k ? fx_bc_invoke(cc->m, k, fx_bsub_unview(self), argc, s + 1) : fx_invoke_b(cc->m, self, argc, s + 1, NULL);
    }
    if (cc->m->kind == FX_M_READER && !argc) return fx_ivar_get_c(fx_bsub_unview(self), cc->m->ivar, &cc->m->ic);
    if (cc->m->kind == FX_M_WRITER && argc == 1) {
      fx_ivar_set_c(fx_bsub_unview(self), cc->m->ivar, s[1], &cc->m->ic);
      return s[1];
    }
  }
  /* the same for a class of the program, as in fx_call_on_class */
  if (self.tag == SP_TAG_CLASS && cc->on_class && cc->gen == fx_lookup_gen && cc->m && cc->cls_id == self.cls_id &&
      cc->m->kind == FX_M_DEF && (!c->receiver || cc->m->vis == FX_VIS_PUBLIC) && !fx_tp_on && !L.nusing) {
    static const FxClass *module;
    if (!module) module = fx_builtin("Module");
    const FxClass *of = fx_class_by_id(self.cls_id);
    if (of && !(of->singleton && !of->attached) && (c->receiver || cc->m->owner != module)) {
      const FxCode *k = fx_bc_of_method(cc->m, argc);
      return k ? fx_bc_invoke(cc->m, k, self, argc, s + 1) : fx_invoke_b(cc->m, self, argc, s + 1, NULL);
    }
  }
  sp_RbVal v;
  if (cc->m && cc->m->kind == FX_M_DIRECT && !cc->special && !fx_tp_on && !L.nusing && fx_direct_hit(cc, self) &&
      fx_direct_run(cc->m, f, self, argc, s + 1, NULL, c->receiver != NULL, &v)) return v;
  return fx_bc_call_slow(f, c, cc, argc, s);
}

/* fx_call_full after the receiver and the arguments, which are in s as for fx_bc_call. */
static SP_NOINLINE sp_RbVal fx_bc_call_block(FxFrame *f, const pm_call_node_t *c, int argc, sp_RbVal *s) {
  SP_GC_SAVE();
  FxCallCache *cc = &fx_side((const pm_node_t *)c)->call;
  sp_RbVal *bv = bc_block_value(c->block) ? &s[1 + argc] : NULL;
  if (cc->kwf) return fx_call_kw(f, c, cc, s, bv);
  const sp_sym sym = fx_sym(c->name);
  const void *kw = argc && PM_NODE_TYPE_P(c->arguments->arguments.nodes[argc - 1], PM_KEYWORD_HASH_NODE) ? s[argc].v.p : NULL;
  if (!c->receiver) s[0] = sp_box_nil();
  FxBlock lit;
  sp_RbVal holder = sp_box_nil();
  SP_GC_ROOT_RBVAL(holder);
  const uint64_t outer = f->call;
  const FxBlock *blk = bv ? fx_block_of(f, c->block, *bv, &lit, bv) : fx_make_block(f, c->block, &lit, &holder);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  L.kwhash = kw;
  fx_flagged_kw = NULL;
  f->at = (const pm_node_t *)c;
  sp_RbVal v;
  const int core = c->receiver && blk && !kw && !fx_tp_on && !L.nusing;
  /* (Hash#merge takes keywords as the Hash that they are) */
  const int merge = kw && !blk && c->receiver && argc == 1 && sym == fx_ops.merge && !fx_tp_on && !L.nusing;
  if (merge) L.kwhash = NULL;
  if (merge && fx_kept_call(s[0], sym, 1, s + 1, NULL, 1, &v)) return v;
  if (merge) L.kwhash = kw;
  if (!core || !fx_kept_call(s[0], sym, argc, s + 1, blk, 1, &v))
    v = fx_call_dispatch(f, c, cc, sym, sp_sym_to_s(sym), s[0], argc, s + 1, kw, blk, core);
  L.kwhash = NULL;
  v = fx_catch_break(f, outer, &lit, v);
  if (c->receiver && PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_ATTRIBUTE_WRITE) && argc > 0) return s[argc];
  return v;
}

static SP_NOINLINE sp_RbVal fx_bc_yield(FxFrame *f, const pm_node_t *n, int argc, sp_RbVal *argv) {
  if (!f->block) sp_raise_cls("LocalJumpError", "no block given (yield)");
  L.kwhash = argc && PM_NODE_TYPE_P(((const pm_yield_node_t *)n)->arguments->arguments.nodes[argc - 1], PM_KEYWORD_HASH_NODE)
             ? argv[argc - 1].v.p : NULL;
  fx_flagged_kw = NULL;
  sp_RbVal v = fx_yield(f->block, argc, argv);
  L.kwhash = NULL;
  return v;
}

/* The keywords of the super n that no Hash holds: the values are at v. */
static FxKwArgs fx_bc_super_kw(const FxFrame *f, const pm_node_t *n, int nkw, const sp_RbVal *v) {
  FxKwArgs ka = { .n = nkw, .v = v };
  if (PM_NODE_TYPE_P(n, PM_SUPER_NODE)) {
    const pm_node_list_t *a = &((const pm_super_node_t *)n)->arguments->arguments;
    ka.lit = (const pm_keyword_hash_node_t *)a->nodes[a->size - 1];
    ka.rec = fx_kw_rec(a->nodes[a->size - 1]);
  } else {
    const pm_def_node_t *def = fx_def_node(f->method->def);
    ka.params = fx_shape_kw(fx_shape_of(def->parameters, &def->locals));
    ka.rec = fx_kw_rec(n);
  }
  return ka;
}

/* super without a block of its own, after its arguments: argc ones, then with nkw keywords a free slot and their values. */
static SP_NOINLINE sp_RbVal fx_bc_super(FxFrame *f, const pm_node_t *n, int argc, int nkw, sp_RbVal *argv) {
  const pm_arguments_node_t *a = PM_NODE_TYPE_P(n, PM_SUPER_NODE) ? ((const pm_super_node_t *)n)->arguments : NULL;
  SP_GC_SAVE();
  if (!f->method) fx_unsupported(n, "super outside a method");
  FxKwArgs ka;
  if (nkw) ka = fx_bc_super_kw(f, n, nkw, argv + argc + 1);
  const void *const kw = !nkw && a && argc && PM_NODE_TYPE_P(a->arguments.nodes[argc - 1], PM_KEYWORD_HASH_NODE) ? argv[argc - 1].v.p : NULL;
  const sp_RbVal v = fx_super_to(f, n, NULL, argc, argv, kw, NULL, nkw ? &ka : NULL, f->block);
  L.kwhash = NULL;
  return v;
}
static inline sp_RbVal fx_bc_string(const pm_node_t *n, int frozen) {
  const pm_string_t *s = &((const pm_string_node_t *)n)->unescaped;
  return frozen ? fx_frozen_literal(pm_string_source(s), pm_string_length(s)) : fx_new_string(pm_string_source(s), pm_string_length(s));
}

/* An Array literal of n elements, which has room for just these; or for BC_LIST
   the `[]` of a local variable, which has the room of any new Array. */
/* The elements after the first splat of an Array literal. */
static void fx_bc_spread(sp_RbVal a, sp_RbVal v, int splat) {
  if (splat) fx_spread((sp_PolyArray *)a.v.p, v);
  else sp_PolyArray_push((sp_PolyArray *)a.v.p, v);
}
static SP_NOINLINE sp_RbVal fx_bc_array(int n, const sp_RbVal *s) {
  if (n == BC_LIST) return sp_box_poly_array(sp_PolyArray_new());
  sp_PolyArray *a = sp_PolyArray_new_fit(n);
  memcpy(a->data, s, sizeof *s * (size_t)n);
  a->len = n;
  return sp_box_poly_array(a);
}

/* A Hash literal of the n pairs whose values are at s, and the keys too, before each, unless they are at keys. */
static SP_NOINLINE sp_RbVal fx_bc_hash(const FxInsn *in, const FxCode *k, const sp_RbVal *s) {
  SP_GC_SAVE();
  const int n = in->x;
  const sp_int room = PM_NODE_TYPE_P(in->n, PM_HASH_NODE) || PM_NODE_TYPE_P(in->n, PM_KEYWORD_HASH_NODE) ? (sp_int)bc_hash_elements(in->n)->size : 0;
  sp_PolyPolyHash *h = room ? sp_PolyPolyHash_new_cap(room) : sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  if (in->j) for (int i = 0; i < n; i++) sp_PolyPolyHash_set(h, k->consts[in->c + i], s[i]);
  else for (int i = 0; i < n; i++) sp_PolyPolyHash_set(h, s[2 * i], s[2 * i + 1]);
  return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
}
static void fx_bc_hash_add(sp_RbVal h, const FxInsn *in, sp_RbVal k, sp_RbVal v) {
  if (in->x) fx_hash_spread((sp_PolyPolyHash *)h.v.p, k);
  else sp_PolyPolyHash_set((sp_PolyPolyHash *)h.v.p, k, v);
}

/* The value *v of a splat of the call in->n becomes an Array, or that of a `**h` a Hash; nil stays. It is the value number
   in->b of the call (bc_gather_args): program code runs here, so the splats ahead take their elements first. */
static sp_RbVal fx_bc_elements(sp_RbVal v, int splat) {
  SP_GC_SAVE();
  const sp_RbVal to = splat ? sp_box_poly_array(sp_PolyArray_new()) : sp_box_obj(sp_PolyPolyHash_new(), SP_BUILTIN_POLY_POLY_HASH);
  SP_GC_ROOT_RBVAL(to);
  if (splat) fx_spread((sp_PolyArray *)to.v.p, v);
  else fx_hash_spread((sp_PolyPolyHash *)to.v.p, v);
  return to;
}
static SP_NOINLINE void fx_bc_spread_now(const FxInsn *in, sp_RbVal *v) {
  const int splat = in->x == BC_LIST;
  if (v->tag == SP_TAG_NIL || (splat ? fx_is_array_value(*v) : fx_is_hash(*v))) return;
  SP_GC_SAVE();
  const pm_node_t *x[64];
  enum pm_node_type kind[64];
  if (in->b) (void)bc_gather_list(((const pm_call_node_t *)in->n)->arguments, x, kind);
  for (int i = 0; i < in->b; i++)
    if (kind[i] != PM_ARGUMENTS_NODE && v[i - in->b].tag == SP_TAG_OBJ) v[i - in->b] = fx_bc_elements(v[i - in->b], kind[i] == PM_SPLAT_NODE);
  *v = fx_bc_elements(*v, splat);
}
static inline void fx_bc_to_s(sp_RbVal *v) {
  if (!fx_is_string(*v)) *v = fx_part_text(*v);
}
/* The String or the Symbol of an interpolated literal, whose parts are at s without the plain texts. */
static SP_NOINLINE sp_RbVal fx_bc_strcat(const pm_node_t *n, const sp_RbVal *s) {
  const pm_node_list_t *parts = bc_interp_parts(n);
  sp_RbVal v[FX_INTERP_PARTS];
  for (size_t i = 0; i < parts->size; i++) v[i] = PM_NODE_TYPE_P(parts->nodes[i], PM_STRING_NODE) ? sp_box_nil() : *s++;
  const sp_RbVal str = fx_interp_join(parts, v, 1);
  return PM_NODE_TYPE_P(n, PM_INTERPOLATED_SYMBOL_NODE) ? fx_send(str, "to_sym", 0, NULL) : str;
}

/* A call with a splat, `...` or a `**h`: the receiver is at s, then the values of the arguments and that of `&expr`. */
static sp_RbVal fx_bc_call_gather(FxFrame *f, const FxInsn *in, sp_RbVal *s) {
  const pm_call_node_t *c = (const pm_call_node_t *)in->n;
  f->at = in->n;
  return fx_call_gather(f, c, &fx_side(in->n)->call, c->receiver ? s[0] : sp_box_nil(), s + 1, in->x ? &s[1 + in->c] : NULL);
}

/* The first n values of v go to the temporaries at to, as in `a, b = v`. */
static void fx_bc_unpack(sp_RbVal v, int n, sp_RbVal *to) {
  if (SP_LIKELY(fx_plain_array(v))) {
    const sp_PolyArray *a = (const sp_PolyArray *)v.v.p;
    for (int i = 0; i < n; i++) to[i] = i < a->len ? a->data[i] : sp_box_nil();
    return;
  }
  v = fx_mw_array(v);
  if (L.ctl != FX_CTL_NONE) return;
  SP_GC_ROOT_RBVAL(v);
  const sp_int len = sp_poly_length(v);
  for (int i = 0; i < n; i++) to[i] = i < len ? sp_poly_arr_get(v, i) : sp_box_nil();
}
/* defined?(@x): one frozen String for all, as in CRuby. */
static sp_RbVal fx_ivar_word(void) {
  if (L.ivar_word.tag != SP_TAG_OBJ) L.ivar_word = fx_box_str_frozen(SPL("instance-variable"));
  return L.ivar_word;
}
static sp_RbVal fx_bc_defiv(const FxFrame *f, const FxInsn *in) {
  return fx_ivar_defined(f->self, fx_sym(in->name)) ? fx_ivar_word() : sp_box_nil();
}
static inline int fx_bc_cmp(int op, sp_RbVal l, sp_RbVal r, int *yes) {
  sp_RbVal v;
  if (!fx_num_op(op, l, r, &v)) return 0;
  *yes = v.v.b != 0;
  return 1;
}

/* Runs k from the instruction pc. */
static SP_NOINLINE sp_RbVal fx_bc_run(FxFrame *f, const FxCode *k, sp_RbVal *temps, int pc) {
  static const void *const go[BC_COUNT] = {
#define T(x) [BC_##x] = &&L_##x
    T(MOVE), T(GETUP), T(SETUP), T(SELF), T(IVGET), T(IVSET), T(ADD), T(SUB), T(MUL), T(DIV), T(MOD), T(LT), T(LE), T(GT),
    T(GE), T(EQ), T(NE), T(AND), T(OR), T(XOR), T(SHL), T(SHR), T(AREF), T(ASET), T(JMP), T(LOOP), T(JT), T(JF), T(JLT),
    T(JLE), T(JGT), T(JGE), T(JEQ), T(JNE), T(CALL), T(CALLB), T(YIELD), T(JNIL), T(WHEN),
    T(CONSTANT), T(CPATH), T(ARRAY), T(EVAL), T(AT), T(RET),
    T(SUPER), T(STRING), T(REGEXP), T(SPREAD), T(DEFIV), T(UNPACK), T(LEAVE), T(HASH), T(HADD), T(TOS), T(STRCAT), T(CALLV)
#undef T
  };
  sp_RbVal *base[3] = { f->locals, temps, k->consts };
  int wb = f->heap || f->env;
  const FxInsn *in = &k->in[pc];
  sp_RbVal v;
#define R(x) base[(x) & 3][(x) >> 2]
#define GO() goto *go[in->op]
#define NEXT() do { in++; GO(); } while (0)
#define SET(x, val) do { R(x) = (val); if (SP_UNLIKELY(wb)) fx_frame_wb(f); } while (0)
/* after anything that can run program code: a Proc can have taken the locals */
#define RELOAD() do { base[0] = f->locals; wb = f->heap || f->env; if (SP_UNLIKELY(L.ctl != FX_CTL_NONE)) return sp_box_nil(); } while (0)
  GO();
L_MOVE: SET(in->a, R(in->b)); NEXT();
L_GETUP: {
    FxFrame *g = f;
    for (int d = in->x; d && g; d--) g = g->parent;
    v = SP_LIKELY(g && in->c < g->names->size && g->names->ids[in->c] == in->name) ? g->locals[in->c]
                                                                                    : *fx_local(f, in->n, in->name, in->x);
    SET(in->a, v);
    NEXT();
  }
L_SETUP: {
    FxFrame *g = f;
    for (int d = in->x; d && g; d--) g = g->parent;
    if (SP_LIKELY(g && in->c < g->names->size && g->names->ids[in->c] == in->name)) {
      if (SP_UNLIKELY(g->heap || g->env)) fx_frame_wb(g);
      g->locals[in->c] = R(in->b);
    } else {
      *fx_local(f, in->n, in->name, in->x) = R(in->b);
    }
    NEXT();
  }
L_SELF: SET(in->a, f->self); NEXT();
L_IVGET: {
    v = fx_ivar_get_c(f->self, fx_sym(in->name), &fx_side(in->n)->ivar);
    SET(in->a, v);
    NEXT();
  }
L_DEFIV:
  v = fx_bc_defiv(f, in);
  SET(in->a, v);
  NEXT();
L_IVSET:
  f->at = in->n;
  fx_ivar_set_c(f->self, fx_sym(in->name), R(in->b), &fx_side(in->n)->ivar);
  NEXT();
#define BIN(x)                                                                    \
L_##x:                                                                            \
  if (SP_LIKELY(fx_num_op(FX_OP_##x, R(in->b), R(in->c), &v))) { SET(in->a, v); NEXT(); } \
  goto slow;
  BIN(ADD) BIN(SUB) BIN(MUL) BIN(DIV) BIN(MOD) BIN(LT) BIN(LE) BIN(GT) BIN(GE) BIN(EQ) BIN(NE) BIN(AND) BIN(OR) BIN(XOR)
L_SHL: L_SHR:
slow:
  v = fx_bc_slow_op(f, in, R(in->b), R(in->c));
  RELOAD();
  SET(in->a, v);
  NEXT();
L_AREF: {
    const sp_RbVal r = R(in->b), i = R(in->c);
    if (SP_LIKELY(i.tag == SP_TAG_INT && fx_plain_array(r))) { SET(in->a, sp_PolyArray_get((sp_PolyArray *)r.v.p, i.v.i)); NEXT(); }
    goto slow;
  }
L_ASET: {
    const sp_RbVal r = R(in->a), i = R(in->b), x = R(in->c);
    if (SP_LIKELY(i.tag == SP_TAG_INT && fx_plain_array(r))) {
      sp_PolyArray *a = (sp_PolyArray *)r.v.p;
      if (SP_LIKELY(i.v.i >= 0 && i.v.i < a->len && !a->frozen && !sp_gc_is_frozen(a))) { sp_PolyArray_set(a, i.v.i, x); NEXT(); }
    }
    fx_bc_slow_aset(f, in, r, i, x);
    RELOAD();
    NEXT();
  }
L_JMP: in = &k->in[in->j]; GO();
L_LOOP:
  if (SP_UNLIKELY(fx_poll_due())) {
    f->at = in->n;   /* (an exception from another thread comes here) */
    fx_poll_run();
  }
  RELOAD();
  if (k->hot < fx_jit_after) ((FxCode *)k)->hot++;
  else if (fx_jit_run(f, (FxCode *)k, temps, (int)(in + 1 - k->in), &v)) return v;
  NEXT();
L_JT: if (sp_poly_truthy(R(in->b))) { in = &k->in[in->j]; GO(); } NEXT();
L_JF: if (!sp_poly_truthy(R(in->b))) { in = &k->in[in->j]; GO(); } NEXT();
#define JCMP(o)                                                                   \
L_J##o: {                                                                         \
    int yes;                                                                      \
    if (SP_UNLIKELY(!fx_bc_cmp(FX_OP_##o, R(in->b), R(in->c), &yes))) goto slow_jump; \
    if (yes == in->x) { in = &k->in[in->j]; GO(); }                               \
    NEXT();                                                                       \
  }
  JCMP(LT) JCMP(LE) JCMP(GT) JCMP(GE) JCMP(EQ) JCMP(NE)
slow_jump:
  v = fx_bc_slow_op(f, in, R(in->b), R(in->c));
  RELOAD();
  if (sp_poly_truthy(v) == in->x) { in = &k->in[in->j]; GO(); }
  NEXT();
L_CALL:
  v = fx_bc_call(f, in->n, in->x, &temps[in->b]);
  RELOAD();
  SET(in->a, v);
  NEXT();
L_CALLB:
  v = fx_bc_call_block(f, (const pm_call_node_t *)in->n, in->x, &temps[in->b]);
  RELOAD();
  SET(in->a, v);
  NEXT();
L_YIELD:
  f->at = in->n;
  v = fx_bc_yield(f, in->n, in->x, &temps[in->b]);
  RELOAD();
  SET(in->a, v);
  NEXT();
L_SUPER:
  f->at = in->n;
  v = fx_bc_super(f, in->n, in->x, in->c, &temps[in->b]);
  RELOAD();
  SET(in->a, v);
  NEXT();
L_STRING:
  v = fx_bc_string(in->n, in->x);
  SET(in->a, v);
  NEXT();
L_REGEXP:
  v = fx_re_literal(f, in->n);
  SET(in->a, v);
  NEXT();
L_JNIL: if (R(in->b).tag == SP_TAG_NIL) { in = &k->in[in->j]; GO(); } NEXT();
L_WHEN: {
    f->at = in->n;
    const int hit = fx_when_hit(R(in->b), &R(in->a));
    RELOAD();
    if (hit) { in = &k->in[in->j]; GO(); }
    NEXT();
  }
L_CONSTANT: {
    const FxConstSeen *s = fx_const_slot(in->n);
    if (SP_LIKELY(fx_const_hit(s, in->n, f->nest, f->cref))) { SET(in->a, s->v); NEXT(); }
    f->at = in->n;
    v = fx_const_read_name(f, in->n);
    RELOAD();
    SET(in->a, v);
    NEXT();
  }
L_CPATH:
  f->at = in->n;
  v = fx_const_read_path(f, in->n);
  RELOAD();
  SET(in->a, v);
  NEXT();
L_ARRAY:
  v = fx_bc_array(in->x, &temps[in->b]);
  SET(in->a, v);
  NEXT();
L_SPREAD:
  f->at = in->n;
  fx_bc_spread(R(in->a), R(in->b), in->x);
  RELOAD();
  NEXT();
L_UNPACK:
  f->at = in->n;
  fx_bc_unpack(R(in->b), in->x, &R(in->a));
  RELOAD();
  NEXT();
L_HASH:
  f->at = in->n;
  v = fx_bc_hash(in, k, &temps[in->b]);
  RELOAD();
  SET(in->a, v);
  NEXT();
L_HADD:
  f->at = in->n;
  fx_bc_hash_add(R(in->a), in, R(in->b), R(in->c));
  RELOAD();
  NEXT();
L_TOS:
  f->at = in->n;
  if (in->x) fx_bc_spread_now(in, &R(in->a));
  else fx_bc_to_s(&R(in->a));
  RELOAD();
  NEXT();
L_STRCAT:
  f->at = in->n;
  v = fx_bc_strcat(in->n, &temps[in->b]);
  RELOAD();
  SET(in->a, v);
  NEXT();
L_CALLV:
  v = fx_bc_call_gather(f, in, &temps[in->b]);
  RELOAD();
  SET(in->a, v);
  NEXT();
L_EVAL:
  if (SP_UNLIKELY(fx_bc_stat)) fx_bc_kinds[PM_NODE_TYPE(in->n)]++;
  f->at = in->n;
  v = fx_eval(f, in->n);
  RELOAD();
  SET(in->a, v);
  NEXT();
L_AT: f->at = in->n; NEXT();
L_RET: return R(in->b);
L_LEAVE:
  f->at = in->n;
  return fx_jump_with(f, (FxCtl)in->x, R(in->b));
}

/* fx_eval of the body n of a method or a block, or of a loop, which kind
   tells: in bytecode after it ran some times. */
static SP_NOINLINE sp_RbVal fx_bc_body(FxFrame *f, const FxCode *k) {
  SP_GC_SAVE();
  sp_RbVal buf[k->ntemps + 1], *t = &buf[1];
  sp_gc_frame_hdr *hdr = (sp_gc_frame_hdr *)((char *)t - sizeof(sp_gc_frame_hdr));
  hdr->nv = k->ntemps;
  hdr->np = 0;
  for (int i = 0; i < k->ntemps; i++) t[i] = sp_box_nil();
  SP_GC_ROOT_FRAME(*hdr);
  return fx_bc_go(f, k, t);
}

static SP_NOINLINE const FxCode *fx_bc_warm(FxFrame *f, const pm_node_t *n, int kind) {
  FxSide *s = fx_side(n);
  if (s->bc.no || !fx_bc_on || ++s->bc.runs < (kind == FX_BC_WHILE ? 1 : fx_bc_after)) return NULL;
  const FxCode *k = fx_bc_make(f, n, kind);
  s = fx_side(n);
  if (!k) s->bc.no = 1;
  s->bc.code = (FxCode *)k;
  return k;
}

static sp_RbVal fx_run_body(FxFrame *f, const pm_node_t *n, int kind) {
  if (SP_UNLIKELY(fx_tp_on || L.nusing || fx_fill) || (kind != FX_BC_WHILE && !fx_is_body(n)))
    return kind == FX_BC_WHILE ? fx_loop_node(f, n) : fx_eval(f, n);
  const FxCode *k = fx_side(n)->bc.code;
  if (!k) k = fx_bc_warm(f, n, kind);
  if (!k || SP_UNLIKELY(k->names != f->names)) return kind == FX_BC_WHILE ? fx_loop_node(f, n) : fx_eval(f, n);
  return fx_bc_body(f, k);
}

/* Whether the node n, a loop or statements, has machine code, which holds the places of its nodes */
static bool fx_bc_jitted(const pm_node_t *n) {
  const FxCode *k = fx_side(n)->bc.code;
  return k && k->jit;
}

/* The node n goes: one that can have code, or parameters (fx_ran_drop, fx_defs_rest). */
static void fx_code_free(const pm_node_t *n) {
  if (PM_NODE_TYPE_P(n, PM_PARAMETERS_NODE)) {
    free(fx_side(n)->shape);
    fx_side(n)->shape = NULL;
    return;
  }
  FxSide *s = fx_side(n);
  if (!s->bc.code) return;
  free(s->bc.code->consts);
  free(s->bc.code);
  s->bc.code = NULL;
}

/* The statements of a begin. */
static sp_RbVal fx_run_part(FxFrame *f, const pm_statements_node_t *s) {
  return s ? fx_run_body(f, (const pm_node_t *)s, FX_BC_PART) : sp_box_nil();
}

static void __attribute__((constructor)) fx_bc_env(void) {
  const char *e = getenv("FX_BC");
  if (e && *e == '0') fx_bc_on = 0;
  fx_bc_stat = getenv("FX_BC_STAT") != NULL;
  e = getenv("FX_BC_AFTER");
  if (e && *e) fx_bc_after = atoi(e) < 255 ? atoi(e) : 255;   /* (FxSide.bc.runs has 8 bits) */
}
static void __attribute__((destructor)) fx_bc_report(void) {
  if (fx_bc_stat)
    fprintf(stderr, "bc: %zu bodies, %zu instructions (%zu of them BC_EVAL), %zu bytes, for %zu nodes\n", fx_bc_codes, fx_bc_insns,
            fx_bc_evals, fx_bc_bytes, fx_bc_nodes);
  for (int i = 0; fx_bc_stat && i < 256; i++)
    if (fx_bc_kinds[i]) fprintf(stderr, "%12zu %s\n", fx_bc_kinds[i], pm_node_type_to_str((pm_node_type_t)i));
}
