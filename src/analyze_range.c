/* analyze_range.c -- which Integer `+`, `-` and `*` can never leave the
   machine word, so that they need no overflow check.

   A bound k says -2^k <= v <= 2^k - 1; RG_ANY says nothing. One is kept for
   every slot of the program: a local or a parameter, the instance variables
   of a name, the constants of a name and the values of the methods of a name.
   It holds for the whole run (no order of statements is read), and it grows
   from 0 until no write of the program raises it. Every value, every write
   and every caller without a rule here is RG_ANY, so a slot is bounded only
   where all that is written to it is known. A bound is of the Integers a slot
   holds; nil, true and false count as 0, and any other value is RG_ANY.

   A counter has no such bound: `i = i + 1` raises it by 1 for ever. After
   RG_ROUNDS rounds such a slot is slow, k = RG_SLOW: it holds what is below
   2^60 and grows by steps of at most 2^RG_STEP. It then takes 2^52 steps to
   double, days of nothing but these additions, so the bound means |v| <=
   2^k (1 + t) for a t below 1 (t is the steps done, over 2^52). Sums, literal
   factors and shifts keep that form; RG_TOP leaves a bit of the word free for
   the t. The product of two slow values, a slow value added to
   itself in its loop, and the like, stay checked. A 32-bit word is counted
   through in seconds and has no slow slots.

   The steps count only if they are taken: a C compiler that sees `c + 1` in a
   loop puts a product in the loop's place, and is past the word at once. So
   the addition that raises a slow slot is kept (IntRange.kept, rg_steps_kept):
   the C compiler has to have each result in a register. So is every operation
   of a method that may call itself. A call whose value a check used was no
   tail call, and a method with a check had an effect; without them the C
   compiler makes a loop of an endless recursion, or drops it, where the
   program raises SystemStackError.

   SP_RANGE_AUDIT (lib/spinel_rt.h) has a program check each bound it was
   compiled with, `make range-audit`. */

#include "analyze_internal.h"
#include "builtin_names.h"
#include "call_plan.h"
#include "decide.h"
#include "holder.h"
#include "implicit_calls.h"
#include "repr.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define RG_ANY 63
#define RG_TOP 62        /* the largest bound an operation without a check may reach: half of the word's */
#define RG_SLOW 60
#define RG_STEP 8
#define RG_ROUNDS 12
#define RG_LEN 47        /* a length, a count or an index: what an address space can hold */

typedef struct { unsigned char k, nk, poison, written; } RgSlot;
/* one write into a slot: the value of node (op CSOP_NONE), the bound fix (RGW_FIX), slot node's bound (RGW_SLOT) or
   `slot op= rhs`. guard: the expression a loop's predicate keeps the slot's old value under (rg_guard), -1 for none;
   its steps are below 2^gsum */
typedef struct { int slot, node, rhs, op, guard; unsigned char fix, gsum; } RgWrite;
enum { RGW_FIX = -1, RGW_UNKNOWN = -2, RGW_SLOT = -3 };
/* The calls of one method name that pass np plain arguments (and with kw keywords): argument i goes into slot first + i,
   which every method of the name reads (rg_bind_calls), so a call costs the same whatever the number of methods. With
   builtin the receivers are of builtin classes. */
typedef struct { int np, first; unsigned char kw, builtin; } RgCalls;
typedef struct { const char *key; int slot; } RgKey;   /* what a keyword passes */
/* A call: from a scope to a method name, and from a name (the scopes' number and up) to its scopes. blk: what from does
   with a block of its own runs in to (or it is one of those of a name). */
typedef struct { int from, to, blk; } RgEdge;
typedef struct {
  int ret;                    /* the slot of the methods' values */
  int loose;                  /* a caller no node shows may pass them anything */
  int *ms, nms, cms;          /* the scopes that have the name, by class */
  int *mo, nmo;               /* those of the top level, of a module and of a reopened builtin: any receiver may have them */
  RgCalls *cl; int ncl, ccl;
  RgKey *ky; int nky, cky;
} RgMeth;
typedef struct {
  Compiler *c;
  const NodeTable *nt;
  const int *par;
  int top;                    /* RG_TOP, or a 32-bit word's 30 */
  RgSlot *s; int ns, cs;
  RgWrite *w; int nw, cw;
  int *rd;                    /* per node, the slot a read or an operator write reads, -1 for none; of a call, what it is (rg_call), RGC_ASK at first */
  unsigned char *memo; int *stamp; int round;
  ANameHash ivars, consts, meths, readers, writers, members, own, assigned;
  char **ownkey; int nown, cown;   /* the names made here (`@x` of an attribute `x`): own holds them; assigned has the constants the program assigns */
  int *iv_slot, *co_slot, civ, cco;   /* per name, its slot */
  RgMeth *m; int cm;          /* per method name */
  RgEdge *e; int ne, ce;
  unsigned char *cyc;         /* per scope and name: may it call itself? */
  unsigned char *step;        /* per node: an operation whose value reaches the slot it was made of */
  int all_loose, ivar_all, const_all, meth_any, evals, off, no_guard;
} RG;

static int rg_slot(RG *g) {
  SP_VEC_ENSURE(g->s, g->cs, g->ns + 1, 256);
  memset(&g->s[g->ns], 0, sizeof(RgSlot));
  return g->ns++;
}
static void rg_poison(RG *g, int s) { if (s >= 0) g->s[s].poison = 1; }
static int rg_named(RG *g, ANameHash *h, int **slots, int *cap, const char *nm) {
  int i = anh_find(h, nm);
  if (i >= 0) return (*slots)[i];
  anh_add(h, nm);
  i = anh_find(h, nm);
  SP_VEC_ENSURE(*slots, *cap, i + 1, 64);
  return (*slots)[i] = rg_slot(g);
}
/* name with pre put before it and the last cut characters left off, kept for the run */
static const char *rg_keep(RG *g, const char *pre, const char *nm, size_t cut) {
  size_t p = strlen(pre), l = strlen(nm) - cut;
  char *s = sp_xmalloc(p + l + 1);
  memcpy(s, pre, p); memcpy(s + p, nm, l); s[p + l] = 0;
  int i = anh_find(&g->own, s);
  if (i >= 0) { free(s); return g->ownkey[i]; }
  anh_add(&g->own, s);
  SP_VEC_ENSURE(g->ownkey, g->cown, g->nown + 1, 64);
  return g->ownkey[g->nown++] = s;
}
static int rg_ivar(RG *g, const char *nm) { return nm ? rg_named(g, &g->ivars, &g->iv_slot, &g->civ, nm) : -1; }
static int rg_attr(RG *g, const char *nm) { return rg_ivar(g, rg_keep(g, "@", nm, 0)); }   /* the variable of attribute nm */
static int rg_const(RG *g, const char *nm) { return nm ? rg_named(g, &g->consts, &g->co_slot, &g->cco, nm) : -1; }

static LocalVar *rg_lv(RG *g, int id) {
  const char *nm = nt_str(g->nt, id, "name");
  Scope *s = nm ? comp_scope_of(g->c, id) : NULL;
  return s ? scope_local(s, nm) : NULL;
}
static int rg_lv_slot(RG *g, LocalVar *lv) {
  if (!lv) return -1;
  if (!lv->range_slot) lv->range_slot = 1 + rg_slot(g);
  return lv->range_slot - 1;
}
static int rg_local(RG *g, int id) { return rg_lv_slot(g, rg_lv(g, id)); }

/* the least k with -2^k <= v < 2^k */
static int rg_lit_k(long long v) {
  int k = 0;
  if (v < 0) v = ~v;
  while (v) { k++; v >>= 1; }
  return k;
}
static int rg_int_lit(RG *g, int n, long long *v) {
  const NodeTable *nt = g->nt;
  int neg = 0;
  n = nt_paren_single(nt, n);
  if (n >= 0 && nt_kind(nt, n) == NK_CallNode && sp_streq(nt_str(nt, n, "name"), "-@")) {
    neg = 1;
    n = nt_paren_single(nt, nt_ref(nt, n, "receiver"));
  }
  if (n < 0 || nt_kind(nt, n) != NK_IntegerNode) return 0;
  long long x = nt_int(nt, n, "value", LLONG_MIN);
  if (nt_str(nt, n, "bigval") || x == LLONG_MIN || x > (1LL << 61) || x < -(1LL << 61)) return 0;
  *v = neg ? -x : x;
  return 1;
}

/* ---- the bound of an operation ---- */
static int rg_max(int a, int b) { return a > b ? a : b; }
static int rg_cap(RG *g, int k) { return k > g->top ? RG_ANY : k; }
static int rg_add(RG *g, int a, int b) {
  if (a == RG_ANY || b == RG_ANY) return RG_ANY;
  int hi = rg_max(a, b), lo = a < b ? a : b;
  if (hi == 0) return 1;
  if (hi >= RG_SLOW && lo <= RG_STEP) return hi;
  return rg_cap(g, hi + 1);
}
static int rg_factor(RG *g, int k, long long v) {
  int p = 0;
  while ((1LL << p) < v) p++;
  return rg_cap(g, k + p);
}
static int rg_mul(RG *g, int a, int b, int an, int bn) {
  long long v;
  if (a == RG_ANY || b == RG_ANY) return RG_ANY;
  if (bn >= 0 && rg_int_lit(g, bn, &v) && v >= 0) return rg_factor(g, a, v);
  if (an >= 0 && rg_int_lit(g, an, &v) && v >= 0) return rg_factor(g, b, v);
  return rg_cap(g, a + b + 1);
}
/* `& | ^` of two words of k bits is one of k bits. Not so for a slow value,
   which may be a little past 2^k: one operation can fill the bits below, and
   the next step carries into a new one, a bit a round of its loop. */
