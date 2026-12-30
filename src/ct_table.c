/* A table's initializer, run when the program is compiled (ct_table.h). */
#include <math.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "ct_table.h"
#include "sp_xalloc.h"
#include "types.h"

/* ---- the lowered tree ---- */

typedef enum {
  O_INT, O_FLT, O_NIL, O_TRUE, O_FALSE,
  O_LGET,     /* a: slot */
  O_LSET,     /* a: slot, b: value */
  O_SEQ,      /* a: first kid, b: count; the last one's value */
  O_IF,       /* a: condition, b: then or -1, c: else or -1 */
  O_AND, O_OR,/* a, b */
  O_NOT,      /* a */
  O_WHILE,    /* a: condition, b: body or -1, sub: 1 for `until` */
  O_ARY,      /* a: first kid, b: count */
  O_BIN,      /* sub: the operator (TbBin), a: receiver, b: argument */
  O_UN,       /* sub: the method (TbUn), a: receiver */
  O_IDXSET,   /* a: receiver, b: index, c: value */
  O_CALL2,    /* sub: the method (TbCall2), a: receiver, b: argument */
  O_RANGE_A,  /* (lo..hi).to_a: a: lo, b: hi, sub: exclusive */
  O_ANEW,     /* Array.new(a), Array.new(a, b), Array.new(a) { c }: b, c or -1 */
  O_ITER      /* sub: the method (TbIter), c: block; over a Range (flag: a lo, b hi)
                 or over the value of a, with argument b or -1 */
} TbOpKind;

typedef enum {
  B_ADD, B_SUB, B_MUL, B_DIV, B_MOD, B_POW, B_AND, B_OR, B_XOR, B_SHL, B_SHR, B_IDX,
  B_EQ, B_NE, B_LT, B_LE, B_GT, B_GE, B_CMP, B__N
} TbBin;
static const char *const tb_bin_name[B__N] = {
  "+", "-", "*", "/", "%", "**", "&", "|", "^", "<<", ">>", "[]", "==", "!=", "<", "<=", ">", ">=", "<=>" };

typedef enum {
  U_NEG, U_POS, U_INV, U_ABS, U_SUCC, U_PRED, U_EVEN, U_ODD, U_ZERO, U_TO_I, U_TO_F,
  U_FLOOR, U_CEIL, U_ROUND,
  U_SIZE, U_FIRST, U_LAST, U_EMPTY, U_REVERSE, U_TRANSPOSE, U_FLATTEN, U_DUP, U_TO_A,
  U_FREEZE, U_SUM, U_MIN, U_MAX, U_SORT, U_COMPACT, U__N
} TbUn;
/* a method of no argument: its names (a second spelling in `alt`) */
static const struct { const char *name, *alt; } tb_un_name[U__N] = {
  { "-@", NULL }, { "+@", NULL }, { "~", NULL }, { "abs", "magnitude" }, { "succ", "next" }, { "pred", NULL },
  { "even?", NULL }, { "odd?", NULL }, { "zero?", NULL }, { "to_i", "to_int" }, { "to_f", NULL },
  { "floor", NULL }, { "ceil", NULL }, { "round", NULL },
  { "size", "length" }, { "first", NULL }, { "last", NULL }, { "empty?", NULL }, { "reverse", NULL },
  { "transpose", NULL }, { "flatten", NULL }, { "dup", NULL }, { "to_a", NULL },
  { "freeze", NULL }, { "sum", NULL }, { "min", NULL }, { "max", NULL }, { "sort", NULL }, { "compact", NULL } };

typedef enum { C_PUSH, C_ROTATE, C_TAKE, C_DROP, C_ZIP, C__N } TbCall2;
static const char *const tb_call2_name[C__N] = { "push", "rotate", "take", "drop", "zip" };

typedef enum {
  I_MAP, I_EACH, I_FLAT_MAP, I_SELECT, I_REJECT, I_EACH_WITH_INDEX, I_MAP_WITH_INDEX,
  I_INJECT, I_SUM, I_TIMES, I_TIMES_MAP, I_UPTO, I_DOWNTO, I__N
} TbIter;
static const char *const tb_iter_name[I__N] = { "map", "each", "flat_map", "select", "reject", "each_with_index",
                                                "map", "inject", "sum", "times", "times", "upto", "downto" };

typedef struct {
  unsigned char op, sub, flag;
  unsigned char rep;   /* 1 + the form of an Array this operation answers (TbLimits.rep_of), 0 until asked */
  int a, b, c;
  union { long long i; double f; } k;
  int node;
} TbOp;

/* a block: its parameters' slots, the slots of every local it declares
   (each call of the block starts them nil) and its body (-1: empty) */
typedef struct { int scope; int np; int ps[2]; int *loc; int nloc; int body; } TbBlk;
typedef struct { int decl; const char *name; } TbSlot;

typedef struct {
  const NodeTable *nt;
  TbResult *r;
  TbLimits lim;
  TbOp *op; int nop, cop;
  int *kid; int nkid, ckid;
  TbBlk *blk; int nblk, cblk;
  TbSlot *slot; int nslot, cslot;
  int *scope; int nscope, cscope;   /* the blocks the node being lowered stands in */
  int *stk; int nstk, cstk;         /* the kids of the lists being lowered */
  TbVal *val;                       /* a value per slot */
  TbRan seen[64];                   /* methods lately recorded as run (tb_ran) */
  /* the methods the expression calls by their second name (`length`, which
     this file runs as `size`): a program that changes that one alone changes
     what the expression does */
  struct { const char *name, *said; } *alt; int nalt, calt;
  jmp_buf stop;
} TbRun;

static void tb_fail(TbRun *e, const char *why, int node) {
  e->r->why = why; e->r->why_node = node;
  longjmp(e->stop, 1);
}

#define TB_GROW(p, n, c, add) do { \
    if ((n) + (add) > (c)) { (c) = ((n) + (add)) * 2 + 16; (p) = sp_xrealloc((p), sizeof *(p) * (size_t)(c)); } \
  } while (0)

static int tb_op(TbRun *e, int kind, int node) {
  TB_GROW(e->op, e->nop, e->cop, 1);
  TbOp *o = &e->op[e->nop];
  memset(o, 0, sizeof *o);
  o->op = (unsigned char)kind; o->a = o->b = o->c = -1; o->node = node;
  return e->nop++;
}

/* ---- lowering ---- */

static int tb_lower(TbRun *e, int node);

/* the expression calls method `name` as `said` */
static void tb_said(TbRun *e, const char *name, const char *said) {
  if (sp_streq(name, said)) return;
  for (int i = 0; i < e->nalt; i++) if (sp_streq(e->alt[i].name, name) && sp_streq(e->alt[i].said, said)) return;
  TB_GROW(e->alt, e->nalt, e->calt, 1);
  e->alt[e->nalt].name = name; e->alt[e->nalt].said = said;
  e->nalt++;
}

/* the slot of local `name` that scope `decl` declares, made on first use;
   -1 where the scope is none of the expression's own blocks (a local of
   the code around the expression: its value is not the run's to know) */
static int tb_slot(TbRun *e, int decl, const char *name) {
  if (!name) return -1;
  int own = 0;
  for (int i = 0; i < e->nscope && !own; i++) own = e->scope[i] == decl;
  if (!own) return -1;
  for (int i = 0; i < e->nslot; i++)
    if (e->slot[i].decl == decl && sp_streq(e->slot[i].name, name)) return i;
  TB_GROW(e->slot, e->nslot, e->cslot, 1);
  e->slot[e->nslot].decl = decl; e->slot[e->nslot].name = name;
  return e->nslot++;
}

/* the kids of a list of nodes, lowered in order: the index of the first */
static int tb_lower_list(TbRun *e, const int *ids, int n) {
  int base = e->nstk;
  for (int i = 0; i < n; i++) {
    int k = tb_lower(e, ids[i]);
    TB_GROW(e->stk, e->nstk, e->cstk, 1);
    e->stk[e->nstk++] = k;
  }
  TB_GROW(e->kid, e->nkid, e->ckid, n);
  int first = e->nkid;
  for (int i = 0; i < n; i++) e->kid[e->nkid++] = e->stk[base + i];
  e->nstk = base;
  return first;
}

/* a StatementsNode, or -1 for none (nil) */
static int tb_lower_stmts(TbRun *e, int stmts) {
  if (stmts < 0) return -1;
  if (nt_kind(e->nt, stmts) != NK_StatementsNode) return tb_lower(e, stmts);
  int n = 0;
  const int *b = nt_arr(e->nt, stmts, "body", &n);
  if (n == 0) return -1;
  if (n == 1) return tb_lower(e, b[0]);
  int first = tb_lower_list(e, b, n);
  int o = tb_op(e, O_SEQ, stmts);
  e->op[o].a = first; e->op[o].b = n;
  return o;
}

