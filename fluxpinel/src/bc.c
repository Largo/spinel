/* Fluxpinel, prototype: bytecode for the bodies of methods, blocks and loops
   that run often. A body becomes a list of instructions over registers: the
   locals of the frame, temporaries, and constants. A node with no instruction
   of its own runs in the tree walker (BC_EVAL), so any body can be translated.

   Limits of the prototype: no bytecode runs while a refinement or a
   TracePoint is on, and a TracePoint that starts inside a body misses the
   rest of it. */

enum {
  BC_MOVE, BC_GETUP, BC_SETUP, BC_SELF, BC_IVGET, BC_IVSET,
  BC_ADD, BC_SUB, BC_MUL, BC_DIV, BC_MOD, BC_LT, BC_LE, BC_GT, BC_GE, BC_EQ, BC_NE, BC_AND, BC_OR, BC_XOR, BC_SHL, BC_SHR,
  BC_AREF, BC_ASET, BC_JMP, BC_LOOP, BC_JT, BC_JF, BC_JLT, BC_JLE, BC_JGT, BC_JGE, BC_JEQ, BC_JNE,
  BC_CALL, BC_EVAL, BC_AT, BC_RET, BC_COUNT
};

/* An operand is an index and one of three spaces: a local of the frame, a
   temporary, a constant of the code. */
#define BC_LOCAL(i) ((i) << 2)
#define BC_TEMP(i)  ((i) << 2 | 1)
#define BC_CONST(i) ((i) << 2 | 2)
#define BC_MAX_OPERAND 16000

typedef struct {
  uint8_t op, x;      /* x: the count of the arguments, the depth of a local, or the outcome a jump waits for */
  uint16_t a, b, c;
  union { int32_t j; uint32_t name; };   /* a jump, or the name of an operator or a local */
  const pm_node_t *n;
} FxInsn;

typedef struct FxCode {
  const pm_constant_id_list_t *names;   /* of the frame that it was made for */
  int n, ntemps, nconsts;
  sp_RbVal *consts;                     /* numbers, true, false, nil: no GC roots */
  FxInsn in[];
} FxCode;

static int fx_bc_stat, fx_bc_on = 1, fx_bc_after = 16;   /* the runs of a body until it is translated (FX_BC_AFTER) */
static size_t fx_bc_nodes;
static bool bc_count_visit(const pm_node_t *n, void *p) { (void)n; ++*(size_t *)p; return true; }
static size_t fx_bc_bytes, fx_bc_codes, fx_bc_insns, fx_bc_evals;

/* ---- translation ---- */

typedef struct FxBcLoop {
  struct FxBcLoop *up;
  int brk, next;      /* the chains of jumps that wait for the two places */
  int dst;
} FxBcLoop;

enum { FX_BC_DEF, FX_BC_BLOCK, FX_BC_WHILE };

typedef struct {
  FxFrame *f;
  int kind, n, cap, nt, maxt, nk, kcap, bad, evals;
  FxInsn *in;
  sp_RbVal *k;
  FxBcLoop *loop;
} FxBc;

#define BC_ANY  (-1)   /* the value, wherever it is */
#define BC_VOID (-2)   /* no value */