static int rg_bits(RG *g, int a, int b) {
  int hi = rg_max(a, b), lo = a < b ? a : b;
  return hi == RG_ANY ? RG_ANY : hi >= RG_SLOW && lo > RG_STEP ? rg_cap(g, hi + 1) : hi;
}
/* `a >> v`: a slow value may be a little past 2^a, and a shift rounds down */
static int rg_shr(RG *g, int a, long long v) {
  if (v < 0) return RG_ANY;
  if (v > 62 || g->top != RG_TOP) return a;
  if (a >= RG_SLOW) a = a == RG_ANY ? 63 : a + 1;
  return a > v ? rg_cap(g, a - (int)v) : 0;
}

static int rg_meth(RG *g, const char *nm) { return nm ? anh_find(&g->meths, nm) : -1; }
static int rg_eval(RG *g, int n);

/* The bound of `a op b`, the operator Integer's own on two Integers; an and
   bn are their nodes (-1 for none). */
static int rg_binop(RG *g, int op, int an, int bn, int a, int b) {
  long long v;
  switch (op) {
  case CSOP_ADD: case CSOP_SUB: return rg_add(g, a, b);
  case CSOP_MUL: return rg_mul(g, a, b, an, bn);
  case CSOP_DIV: return a == RG_ANY ? RG_ANY : rg_int_lit(g, bn, &v) && v > 0 ? a : rg_cap(g, a + 1);
  case CSOP_MOD: return rg_int_lit(g, bn, &v) && v > 0 ? rg_lit_k(v - 1) : b;
  case CSOP_BAND:
    if (rg_int_lit(g, bn, &v) && v >= 0) return rg_lit_k(v);
    if (an >= 0 && rg_int_lit(g, an, &v) && v >= 0) return rg_lit_k(v);
    return rg_bits(g, a, b);
  case CSOP_BOR: case CSOP_BXOR: return rg_bits(g, a, b);
  case CSOP_SHL: return a != RG_ANY && rg_int_lit(g, bn, &v) && v >= 0 && v < 62 ? rg_cap(g, a + (int)v) : RG_ANY;
  case CSOP_SHR: return rg_int_lit(g, bn, &v) ? rg_shr(g, a, v) : RG_ANY;
  case CSOP_CMP: return 1;
  default: return RG_ANY;
  }
}
/* the operator of Integer's own that call id is, on two Integers */
static CplanScalarOp rg_op_of(RG *g, int id) {
  CplanScalarOp op = cplan_low_bits_operator(g->c, id);
  if (op != CSOP_NONE) return op;
  int recv = nt_ref(g->nt, id, "receiver"), ac = 0;
  const int *av = call_args(g->nt, id, &ac);
  if (recv < 0 || ac > 1 || repr_as_ty(g->c, recv) != TY_INT || (ac == 1 && repr_as_ty(g->c, av[0]) != TY_INT)) return CSOP_NONE;
  op = cplan_scalar_operator(g->c, id);
  return op != CSOP_NONE ? op : cplan_int_bit_operator(g->c, id);
}
static CplanScalarOp rg_opname(const char *op) {
  if (!op || !op[0]) return CSOP_NONE;
  if (op[1]) return sp_streq(op, "<<") ? CSOP_SHL : sp_streq(op, ">>") ? CSOP_SHR : CSOP_NONE;
  switch (op[0]) {
  case '+': return CSOP_ADD;
  case '-': return CSOP_SUB;
  case '*': return CSOP_MUL;
  case '/': return CSOP_DIV;
  case '%': return CSOP_MOD;
  case '&': return CSOP_BAND;
  case '|': return CSOP_BOR;
  case '^': return CSOP_BXOR;
  default: return CSOP_NONE;
  }
}

/* ---- the value of a call ---- */

/* May a call of nm on an instance of class k (on the class object itself
   with sg), or on a self of that class, run a method of a builtin class? Any
   subclass of k, and what the program may mix into one, is asked with it. */
static int rg_may_run_builtin(RG *g, int k, int sg, const char *nm) {
  static const char *const mods[] = { "Process", "Math", "GC", "Marshal", "ObjectSpace", "FileTest", "Signal", "Etc", "Singleton", NULL };
  Compiler *c = g->c;
  if (!core_method_name_any(nm) && !builtin_cmethod_name_any(nm) && !builtin_method_known_any(nm)) {
    /* a name no core class has: an OpenStruct's or a delegator's own answer only */
    return k >= 0 && (comp_class_is_module(c, &c->classes[k]) || class_builtin_parent(c, k) != -116) && comp_method_in_chain(c, k, nm, NULL) < 0 &&
           comp_cmethod_in_chain(c, k, nm, NULL) < 0;
  }
  if (g->evals) return 1;
  if (k >= 0 && (comp_class_is_module(c, &c->classes[k]) || class_is_builtin_reopen(c, k) || class_builtin_parent(c, k) != -116)) return 1;
  if (object_instance_method_name(nm) || name_is_enumerable_module_method(nm) || str_in(nm, comparable_names)) return 1;
  if (sg && core_method_vis("Class", nm, 1, NULL)) return 1;
  for (int i = 0; mods[i]; i++) if (core_method_vis(mods[i], nm, 0, NULL) > 0 || builtin_cmethod_known(mods[i], nm)) return 1;
  return 0;
}
static int rg_break_value(const NodeTable *nt, int j, void *ud) { (void)ud; return nt_ref(nt, j, "arguments") >= 0; }
static int rg_len_recv(TyKind t) { return t == TY_STRING || ty_is_array(t) || ty_is_hash(t); }

/* What a call is, settled when it is first read: one of the program's methods (from 0, the index of its name), an operator
   on Integers, a value of a fixed bound, or one of the builtins whose bound its operands give. */
enum { RGC_ASK = -1, RGC_ANY = -2, RGC_ABS = -3, RGC_CLAMP = -4, RGC_ENDS = -5, RGC_FIX = -100, RGC_OP = -200 };   /* RGC_FIX - k, RGC_OP - op */

/* a builtin's value: a count, a byte, a character code, abs, the least of a literal Array */
static int rg_builtin(RG *g, int id, int recv, TyKind rt, const char *nm, int ac, int block) {
  const NodeTable *nt = g->nt;
  int wide = g->top == RG_TOP;
  if (comp_builtin_kind_reopen_mi(g->c, id, rt, nm) >= 0) return RGC_ANY;
  if (rg_len_recv(rt) && ac == 0 && block < 0 && (sp_streq(nm, "size") || sp_streq(nm, "length") || sp_streq(nm, "bytesize") || sp_streq(nm, "count")))
    return wide ? RGC_FIX - RG_LEN : RGC_ANY;
  if (rt == TY_STRING && sp_streq(nm, "getbyte") && ac == 1) return RGC_FIX - 8;
  if (rt == TY_STRING && sp_streq(nm, "ord") && ac == 0 && wide) return RGC_FIX - 32;   /* (GB18030's four bytes) */
  if (rt == TY_INT && sp_streq(nm, "abs") && ac == 0) return RGC_ABS;
  if (rt == TY_INT && sp_streq(nm, "clamp") && ac == 2 && an_name_binder_free(g->c, nm)) return RGC_CLAMP;   /* (Comparable's: Numeric may have one) */
  int lit = nt_paren_single(nt, recv);
  if (ac == 0 && block < 0 && lit >= 0 && nt_kind(nt, lit) == NK_ArrayNode && (sp_streq(nm, "min") || sp_streq(nm, "max"))) return RGC_ENDS;
  return RGC_ANY;
}
static int rg_call_kind(RG *g, int id) {
  const NodeTable *nt = g->nt;
  Compiler *c = g->c;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), block = nt_ref(nt, id, "block"), ac = 0;
  const int *av = call_args(nt, id, &ac);
  (void)av;
  size_t nl = nm ? strlen(nm) : 0;
  if (!nl || (nl > 1 && nm[nl - 1] == '=' && !strchr("=!<>", nm[nl - 2]))) return RGC_ANY;   /* (`x.a = v` is v, whatever a= answers) */
  if (recv >= 0 && ac <= 1) {
    CplanScalarOp op = rg_op_of(g, id);
    if (op != CSOP_NONE) return RGC_OP - (int)op;
  }
  /* (a break leaves the call with a value of its own) */
  if (block >= 0 && nt_kind(nt, block) == NK_BlockNode && vp_each_jump(nt, block, VJ_BREAK, rg_break_value, NULL)) return RGC_ANY;
  int k = -1, sg = 0, m = rg_meth(g, nm);
  if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
    Scope *s = comp_scope_of(c, id);
    if (!s) return RGC_ANY;
    k = s->class_id; sg = s->is_cmethod;
  }
  else {
    TyKind rt = infer_type(c, recv);
    if (ty_is_object(rt)) k = ty_object_class(rt);
    else if (m >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv)) && (k = const_node_class_index(c, recv)) >= 0 && comp_cmethod_in_chain(c, k, nm, NULL) >= 0) sg = 1;
    else return rg_builtin(g, id, recv, rt, nm, ac, block);
  }
  return m < 0 || g->meth_any || anh_has(&g->members, nm) || rg_may_run_builtin(g, k, sg, nm) ? RGC_ANY : m;
}
static int rg_call(RG *g, int id) {
  const NodeTable *nt = g->nt;
  int k = g->rd[id], ac = 0, recv = nt_ref(nt, id, "receiver");
  long long v;
  if (k == RGC_ASK) k = g->rd[id] = rg_call_kind(g, id);
  if (k >= 0) return g->s[g->m[k].ret].k;
  if (k == RGC_ANY) return RG_ANY;
  if (k <= RGC_FIX && k > RGC_OP) return RGC_FIX - k;
  const int *av = call_args(nt, id, &ac);
  if (k == RGC_ABS) { int a = rg_eval(g, recv); return a == RG_ANY ? RG_ANY : rg_cap(g, a + 1); }
  if (k == RGC_CLAMP) return rg_max(rg_eval(g, av[0]), rg_eval(g, av[1]));
  if (k == RGC_ENDS) {
    int en = 0, r = 0;
    const int *ev = nt_arr(nt, nt_paren_single(nt, recv), "elements", &en);
    for (int i = 0; i < en; i++) r = nt_arg_shape(nt_kind(nt, ev[i])) != 0 ? RG_ANY : rg_max(r, rg_eval(g, ev[i]));
    return r;
  }
  int op = RGC_OP - k, a = rg_eval(g, recv);
  if (op == CSOP_NEG) return rg_int_lit(g, id, &v) ? rg_lit_k(v) : a == RG_ANY ? RG_ANY : rg_cap(g, a + 1);
  if (op == CSOP_INVERT) return a;
  return ac == 1 ? rg_binop(g, op, recv, av[0], a, rg_eval(g, av[0])) : RG_ANY;
}