/* the node inside any parentheses that hold one expression */
static int tb_unparen(const NodeTable *nt, int node) {
  while (node >= 0 && nt_kind(nt, node) == NK_ParenthesesNode) {
    int body = nt_ref(nt, node, "body"), n = 0;
    if (body < 0) return node;
    if (nt_kind(nt, body) != NK_StatementsNode) { node = body; continue; }
    const int *b = nt_arr(nt, body, "body", &n);
    if (n != 1) return node;
    node = b[0];
  }
  return node;
}

/* A block literal of two required parameters at most and nothing else (no
   optional, rest, keyword or block parameter, no block-local list, no
   numbered parameter): its record. */
static int tb_lower_block(TbRun *e, int blk) {
  const NodeTable *nt = e->nt;
  if (nt_kind(nt, blk) != NK_BlockNode) tb_fail(e, "a block that is not a literal", blk);
  int bp = nt_ref(nt, blk, "parameters");
  int np = 0; const int *req = NULL;
  if (bp >= 0) {
    if (nt_kind(nt, bp) != NK_BlockParametersNode) tb_fail(e, "a numbered block parameter", blk);
    int ln = 0;
    nt_arr(nt, bp, "locals", &ln);
    if (ln) tb_fail(e, "a block-local variable list", blk);
    int ps = nt_ref(nt, bp, "parameters");
    if (ps >= 0) {
      static const char *const other[] = { "optionals", "keywords", "posts" };
      for (int i = 0; i < 3; i++) { int n = 0; nt_arr(nt, ps, other[i], &n); if (n) tb_fail(e, "a block parameter that is not a plain one", blk); }
      if (nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "keyword_rest") >= 0 || nt_ref(nt, ps, "block") >= 0)
        tb_fail(e, "a block parameter that is not a plain one", blk);
      req = nt_arr(nt, ps, "requireds", &np);
    }
  }
  if (np > 2) tb_fail(e, "a block of more than two parameters", blk);
  TB_GROW(e->scope, e->nscope, e->cscope, 1);
  e->scope[e->nscope++] = blk;
  int ps[2] = { -1, -1 };
  for (int i = 0; i < np; i++) {
    if (nt_kind(nt, req[i]) != NK_RequiredParameterNode) tb_fail(e, "a block parameter that is not a plain one", blk);
    ps[i] = tb_slot(e, blk, nt_str(nt, req[i], "name"));
    if (ps[i] < 0) tb_fail(e, "a block parameter without a name", blk);
  }
  if (np == 2 && ps[0] == ps[1]) tb_fail(e, "one name for two block parameters", blk);
  int body = tb_lower_stmts(e, nt_ref(nt, blk, "body"));
  e->nscope--;
  /* the locals of the block are the slots it declares: made while its body
     (and its parameters) lowered */
  int nloc = 0;
  for (int i = 0; i < e->nslot; i++) nloc += e->slot[i].decl == blk;
  TB_GROW(e->blk, e->nblk, e->cblk, 1);
  TbBlk *b = &e->blk[e->nblk];
  b->scope = blk; b->np = np; b->ps[0] = ps[0]; b->ps[1] = ps[1]; b->body = body;
  b->loc = nloc ? sp_xmalloc(sizeof *b->loc * (size_t)nloc) : NULL; b->nloc = 0;
  for (int i = 0; i < e->nslot; i++) if (e->slot[i].decl == blk) b->loc[b->nloc++] = i;
  return e->nblk++;
}

static int tb_find_un(const char *nm) {
  for (int i = 0; i < U__N; i++)
    if (sp_streq(tb_un_name[i].name, nm) || (tb_un_name[i].alt && sp_streq(tb_un_name[i].alt, nm))) return i;
  return -1;
}
static int tb_find_bin(const char *nm) {
  for (int i = 0; i < B__N; i++) if (sp_streq(tb_bin_name[i], nm)) return i;
  return -1;
}

/* a call of no block: `recv.name(args)` */
static int tb_lower_plain_call(TbRun *e, int call, const char *nm, int recv, const int *av, int argc) {
  const NodeTable *nt = e->nt;
  int inner = tb_unparen(nt, recv);
  /* Array.new(n) and Array.new(n, v) */
  if (nt_kind(nt, recv) == NK_ConstantReadNode && sp_streq(nt_str(nt, recv, "name"), "Array") && sp_streq(nm, "new") &&
      (argc == 1 || argc == 2)) {
    int o = tb_op(e, O_ANEW, call);
    int a = tb_lower(e, av[0]), b = argc == 2 ? tb_lower(e, av[1]) : -1;
    e->op[o].a = a; e->op[o].b = b;
    e->r->names_array = recv + 1;
    return o;
  }
  /* (lo..hi).to_a */
  if (nt_kind(nt, inner) == NK_RangeNode) {
    if (argc != 0 || !(sp_streq(nm, "to_a") || sp_streq(nm, "entries"))) tb_fail(e, "a Range method that is not followed", call);
    int lo = nt_ref(nt, inner, "left"), hi = nt_ref(nt, inner, "right");
    if (lo < 0 || hi < 0) tb_fail(e, "a Range without an end", inner);
    tb_said(e, "to_a", nm);
    int o = tb_op(e, O_RANGE_A, call);
    int a = tb_lower(e, lo), b = tb_lower(e, hi);
    e->op[o].a = a; e->op[o].b = b; e->op[o].sub = nt_range_excl(nt, inner);
    return o;
  }
  if (argc == 0) {
    if (sp_streq(nm, "!")) { int o = tb_op(e, O_NOT, call); int a = tb_lower(e, recv); e->op[o].a = a; return o; }
    int u = tb_find_un(nm);
    if (u < 0) tb_fail(e, "a method that is not followed", call);
    tb_said(e, tb_un_name[u].name, nm);
    int o = tb_op(e, O_UN, call);
    int a = tb_lower(e, recv);
    e->op[o].a = a; e->op[o].sub = (unsigned char)u;
    return o;
  }
  if (argc == 1) {
    int bn = tb_find_bin(nm), c2 = -1;
    for (int i = 0; bn < 0 && i < C__N; i++) if (sp_streq(tb_call2_name[i], nm)) c2 = i;
    if (bn < 0 && c2 < 0) tb_fail(e, "a method that is not followed", call);
    int o = tb_op(e, bn >= 0 ? O_BIN : O_CALL2, call);
    int a = tb_lower(e, recv), b = tb_lower(e, av[0]);
    e->op[o].a = a; e->op[o].b = b; e->op[o].sub = (unsigned char)(bn >= 0 ? bn : c2);
    return o;
  }
  if (argc == 2 && sp_streq(nm, "[]=")) {
    int o = tb_op(e, O_IDXSET, call);
    int a = tb_lower(e, recv), b = tb_lower(e, av[0]), c = tb_lower(e, av[1]);
    e->op[o].a = a; e->op[o].b = b; e->op[o].c = c;
    return o;
  }
  tb_fail(e, "a method that is not followed", call);
  return -1;
}