static int bc_emit(FxBc *b, int op, int a, int x, int y, const pm_node_t *n) {
  if (b->n == b->cap) b->in = realloc(b->in, sizeof *b->in * (size_t)(b->cap = b->cap ? b->cap * 2 : 32));
  b->in[b->n] = (FxInsn){ .op = (uint8_t)op, .a = (uint16_t)a, .b = (uint16_t)x, .c = (uint16_t)y, .n = n };
  return b->n++;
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

/* n in the tree walker. One that jumps out of a translated loop would leave
   the jump in L.ctl, which the loop does not read. */
static int bc_eval(FxBc *b, const pm_node_t *n, int dst) {
  if (b->loop) {
    FxBcScan s = { 0 };
    pm_visit_node(n, bc_scan_visit, &s);
    if (s.hit) b->bad = 1;
  }
  int d = bc_out(b, dst);
  bc_emit(b, BC_EVAL, d, 0, 0, n);
  b->evals++;
  return d;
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
  case PM_TRUE_NODE: case PM_FALSE_NODE: case PM_INSTANCE_VARIABLE_READ_NODE: return 1;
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
    int at = bc_emit(b, BC_JLT + (op - FX_OP_LT), 0, l, r, n);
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
  bc_emit(b, BC_LOOP, 0, 0, 0, NULL);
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
  return d;
}

static int bc_args_plain(const pm_arguments_node_t *a, size_t n) { return a && a->arguments.size == n; }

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
      b->nt = mark;
      return bc_put(b, BC_LOCAL(s), dst);
    }
    int r = bc_expr(b, w->value, dst == BC_VOID ? BC_ANY : dst), at = bc_emit(b, BC_SETUP, 0, r, s, n);
    b->in[at].x = (uint8_t)w->depth;
    b->in[at].name = w->name;
    return r;
  }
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
    int l = bc_held(b, w->receiver, w->value), i = bc_held(b, w->arguments->arguments.nodes[0], w->value), t = bc_temp(b);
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
      return bc_eval(b, n, dst);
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
    if (!cc->lean) return bc_eval(b, n, dst);
    if (PM_NODE_FLAG_P(n, PM_CALL_NODE_FLAGS_ATTRIBUTE_WRITE)) {
      if (argc != 2 || fx_sym(c->name) != fx_ops.aset) return bc_eval(b, n, dst);
      const pm_node_t *i = c->arguments->arguments.nodes[0], *v = c->arguments->arguments.nodes[1];
      int l = bc_expr(b, c->receiver, BC_ANY);
      if ((l & 3) == 0 && !(bc_quiet(i) && bc_quiet(v))) l = bc_put(b, l, bc_temp(b));
      int ix = bc_held(b, i, v), r = bc_expr(b, v, BC_ANY);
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
    int d = bc_out(b, dst), at = bc_emit(b, BC_CALL, d, base >> 2, 0, n);
    b->in[at].x = (uint8_t)argc;
    return d;
  }
  default: return bc_eval(b, n, dst);
  }
}