typedef struct { RG *g; int k; } RgV;
static int rg_leaf(const VpLeaf *l, void *ud) {
  RgV *v = ud;
  RG *g = v->g;
  const NodeTable *nt = g->nt;
  /* (a return's value is counted with the method's, a break's by rg_call) */
  if (l->kind == VPK_NIL || l->kind == VPK_JUMP) return 0;
  if (l->kind != VPK_EXPR) { v->k = RG_ANY; return 1; }
  int n = l->node, k = RG_ANY;
  long long x;
  switch (nt_kind(nt, n)) {
  case NK_IntegerNode: k = rg_int_lit(g, n, &x) ? rg_lit_k(x) : RG_ANY; break;
  case NK_NilNode: case NK_TrueNode: case NK_FalseNode: k = 0; break;
  case NK_CallNode: k = rg_call(g, n); break;
  case NK_LocalVariableWriteNode: case NK_InstanceVariableWriteNode: case NK_ConstantWriteNode: k = rg_eval(g, nt_ref(nt, n, "value")); break;
  default: if (g->rd[n] >= 0) k = g->s[g->rd[n]].k;   /* a read, or an operator's write */
  }
  if (k > v->k) v->k = k;
  return v->k == RG_ANY;
}
static int rg_eval(RG *g, int n) {
  if (n < 0) return 0;
  if (g->stamp[n] == g->round) return g->memo[n];
  g->stamp[n] = g->round;
  g->memo[n] = RG_ANY;   /* (what a cycle of nodes would read) */
  RgV v = { g, 0 };
  for_each_value_position(g->nt, n, VP_AND_LEFT, rg_leaf, &v);
  return g->memo[n] = (unsigned char)v.k;
}

/* ---- the loop guard: `i += 1` in `while i < e` ----
   The body runs only while i is below e, so a step leaves i at most the
   loop's steps above e. Only for a local that no closure holds, whose writes
   in the loop all step it the same way, each at most once a turn. */
typedef struct { const char *nm; Scope *sc; int up, ok; long long sum; int loop; } RgSteps;

static int rg_is_read(RG *g, int n, const RgSteps *st) {
  return n >= 0 && nt_kind(g->nt, n) == NK_LocalVariableReadNode && sp_streq(nt_str(g->nt, n, "name"), st->nm) && comp_scope_of(g->c, n) == st->sc;
}
/* Does predicate p (of a while, of an until with neg) hold only with the local below (above, stepping down) *e? */
static int rg_pred_bounds(RG *g, int p, const RgSteps *st, int neg, int *e) {
  const NodeTable *nt = g->nt;
  p = nt_paren_single(nt, p);
  if (p < 0) return 0;
  NodeKind k = nt_kind(nt, p);
  if (k == (neg ? NK_OrNode : NK_AndNode))
    return rg_pred_bounds(g, nt_ref(nt, p, "left"), st, neg, e) || rg_pred_bounds(g, nt_ref(nt, p, "right"), st, neg, e);
  if (k != NK_CallNode) return 0;
  CplanScalarOp op = cplan_scalar_operator(g->c, p);
  int r = nt_paren_single(nt, nt_ref(nt, p, "receiver")), ac = 0;
  const int *av = call_args(nt, p, &ac);
  if (ac != 1 || r < 0 || repr_as_ty(g->c, r) != TY_INT || repr_as_ty(g->c, av[0]) != TY_INT) return 0;
  int a = nt_paren_single(nt, av[0]), below = op == CSOP_LT || op == CSOP_LE;
  if (a < 0 || (!below && op != CSOP_GT && op != CSOP_GE)) return 0;
  if (rg_is_read(g, r, st)) *e = a;
  else if (rg_is_read(g, a, st)) { *e = r; below = !below; }
  else return 0;
  return (below != neg) == st->up;
}
/* the literal step of the write `i += v` or `i = i + v` (0: none) */
static long long rg_step_of(RG *g, int w, const RgSteps *st) {
  const NodeTable *nt = g->nt;
  long long v;
  if (nt_kind(nt, w) == NK_LocalVariableOperatorWriteNode) {
    CplanScalarOp op = rg_opname(nt_str(nt, w, "binary_operator"));
    if ((op != CSOP_ADD && op != CSOP_SUB) || !rg_int_lit(g, nt_ref(nt, w, "value"), &v)) return 0;
    return op == CSOP_ADD ? v : -v;
  }
  if (nt_kind(nt, w) != NK_LocalVariableWriteNode) return 0;
  int e = nt_paren_single(nt, nt_ref(nt, w, "value")), ac = 0;
  if (e < 0 || nt_kind(nt, e) != NK_CallNode) return 0;
  CplanScalarOp op = rg_op_of(g, e);
  if (op != CSOP_ADD && op != CSOP_SUB) return 0;
  const int *av = call_args(nt, e, &ac);
  if (ac != 1 || !rg_is_read(g, nt_paren_single(nt, nt_ref(nt, e, "receiver")), st) || !rg_int_lit(g, av[0], &v)) return 0;
  return op == CSOP_ADD ? v : -v;
}
/* the loop whose body runs n at most once a turn, -1 for none */
static int rg_loop_of(RG *g, int n) {
  const NodeTable *nt = g->nt;
  for (int d = 0, ch = n, p = g->par[n]; p >= 0 && d < 400; d++, ch = p, p = g->par[p]) {
    if (nt->par_nref[ch] != 1) return -1;
    switch (nt_kind(nt, p)) {
    case NK_StatementsNode: case NK_IfNode: case NK_ElseNode: case NK_UnlessNode: case NK_ParenthesesNode:
    case NK_CaseNode: case NK_WhenNode: case NK_AndNode: case NK_OrNode:
      break;
    case NK_WhileNode: case NK_UntilNode:
      /* (begin ... end while runs its body before it asks) */
      return nt_ref(nt, p, "statements") == ch && !nt_int(nt, p, "begin_modifier", 0) && !(nt_int(nt, p, "flags", 0) & 4) ? p : -1;
    default:
      return -1;
    }
  }
  return -1;
}
static void rg_steps(RG *g, int n, RgSteps *st, int depth) {
  const NodeTable *nt = g->nt;
  if (!st->ok) return;
  if (depth > 400) { st->ok = 0; return; }
  uint32_t t = nt_kind_traits(nt_kind(nt, n));
  if ((t & NTK_LOCAL) && (t & NTK_ANY_WRITE) && sp_streq(nt_str(nt, n, "name"), st->nm) && comp_scope_of(g->c, n) == st->sc) {
    long long v = rg_step_of(g, n, st);
    if (v == 0 || (v > 0) != st->up || v > (1 << 20) || v < -(1 << 20) || rg_loop_of(g, n) != st->loop) { st->ok = 0; return; }
    st->sum += v > 0 ? v : -v;
  }
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); ) rg_steps(g, ch, st, depth + 1);
}
static void rg_guard(RG *g, int id, LocalVar *lv, RgWrite *w) {
  const NodeTable *nt = g->nt;
  if (g->no_guard || !w || !lv || lv->is_cell) return;
  RgSteps st = { nt_str(nt, id, "name"), comp_scope_of(g->c, id), 1, 1, 0, -1 };
  long long v = rg_step_of(g, id, &st);
  int e = -1;
  if (!v || (st.loop = rg_loop_of(g, id)) < 0) return;
  st.up = v > 0;
  if (!rg_pred_bounds(g, nt_ref(nt, st.loop, "predicate"), &st, nt_kind(nt, st.loop) == NK_UntilNode, &e)) return;
  rg_steps(g, st.loop, &st, 0);
  if (st.ok) { w->guard = e; w->gsum = (unsigned char)rg_lit_k(st.sum); }
}