/* a call with a block literal */
static int tb_lower_block_call(TbRun *e, int call, const char *nm, int recv, const int *av, int argc, int blk) {
  const NodeTable *nt = e->nt;
  /* Array.new(n) { |i| ... } */
  if (nt_kind(nt, recv) == NK_ConstantReadNode && sp_streq(nt_str(nt, recv, "name"), "Array") && sp_streq(nm, "new")) {
    if (argc != 1) tb_fail(e, "Array.new with a block and not one argument", call);
    int o = tb_op(e, O_ANEW, call);
    int a = tb_lower(e, av[0]);
    int c = tb_lower_block(e, blk);
    e->op[o].a = a; e->op[o].c = c;
    e->r->names_array = recv + 1;
    return o;
  }
  int it = -1, need_arg = 0;
  /* `recv.map.with_index { |x, i| }`, `recv.each_with_index.map { |x, i| }`
     and `n.times.map { |i| }`: the method in front makes an Enumerator
     that the one with the block walks */
  int rk = nt_kind(nt, recv);
  if (rk == NK_CallNode && nt_ref(nt, recv, "block") < 0 && nt_ref(nt, recv, "arguments") < 0 &&
      !nt_safe_nav(nt, recv) && nt_ref(nt, recv, "receiver") >= 0 && argc == 0) {
    const char *rn = nt_str(nt, recv, "name");
    int pair = rn && ((sp_streq(rn, "map") && sp_streq(nm, "with_index")) || (sp_streq(rn, "collect") && sp_streq(nm, "with_index")) ||
                      (sp_streq(rn, "each_with_index") && (sp_streq(nm, "map") || sp_streq(nm, "collect"))));
    int tm = rn && sp_streq(rn, "times") && (sp_streq(nm, "map") || sp_streq(nm, "collect"));
    if (pair || tm) {
      tb_said(e, "map", sp_streq(rn, "collect") || sp_streq(nm, "collect") ? "collect" : "map");
      it = pair ? I_MAP_WITH_INDEX : I_TIMES_MAP;
      recv = nt_ref(nt, recv, "receiver");
    }
  }
  if (it < 0) {
    if (sp_streq(nm, "map") || sp_streq(nm, "collect")) it = I_MAP;
    else if (sp_streq(nm, "each")) it = I_EACH;
    else if (sp_streq(nm, "flat_map") || sp_streq(nm, "collect_concat")) it = I_FLAT_MAP;
    else if (sp_streq(nm, "select") || sp_streq(nm, "filter")) it = I_SELECT;
    else if (sp_streq(nm, "reject")) it = I_REJECT;
    else if (sp_streq(nm, "each_with_index")) it = I_EACH_WITH_INDEX;
    else if (sp_streq(nm, "inject") || sp_streq(nm, "reduce")) it = I_INJECT;
    else if (sp_streq(nm, "sum")) it = I_SUM;
    else if (sp_streq(nm, "times")) it = I_TIMES;
    else if (sp_streq(nm, "upto")) { it = I_UPTO; need_arg = 1; }
    else if (sp_streq(nm, "downto")) { it = I_DOWNTO; need_arg = 1; }
    else tb_fail(e, "a method with a block that is not followed", call);
    tb_said(e, tb_iter_name[it], nm);
    if (argc != need_arg && !(it == I_INJECT && argc <= 1)) tb_fail(e, "arguments the method with a block is not followed with", call);
  }
  int o = tb_op(e, O_ITER, call);
  e->op[o].sub = (unsigned char)it;
  int inner = tb_unparen(nt, recv);
  int a, b = -1;
  if (nt_kind(nt, inner) == NK_RangeNode) {
    if (it == I_TIMES || it == I_TIMES_MAP || it == I_UPTO || it == I_DOWNTO) tb_fail(e, "a Range method that is not followed", call);
    int lo = nt_ref(nt, inner, "left"), hi = nt_ref(nt, inner, "right");
    if (lo < 0 || hi < 0) tb_fail(e, "a Range without an end", inner);
    a = tb_lower(e, lo); b = tb_lower(e, hi);
    e->op[o].flag = (unsigned char)(1 | (nt_range_excl(nt, inner) ? 2 : 0));
    if (it == I_INJECT && argc == 1) tb_fail(e, "inject with a first value over a Range", call);
  } else {
    a = tb_lower(e, recv);
    if (argc == 1) b = tb_lower(e, av[0]);
  }
  int c = tb_lower_block(e, blk);
  if (it == I_INJECT && e->blk[c].np != 2) tb_fail(e, "inject with a block of other than two parameters", call);
  e->op[o].a = a; e->op[o].b = b; e->op[o].c = c;
  return o;
}

static int tb_lower(TbRun *e, int node) {
  const NodeTable *nt = e->nt;
  if (e->nop > 200000) tb_fail(e, "an expression too large", node);
  switch (nt_kind(nt, node)) {
  case NK_IntegerNode: {
    if (nt_str(nt, node, "bigval")) tb_fail(e, "an Integer literal past 64 bits", node);
    int o = tb_op(e, O_INT, node);
    e->op[o].k.i = nt_int(nt, node, "value", 0);
    return o;
  }
  case NK_FloatNode: {
    const char *t = nt_content(nt, node);
    char *end = NULL;
    double f = t ? strtod(t, &end) : 0;
    if (!t || !end || *end || !isfinite(f)) tb_fail(e, "a Float literal that is not a plain number", node);
    int o = tb_op(e, O_FLT, node);
    e->op[o].k.f = f;
    return o;
  }
  case NK_ConstantReadNode: {
    int lit = e->lim.lit_of ? e->lim.lit_of(e->lim.ctx, node) : -1;
    NodeKind lk = lit >= 0 ? nt_kind(nt, lit) : NK_NONE;
    if (lk != NK_IntegerNode && lk != NK_FloatNode) tb_fail(e, "a constant other than a number written once", node);
    return tb_lower(e, lit);
  }
  case NK_NilNode: return tb_op(e, O_NIL, node);
  case NK_TrueNode: return tb_op(e, O_TRUE, node);
  case NK_FalseNode: return tb_op(e, O_FALSE, node);
  case NK_ParenthesesNode: {
    int body = nt_ref(nt, node, "body");
    if (body < 0) return tb_op(e, O_NIL, node);
    int o = tb_lower_stmts(e, body);
    return o < 0 ? tb_op(e, O_NIL, node) : o;
  }
  case NK_StatementsNode: {
    int o = tb_lower_stmts(e, node);
    return o < 0 ? tb_op(e, O_NIL, node) : o;
  }
  case NK_LocalVariableReadNode: {
    int s = tb_slot(e, (int)nt_int(nt, node, "decl", -1), nt_str(nt, node, "name"));
    if (s < 0) tb_fail(e, "a local of the code around the expression", node);
    int o = tb_op(e, O_LGET, node);
    e->op[o].a = s;
    return o;
  }
  case NK_LocalVariableWriteNode: {
    int s = tb_slot(e, (int)nt_int(nt, node, "decl", -1), nt_str(nt, node, "name"));
    if (s < 0) tb_fail(e, "a local of the code around the expression", node);
    int o = tb_op(e, O_LSET, node);
    int v = tb_lower(e, nt_ref(nt, node, "value"));
    e->op[o].a = s; e->op[o].b = v;
    return o;
  }
  case NK_LocalVariableOperatorWriteNode: {
    /* `x op= v` is `x = x op v` */
    int s = tb_slot(e, (int)nt_int(nt, node, "decl", -1), nt_str(nt, node, "name"));
    const char *opn = nt_str(nt, node, "binary_operator");
    int bn = opn ? tb_find_bin(opn) : -1;
    if (s < 0) tb_fail(e, "a local of the code around the expression", node);
    if (bn < 0 || bn == B_IDX) tb_fail(e, "an operator that is not followed", node);
    int o = tb_op(e, O_LSET, node);
    int g = tb_op(e, O_LGET, node);
    int b = tb_op(e, O_BIN, node);
    int v = tb_lower(e, nt_ref(nt, node, "value"));
    e->op[g].a = s;
    e->op[b].sub = (unsigned char)bn; e->op[b].a = g; e->op[b].b = v;
    e->op[o].a = s; e->op[o].b = b;
    return o;
  }
  case NK_IfNode: case NK_UnlessNode: {
    int un = nt_kind(nt, node) == NK_UnlessNode;
    int o = tb_op(e, O_IF, node);
    int c = tb_lower(e, nt_ref(nt, node, "predicate"));
    int t = tb_lower_stmts(e, nt_ref(nt, node, "statements"));
    int els = nt_ref(nt, node, un ? "else_clause" : "subsequent"), f = -1;
    if (els >= 0 && nt_kind(nt, els) == NK_ElseNode) f = tb_lower_stmts(e, nt_ref(nt, els, "statements"));
    else if (els >= 0 && !un && nt_kind(nt, els) == NK_IfNode) f = tb_lower(e, els);
    else if (els >= 0) tb_fail(e, "a conditional's branch that is not followed", els);
    e->op[o].a = c; e->op[o].b = un ? f : t; e->op[o].c = un ? t : f;
    return o;
  }
  case NK_AndNode: case NK_OrNode: {
    int o = tb_op(e, nt_kind(nt, node) == NK_AndNode ? O_AND : O_OR, node);
    int a = tb_lower(e, nt_ref(nt, node, "left")), b = tb_lower(e, nt_ref(nt, node, "right"));
    e->op[o].a = a; e->op[o].b = b;
    return o;
  }
  case NK_WhileNode: case NK_UntilNode: {
    /* (`begin ... end while c` runs its body first: not followed) */
    if (nt_loop_post(nt, node)) tb_fail(e, "a loop that runs its body first", node);
    int o = tb_op(e, O_WHILE, node);
    int c = tb_lower(e, nt_ref(nt, node, "predicate"));
    int b = tb_lower_stmts(e, nt_ref(nt, node, "statements"));
    e->op[o].a = c; e->op[o].b = b; e->op[o].sub = nt_kind(nt, node) == NK_UntilNode;
    return o;
  }
  case NK_ArrayNode: {
    int n = 0;
    const int *el = nt_arr(nt, node, "elements", &n);
    for (int i = 0; i < n; i++)
      if (nt_kind(nt, el[i]) == NK_SplatNode || nt_kind(nt, el[i]) == NK_KeywordHashNode) tb_fail(e, "an Array element that is not a plain value", el[i]);
    int first = tb_lower_list(e, el, n);
    int o = tb_op(e, O_ARY, node);
    e->op[o].a = first; e->op[o].b = n;
    return o;
  }
  case NK_CallNode: {
    const char *nm = nt_str(nt, node, "name");
    int recv = nt_ref(nt, node, "receiver"), an = nt_ref(nt, node, "arguments"), blk = nt_ref(nt, node, "block");
    if (!nm || recv < 0) tb_fail(e, "a call on self", node);
    if (nt_safe_nav(nt, node)) tb_fail(e, "a call with &.", node);
    if (nt_int(nt, node, "attr_write", 0) && !sp_streq(nm, "[]=")) tb_fail(e, "an attribute write", node);
    int argc = 0;
    const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &argc) : NULL;
    for (int i = 0; i < argc; i++) {
      NodeKind k = nt_kind(nt, av[i]);
      if (k == NK_SplatNode || k == NK_KeywordHashNode || k == NK_BlockArgumentNode || k == NK_ForwardingArgumentsNode)
        tb_fail(e, "an argument that is not a plain value", av[i]);
    }
    if (blk >= 0) return tb_lower_block_call(e, node, nm, recv, av, argc, blk);
    return tb_lower_plain_call(e, node, nm, recv, av, argc);
  }
  default:
    tb_fail(e, "a node that is not followed", node);
    return -1;
  }
}