static FxCode *fx_bc_make(FxFrame *f, const pm_node_t *n, int kind) {
  FxBc b = { .f = f, .kind = kind };
  if (!fx_ops.ready) fx_ops_init();
  int r = bc_expr(&b, n, BC_ANY);
  bc_emit(&b, BC_RET, 0, r, 0, NULL);
  FxCode *k = NULL;
  /* a body that is all tree gains nothing */
  if (!b.bad && b.n > 2 && b.n > 2 * b.evals) {
    k = malloc(sizeof *k + sizeof *b.in * (size_t)b.n);
    *k = (FxCode){ .names = f->names, .n = b.n, .ntemps = b.maxt, .nconsts = b.nk, .consts = b.k };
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
  f->fs->tr[f->depth].at = in->n;
  if (in->op == BC_AREF) {
    sp_RbVal v;
    SP_GC_ROOT_RBVAL(l);
    SP_GC_ROOT_RBVAL(r);
    return fx_fast_call(l, fx_ops.aref, 1, &r, &v) ? v : fx_send(l, "[]", 1, &r);
  }
  return fx_op(l, in->name, r);
}

static SP_NOINLINE void fx_bc_slow_aset(FxFrame *f, const FxInsn *in, sp_RbVal l, sp_RbVal i, sp_RbVal v) {
  sp_RbVal s[3] = { l, i, v };
  SP_GC_ROOT_RBVAL(s[0]);
  SP_GC_ROOT_RBVAL(s[1]);
  SP_GC_ROOT_RBVAL(s[2]);
  f->fs->tr[f->depth].at = in->n;
  sp_RbVal out;
  if (fx_fast_call(l, fx_ops.aset, 2, s + 1, &out)) return;
  if (PM_NODE_TYPE_P(in->n, PM_CALL_NODE)) {
    fx_call_dispatch(f, (const pm_call_node_t *)in->n, &fx_side(in->n)->call, fx_ops.aset, "[]=", l, 2, s + 1, NULL, NULL, 1);
    L.kwhash = NULL;
  } else {
    fx_send(l, "[]=", 2, s + 1);
  }
}

static sp_RbVal fx_bc_run(FxFrame *f, const FxCode *k, sp_RbVal *temps);

/* fx_invoke_at for a def with plain parameters whose body has bytecode: one
   root frame for the locals and the temporaries. self and argv are rooted by
   the caller. */
static SP_NOINLINE sp_RbVal fx_bc_invoke(const FxMethod *m, const FxCode *k, sp_RbVal self, int argc, const sp_RbVal *argv) {
  const unsigned gen = fx_methods_gen;
  const pm_def_node_t *def = m->def;
  SP_GC_SAVE();
  fx_poll();
  const int nl = (int)def->locals.size + 3, total = nl + k->ntemps;
  sp_RbVal buf[total + 1], *slots = &buf[1];
  sp_gc_frame_hdr *hdr = (sp_gc_frame_hdr *)((char *)slots - sizeof(sp_gc_frame_hdr));
  hdr->nv = total;
  hdr->np = 0;
  for (int i = 0; i < argc; i++) slots[i] = argv[i];
  for (int i = argc; i < total; i++) slots[i] = sp_box_nil();
  SP_GC_ROOT_FRAME(*hdr);
  FxFrame f __attribute__((cleanup(fx_frame_exit)));
  fx_frame_init(&f, slots, &def->locals, self, m->lexical ? m->lexical : m->owner);
  _sp_gc_root_push((void **)&f.env);
  f.nest = m->nest;
  f.method = m;
  f.gen = gen;
  fx_frame_tag(&f, FX_TR_METHOD, m, NULL, (const pm_node_t *)def, self.tag == SP_TAG_CLASS, 0);
  L.kwhash = NULL;
  fx_flagged_kw = NULL;
  sp_RbVal v = fx_bc_run(&f, k, slots + nl);
  if (SP_UNLIKELY(L.ctl != FX_CTL_NONE) && L.ctl == FX_CTL_RETURN && L.ctl_target == &f) { v = L.ctl_val; L.ctl = FX_CTL_NONE; }
  return v;
}

/* The bytecode of the body of m, when fx_bc_invoke can take the call. */
static inline const FxCode *fx_bc_of_method(const FxMethod *m, int argc) {
  const pm_def_node_t *d = m->def;
  if (m->plain_params != 1 || m->matches != 1 || m->gvar_gen != fx_gvar_alias_gen || (d->base.flags & FX_DEF_DROPPED) || !d->body ||
      (size_t)argc != (d->parameters ? d->parameters->requireds.size : 0) || !PM_NODE_TYPE_P(d->body, PM_STATEMENTS_NODE) || !fx_bc_on) return NULL;
  return fx_side(d->body)->bc.code;
}

static SP_NOINLINE sp_RbVal fx_bc_call_slow(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, int argc, sp_RbVal *s) {
  const sp_sym sym = fx_sym(c->name);
  sp_RbVal v;
  int tried = 0;
  if (!c->receiver || !(tried = 1, fx_fast_call(s[0], sym, argc, s + 1, &v)))
    v = fx_call_dispatch(f, c, cc, sym, sp_sym_to_s(sym), s[0], argc, s + 1, NULL, NULL, tried);
  L.kwhash = NULL;
  return v;
}

/* s: the receiver, or a free slot when the call has none, then the arguments. */
static sp_RbVal fx_bc_call(FxFrame *f, const pm_node_t *n, int argc, sp_RbVal *s) {
  const pm_call_node_t *c = (const pm_call_node_t *)n;
  FxCallCache *cc = &fx_side(n)->call;
  L.kwhash = NULL;
  f->fs->tr[f->depth].at = n;
  if (!c->receiver) s[0] = sp_box_nil();
  const sp_RbVal self = c->receiver ? s[0] : f->self;
  if (SP_LIKELY(cc->gen == fx_methods_gen && cc->m && !cc->on_class && fx_is_fx_object(self) && cc->cls_id == self.cls_id &&
                (!c->receiver || cc->m->vis == FX_VIS_PUBLIC) && !fx_tp_on && !(fx_nweak && fx_singleton_of(self, 0)) && !L.nusing)) {
    if (cc->m->kind == FX_M_DEF) {
      const FxCode *k = fx_bc_of_method(cc->m, argc);
      return k ? fx_bc_invoke(cc->m, k, fx_bsub_unview(self), argc, s + 1) : fx_invoke_b(cc->m, self, argc, s + 1, NULL);
    }
    if (cc->m->kind == FX_M_READER && !argc) return fx_ivar_get_c(fx_bsub_unview(self), cc->m->ivar, &cc->m->ic);
  }
  return fx_bc_call_slow(f, c, cc, argc, s);
}

static inline int fx_bc_cmp(int op, sp_RbVal l, sp_RbVal r, int *yes) {
  sp_RbVal v;
  if (!fx_num_op(op, l, r, &v)) return 0;
  *yes = v.v.b != 0;
  return 1;
}

static SP_NOINLINE sp_RbVal fx_bc_run(FxFrame *f, const FxCode *k, sp_RbVal *temps) {
  static const void *const go[BC_COUNT] = {
#define T(x) [BC_##x] = &&L_##x
    T(MOVE), T(GETUP), T(SETUP), T(SELF), T(IVGET), T(IVSET), T(ADD), T(SUB), T(MUL), T(DIV), T(MOD), T(LT), T(LE), T(GT),
    T(GE), T(EQ), T(NE), T(AND), T(OR), T(XOR), T(SHL), T(SHR), T(AREF), T(ASET), T(JMP), T(LOOP), T(JT), T(JF), T(JLT),
    T(JLE), T(JGT), T(JGE), T(JEQ), T(JNE), T(CALL), T(EVAL), T(AT), T(RET)
#undef T
  };
  sp_RbVal *base[3] = { f->locals, temps, k->consts };
  int wb = f->heap || f->env;
  const FxInsn *in = k->in;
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
L_IVSET:
  f->fs->tr[f->depth].at = in->n;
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
L_LOOP: fx_poll(); RELOAD(); NEXT();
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
L_EVAL:
  f->fs->tr[f->depth].at = in->n;
  v = fx_eval(f, in->n);
  RELOAD();
  SET(in->a, v);
  NEXT();
L_AT: f->fs->tr[f->depth].at = in->n; NEXT();
L_RET: return R(in->b);
}

/* fx_eval of the body n of a method or a block, or of a loop, which kind
   tells: in bytecode after it ran some times. */
static SP_NOINLINE sp_RbVal fx_bc_body(FxFrame *f, const pm_node_t *n, const FxCode *k) {
  SP_GC_SAVE();
  sp_RbVal buf[k->ntemps + 1], *t = &buf[1];
  sp_gc_frame_hdr *hdr = (sp_gc_frame_hdr *)((char *)t - sizeof(sp_gc_frame_hdr));
  hdr->nv = k->ntemps;
  hdr->np = 0;
  for (int i = 0; i < k->ntemps; i++) t[i] = sp_box_nil();
  SP_GC_ROOT_FRAME(*hdr);
  (void)n;
  return fx_bc_run(f, k, t);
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
  if (SP_UNLIKELY(fx_tp_on || L.nusing || fx_fill) || (kind != FX_BC_WHILE && !PM_NODE_TYPE_P(n, PM_STATEMENTS_NODE)))
    return kind == FX_BC_WHILE ? fx_loop_node(f, n) : fx_eval(f, n);
  const FxCode *k = fx_side(n)->bc.code;
  if (!k) k = fx_bc_warm(f, n, kind);
  if (!k || SP_UNLIKELY(k->names != f->names)) return kind == FX_BC_WHILE ? fx_loop_node(f, n) : fx_eval(f, n);
  return fx_bc_body(f, n, k);
}

static void __attribute__((constructor)) fx_bc_env(void) {
  const char *e = getenv("FX_BC");
  if (e && *e == '0') fx_bc_on = 0;
  fx_bc_stat = getenv("FX_BC_STAT") != NULL;
  e = getenv("FX_BC_AFTER");
  if (e && *e) fx_bc_after = atoi(e);
}
static void __attribute__((destructor)) fx_bc_report(void) {
  if (fx_bc_stat)
    fprintf(stderr, "bc: %zu codes, %zu instructions (%zu in the tree), %zu bytes, for %zu nodes with %zu bytes of side table\n", fx_bc_codes, fx_bc_insns, fx_bc_evals, fx_bc_bytes, fx_bc_nodes, fx_bc_nodes * sizeof(FxSide));
}