/* ---- the writes ---- */
static RgWrite *rg_write(RG *g, int slot, int node) {
  if (slot < 0) return NULL;
  SP_VEC_ENSURE(g->w, g->cw, g->nw + 1, 1024);
  RgWrite *w = &g->w[g->nw++];
  *w = (RgWrite){ slot, node, -1, CSOP_NONE, -1, 0, 0 };
  g->s[slot].written = 1;
  return w;
}
static void rg_write_fix(RG *g, int slot, int k) {
  RgWrite *w = g->top == RG_TOP ? rg_write(g, slot, -1) : NULL;
  if (w) { w->op = RGW_FIX; w->fix = (unsigned char)k; }
  else rg_poison(g, slot);
}
/* `slot op= rhs` at id: the operator is Integer's on an Integer slot (t) with an Integer value, and else may be a method */
static RgWrite *rg_write_op(RG *g, int slot, int id, TyKind t) {
  RgWrite *w = rg_write(g, slot, id);
  if (!w) return NULL;
  w->rhs = nt_ref(g->nt, id, "value");
  w->op = rg_opname(nt_str(g->nt, id, "binary_operator"));
  if (w->op == CSOP_NONE || t != TY_INT || repr_as_ty(g->c, w->rhs) != TY_INT) w->op = RGW_UNKNOWN;
  return w;
}
static void rg_params_poison(RG *g, Scope *s) {
  for (int i = 0; i < s->nlocals; i++) if (s->locals[i].is_param) rg_poison(g, rg_lv_slot(g, &s->locals[i]));
}
static int rg_param(RG *g, Scope *s, int pn) {
  const char *nm = nt_str(g->nt, pn, "name");
  return nm ? rg_lv_slot(g, scope_local(s, nm)) : -1;
}
static const char *rg_key_text(const NodeTable *nt, int n) {
  if (n < 0 || (nt_kind(nt, n) != NK_SymbolNode && nt_kind(nt, n) != NK_StringNode)) return NULL;
  const char *s = nt_str(nt, n, "value");
  return s ? s : nt_content(nt, n);
}
static void rg_meth_add(RG *g, const char *nm, int si) {
  int i = rg_meth(g, nm);
  if (i < 0) {
    anh_add(&g->meths, nm);
    i = rg_meth(g, nm);
    SP_VEC_ENSURE(g->m, g->cm, i + 1, 64);
    memset(&g->m[i], 0, sizeof(RgMeth));
    g->m[i].ret = rg_slot(g);
  }
  RgMeth *m = &g->m[i];
  if (si < 0) return;
  SP_VEC_ENSURE(m->ms, m->cms, m->nms + 1, 4);
  m->ms[m->nms++] = si;
}
/* a call that no node shows may run nm */
static void rg_loosen(RG *g, const char *nm) { int i = rg_meth(g, nm); if (i >= 0) g->m[i].loose = 1; }
/* ...and a method of that name may be made of something no def shows (an alias, define_method, attr_accessor under another name) */
static void rg_unknown_name(RG *g, const char *nm) {
  int i = rg_meth(g, nm);
  if (i >= 0) { g->m[i].loose = 1; rg_poison(g, g->m[i].ret); }
}
/* The slots argument i of a call goes into: those of the calls of its name and count, of the receivers it has. */
static int rg_calls(RG *g, RgMeth *m, int np, int kw, int builtin) {
  for (int i = 0; i < m->ncl; i++) if (m->cl[i].np == np && m->cl[i].kw == kw && m->cl[i].builtin == builtin) return m->cl[i].first;
  SP_VEC_ENSURE(m->cl, m->ccl, m->ncl + 1, 2);
  RgCalls *q = &m->cl[m->ncl++];
  *q = (RgCalls){ np, g->ns, (unsigned char)kw, (unsigned char)builtin };
  for (int i = 0; i < np; i++) rg_slot(g);
  return q->first;
}
static int rg_key_slot(RG *g, RgMeth *m, const char *key) {
  for (int i = 0; i < m->nky; i++) if (sp_streq(m->ky[i].key, key)) return m->ky[i].slot;
  SP_VEC_ENSURE(m->ky, m->cky, m->nky + 1, 4);
  m->ky[m->nky] = (RgKey){ key, rg_slot(g) };
  return m->ky[m->nky++].slot;
}
/* A call of method name i with these arguments. What is not a plain argument or a keyword by its name leaves the
   parameters unknown. */
static void rg_pass(RG *g, int i, int args, int builtin) {
  const NodeTable *nt = g->nt;
  RgMeth *m = &g->m[i];
  int ac = 0, en = 0;
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &ac) : NULL;
  int kh = ac && nt_kind(nt, av[ac - 1]) == NK_KeywordHashNode ? av[ac - 1] : -1, np = kh >= 0 ? ac - 1 : ac;
  if (m->loose) return;
  for (int j = 0; j < np; j++) if (nt_arg_shape(nt_kind(nt, av[j])) != 0) { m->loose = 1; return; }
  const int *ev = kh >= 0 ? nt_arr(nt, kh, "elements", &en) : NULL;
  for (int j = 0; j < en; j++) if (nt_kind(nt, ev[j]) != NK_AssocNode || !rg_key_text(nt, nt_ref(nt, ev[j], "key"))) { m->loose = 1; return; }
  int first = rg_calls(g, m, np, kh >= 0, builtin);
  for (int j = 0; j < np; j++) rg_write(g, first + j, av[j]);
  for (int j = 0; j < en; j++) rg_write(g, rg_key_slot(g, m, rg_key_text(nt, nt_ref(nt, ev[j], "key"))), nt_ref(nt, ev[j], "value"));
}
static void rg_from(RG *g, int slot, int src) {
  RgWrite *w = rg_write(g, slot, src);
  if (w) w->op = RGW_SLOT;
}
/* the calls q of the name m, bound to the parameters of its method s */
static void rg_bind(RG *g, Scope *s, const RgMeth *m, const RgCalls *q) {
  const NodeTable *nt = g->nt;
  int def = s->def_node, nr = 0, no = 0, npo = 0, nk = 0;
  if (def < 0 || nt_kind(nt, def) != NK_DefNode) { rg_params_poison(g, s); return; }
  int pn = nt_ref(nt, def, "parameters");
  if (pn < 0) return;
  const int *r = nt_arr(nt, pn, "requireds", &nr), *o = nt_arr(nt, pn, "optionals", &no), *kw = nt_arr(nt, pn, "keywords", &nk);
  int rest = nt_ref(nt, pn, "rest");
  nt_arr(nt, pn, "posts", &npo);
  if (npo || (rest >= 0 && nt_kind(nt, rest) != NK_RestParameterNode) || (q->kw && !nk && nt_ref(nt, pn, "keyword_rest") < 0)) { rg_params_poison(g, s); return; }
  if (q->np < nr || (q->np > nr + no && rest < 0)) return;   /* an ArgumentError */
  for (int i = 0; i < q->np && i < nr + no; i++) {
    int p = i < nr ? r[i] : o[i - nr];
    if (nt_kind(nt, p) != NK_RequiredParameterNode && nt_kind(nt, p) != NK_OptionalParameterNode) { rg_params_poison(g, s); return; }
    rg_from(g, rg_param(g, s, p), q->first + i);
  }
  for (int i = 0; q->kw && i < nk; i++)
    for (int j = 0; j < m->nky; j++)
      if (sp_streq(nt_str(nt, kw[i], "name"), m->ky[j].key)) rg_from(g, rg_param(g, s, kw[i]), m->ky[j].slot);
}
static void rg_bind_calls(RG *g) {
  for (int i = 0; i < g->meths.n; i++) {
    RgMeth *m = &g->m[i];
    for (int j = 0; j < m->nms; j++) if (m->loose) rg_params_poison(g, &g->c->scopes[m->ms[j]]);
    for (int q = 0; q < m->ncl && !m->loose; q++) {
      const int *v = m->cl[q].builtin ? m->mo : m->ms;
      int n = m->cl[q].builtin ? m->nmo : m->nms;
      for (int j = 0; j < n; j++) rg_bind(g, &g->c->scopes[v[j]], m, &m->cl[q]);
    }
  }
}
static int rg_any_receiver(RG *g, const Scope *s) {
  int k = s->class_id;
  return k < 0 || comp_class_is_module(g->c, &g->c->classes[k]) || class_is_builtin_reopen(g->c, k);
}
static const Scope *g_rg_scopes;
static int rg_scope_cmp(const void *a, const void *b) {
  int x = *(const int *)a, y = *(const int *)b, p = g_rg_scopes[x].class_id, q = g_rg_scopes[y].class_id;
  return p != q ? (p > q) - (p < q) : (x > y) - (x < y);
}
static void rg_sort_methods(RG *g) {
  g_rg_scopes = g->c->scopes;
  for (int i = 0; i < g->meths.n; i++) {
    RgMeth *m = &g->m[i];
    int cap = 0;
    qsort(m->ms, (size_t)m->nms, sizeof(int), rg_scope_cmp);
    for (int j = 0; j < m->nms; j++) if (rg_any_receiver(g, &g->c->scopes[m->ms[j]])) { SP_VEC_ENSURE(m->mo, cap, m->nmo + 1, 4); m->mo[m->nmo++] = m->ms[j]; }
  }
}
/* The method name i as class k finds it, on an instance (on the class object with sg): the first class's up its parents
   that has one, and those any receiver may have. An entry of its own; i where the parents are not all known. */