/* ---- values ---- */

static inline TbVal tb_nil(void) { TbVal v; v.k = TB_NIL; v.u.i = 0; return v; }
static inline TbVal tb_int(long long i) { TbVal v; v.k = TB_INT; v.u.i = i; return v; }
static inline TbVal tb_flt(double f) { TbVal v; v.k = TB_FLT; v.u.f = f; return v; }
static inline TbVal tb_bool(int b) { TbVal v; v.k = b ? TB_TRUE : TB_FALSE; v.u.i = 0; return v; }
static inline int tb_truthy(TbVal v) { return v.k != TB_NIL && v.k != TB_FALSE; }

static const char *tb_cls(TbVal v) {
  switch (v.k) {
  case TB_NIL: return "NilClass";
  case TB_FALSE: return "FalseClass";
  case TB_TRUE: return "TrueClass";
  case TB_INT: return "Integer";
  case TB_FLT: return "Float";
  case TB_ARR: return "Array";
  default: return "Object";
  }
}

/* note that core method cls#meth ran (each once: the names are literals of
   this file, so the pointers tell them apart) */
static void tb_ran(TbRun *e, const char *cls, const char *meth, int meta) {
  TbResult *r = e->r;
  /* (asked once per element of a table; the names are literals, so the
     same call asks with the same pointers) */
  TbRan *s = &e->seen[((((uintptr_t)cls >> 3) * 31u) ^ ((uintptr_t)meth >> 3) ^ (unsigned)meta) & 63];
  if (s->meth == meth && s->cls == cls && s->meta == meta) return;
  s->cls = cls; s->meth = meth; s->meta = meta;
  for (int i = 0; i < r->nran; i++)
    if (r->ran[i].cls == cls && r->ran[i].meth == meth && r->ran[i].meta == meta) return;
  TB_GROW(r->ran, r->nran, r->cran, 1);
  r->ran[r->nran].cls = cls; r->ran[r->nran].meth = meth; r->ran[r->nran].meta = meta;
  r->nran++;
  for (int i = 0; i < e->nalt; i++) if (sp_streq(e->alt[i].name, meth)) tb_ran(e, cls, e->alt[i].said, meta);
}

/* `n` operations' worth of work */
static inline void tb_work(TbRun *e, long long n, int node) {
  e->r->steps += n;
  if (e->r->steps > e->lim.steps) {
    e->r->steps = e->lim.steps;   /* (the work asked for is not done) */
    tb_fail(e, "more work than the limit", node);
  }
}

/* `n` more elements allocated (and, each written once at least, that much
   work) */
static void tb_cells(TbRun *e, long long n, int node) {
  e->r->cells += n;
  if (e->r->cells > e->lim.cells) tb_fail(e, "more elements than the limit", node);
  tb_work(e, n, node);
}

/* What an Array costs besides its elements, in elements: its record and
   what the allocator adds. All of a run's Arrays are kept to its end. */
#define TB_ARR_CELLS 10

/* a new Array with room for `cap` elements, all Integers so far */
static int tb_arr_new(TbRun *e, int cap, int node) {
  TbResult *r = e->r;
  if (cap < 0) tb_fail(e, "an Array of negative size", node);
  tb_cells(e, (long long)cap + TB_ARR_CELLS, node);
  TB_GROW(r->arr, r->narr, r->carr, 1);
  TbArr *a = &r->arr[r->narr];
  memset(a, 0, sizeof *a);
  a->cap = cap; a->id = -1;
  a->iv = sp_xmalloc(sizeof *a->iv * (size_t)(cap ? cap : 1));
  return r->narr++;
}

static void tb_arr_room(TbRun *e, TbArr *a, int need, int node) {
  if (need <= a->cap) return;
  int nc = a->cap < 8 ? 8 : a->cap * 2;
  if (nc < need) nc = need;
  tb_cells(e, nc - a->cap, node);
  if (a->iv) a->iv = sp_xrealloc(a->iv, sizeof *a->iv * (size_t)nc);
  else a->v = sp_xrealloc(a->v, sizeof *a->v * (size_t)nc);
  a->cap = nc;
}

/* move the elements of an all-Integer Array to the boxed form */
static void tb_arr_box(TbArr *a) {
  if (!a->iv) return;
  a->v = sp_xmalloc(sizeof *a->v * (size_t)(a->cap ? a->cap : 1));
  for (int i = 0; i < a->len; i++) a->v[i] = tb_int(a->iv[i]);
  free(a->iv); a->iv = NULL;
}

static void tb_arr_push(TbRun *e, int ai, TbVal v, int node) {
  TbArr *a = &e->r->arr[ai];
  if (v.k == TB_VOID) tb_fail(e, "a value that is not followed", node);
  tb_arr_room(e, a, a->len + 1, node);
  if (a->iv && v.k == TB_INT) { a->iv[a->len++] = v.u.i; return; }
  tb_arr_box(a);
  a->v[a->len++] = v;
}

static void tb_arr_set(TbArr *a, int i, TbVal v) {
  if (a->iv && v.k == TB_INT) { a->iv[i] = v.u.i; return; }
  tb_arr_box(a);
  a->v[i] = v;
}

static inline TbVal tb_aval(int ai) { TbVal v; v.k = TB_ARR; v.u.a = ai; return v; }

/* an Array a run may store into: not frozen, and no block walking it */
static void tb_arr_writable(TbRun *e, int ai, int node) {
  const TbArr *a = &e->r->arr[ai];
  if (a->frozen) tb_fail(e, "a store into a frozen Array", node);
  if (a->walks) tb_fail(e, "a store into an Array a block is walking", node);
}

/* ---- the run ---- */

static TbVal tb_run(TbRun *e, int o);

/* an operand that must be an Integer */
static long long tb_need_int(TbRun *e, TbVal v, int node) {
  if (v.k != TB_INT) tb_fail(e, "an operand that is not an Integer", node);
  return v.u.i;
}

/* Does double f equal Integer i, as Ruby compares them: by value, with no
   rounding of i? Only an i a double holds exactly is followed. */
static double tb_exact(TbRun *e, long long i, int node) {
  if (i > (1LL << 53) || i < -(1LL << 53)) tb_fail(e, "an Integer past 2**53 compared or computed with a Float", node);
  return (double)i;
}

static TbVal tb_int_bin(TbRun *e, int sub, long long a, long long b, int node) {
  long long r;
  switch (sub) {
  case B_ADD: if (__builtin_add_overflow(a, b, &r)) break; return tb_int(r);
  case B_SUB: if (__builtin_sub_overflow(a, b, &r)) break; return tb_int(r);
  case B_MUL: if (__builtin_mul_overflow(a, b, &r)) break; return tb_int(r);
  case B_DIV:   /* rounds toward minus infinity */
    if (b == 0) tb_fail(e, "a division by zero", node);
    if (b == -1) { if (__builtin_sub_overflow(0LL, a, &r)) break; return tb_int(r); }
    r = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) r--;
    return tb_int(r);
  case B_MOD:   /* has the sign of the divisor */
    if (b == 0) tb_fail(e, "a division by zero", node);
    if (b == -1) return tb_int(0);
    r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) r += b;
    return tb_int(r);
  case B_POW: {
    if (b < 0) tb_fail(e, "a negative power of an Integer", node);
    long long acc = 1, base = a; int over = 0;
    if (b > 1) tb_work(e, (64 - __builtin_clzll((unsigned long long)b)) / 4, node);
    for (long long n = b; n > 0 && !over; n >>= 1) {
      if (n & 1) over |= __builtin_mul_overflow(acc, base, &acc);
      if (n > 1 && __builtin_mul_overflow(base, base, &base)) {
        /* the square is past 64 bits and still to be used */
        over = 1;
      }
    }
    if (over) break;
    return tb_int(acc);
  }
  case B_AND: return tb_int(a & b);
  case B_OR: return tb_int(a | b);
  case B_XOR: return tb_int(a ^ b);
  case B_SHL: case B_SHR: {
    /* a shift by a negative count is the other shift */
    int left = sub == B_SHL;
    if (b < 0) { if (b == INT64_MIN) break; left = !left; b = -b; }
    if (!left) return tb_int(b >= 63 ? (a < 0 ? -1 : 0) : a >> b);
    if (a == 0) return tb_int(0);
    if (b >= 63) break;
    r = (long long)((unsigned long long)a << b);
    if ((r >> b) != a) break;
    return tb_int(r);
  }
  case B_IDX:   /* bit b of a, in two's complement of any width */
    if (b < 0) return tb_int(0);
    return tb_int(b >= 63 ? (a < 0) : (a >> b) & 1);
  case B_EQ: return tb_bool(a == b);
  case B_NE: return tb_bool(a != b);
  case B_LT: return tb_bool(a < b);
  case B_LE: return tb_bool(a <= b);
  case B_GT: return tb_bool(a > b);
  case B_GE: return tb_bool(a >= b);
  case B_CMP: return tb_int(a < b ? -1 : a > b);
  default: tb_fail(e, "an operator that is not followed on Integers", node);
  }
  tb_fail(e, "an Integer result past 64 bits", node);
  return tb_nil();
}

static TbVal tb_flt_bin(TbRun *e, int sub, double a, double b, int node) {
  switch (sub) {
  case B_ADD: return tb_flt(a + b);
  case B_SUB: return tb_flt(a - b);
  case B_MUL: return tb_flt(a * b);
  case B_DIV: return tb_flt(a / b);
  case B_EQ: return tb_bool(a == b);
  case B_NE: return tb_bool(a != b);
  case B_LT: return tb_bool(a < b);
  case B_LE: return tb_bool(a <= b);
  case B_GT: return tb_bool(a > b);
  case B_GE: return tb_bool(a >= b);
  case B_CMP:
    if (isnan(a) || isnan(b)) tb_fail(e, "a comparison with NaN", node);
    return tb_int(a < b ? -1 : a > b);
  default: tb_fail(e, "an operator that is not followed on Floats", node);
  }
  return tb_nil();
}

static TbVal tb_arr_idx(TbRun *e, int ai, TbVal idx, int node) {
  const TbArr *a = &e->r->arr[ai];
  long long i = tb_need_int(e, idx, node);
  if (i < 0) i += a->len;
  if (i < 0 || i >= a->len) return tb_nil();
  return tb_arr_at(a, (int)i);
}

static TbVal tb_bin(TbRun *e, int sub, TbVal x, TbVal y, int node) {
  tb_ran(e, tb_cls(x), tb_bin_name[sub], 0);
  /* `!=` is `==` and `!`, both the receiver's */
  if (sub == B_NE) { tb_ran(e, tb_cls(x), "==", 0); tb_ran(e, tb_cls(x), "!", 0); }
  if (x.k == TB_INT && y.k == TB_INT) return tb_int_bin(e, sub, x.u.i, y.u.i, node);
  if ((x.k == TB_INT || x.k == TB_FLT) && (y.k == TB_INT || y.k == TB_FLT)) {
    /* one of them a Float: the Integer is the Float of its value */
    if (sub == B_IDX || sub == B_AND || sub == B_OR || sub == B_XOR || sub == B_SHL || sub == B_SHR)
      tb_fail(e, "an operator that is not followed on Floats", node);
    double a = x.k == TB_FLT ? x.u.f : tb_exact(e, x.u.i, node);
    double b = y.k == TB_FLT ? y.u.f : tb_exact(e, y.u.i, node);
    return tb_flt_bin(e, sub, a, b, node);
  }
  if (x.k == TB_ARR) {
    switch (sub) {
    case B_IDX: return tb_arr_idx(e, x.u.a, y, node);
    case B_SHL:
      tb_arr_writable(e, x.u.a, node);
      tb_arr_push(e, x.u.a, y, node);
      return x;
    case B_ADD: {
      if (y.k != TB_ARR) tb_fail(e, "an Array plus a value that is not one", node);
      int la = e->r->arr[x.u.a].len, lb = e->r->arr[y.u.a].len;
      if (la > INT32_MAX - lb) tb_fail(e, "more elements than the limit", node);
      int n = tb_arr_new(e, la + lb, node);
      for (int i = 0; i < la; i++) tb_arr_push(e, n, tb_arr_at(&e->r->arr[x.u.a], i), node);
      for (int i = 0; i < lb; i++) tb_arr_push(e, n, tb_arr_at(&e->r->arr[y.u.a], i), node);
      return tb_aval(n);
    }
    case B_MUL: {
      long long times = tb_need_int(e, y, node);
      int la = e->r->arr[x.u.a].len;
      if (times < 0) tb_fail(e, "an Array times a negative count", node);
      if (la == 0) times = 0;
      else if (times > INT32_MAX / la) tb_fail(e, "more elements than the limit", node);
      int n = tb_arr_new(e, (int)(la * times), node);
      for (long long t = 0; t < times; t++)
        for (int i = 0; i < la; i++) tb_arr_push(e, n, tb_arr_at(&e->r->arr[x.u.a], i), node);
      return tb_aval(n);
    }
    default: tb_fail(e, "an operator that is not followed on Arrays", node);
    }
  }
  /* `==` and `!=` of nil, true and false with anything but an Array are by
     identity; an Integer or a Float is never one of them */
  if ((sub == B_EQ || sub == B_NE) && x.k != TB_VOID && y.k != TB_VOID && y.k != TB_ARR) {
    int same = x.k == y.k && (x.k == TB_NIL || x.k == TB_TRUE || x.k == TB_FALSE);
    return tb_bool(sub == B_EQ ? same : !same);
  }
  tb_fail(e, "an operator on operands that are not followed", node);
  return tb_nil();
}

/* a Float as the Integer nearest by `how` (truncate, floor, ceil, round),
   where it is one of 64 bits */
static TbVal tb_flt_to_int(TbRun *e, double f, int node) {
  if (!isfinite(f) || f >= 9223372036854775808.0 || f < -9223372036854775808.0)
    tb_fail(e, "a Float that is no Integer of 64 bits", node);
  return tb_int((long long)f);
}

static int tb_cmp_num(TbRun *e, TbVal a, TbVal b, int node) {
  if (a.k == TB_INT && b.k == TB_INT) return a.u.i < b.u.i ? -1 : a.u.i > b.u.i;
  if (a.k == TB_FLT && b.k == TB_FLT) {
    if (isnan(a.u.f) || isnan(b.u.f)) tb_fail(e, "a comparison with NaN", node);
    return a.u.f < b.u.f ? -1 : a.u.f > b.u.f;
  }
  tb_fail(e, "a comparison of elements that are not all Integers or all Floats", node);
  return 0;
}
static TbRun *tb_sort_run;
static int tb_sort_node;
static int tb_sort_cmp(const void *pa, const void *pb) {
  return tb_cmp_num(tb_sort_run, *(const TbVal *)pa, *(const TbVal *)pb, tb_sort_node);
}