static int rg_from_class(RG *g, int i, int k, int sg) {
  Compiler *c = g->c;
  char b[32];
  if (g->m[i].loose) return i;
  snprintf(b, sizeof b, " %d %d", k, sg);
  const char *key = rg_keep(g, g->meths.key[i], b, 0);
  int e = rg_meth(g, key), found = 0;
  if (e >= 0) return e;
  int *v = NULL, n = 0, cap = 0;
  for (int d = 0; k >= 0 && !found; d++) {
    const RgMeth *m = &g->m[i];
    int lo = 0, hi = m->nms;
    if (d > 256) { free(v); return i; }
    while (lo < hi) { int mid = (lo + hi) / 2; if (c->scopes[m->ms[mid]].class_id < k) lo = mid + 1; else hi = mid; }
    for (; lo < m->nms && c->scopes[m->ms[lo]].class_id == k; lo++) {
      SP_VEC_ENSURE(v, cap, n + 1, 4);
      v[n++] = m->ms[lo];
      if (c->scopes[m->ms[lo]].is_cmethod == sg) found = 1;
    }
    int up = c->classes[k].parent;
    if (up < 0 && !found && class_builtin_superclass(c, k) == -116) {
      int sup = class_def_super(c->nt, c->classes[k].def_node);
      const char *sn = sup >= 0 ? nt_str(c->nt, sup, "name") : "Object";
      if (!sn || !nt_is_const_ref_kind(sup >= 0 ? nt_kind(c->nt, sup) : NK_ConstantReadNode) || (!sp_streq(sn, "Object") && !sp_streq(sn, "BasicObject"))) { free(v); return i; }
    }
    k = up;
  }
  rg_meth_add(g, key, -1);
  RgMeth *q = &g->m[rg_meth(g, key)], *m = &g->m[i];
  for (int j = 0; j < m->nmo; j++) { SP_VEC_ENSURE(v, cap, n + 1, 4); v[n++] = m->mo[j]; }
  q->ms = v; q->nms = n;
  return (int)(q - g->m);
}
static void rg_edge(RG *g, int from, int to, int blk) {
  if (from <= 0) return;   /* (nothing calls the top level) */
  SP_VEC_ENSURE(g->e, g->ce, g->ne + 1, 1024);
  g->e[g->ne++] = (RgEdge){ from, to, blk };
}
static int rg_scope_index(RG *g, int id) { Scope *s = comp_scope_of(g->c, id); return s ? (int)(s - g->c->scopes) : 0; }
/* What is on a cycle of the graph e of n nodes, or between two: what is left once those that lead nowhere, or that
   nothing leads to, are taken out, again and again. */
static unsigned char *rg_cycles(const RgEdge *e, int ne, int n) {
  unsigned char *in = sp_xmalloc((size_t)n + 1), *out = sp_xmalloc((size_t)n + 1), *cyc = sp_xmalloc((size_t)n + 1);
  memset(cyc, 1, (size_t)n + 1);
  for (int ch = 1, r = 0; ch && r < 200; r++) {   /* (what a longer chain leaves counts as on one) */
    ch = 0;
    memset(in, 0, (size_t)n + 1); memset(out, 0, (size_t)n + 1);
    for (int i = 0; i < ne; i++) if (cyc[e[i].from] && cyc[e[i].to]) out[e[i].from] = in[e[i].to] = 1;
    for (int i = 0; i < n; i++) if (cyc[i] && !(in[i] && out[i])) { cyc[i] = 0; ch = 1; }
  }
  free(in); free(out);
  return cyc;
}
/* the names a scope's method answers to, *n of them */
static void rg_names(RG *g, const Scope *s, const char *out[8], int *n) {
  const char *t[6] = { s->name, s->shadow_user, s->alias_of, s->def_node >= 0 ? nt_str(g->nt, s->def_node, "name") : NULL, comp_scope_user_name(s), NULL };
  *n = 0;
  for (int i = 0; i < 5; i++) {
    if (!t[i]) continue;
    const char *h = strchr(t[i], '#');   /* `m#pf`, a copy that yields to a Proc */
    const char *q = h && h != t[i] ? rg_keep(g, "", t[i], strlen(h)) : t[i];
    int dup = 0;
    for (int j = 0; j < *n; j++) if (sp_streq(out[j], q)) dup = 1;
    if (!dup) out[(*n)++] = q;
  }
}

typedef struct { RG *g; int slot; } RgRet;
static int rg_ret_jump(const NodeTable *nt, int j, void *ud) {
  RgRet *r = ud;
  int ac = 0, args = nt_ref(nt, j, "arguments");
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &ac) : NULL;
  if (ac == 1 && nt_arg_shape(nt_kind(nt, av[0])) == 0) rg_write(r->g, r->slot, av[0]);
  else if (ac > 0) rg_poison(r->g, r->slot);
  return 0;
}

/* The methods: their names, what enters each unseen, and their values. */
static void rg_methods(RG *g) {
  Compiler *c = g->c;
  const NodeTable *nt = g->nt;
  const char *nm[8];
  int n;
  for (int s = 1; s < c->nscopes; s++) {
    rg_names(g, &c->scopes[s], nm, &n);
    for (int i = 0; i < n; i++) { rg_meth_add(g, nm[i], s); rg_edge(g, c->nscopes + rg_meth(g, nm[i]), s, 1); }
  }
  if (rg_meth(g, "method_missing") >= 0) g->meth_any = 1;
  for (int i = 0; i < g->meths.n; i++) {
    const char *m = g->meths.key[i];
    int word = m[0] == '_' || (m[0] >= 'a' && m[0] <= 'z') || (m[0] >= 'A' && m[0] <= 'Z') || (unsigned char)m[0] >= 0x80;
    if (sp_streq(m, "initialize")) continue;
    if (g->all_loose || (!word && !sp_streq(m, "[]") && !sp_streq(m, "[]=")) || ic_core_callback(m, 0) || ic_core_callback(m, 1) ||
        method_name_implicitly_invoked(m) || is_implicitly_private_name(m) || is_check_funcall_name(m) || is_module_hook_name(m) ||
        is_basic_object_hook_name(m) || is_pattern_protocol_name(m) || (!c->names_by_value && an_name_run_spelled(c, m))) g->m[i].loose = 1;
  }
  for (int i = 0; i < c->dt_names.n; i++) rg_loosen(g, c->dt_names.key[i]);
  for (int s = 1; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    if (sc->is_ext_entry || sc->is_ext_method || scope_yields_by_proc(sc)) rg_params_poison(g, sc);
    rg_names(g, sc, nm, &n);
    /* `new` hands initialize what the program wrote, but not where a builtin makes the object: raise, a Struct's or a Data's new */
    int k = sc->class_id;
    for (int i = 0; i < n; i++)
      if (sp_streq(nm[i], "initialize") && (g->all_loose || k < 0 || class_has_exc_name(c, k) || class_builtin_parent(c, k) != -116 || class_is_builtin_reopen(c, k) ||
                                            c->classes[k].is_struct || c->classes[k].is_data)) rg_params_poison(g, sc);
    for (int i = 0; i < n; i++) {
      int r = g->m[rg_meth(g, nm[i])].ret;
      if (sc->def_node < 0 || nt_kind(nt, sc->def_node) != NK_DefNode || sc->is_ext_method) rg_poison(g, r);
      else if (sc->body < 0) g->s[r].written = 1;
      else {
        RgRet rr = { g, r };
        rg_write(g, r, sc->body);
        vp_each_jump(nt, sc->body, VJ_RETURN | VJ_BLOCKS_AS_PROCS, rg_ret_jump, &rr);
      }
    }
  }
  for (int k = 0; k < c->nclasses; k++)
    for (int i = 0; i < c->classes[k].naliases; i++) { rg_loosen(g, c->classes[k].alias_old[i]); rg_unknown_name(g, c->classes[k].alias_new[i]); }
}