static void tb_flatten_into(TbRun *e, int dst, int src, int depth, int node) {
  if (depth > 64) tb_fail(e, "an Array nested too deep to flatten", node);
  tb_work(e, (long long)e->r->arr[src].len + 1, node);
  for (int i = 0; i < e->r->arr[src].len; i++) {
    TbVal v = tb_arr_at(&e->r->arr[src], i);
    if (v.k == TB_ARR) tb_flatten_into(e, dst, v.u.a, depth + 1, node);
    else tb_arr_push(e, dst, v, node);
  }
}

static TbVal tb_un(TbRun *e, int sub, TbVal x, int node) {
  tb_ran(e, tb_cls(x), tb_un_name[sub].name, 0);
  if (x.k == TB_INT) {
    long long a = x.u.i, r;
    switch (sub) {
    case U_NEG: if (__builtin_sub_overflow(0LL, a, &r)) break; return tb_int(r);
    case U_POS: case U_TO_I: case U_FLOOR: case U_CEIL: case U_ROUND: return x;
    case U_INV: return tb_int(~a);
    case U_ABS: if (a < 0 && __builtin_sub_overflow(0LL, a, &a)) break; return tb_int(a);
    case U_SUCC: if (__builtin_add_overflow(a, 1LL, &r)) break; return tb_int(r);
    case U_PRED: if (__builtin_sub_overflow(a, 1LL, &r)) break; return tb_int(r);
    case U_EVEN: return tb_bool((a & 1) == 0);
    case U_ODD: return tb_bool((a & 1) != 0);
    case U_ZERO: return tb_bool(a == 0);
    case U_TO_F: return tb_flt((double)a);
    default: tb_fail(e, "a method that is not followed on an Integer", node);
    }
    tb_fail(e, "an Integer result past 64 bits", node);
  }
  if (x.k == TB_FLT) {
    double f = x.u.f;
    switch (sub) {
    case U_NEG: return tb_flt(-f);
    case U_POS: case U_TO_F: return x;
    case U_ABS: return tb_flt(fabs(f));
    case U_ZERO: return tb_bool(f == 0);
    case U_TO_I: return tb_flt_to_int(e, trunc(f), node);
    case U_FLOOR: return tb_flt_to_int(e, floor(f), node);
    case U_CEIL: return tb_flt_to_int(e, ceil(f), node);
    case U_ROUND: return tb_flt_to_int(e, round(f), node);   /* half away from zero, as Float#round */
    default: tb_fail(e, "a method that is not followed on a Float", node);
    }
  }
  if (x.k != TB_ARR) tb_fail(e, "a method on a value it is not followed on", node);
  int ai = x.u.a, len = e->r->arr[ai].len;
  switch (sub) {
  case U_SIZE: return tb_int(len);
  case U_EMPTY: return tb_bool(len == 0);
  case U_FIRST: return len ? tb_arr_at(&e->r->arr[ai], 0) : tb_nil();
  case U_LAST: return len ? tb_arr_at(&e->r->arr[ai], len - 1) : tb_nil();
  case U_TO_A: return x;
  case U_FREEZE: e->r->arr[ai].frozen = 1; return x;
  case U_DUP: case U_REVERSE: case U_COMPACT: case U_SORT: {
    int n = tb_arr_new(e, len, node);
    for (int i = 0; i < len; i++) {
      TbVal v = tb_arr_at(&e->r->arr[ai], sub == U_REVERSE ? len - 1 - i : i);
      if (sub == U_COMPACT && v.k == TB_NIL) continue;
      tb_arr_push(e, n, v, node);
    }
    if (sub == U_SORT && len > 1) {
      /* (of Integers alone or Floats alone: a stable order is theirs, since
         equal ones cannot be told apart, but for the two zeros) */
      TbArr *s = &e->r->arr[n];
      tb_arr_box(s);
      tb_work(e, (long long)len * 32, node);
      for (int i = 0; i < len; i++)
        if (s->v[i].k == TB_FLT && s->v[i].u.f == 0) tb_fail(e, "a sort of Floats with a zero", node);
      tb_sort_run = e; tb_sort_node = node;
      tb_ran(e, tb_cls(s->v[0]), "<=>", 0);
      tb_cmp_num(e, s->v[0], s->v[1], node);
      for (int i = 1; i < len; i++) tb_cmp_num(e, s->v[0], s->v[i], node);
      qsort(s->v, (size_t)len, sizeof *s->v, tb_sort_cmp);
    }
    return tb_aval(n);
  }
  case U_FLATTEN: {
    int n = tb_arr_new(e, len, node);
    tb_flatten_into(e, n, ai, 0, node);
    return tb_aval(n);
  }
  case U_TRANSPOSE: {
    /* every row an Array of the first row's length, else Ruby raises */
    if (len == 0) return tb_aval(tb_arr_new(e, 0, node));
    tb_work(e, len, node);
    int w = -1;
    for (int i = 0; i < len; i++) {
      TbVal row = tb_arr_at(&e->r->arr[ai], i);
      if (row.k != TB_ARR) tb_fail(e, "a transpose of rows that are not Arrays", node);
      if (w < 0) w = e->r->arr[row.u.a].len;
      else if (e->r->arr[row.u.a].len != w) tb_fail(e, "a transpose of rows of different lengths", node);
    }
    /* The program's transpose (sp_poly_array_transpose) makes each column
       in the rows' form when all rows have one unboxed form, and boxed
       otherwise. */
    int crep = e->r->arr[tb_arr_at(&e->r->arr[ai], 0).u.a].rep;
    for (int i = 1; i < len; i++) {
      int rr = e->r->arr[tb_arr_at(&e->r->arr[ai], i).u.a].rep;
      if (rr != crep) crep = (rr == TB_REP_INT || rr == TB_REP_FLT || rr == TB_REP_POLY) &&
                             (crep == TB_REP_INT || crep == TB_REP_FLT || crep == TB_REP_POLY) ? TB_REP_POLY : TB_REP_ANY;
    }
    if (crep != TB_REP_INT && crep != TB_REP_FLT && crep != TB_REP_POLY) crep = TB_REP_ANY;
    int n = tb_arr_new(e, w, node);
    for (int c = 0; c < w; c++) {
      int col = tb_arr_new(e, len, node);
      e->r->arr[col].rep = (unsigned char)crep;
      for (int i = 0; i < len; i++) {
        TbVal row = tb_arr_at(&e->r->arr[ai], i);
        tb_arr_push(e, col, tb_arr_at(&e->r->arr[row.u.a], c), node);
      }
      tb_arr_push(e, n, tb_aval(col), node);
    }
    return tb_aval(n);
  }
  case U_SUM: {
    /* of Integers (a sum with a Float in it is rounded another way) */
    long long s = 0;
    tb_work(e, len, node);
    tb_ran(e, "Integer", "+", 0);
    for (int i = 0; i < len; i++) {
      TbVal v = tb_arr_at(&e->r->arr[ai], i);
      if (v.k != TB_INT) tb_fail(e, "a sum of elements that are not all Integers", node);
      if (__builtin_add_overflow(s, v.u.i, &s)) tb_fail(e, "an Integer result past 64 bits", node);
    }
    return tb_int(s);
  }
  case U_MIN: case U_MAX: {
    if (len == 0) return tb_nil();
    tb_work(e, len, node);
    tb_ran(e, tb_cls(tb_arr_at(&e->r->arr[ai], 0)), "<=>", 0);
    TbVal best = tb_arr_at(&e->r->arr[ai], 0);
    if (best.k == TB_FLT && best.u.f == 0 && len > 1) tb_fail(e, "a min or max of Floats with a zero", node);
    if (len == 1 && best.k != TB_INT && best.k != TB_FLT) tb_fail(e, "a min or max of an element that is no number", node);
    for (int i = 1; i < len; i++) {
      TbVal v = tb_arr_at(&e->r->arr[ai], i);
      if (v.k == TB_FLT && v.u.f == 0) tb_fail(e, "a min or max of Floats with a zero", node);
      int c = tb_cmp_num(e, v, best, node);
      if (sub == U_MIN ? c < 0 : c > 0) best = v;
    }
    return best;
  }
  default: tb_fail(e, "a method that is not followed on an Array", node);
  }
  return tb_nil();
}