/* a call's name as a writer: `x=` (0: none, `==` and `[]=` too) */
static int rg_setter(const char *nm, char b[256]) {
  size_t l = strlen(nm);
  if (l < 2 || l > 250 || nm[l - 1] != '=' || strchr("=!<>]~", nm[l - 2])) return 0;
  memcpy(b, nm, l - 1);
  b[l - 1] = 0;
  return 1;
}
/* attribute nm's reader, a method that answers its variable; a Struct's (st) is none of the program's */
static void rg_reader(RG *g, const char *nm, int st) {
  int v = rg_attr(g, nm);
  if (anh_has(st ? &g->members : &g->readers, nm)) return;
  anh_add(st ? &g->members : &g->readers, nm);
  if (st) { rg_poison(g, v); return; }
  if (rg_meth(g, nm) < 0) rg_meth_add(g, nm, -1);
  rg_from(g, g->m[rg_meth(g, nm)].ret, v);
}
/* The attributes: a reader's value is its variable's, a writer's call writes it (rg_node). A Struct's or a Data's members are
   no variables of the program. */
static void rg_attrs(RG *g) {
  Compiler *c = g->c;
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    int st = ci->is_struct || ci->is_data;
    for (int i = 0; i < ci->nreaders; i++) rg_reader(g, ci->readers[i], st);
    for (int i = 0; i < ci->nwriters; i++) { if (st) rg_poison(g, rg_attr(g, ci->writers[i])); else anh_add(&g->writers, ci->writers[i]); }
    for (int i = 0; i < ci->nsg_readers; i++) rg_reader(g, ci->sg_readers[i], 0);
    for (int i = 0; i < ci->nsg_writers; i++) anh_add(&g->writers, ci->sg_writers[i]);
  }
  if (g->all_loose) for (int i = 0; i < g->writers.n; i++) rg_poison(g, rg_attr(g, g->writers.key[i]));
  char b[256];
  for (int i = 0; i < c->dt_names.n; i++) if (rg_setter(c->dt_names.key[i], b)) rg_poison(g, rg_attr(g, b));
}