static TbVal tb_call2(TbRun *e, int sub, TbVal x, TbVal y, int node) {
  tb_ran(e, tb_cls(x), tb_call2_name[sub], 0);
  if (x.k != TB_ARR) tb_fail(e, "a method on a value it is not followed on", node);
  int ai = x.u.a, len = e->r->arr[ai].len;
  switch (sub) {
  case C_PUSH:
    tb_arr_writable(e, ai, node);
    tb_arr_push(e, ai, y, node);
    return x;
  case C_ROTATE: case C_TAKE: case C_DROP: {
    long long k = tb_need_int(e, y, node);
    int from = 0, cnt = len;
    if (sub == C_ROTATE) { from = len ? (int)(((k % len) + len) % len) : 0; }
    else {
      if (k < 0) tb_fail(e, "a negative count", node);
      if (k > len) k = len;
      if (sub == C_TAKE) cnt = (int)k; else { from = (int)k; cnt = len - (int)k; }
    }
    int n = tb_arr_new(e, cnt, node);
    for (int i = 0; i < cnt; i++) tb_arr_push(e, n, tb_arr_at(&e->r->arr[ai], sub == C_ROTATE ? (from + i) % len : from + i), node);
    return tb_aval(n);
  }
  case C_ZIP: {
    if (y.k != TB_ARR) tb_fail(e, "a zip with a value that is not an Array", node);
    int n = tb_arr_new(e, len, node);
    for (int i = 0; i < len; i++) {
      int pair = tb_arr_new(e, 2, node);
      e->r->arr[pair].rep = TB_REP_ANY;   /* (made inside the method: its form is the runtime's choice) */
      tb_arr_push(e, pair, tb_arr_at(&e->r->arr[ai], i), node);
      tb_arr_push(e, pair, i < e->r->arr[y.u.a].len ? tb_arr_at(&e->r->arr[y.u.a], i) : tb_nil(), node);
      tb_arr_push(e, n, tb_aval(pair), node);
    }
    return tb_aval(n);
  }
  default: tb_fail(e, "a method that is not followed", node);
  }
  return tb_nil();
}

/* How many Integers lo..hi holds (lo...hi with excl): -1 where more than
   an Array may hold. */
static long long tb_span(long long lo, long long hi, int excl) {
  if (excl) { if (hi <= lo) return 0; hi--; }
  if (hi < lo) return 0;
  unsigned long long d = (unsigned long long)hi - (unsigned long long)lo;
  return d >= (unsigned long long)INT32_MAX ? -1 : (long long)d + 1;
}

/* one call of block `bi` with nv values: a block of two parameters given
   one value that is an Array takes its first two elements */
static TbVal tb_yield(TbRun *e, int bi, TbVal v0, TbVal v1, int nv, int node) {
  const TbBlk *b = &e->blk[bi];
  for (int i = 0; i < b->nloc; i++) e->val[b->loc[i]] = tb_nil();
  tb_work(e, b->nloc / 4, node);
  if (b->np == 2 && nv == 1) {
    if (v0.k == TB_ARR) {
      const TbArr *a = &e->r->arr[v0.u.a];
      v1 = a->len > 1 ? tb_arr_at(a, 1) : tb_nil();
      v0 = a->len > 0 ? tb_arr_at(a, 0) : tb_nil();
    } else v1 = tb_nil();
  }
  if (b->np >= 1) e->val[b->ps[0]] = v0;
  if (b->np == 2) e->val[b->ps[1]] = v1;
  return b->body >= 0 ? tb_run(e, b->body) : tb_nil();
}

static inline void tb_step(TbRun *e, int node) { tb_work(e, 1, node); }

/* note the core methods a method with a block takes on its receiver:
   the one named, and those it runs. A Range has `each` alone of its own:
   the others are Enumerable's, which run it. `x.map.with_index` and
   `x.each_with_index.map` go through an Enumerator (the source's spelling
   is not kept, so both are noted). */
static void tb_iter_ran(TbRun *e, int it, const char *cls) {
  tb_ran(e, cls, tb_iter_name[it], 0);
  if (it == I_TIMES || it == I_UPTO || it == I_DOWNTO) return;
  if (it != I_TIMES_MAP) tb_ran(e, cls, "each", 0);
  if (it == I_MAP_WITH_INDEX || it == I_TIMES_MAP) {
    tb_ran(e, "Enumerator", "map", 0);
    tb_ran(e, "Enumerator", "each", 0);
  }
  if (it == I_MAP_WITH_INDEX) {
    tb_ran(e, cls, "each_with_index", 0);
    tb_ran(e, "Enumerator", "with_index", 0);
    tb_ran(e, "Enumerator", "each_with_index", 0);
  }
}

static TbVal tb_iter(TbRun *e, const TbOp *o) {
  int it = o->sub, node = o->node, bi = o->c;
  long long lo = 0;           /* the Integers walked: `count` of them from lo, up or (downto) down */
  long long count = 0;
  int ai = -1;                /* or the Array */
  TbVal self = tb_nil();      /* what `times`, `upto` and `downto` answer: their receiver */
  TbVal acc = tb_nil(); int has_acc = 0;
  if (o->flag & 1) {
    int hi_op = o->b;
    lo = tb_need_int(e, tb_run(e, o->a), node);
    long long hi = tb_need_int(e, tb_run(e, hi_op), node);
    count = tb_span(lo, hi, (o->flag & 2) != 0);
    tb_iter_ran(e, it, "Range");
  } else {
    int arg = o->b;
    TbVal recv = tb_run(e, o->a);
    if (it == I_TIMES || it == I_TIMES_MAP) {
      long long n = tb_need_int(e, recv, node);
      count = n <= 0 ? 0 : n > INT32_MAX ? -1 : n;
      self = recv;
      tb_iter_ran(e, it, "Integer");
    } else if (it == I_UPTO || it == I_DOWNTO) {
      lo = tb_need_int(e, recv, node);
      long long hi = tb_need_int(e, tb_run(e, arg), node);
      count = it == I_UPTO ? tb_span(lo, hi, 0) : tb_span(hi, lo, 0);
      self = recv;
      tb_iter_ran(e, it, "Integer");
    } else {
      if (recv.k != TB_ARR) tb_fail(e, "a method with a block on a value it is not followed on", node);
      ai = recv.u.a;
      count = e->r->arr[ai].len;
      tb_iter_ran(e, it, "Array");
      if (it == I_INJECT && arg >= 0) {
        acc = tb_run(e, arg); has_acc = 1;
        if (acc.k == TB_VOID) tb_fail(e, "a value that is not followed", node);
      }
    }
  }
  if (count < 0) tb_fail(e, "more rounds than the limit", node);
  int down = it == I_DOWNTO;
  int sized = it == I_MAP || it == I_MAP_WITH_INDEX || it == I_TIMES_MAP;
  int out = sized || it == I_FLAT_MAP || it == I_SELECT || it == I_REJECT ? tb_arr_new(e, sized ? (int)count : 0, node) : -1;
  long long sum = 0;
  /* a store into the Array walked stops the run (tb_arr_writable), so its
     length and elements are the same in every round */
  if (ai >= 0) e->r->arr[ai].walks++;
  for (long long i = 0; i < count; i++) {
    tb_step(e, node);
    TbVal x = ai >= 0 ? tb_arr_at(&e->r->arr[ai], (int)i) : tb_int(down ? lo - i : lo + i);
    TbVal r;
    switch (it) {
    case I_MAP: case I_TIMES_MAP: tb_arr_push(e, out, tb_yield(e, bi, x, tb_nil(), 1, node), node); break;
    case I_MAP_WITH_INDEX: tb_arr_push(e, out, tb_yield(e, bi, x, tb_int(i), 2, node), node); break;
    case I_EACH: case I_TIMES: case I_UPTO: case I_DOWNTO: tb_yield(e, bi, x, tb_nil(), 1, node); break;
    case I_EACH_WITH_INDEX: tb_yield(e, bi, x, tb_int(i), 2, node); break;
    case I_FLAT_MAP:
      r = tb_yield(e, bi, x, tb_nil(), 1, node);
      if (r.k == TB_ARR) { for (int k = 0; k < e->r->arr[r.u.a].len; k++) tb_arr_push(e, out, tb_arr_at(&e->r->arr[r.u.a], k), node); }
      else tb_arr_push(e, out, r, node);
      break;
    case I_SELECT: case I_REJECT:
      if (tb_truthy(tb_yield(e, bi, x, tb_nil(), 1, node)) == (it == I_SELECT)) tb_arr_push(e, out, x, node);
      break;
    case I_INJECT:
      if (!has_acc) { acc = x; has_acc = 1; }
      else acc = tb_yield(e, bi, acc, x, 2, node);
      break;
    case I_SUM:
      r = tb_yield(e, bi, x, tb_nil(), 1, node);
      if (r.k != TB_INT) tb_fail(e, "a sum of values that are not all Integers", node);
      tb_ran(e, "Integer", "+", 0);
      if (__builtin_add_overflow(sum, r.u.i, &sum)) tb_fail(e, "an Integer result past 64 bits", node);
      break;
    default: tb_fail(e, "a method with a block that is not followed", node);
    }
  }
  if (ai >= 0) e->r->arr[ai].walks--;
  switch (it) {
  case I_EACH: case I_EACH_WITH_INDEX:
    if (ai >= 0) return tb_aval(ai);
    { TbVal v; v.k = TB_VOID; v.u.i = 0; return v; }   /* the Range */
  case I_TIMES: case I_UPTO: case I_DOWNTO: return self;
  case I_INJECT: return has_acc ? acc : tb_nil();
  case I_SUM: return tb_int(sum);
  default: return tb_aval(out);
  }
}