/* a block's parameter p at position 0 or 1: the iterators whose value is known */
static int rg_block_param(RG *g, int p, int slot) {
  const NodeTable *nt = g->nt;
  Compiler *c = g->c;
  int pl = g->par[p], bp = pl >= 0 ? g->par[pl] : -1, bl = bp >= 0 ? g->par[bp] : -1, call = bl >= 0 ? g->par[bl] : -1;
  if (call < 0 || nt_kind(nt, pl) != NK_ParametersNode || nt_kind(nt, bl) != NK_BlockNode || nt_kind(nt, call) != NK_CallNode || nt->par_nref[bl] != 1) return 0;
  int rq = 0, ac = 0, recv = nt_ref(nt, call, "receiver");
  const int *ra = nt_arr(nt, pl, "requireds", &rq), *av = call_args(nt, call, &ac);
  const char *cn = nt_str(nt, call, "name");
  if (!cn || recv < 0 || rg_meth(g, cn) >= 0) return 0;
  TyKind rt = infer_type(c, recv);
  if (rq == 1 && ac >= 1 && nt_kind(nt, recv) == NK_ConstantReadNode && sp_streq(nt_str(nt, recv, "name"), "Array") && const_node_class_index(c, recv) < 0 && !anh_has(&g->assigned, "Array") && sp_streq(cn, "new")) {
    rg_write_fix(g, slot, RG_LEN);
    return 1;
  }
  if (comp_builtin_kind_reopen_mi(c, call, rt, cn) >= 0) return 0;
  int rn = nt_paren_single(nt, recv);
  if (rq == 1 && rt == TY_INT && ac == 0 && sp_streq(cn, "times")) { rg_write(g, slot, recv); return 1; }
  if (rq == 1 && rt == TY_INT && ac == 1 && (sp_streq(cn, "upto") || sp_streq(cn, "downto"))) { rg_write(g, slot, recv); rg_write(g, slot, av[0]); return 1; }
  if (rq == 1 && rn >= 0 && nt_kind(nt, rn) == NK_RangeNode && ac == 0 && sp_streq(cn, "each") && nt_ref(nt, rn, "left") >= 0 && nt_ref(nt, rn, "right") >= 0) {
    int from = nt_ref(nt, rn, "left"), to = nt_ref(nt, rn, "right");
    if (repr_as_ty(c, from) != TY_INT || repr_as_ty(c, to) != TY_INT || repr_of(c, to).may_nil) return 0;   /* (to nil it has no end) */
    rg_write(g, slot, from); rg_write(g, slot, to);
    return 1;
  }
  if (rg_len_recv(rt) && ac == 0 && ((rq == 2 && ra[1] == p && sp_streq(cn, "each_with_index")) || (rq == 1 && rt != TY_STRING && sp_streq(cn, "each_index")))) {
    rg_write_fix(g, slot, RG_LEN);
    return 1;
  }
  return 0;
}
static int rg_is_decl(const char *nm) {
  static const char *const t[] = { "attr_reader", "attr_writer", "attr_accessor", "private", "public", "protected", "module_function", "private_class_method", "private_constant", NULL };
  return nm && str_in(nm, t);
}
/* does the Symbol id name no method: a keyword's or a Hash's key, an attribute declared, a visibility? */
static int rg_symbol_inert(RG *g, int id) {
  const NodeTable *nt = g->nt;
  int p = g->par[id], q = p >= 0 ? g->par[p] : -1;
  if (q < 0 || nt->par_nref[id] != 1) return 0;
  if (nt_kind(nt, p) == NK_AssocNode) return nt_ref(nt, p, "key") == id && nt_kind(nt, q) == NK_KeywordHashNode;
  return nt_kind(nt, p) == NK_ArgumentsNode && nt_kind(nt, q) == NK_CallNode && nt_ref(nt, q, "receiver") < 0 && rg_is_decl(nt_str(nt, q, "name"));
}
static void rg_param_node(RG *g, int id, NodeKind k) {
  const NodeTable *nt = g->nt;
  LocalVar *lv = rg_lv(g, id);
  int s = rg_lv_slot(g, lv), pl = g->par[id];
  if (s < 0) return;
  if (lv->is_param && pl >= 0 && nt_kind(nt, pl) == NK_ParametersNode && g->par[pl] >= 0 && nt_kind(nt, g->par[pl]) == NK_DefNode) {
    if (k == NK_OptionalParameterNode || k == NK_OptionalKeywordParameterNode) { rg_write(g, s, nt_ref(nt, id, "value")); return; }
    if (k == NK_RequiredParameterNode || k == NK_RequiredKeywordParameterNode) return;
  }
  if (k != NK_RequiredParameterNode || !rg_block_param(g, id, s)) rg_poison(g, s);
}
static void rg_call_node(RG *g, int id) {
  const NodeTable *nt = g->nt;
  Compiler *c = g->c;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), args = nt_ref(nt, id, "arguments"), ac = 0;
  const int *av = call_args(nt, id, &ac);
  char b[256];
  if (!nm) return;
  if (sp_streq(nm, "new") || sp_streq(nm, "allocate")) {
    int k = -1, skip = 0;
    if (recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv))) {
      k = const_node_class_index(c, recv);
      /* (a builtin's own: it makes no object of the program's) */
      skip = k < 0 && nt_kind(nt, recv) == NK_ConstantReadNode && is_builtin_class_name(nt_str(nt, recv, "name")) && !anh_has(&g->assigned, nt_str(nt, recv, "name"));
    }
    int i = rg_meth(g, "initialize");
    if (!skip && i >= 0) {
      rg_edge(g, rg_scope_index(g, id), c->nscopes + i, nt_ref(nt, id, "block") >= 0);
      rg_pass(g, k >= 0 ? rg_from_class(g, i, k, 0) : i, args, 0);
    }
  }
  else if (rg_setter(nm, b) && anh_find(&g->writers, b) >= 0) {
    if (ac == 1 && nt_arg_shape(nt_kind(nt, av[0])) == 0) rg_write(g, rg_attr(g, b), av[0]);
    else rg_poison(g, rg_attr(g, b));
  }
  int m = rg_meth(g, nm);
  if (m < 0) return;
  rg_edge(g, rg_scope_index(g, id), c->nscopes + m, nt_ref(nt, id, "block") >= 0);
  TyKind rt = recv >= 0 ? infer_type(c, recv) : TY_UNKNOWN;
  int plain = rt == TY_INT || rt == TY_FLOAT || rt == TY_STRING || rt == TY_SYMBOL || ty_is_array(rt) || ty_is_hash(rt);
  rg_pass(g, m, args, plain);
}
/* What the program can do anywhere: read before the walk of the nodes. */
static void rg_survey(RG *g) {
  Compiler *c = g->c;
  const NodeTable *nt = g->nt;
  static const char *const evals[] = { "instance_eval", "instance_exec", "class_eval", "module_eval", "class_exec", "module_exec", NULL };
  if (elab_runs_unseen(c) || c->n_cext_extensions || nt->has_cext_decls) { g->off = 1; return; }
  if (c->names_by_other) g->all_loose = g->meth_any = 1;
  if (elab_const_names_open(c)) g->const_all = 1;
  /* the names a computed send may take (desugar_dynamic_send) */
  for (int i = 0; i < c->dt_names.n; i++) {
    const char *nm = c->dt_names.key[i];
    if (an_is_by_name_word(nm) || sp_streq(nm, "const_set") || sp_streq(nm, "instance_variable_set") || sp_streq(nm, "remove_instance_variable"))
      g->all_loose = g->meth_any = g->ivar_all = g->const_all = 1;
  }
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    uint32_t t = nt_kind_traits(k);
    if ((t & NTK_CONST) && (t & NTK_ANY_WRITE) && nt_str(nt, id, "name")) anh_add(&g->assigned, nt_str(nt, id, "name"));
    if (k == NK_RedoNode || k == NK_RetryNode) g->no_guard = 1;
    else if (k == NK_ConstantReadNode || k == NK_ConstantPathNode) {
      const char *nm = nt_str(nt, id, "name");
      /* (what builds an object from data writes its variables unseen) */
      if (nm && (sp_streq(nm, "Marshal") || sp_streq(nm, "YAML") || sp_streq(nm, "Psych") || sp_streq(nm, "PStore"))) g->ivar_all = 1;
    }
    else if (k == NK_CallNode) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm) continue;
      if (sp_streq(nm, "binding") || sp_streq(nm, "local_variable_set")) { g->off = 1; return; }
      if (sp_streq(nm, "instance_variable_set") || sp_streq(nm, "remove_instance_variable")) g->ivar_all = 1;
      if (sp_streq(nm, "const_set")) g->const_all = 1;
      if (str_in(nm, evals)) g->evals = 1;
      if (is_send_family(nm) && !nt_pass_flag(nt, id, NT_PF_DYN_SEND_COMPLETE)) {
        int ac = 0;
        const int *av = call_args(nt, id, &ac);
        if (ac && !rg_key_text(nt, av[0])) g->all_loose = g->meth_any = 1;
      }
    }
    else if (k == NK_BlockArgumentNode) {
      /* (`&name`, a Symbol the program computed) */
      int e = nt_paren_single(nt, nt_ref(nt, id, "expression"));
      TyKind et = e >= 0 && !rg_key_text(nt, e) ? infer_type(c, e) : TY_PROC;
      if (et != TY_PROC && et != TY_METHOD && et != TY_NIL) g->all_loose = 1;
    }
  }
}
static void rg_node(RG *g, int id) {
  const NodeTable *nt = g->nt;
  Compiler *c = g->c;
  NodeKind k = nt_kind(nt, id);
  uint32_t t = nt_kind_traits(k);
  const char *nm = (t & NTK_NAMED_SLOT) ? nt_str(nt, id, "name") : NULL;
  char b[256];
  if (t & NTK_LOCAL) {
    LocalVar *lv = rg_lv(g, id);
    int s = rg_lv_slot(g, lv);
    if (t & NTK_READ) g->rd[id] = s;
    else if (t & NTK_PLAIN_W) rg_guard(g, id, lv, rg_write(g, s, nt_ref(nt, id, "value")));
    else if (t & NTK_LOGICAL_W) rg_write(g, s, nt_ref(nt, id, "value"));
    else if (t & NTK_OP_W) rg_guard(g, id, lv, rg_write_op(g, g->rd[id] = s, id, lv ? lv->type : TY_UNKNOWN));
    else rg_poison(g, s);
  }
  else if (t & NTK_IVAR) {
    int s = rg_ivar(g, nm);
    if (t & NTK_READ) g->rd[id] = s;
    else if (t & (NTK_PLAIN_W | NTK_LOGICAL_W)) rg_write(g, s, nt_ref(nt, id, "value"));
    else if (t & NTK_OP_W) rg_write_op(g, g->rd[id] = s, id, repr_as_ty(c, id));
    else rg_poison(g, s);
  }
  else if (t & NTK_CONST) {
    int s = rg_const(g, nm);
    /* (a name a builtin module has a constant of may be that one) */
    if (t & NTK_READ) g->rd[id] = is_cruby_scoped_const(nm) ? -1 : s;
    else if (t & NTK_PLAIN_W) rg_write(g, s, nt_ref(nt, id, "value"));
    else rg_poison(g, s);
  }
  else if ((t & NTK_CPATH) && (t & NTK_ANY_WRITE)) {
    int p = nt_ref(nt, id, "target");
    const char *cn = p >= 0 ? nt_str(nt, p, "name") : nm;
    if (cn) rg_poison(g, rg_const(g, cn)); else g->const_all = 1;
  }
  else if (t & NTK_CALL_W) {
    const char *rn = nt_str(nt, id, "read_name");
    if (!rn) rn = nt_str(nt, id, "name");
    if (!rn || strlen(rn) > 250) { g->off = 1; return; }
    if (!rg_setter(rn, b)) strcpy(b, rn);
    rg_poison(g, rg_attr(g, b));
    rg_loosen(g, b); strcat(b, "="); rg_loosen(g, b);
  }
  else if (t & NTK_INDEX_W) { rg_loosen(g, "[]"); rg_loosen(g, "[]="); }
  else if ((t & NTK_PARAM) || k == NK_BlockLocalVariableNode) { if (k != NK_BlockLocalVariableNode) rg_param_node(g, id, k); }
  else if (k == NK_SymbolNode || k == NK_StringNode) {
    const char *s = rg_key_text(nt, id);
    if (!s || rg_symbol_inert(g, id)) return;
    rg_unknown_name(g, s);
    if (sp_streq(s, "new") || sp_streq(s, "allocate")) rg_loosen(g, "initialize");
    if (rg_setter(s, b)) rg_poison(g, rg_attr(g, b));
  }
  else if (k == NK_ForwardingSuperNode || k == NK_SuperNode) {
    Scope *sc = comp_scope_of(c, id);
    const char *names[8];
    int n = 0;
    if (sc) rg_names(g, sc, names, &n);
    if (!n) { g->off = 1; return; }
    /* in the class itself too: the methods of a module it includes are copied into it. And Class#new calls initialize. */
    int in = sc->class_id >= 0 && !rg_any_receiver(g, sc) ? sc->class_id : -1;
    for (int i = 0; i < n; i++) {
      int nw = sp_streq(names[i], "new"), m = rg_meth(g, names[i]), at[3] = { m, m, nw ? rg_meth(g, "initialize") : -1 };
      if (m >= 0 && in >= 0) {
        at[0] = rg_from_class(g, m, in, sc->is_cmethod);
        at[1] = c->classes[in].parent >= 0 ? rg_from_class(g, m, c->classes[in].parent, sc->is_cmethod) : -1;
      }
      for (int j = 0; j < 3; j++) {
        if (at[j] < 0 || (j == 1 && at[1] == at[0])) continue;
        if (k == NK_SuperNode) rg_pass(g, at[j], nt_ref(nt, id, "arguments"), 0); else g->m[at[j]].loose = 1;
      }
      if (m >= 0) rg_edge(g, rg_scope_index(g, id), c->nscopes + m, 1);
      if (at[2] >= 0) rg_edge(g, rg_scope_index(g, id), c->nscopes + at[2], 1);
    }
  }
  else if (k == NK_CallNode) rg_call_node(g, id);
}

/* ---- the solution ---- */
static int rg_write_k(RG *g, const RgWrite *w) {
  int k, old = g->s[w->slot].k;
  if (w->op == RGW_FIX) return w->fix;
  if (w->op == RGW_SLOT) return g->s[w->node].k;
  if (w->op == RGW_UNKNOWN) return RG_ANY;
  k = w->op == CSOP_NONE ? rg_eval(g, w->node) : rg_binop(g, w->op, -1, w->rhs, old, rg_eval(g, w->rhs));
  int e = w->guard >= 0 ? rg_eval(g, w->guard) : RG_ANY;
  if (e != RG_ANY) {
    /* (at once, not a bit a round: RG_ROUNDS would end that) */
    int gk = rg_max(old, rg_cap(g, rg_max(e, w->gsum) + 1));
    if (gk < k || (k > old && gk < RG_SLOW)) k = gk;
  }
  return k;
}
static void rg_solve(RG *g) {
  rg_bind_calls(g);
  if (g->ivar_all) for (int i = 0; i < g->ivars.n; i++) rg_poison(g, g->iv_slot[i]);
  if (g->const_all) for (int i = 0; i < g->consts.n; i++) rg_poison(g, g->co_slot[i]);
  for (int i = 0; i < g->ns; i++) g->s[i].k = g->s[i].poison || !g->s[i].written ? RG_ANY : 0;
  for (int ch = 1; ch; ) {
    ch = 0;
    g->round++;
    for (int i = 0; i < g->nw; i++) {
      RgSlot *s = &g->s[g->w[i].slot];
      if (s->k == RG_ANY) continue;
      int k = rg_write_k(g, &g->w[i]);
      if (k <= s->k) continue;
      if (g->round > RG_ROUNDS && k < RG_SLOW) k = g->top == RG_TOP ? RG_SLOW : RG_ANY;
      s->k = (unsigned char)k;
      ch = 1;
    }
  }
  /* what the jump to RG_SLOW gave away: bounds that hold still hold after one more pass over every write */
  for (int r = 0; r < 3; r++) {
    g->round++;
    for (int i = 0; i < g->ns; i++) g->s[i].nk = 0;
    for (int i = 0; i < g->nw; i++) {
      RgSlot *s = &g->s[g->w[i].slot];
      int k = rg_write_k(g, &g->w[i]);
      if (k > s->nk) s->nk = (unsigned char)k;
    }
    for (int i = 0; i < g->ns; i++) if (g->s[i].k != RG_ANY && g->s[i].nk < g->s[i].k) g->s[i].k = g->s[i].nk;
  }
  g->round++;
}