/* Array `ai` is the value of operation `oi`: the first operation an Array
   is the value of is the one that made it, and its type is the Array's
   form; a later one of another Array type would be a conversion. */
static void tb_rep_seen(TbRun *e, int ai, int oi) {
  TbOp *o = &e->op[oi];
  if (!o->rep) o->rep = (unsigned char)(1 + e->lim.rep_of(e->lim.ctx, o->node));
  int want = o->rep - 1;
  TbArr *a = &e->r->arr[ai];
  if (a->rep == TB_REP_NONE) a->rep = (unsigned char)(want != TB_REP_NONE ? want : TB_REP_ANY);
  else if (want != TB_REP_NONE && a->rep != want) a->rep = TB_REP_ANY;
}

static TbVal tb_run1(TbRun *e, int oi);
static TbVal tb_run(TbRun *e, int oi) {
  TbVal v = tb_run1(e, oi);
  if (v.k == TB_ARR && e->lim.rep_of) tb_rep_seen(e, v.u.a, oi);
  return v;
}

static TbVal tb_run1(TbRun *e, int oi) {
  const TbOp *o = &e->op[oi];
  tb_step(e, o->node);
  switch (o->op) {
  case O_INT: return tb_int(o->k.i);
  case O_FLT: return tb_flt(o->k.f);
  case O_NIL: return tb_nil();
  case O_TRUE: return tb_bool(1);
  case O_FALSE: return tb_bool(0);
  case O_LGET: return e->val[o->a];
  case O_LSET: { TbVal v = tb_run(e, o->b); if (v.k == TB_VOID) tb_fail(e, "a value that is not followed", o->node); e->val[e->op[oi].a] = v; return v; }
  case O_SEQ: {
    TbVal v = tb_nil();
    int first = o->a, n = o->b;
    for (int i = 0; i < n; i++) v = tb_run(e, e->kid[first + i]);
    return v;
  }
  case O_IF: {
    int c = tb_truthy(tb_run(e, o->a));
    int br = c ? e->op[oi].b : e->op[oi].c;
    return br >= 0 ? tb_run(e, br) : tb_nil();
  }
  case O_AND: { TbVal a = tb_run(e, o->a); return tb_truthy(a) ? tb_run(e, e->op[oi].b) : a; }
  case O_OR: { TbVal a = tb_run(e, o->a); return tb_truthy(a) ? a : tb_run(e, e->op[oi].b); }
  case O_NOT: {
    TbVal a = tb_run(e, o->a);
    if (a.k == TB_VOID) tb_fail(e, "a value that is not followed", o->node);
    tb_ran(e, tb_cls(a), "!", 0);
    return tb_bool(!tb_truthy(a));
  }
  case O_WHILE:
    for (;;) {
      tb_step(e, e->op[oi].node);
      if (tb_truthy(tb_run(e, e->op[oi].a)) == (e->op[oi].sub != 0)) break;
      if (e->op[oi].b >= 0) tb_run(e, e->op[oi].b);
    }
    return tb_nil();
  case O_ARY: {
    int first = o->a, n = o->b, node = o->node;
    int a = tb_arr_new(e, n, node);
    for (int i = 0; i < n; i++) {
      TbVal v = tb_run(e, e->kid[first + i]);
      if (v.k == TB_VOID) tb_fail(e, "a value that is not followed", node);
      tb_arr_push(e, a, v, node);
    }
    return tb_aval(a);
  }
  case O_BIN: {
    int sub = o->sub, node = o->node, b = o->b;
    TbVal x = tb_run(e, o->a);
    TbVal y = tb_run(e, b);
    if (x.k == TB_VOID || y.k == TB_VOID) tb_fail(e, "a value that is not followed", node);
    return tb_bin(e, sub, x, y, node);
  }
  case O_UN: {
    int sub = o->sub, node = o->node;
    TbVal x = tb_run(e, o->a);
    return tb_un(e, sub, x, node);
  }
  case O_CALL2: {
    int sub = o->sub, node = o->node, b = o->b;
    TbVal x = tb_run(e, o->a);
    TbVal y = tb_run(e, b);
    if (y.k == TB_VOID) tb_fail(e, "a value that is not followed", node);
    return tb_call2(e, sub, x, y, node);
  }
  case O_IDXSET: {
    int node = o->node, bi = o->b, ci = o->c;
    TbVal x = tb_run(e, o->a);
    TbVal idx = tb_run(e, bi);
    TbVal v = tb_run(e, ci);
    if (x.k != TB_ARR || v.k == TB_VOID) tb_fail(e, "an index store that is not followed", node);
    tb_ran(e, "Array", "[]=", 0);
    tb_arr_writable(e, x.u.a, node);
    long long i = tb_need_int(e, idx, node);
    int len = e->r->arr[x.u.a].len;
    if (i < 0) i += len;
    /* (a store past the end fills with nil in Ruby; only the next slot is followed) */
    if (i < 0 || i > len) tb_fail(e, "an index store outside the Array", node);
    if (i == len) tb_arr_push(e, x.u.a, v, node);
    else tb_arr_set(&e->r->arr[x.u.a], (int)i, v);
    return v;
  }
  case O_RANGE_A: {
    int node = o->node, excl = o->sub, b = o->b;
    long long lo = tb_need_int(e, tb_run(e, o->a), node);
    long long hi = tb_need_int(e, tb_run(e, b), node);
    tb_ran(e, "Range", "to_a", 0);
    tb_ran(e, "Range", "each", 0);
    long long count = tb_span(lo, hi, excl);
    if (count < 0) tb_fail(e, "more elements than the limit", node);
    int a = tb_arr_new(e, (int)count, node);
    for (long long i = 0; i < count; i++) tb_arr_push(e, a, tb_int(lo + i), node);
    return tb_aval(a);
  }
  case O_ANEW: {
    int node = o->node, bi = o->b, ci = o->c;
    long long n = tb_need_int(e, tb_run(e, o->a), node);
    if (n < 0 || n > INT32_MAX) tb_fail(e, "an Array size that is not followed", node);
    TbVal fill = bi >= 0 ? tb_run(e, bi) : tb_nil();
    if (fill.k == TB_VOID) tb_fail(e, "a value that is not followed", node);
    tb_ran(e, "Array", "new", 1);
    tb_ran(e, "Array", "initialize", 0);
    int a = tb_arr_new(e, (int)n, node);
    for (long long i = 0; i < n; i++) {
      tb_step(e, node);
      tb_arr_push(e, a, ci >= 0 ? tb_yield(e, ci, tb_int(i), tb_nil(), 1, node) : fill, node);
    }
    return tb_aval(a);
  }
  case O_ITER: return tb_iter(e, o);
  default: tb_fail(e, "an operation that is not followed", o->node);
  }
  return tb_nil();
}

/* ---- the entry ---- */

static void tb_run_free(TbRun *e) {
  for (int i = 0; i < e->nblk; i++) free(e->blk[i].loc);
  free(e->op); free(e->kid); free(e->blk); free(e->slot); free(e->scope); free(e->stk); free(e->val); free(e->alt);
}

int tb_eval(const NodeTable *nt, int node, const TbLimits *lim, TbResult *out) {
  TbRun e;
  memset(&e, 0, sizeof e);
  memset(out, 0, sizeof *out);
  out->why_node = -1;
  e.nt = nt; e.r = out; e.lim = *lim;
  int ok = 0;
  if (setjmp(e.stop) == 0) {
    int root = tb_lower(&e, node);
    e.val = sp_xcalloc((size_t)e.nslot + 1, sizeof *e.val);
    out->root = tb_run(&e, root);
    ok = out->root.k != TB_VOID;
    if (!ok) { out->why = "a value that is not followed"; out->why_node = node; }
  }
  tb_run_free(&e);
  return ok;
}

void tb_result_free(TbResult *r) {
  for (int i = 0; i < r->narr; i++) { free(r->arr[i].iv); free(r->arr[i].v); }
  free(r->arr); free(r->ran);
  memset(r, 0, sizeof *r);
}