/* ---- the answers ---- */
static int rg_is_checked(int op) { return op == CSOP_ADD || op == CSOP_SUB || op == CSOP_MUL; }
/* The slots and operations the value of n is made of: an edge from each slot to slot `to`, or with mark each operation
   marked a step. */
typedef struct { RG *g; int to, mark; } RgParts;
static void rg_parts(RG *g, int n, int to, int mark);
static int rg_part(const VpLeaf *l, void *ud) {
  RgParts *p = ud;
  RG *g = p->g;
  const NodeTable *nt = g->nt;
  int n = l->node, ac = 0;
  if (l->kind != VPK_EXPR) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_LocalVariableWriteNode || k == NK_InstanceVariableWriteNode || k == NK_ConstantWriteNode) rg_parts(g, nt_ref(nt, n, "value"), p->to, p->mark);
  else if (k == NK_CallNode && g->rd[n] < 0) {
    if (g->rd[n] == RGC_ANY || (g->rd[n] <= RGC_FIX && g->rd[n] > RGC_OP)) return 0;
    if (p->mark) g->step[n] = 1;
    const int *av = call_args(nt, n, &ac);
    rg_parts(g, nt_ref(nt, n, "receiver"), p->to, p->mark);
    for (int i = 0; i < ac; i++) rg_parts(g, av[i], p->to, p->mark);
  }
  else if (k == NK_ArrayNode) {
    const int *ev = nt_arr(nt, n, "elements", &ac);
    for (int i = 0; i < ac; i++) rg_parts(g, ev[i], p->to, p->mark);
  }
  else if (!p->mark && g->rd[n] >= 0) rg_edge(g, 1 + (k == NK_CallNode ? g->m[g->rd[n]].ret : g->rd[n]), 1 + p->to, 0);
  return 0;
}
static void rg_parts(RG *g, int n, int to, int mark) {
  RgParts p = { g, to, mark };
  if (n >= 0) for_each_value_position(g->nt, n, VP_AND_LEFT, rg_part, &p);
}
/* The operations whose value comes back to the slot it was made of, over any number of slots (the graph of calls is done
   with: the edges are the slots' now). */
static void rg_steps_kept(RG *g) {
  g->step = sp_xcalloc((size_t)g->nt->count + 1, 1);
  g->ne = 0;
  unsigned char *cyc = NULL;
  for (int mark = 0; mark < 2; mark++) {
    for (int i = 0; i < g->nw; i++) {
      const RgWrite *w = &g->w[i];
      if (g->s[w->slot].k == RG_ANY || w->op == RGW_FIX || w->op == RGW_UNKNOWN || (mark && !cyc[1 + w->slot])) continue;
      if (w->op == RGW_SLOT) { if (!mark) rg_edge(g, 1 + w->node, 1 + w->slot, 0); continue; }
      if (w->op != CSOP_NONE) { if (mark) g->step[w->node] = 1; else rg_edge(g, 1 + w->slot, 1 + w->slot, 0); }
      rg_parts(g, w->op == CSOP_NONE ? w->node : w->rhs, w->slot, mark);
    }
    if (!mark) cyc = rg_cycles(g->e, g->ne, g->ns + 1);
  }
  free(cyc);
}
static void rg_prove(RG *g, int node, int key, int a, int b, int r) {
  Compiler *c = g->c;
  if (r == RG_ANY || !decide_node(c->nt, node, "int-range", NULL)) return;
  SP_VEC_ENSURE(c->int_ranges, c->cint_ranges, c->nint_ranges + 1, 256);
  c->int_ranges[c->nint_ranges++] = (IntRange){ key, (unsigned char)a, (unsigned char)b, (unsigned char)r, (r >= RG_SLOW && g->step[node]) || g->cyc[rg_scope_index(g, node)] };
}
static int rg_range_cmp(const void *a, const void *b) { int x = ((const IntRange *)a)->key, y = ((const IntRange *)b)->key; return (x > y) - (x < y); }
static void rg_answers(RG *g) {
  const NodeTable *nt = g->nt;
  /* what may call itself, and what is handed a block by such a one: it runs it */
  g->cyc = rg_cycles(g->e, g->ne, g->c->nscopes + g->meths.n);
  for (int ch = 1; ch; ) {
    ch = 0;
    for (int i = 0; i < g->ne; i++) if (g->e[i].blk && g->cyc[g->e[i].from] && !g->cyc[g->e[i].to]) g->cyc[g->e[i].to] = 1, ch = 1;
  }
  rg_steps_kept(g);
  for (int id = 0; id < nt->count; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    if (g->rd[id] == RGC_ASK) rg_call(g, id);
    int op = g->rd[id] <= RGC_OP ? RGC_OP - g->rd[id] : CSOP_NONE;
    if (!rg_is_checked(op)) continue;
    int r = nt_ref(nt, id, "receiver"), ac = 0;
    const int *av = call_args(nt, id, &ac);
    int a = rg_eval(g, r), b = rg_eval(g, av[0]);
    rg_prove(g, id, 2 * id, a, b, rg_binop(g, op, r, av[0], a, b));
  }
  for (int i = 0; i < g->nw; i++) {
    const RgWrite *w = &g->w[i];
    if (rg_is_checked(w->op) && nt->par_nref[w->rhs] == 1) rg_prove(g, w->node, 2 * w->rhs + 1, g->s[w->slot].k, rg_eval(g, w->rhs), rg_write_k(g, w));
  }
  if (g->c->nint_ranges) qsort(g->c->int_ranges, (size_t)g->c->nint_ranges, sizeof(IntRange), rg_range_cmp);
}
const IntRange *an_int_range(const Compiler *c, int id, int opa) {
  int key = 2 * id + (opa != 0), lo = 0, hi = c->nint_ranges - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2, k = c->int_ranges[mid].key;
    if (k == key) return &c->int_ranges[mid];
    if (k < key) lo = mid + 1; else hi = mid - 1;
  }
  return NULL;
}

static void rg_free(RG *g) {
  for (int i = 0; i < g->meths.n; i++) { free(g->m[i].ms); free(g->m[i].mo); free(g->m[i].cl); free(g->m[i].ky); }
  free(g->m); free(g->iv_slot); free(g->co_slot);
  free(g->s); free(g->w); free(g->e); free(g->cyc); free(g->step); free(g->rd); free(g->memo); free(g->stamp);
  anh_free(&g->ivars); anh_free(&g->consts); anh_free(&g->meths); anh_free(&g->readers); anh_free(&g->writers); anh_free(&g->members);
  anh_free(&g->own); anh_free(&g->assigned);
  for (int i = 0; i < g->nown; i++) free(g->ownkey[i]);
  free(g->ownkey);
}
void an_int_ranges(Compiler *c) {
  RG g0, *g = &g0;
  size_t nn = (size_t)c->nt->count + 1;
  c->nint_ranges = 0;
  if (g_wrap_mode || g_promote_mode) return;
  memset(g, 0, sizeof *g);
  g->c = c; g->nt = c->nt;
  g->top = sp_target_int_bits == 32 ? 30 : RG_TOP;
  g->par = comp_parent_map(c);
  if (!g->par || !c->nt->par_nref) return;
  rg_survey(g);
  if (!g->off) {
    g->rd = sp_xmalloc(sizeof(int) * nn);
    for (size_t i = 0; i < nn; i++) g->rd[i] = -1;
    g->memo = sp_xcalloc(nn, 1);
    g->stamp = sp_xcalloc(nn, sizeof(int));
    for (int s = 0; s < c->nscopes; s++) {
      Scope *sc = &c->scopes[s];
      for (int i = 0; i < sc->nlocals; i++) sc->locals[i].range_slot = 0;
      if (sc->env_host || sc->has_env_child) for (int i = 0; i < sc->nlocals; i++) rg_poison(g, rg_lv_slot(g, &sc->locals[i]));
    }
    rg_methods(g);
    rg_sort_methods(g);
    rg_attrs(g);
    for (int id = 0; id < c->nt->count && !g->off; id++) rg_node(g, id);
  }
  if (!g->off) {
    rg_solve(g);
    rg_answers(g);
  }
  rg_free(g);
}
