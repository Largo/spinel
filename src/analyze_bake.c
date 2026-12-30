/* Baked tables: the decision (see analyze_bake.h). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "analyze_bake.h"
#include "analyze_internal.h"
#include "ct_table.h"
#include "decide.h"
#include "repr.h"
#include "sp_xalloc.h"

long long g_opt_bake_bytes = 32LL << 20;

/* What the pass may cost the compiler: the operations of a table of a few
   million elements for the whole program, of which one constant may use up
   to half of what is left (so one that takes long, and is left as written
   after all, does not use up the later ones' share), and for each constant
   four cells for each element the budget lets the program hold (the rows a
   `transpose` reads, the pairs a `zip` makes). */
#define BAKE_STEPS 200000000LL
/* The words of a table's program (the Arrays to build on the heap) that
   are always allowed; past them it must be smaller than the data. */
#define BAKE_PROG_FREE 1024
#define BAKE_DEPTH 64   /* Arrays inside Arrays, at most */
/* The tables of files that may run a second time, at most: the program
   keeps the code as written beside each of these, and with a thousand of
   them the C compiler takes several times longer. */
#define BAKE_AGAIN 200

static BakedTable *g_baked;
static int g_nbaked, g_cbaked;
static int *g_baked_of;        /* by node: 1 + the index in g_baked, or 0 */
static int g_baked_of_n;
static long long g_baked_bytes;   /* table data decided so far */
static long long g_bake_steps;    /* operations left for the constants to come */
static int g_nagain;              /* tables decided so far in files that may run again */
static void bake_asked_free(void);

const BakedTable *an_baked_table(int node) {
  return node >= 0 && node < g_baked_of_n && g_baked_of[node] ? &g_baked[g_baked_of[node] - 1] : NULL;
}

int an_baked_count(void) { return g_nbaked; }
const BakedTable *an_baked_at(int index) { return index >= 0 && index < g_nbaked ? &g_baked[index] : NULL; }

static void baked_table_free(BakedTable *t) {
  free(t->iv); free(t->fv); free(t->iruns); free(t->fruns); free(t->prog);
  memset(t, 0, sizeof *t);
}

void an_bake_free(void) {
  for (int i = 0; i < g_nbaked; i++) baked_table_free(&g_baked[i]);
  free(g_baked); free(g_baked_of);
  g_baked = NULL; g_baked_of = NULL;
  g_nbaked = g_cbaked = g_baked_of_n = g_nagain = 0;
  g_baked_bytes = 0;
  bake_asked_free();
}

/* ---- what the evaluator asks ---- */

/* The Integer or Float literal a read of a constant stands for: the
   constant's only write, which no read can come before. */
static int bake_lit_of(void *ctx, int node) {
  Compiler *c = ctx;
  LocalVar *lv = comp_const_at(c, node);
  return lv && lv->const_lit > 0 && !lv->const_early && !lv->const_removed ? lv->const_lit - 1 : -1;
}

/* The form an Array that is the value of `node` has in the program. */
static int bake_rep_of(void *ctx, int node) {
  Compiler *c = ctx;
  TyKind t = repr_of(c, node).as_ty;
  /* An Integer or Float array that is made a general Array where it is
     boxed (a store of another kind reaches the box: box_lift_arr) has one
     form in a typed slot and another in a boxed one. */
  if (repr_array_box_lift(c, node, t)) return TB_REP_ANY;
  switch (t) {
  case TY_INT_ARRAY: return TB_REP_INT;
  case TY_FLOAT_ARRAY: return TB_REP_FLT;
  case TY_POLY_ARRAY: return TB_REP_POLY;
  case TY_INT_ARRAY_ARRAY: case TY_FLOAT_ARRAY_ARRAY: return TB_REP_ROWS;
  default: return ty_is_array(t) || ty_is_obj_array(t) ? TB_REP_ANY : TB_REP_NONE;
  }
}

/* ---- the value, turned into records and a list of arrays to build ---- */

enum { BK_INTS = 1, BK_FLTS, BK_INT_ROWS, BK_FLT_ROWS, BK_POLY };
/* the words of a table's program (lib/sp_array.c, SP_STATIC_TAB_*) */
enum { PW_INT, PW_INTS, PW_FLT, PW_NIL, PW_TRUE, PW_FALSE, PW_INT_ARRS, PW_FLT_ARRS, PW_ARR };

typedef struct {
  const TbResult *r;
  BakedTable *t;
  unsigned char *state;   /* per Array of the run: 0 not seen, 1 being walked, 2 placed */
  unsigned char *leaf;    /* ...1 an Integer record, 2 a Float record, 0 an array to build */
  long long *ref;         /* ...its record's or its array's number */
  long long civ, cfv, cprog;
  int ciruns, cfruns;
  double *fs; long long nfs, cfs;       /* the Floats general Arrays hold */
  long long *fsat; long long nfsat, cfsat;   /* where the program names one, to be moved past the records' Floats */
  long long ncont;
  const char *why;
} BakeWalk;

#define BK_GROW(p, n, c, add) do { \
    if ((n) + (add) > (c)) { (c) = ((n) + (add)) * 2 + 16; (p) = sp_xrealloc((p), sizeof *(p) * (size_t)(c)); } \
  } while (0)

static int bw_no(BakeWalk *w, const char *why) { if (!w->why) w->why = why; return 0; }

static int arr_all_int(const TbArr *a) {
  if (a->iv) return 1;
  for (int i = 0; i < a->len; i++) if (a->v[i].k != TB_INT) return 0;
  return 1;
}
static int arr_all_flt(const TbArr *a) {
  if (a->iv) return a->len == 0;
  for (int i = 0; i < a->len; i++) if (a->v[i].k != TB_FLT || !isfinite(a->v[i].u.f)) return 0;
  return 1;
}

static void bw_run(int **runs, int *n, int *cap, int len, int frozen) {
  if (*n > 0 && (*runs)[3 * (*n - 1) + 1] == len && (*runs)[3 * (*n - 1) + 2] == frozen && (*runs)[3 * (*n - 1)] < INT32_MAX) {
    (*runs)[3 * (*n - 1)]++;
    return;
  }
  if (3 * (*n + 1) > *cap) { *cap = 3 * (*n + 1) * 2 + 12; *runs = sp_xrealloc(*runs, sizeof **runs * (size_t)*cap); }
  (*runs)[3 * *n] = 1; (*runs)[3 * *n + 1] = len; (*runs)[3 * *n + 2] = frozen;
  (*n)++;
}

/* Array ai as an Integer record (1) or a Float record (2): its number, the
   one it has when another array holds it already */
static long long bw_leaf(BakeWalk *w, int ai, int kind) {
  const TbArr *a = &w->r->arr[ai];
  BakedTable *t = w->t;
  if (w->state[ai]) return w->ref[ai];
  if (kind == 1) {
    BK_GROW(t->iv, t->niv, w->civ, a->len);
    for (int i = 0; i < a->len; i++) t->iv[t->niv++] = a->iv ? a->iv[i] : a->v[i].u.i;
    bw_run(&t->iruns, &t->niruns, &w->ciruns, a->len, a->frozen != 0);
  } else {
    BK_GROW(t->fv, t->nfv, w->cfv, a->len);
    for (int i = 0; i < a->len; i++) t->fv[t->nfv++] = a->v[i].u.f;
    bw_run(&t->fruns, &t->nfruns, &w->cfruns, a->len, a->frozen != 0);
  }
  w->state[ai] = 2; w->leaf[ai] = (unsigned char)kind;
  return w->ref[ai] = kind == 1 ? t->nir++ : t->nfr++;
}

static void bw_word(BakeWalk *w, long long v) {
  BK_GROW(w->t->prog, w->t->nprog, w->cprog, 1);
  w->t->prog[w->t->nprog++] = v;
}

/* The array to build for Array ai, after the arrays it holds: `kind` 0 a
   general Array (elements of any followed kind), 1 and 2 rows of Integer
   and Float records. Every Array it holds is placed already. */
static void bw_container(BakeWalk *w, int ai, int kind) {
  const TbArr *a = &w->r->arr[ai];
  BakedTable *t = w->t;
  bw_word(w, kind | (a->frozen ? 256 : 0));
  bw_word(w, a->len);
  long long ints_at = -1, arrs_at = -1;   /* the open run of Integers, and of records */
  for (int i = 0; i < a->len; i++) {
    TbVal v = tb_arr_at(a, i);
    if (v.k != TB_INT) ints_at = -1;
    if (v.k != TB_ARR) arrs_at = -1;
    switch (v.k) {
    case TB_INT:
      if (ints_at < 0) { bw_word(w, PW_INTS); ints_at = t->nprog; bw_word(w, 0); }
      t->prog[ints_at]++;
      bw_word(w, v.u.i);
      break;
    case TB_FLT:
      bw_word(w, PW_FLT);
      BK_GROW(w->fsat, w->nfsat, w->cfsat, 1);
      w->fsat[w->nfsat++] = t->nprog;
      BK_GROW(w->fs, w->nfs, w->cfs, 1);
      bw_word(w, w->nfs);
      w->fs[w->nfs++] = v.u.f;
      break;
    case TB_NIL: bw_word(w, PW_NIL); break;
    case TB_TRUE: bw_word(w, PW_TRUE); break;
    case TB_FALSE: bw_word(w, PW_FALSE); break;
    default: {
      int lk = w->leaf[v.u.a];
      long long ref = w->ref[v.u.a];
      if (!lk) { bw_word(w, PW_ARR); bw_word(w, ref); arrs_at = -1; break; }
      int op = lk == 1 ? PW_INT_ARRS : PW_FLT_ARRS;
      if (arrs_at >= 0 && t->prog[arrs_at] == op && t->prog[arrs_at + 1] + t->prog[arrs_at + 2] == ref) { t->prog[arrs_at + 2]++; break; }
      arrs_at = t->nprog;
      bw_word(w, op); bw_word(w, ref); bw_word(w, 1);
      break; }
    }
  }
  w->state[ai] = 2; w->leaf[ai] = 0; w->ref[ai] = w->ncont++;
}

/* Place Array ai of a general Array's value and every Array under it. */
static int bw_visit(BakeWalk *w, int ai, int depth) {
  const TbArr *a = &w->r->arr[ai];
  if (w->state[ai] == 2) return 1;
  if (w->state[ai] == 1) return bw_no(w, "an Array that holds itself");
  if (depth > BAKE_DEPTH) return bw_no(w, "Arrays nested too deep");
  switch (a->rep) {
  case TB_REP_INT:
    if (!arr_all_int(a)) return bw_no(w, "an Integer array that holds another kind of value");
    bw_leaf(w, ai, 1);
    return 1;
  case TB_REP_FLT:
    if (!arr_all_flt(a)) return bw_no(w, "a Float array that holds another kind of value");
    bw_leaf(w, ai, 2);
    return 1;
  case TB_REP_POLY: break;
  default: return bw_no(w, "an Array whose form in the program is not known");
  }
  w->state[ai] = 1;
  for (int i = 0; i < a->len; i++) {
    TbVal v = tb_arr_at(a, i);
    if (v.k == TB_FLT && !isfinite(v.u.f)) return bw_no(w, "a Float that is not finite");
    if (v.k == TB_ARR && !bw_visit(w, v.u.a, depth + 1)) return 0;
  }
  bw_container(w, ai, 0);
  return 1;
}

/* The run's value as the table of a slot of type `st`: 1, or 0 with w->why. */
static int bw_table(BakeWalk *w, TyKind st) {
  const TbResult *r = w->r;
  BakedTable *t = w->t;
  int root = r->root.u.a;
  const TbArr *a = &r->arr[root];
  bw_word(w, 0);   /* the count of arrays, set below */
  switch (st) {
  case TY_INT_ARRAY:
    if (!arr_all_int(a)) return bw_no(w, "a value that is not Integers alone");
    t->root_kind = 0; t->root = bw_leaf(w, root, 1);
    break;
  case TY_FLOAT_ARRAY:
    if (!arr_all_flt(a)) return bw_no(w, "a value that is not Floats alone");
    t->root_kind = 1; t->root = bw_leaf(w, root, 2);
    break;
  case TY_INT_ARRAY_ARRAY: case TY_FLOAT_ARRAY_ARRAY: {
    int kind = st == TY_INT_ARRAY_ARRAY ? 1 : 2;
    w->state[root] = 1;
    for (int i = 0; i < a->len; i++) {
      TbVal v = tb_arr_at(a, i);
      if (v.k != TB_ARR || w->state[v.u.a] == 1) return bw_no(w, "a row that is not an Array");
      const TbArr *row = &r->arr[v.u.a];
      if (w->state[v.u.a] == 2) continue;
      if (kind == 1 ? !arr_all_int(row) : !arr_all_flt(row)) return bw_no(w, "a row of another kind of value");
      bw_leaf(w, v.u.a, kind);
    }
    bw_container(w, root, kind);
    t->root_kind = 2; t->root = 0;
    break; }
  case TY_POLY_ARRAY:
    if (a->rep != TB_REP_POLY) return bw_no(w, "a value the program converts as it stores it");
    if (!bw_visit(w, root, 0)) return 0;
    t->root_kind = 2; t->root = 0;
    break;
  default: return bw_no(w, "a constant of another type");
  }
  /* The Floats of general Arrays go behind the records' own. */
  for (long long i = 0; i < w->nfsat; i++) t->prog[w->fsat[i]] += t->nfv;
  BK_GROW(t->fv, t->nfv, w->cfv, w->nfs);
  for (long long i = 0; i < w->nfs; i++) t->fv[t->nfv++] = w->fs[i];
  if (w->ncont) t->prog[0] = w->ncont;
  else { free(t->prog); t->prog = NULL; t->nprog = 0; }
  return 1;
}

/* ---- the pass ---- */

static void bake_trace(Compiler *c, int w, const char *name, const char *what, const char *why, int at) {
  if (!getenv("SPINEL_BAKE_TRACE")) return;
  int line = (int)nt_int(c->nt, at >= 0 ? at : w, "node_line", 0);
  fprintf(stderr, "bake: %s: %s%s%s", name ? name : "?", what, why ? ": " : "", why ? why : "");
  if (line > 0) fprintf(stderr, " (line %d)", line);
  fputc('\n', stderr);
}

/* Does the program change core method x? Each answer is a walk of the whole
   program, and the same few methods are asked about for every table: kept
   for the pass (the node table does not change under it). */
typedef struct { const char *cls, *meth; int meta, changed; } BakeAsked;
static BakeAsked *g_asked;
static int g_nasked, g_casked;

static void bake_asked_free(void) {
  free(g_asked);
  g_asked = NULL; g_nasked = g_casked = 0;
}

static int bake_method_changed(Compiler *c, const int *par, const TbRan *x) {
  const NodeTable *nt = c->nt;
  for (int i = 0; i < g_nasked; i++)
    if (g_asked[i].meta == x->meta && sp_streq(g_asked[i].cls, x->cls) && sp_streq(g_asked[i].meth, x->meth)) return g_asked[i].changed;
  int ch;
  /* Array.new: the class's own `new`, which a def of that name on any class
     object may be, and the initialize it calls */
  if (x->meta) ch = ct_method_defined_for_class_values(nt, par, x->meth) || ct_table_each_changed(nt, par, nt->count, x->cls, "initialize");
  else ch = ct_table_each_changed(nt, par, nt->count, x->cls, x->meth);
  ch = ch || ct_core_method_withdrawn(nt, par, x->cls, x->meth, x->meta);
  if (g_nasked == g_casked) { g_casked = g_casked * 2 + 16; g_asked = sp_xrealloc(g_asked, sizeof *g_asked * (size_t)g_casked); }
  g_asked[g_nasked].cls = x->cls; g_asked[g_nasked].meth = x->meth; g_asked[g_nasked].meta = x->meta; g_asked[g_nasked].changed = ch;
  g_nasked++;
  return ch;
}

/* ---- the files that may run a second time ----
   A required file whose top level raises is not loaded, and the next
   require of it runs it again. The program is there to do that only where
   something may catch the exception, or where it is raised apart from the
   main program's course: a require in a `begin`, a method, a block. From a
   require that stands plainly at a file's top level or in a class body
   there, it goes on to the require of that file, and from the main program
   it ends the process. */

/* The file whose top level load `id` stands plainly in, or -1 */
static int bake_load_plain(const NodeTable *nt, const int *par, int id) {
  int a = id;
  for (; par[a] >= 0; a = par[a])
    switch (nt_kind(nt, par[a])) {
    case NK_ProgramNode: case NK_StatementsNode: case NK_ParenthesesNode:
    case NK_ClassNode: case NK_ModuleNode:
    case NK_IfNode: case NK_UnlessNode: case NK_ElseNode: break;
    default: return -1;
    }
  for (int f = 0; f < nt_nroots(nt); f++) if (nt_root(nt, f) == a) return f;
  return -1;
}

/* By file: may its top level run a second time? */
static unsigned char *bake_again_files(const NodeTable *nt, const int *par) {
  int n = nt_nroots(nt), all = 0, more = 1;
  unsigned char *again = sp_xcalloc((size_t)n + 1, 1);
  NT_FOREACH_KIND(nt, NK_CallNode, id) if (require_is_computed(nt, id)) { all = 1; break; }
  NT_FOREACH_KIND(nt, NK_LoadNode, id) {
    all |= prog_load_open(nt, id);
    int t = (int)nt_int(nt, id, "target_file", -1);
    if (t > 0 && t < n && !again[t]) again[t] = bake_load_plain(nt, par, id) < 0;
    for (int k = 0; k < prog_load_ncand(nt, id); k++) {
      t = prog_load_cand(nt, id, k);
      if (t > 0 && t < n) again[t] = 1;
    }
  }
  if (all) memset(again + 1, 1, (size_t)n);
  /* what such a file requires runs again with it */
  while (more && !all) {
    more = 0;
    NT_FOREACH_KIND(nt, NK_LoadNode, id) {
      int t = (int)nt_int(nt, id, "target_file", -1);
      if (t <= 0 || t >= n || again[t]) continue;
      if (again[bake_load_plain(nt, par, id)]) again[t] = more = 1;
    }
  }
  return again;
}

/* Does the program change a core method the run took? */
static int bake_ran_changed(Compiler *c, const int *par, const TbResult *r, const char **which) {
  for (int i = 0; i < r->nran; i++)
    if (bake_method_changed(c, par, &r->ran[i])) { *which = r->ran[i].meth; return 1; }
  return 0;
}

static int bake_one(Compiler *c, const int *par, int w, const unsigned char *again) {
  const NodeTable *nt = c->nt;
  LocalVar *lv = comp_const_at(c, w);
  int v = nt_ref(nt, w, "value");
  if (!lv || v < 0) return 0;
  TyKind st = lv->type;
  if (st != TY_INT_ARRAY && st != TY_FLOAT_ARRAY && st != TY_POLY_ARRAY &&
      st != TY_INT_ARRAY_ARRAY && st != TY_FLOAT_ARRAY_ARRAY) return 0;
  Repr sr = repr_of_slot(c, lv);
  if (sr.kind != RK_PTR || sr.handle || sr.as_ty != st) return 0;
  long long room = g_opt_bake_bytes - g_baked_bytes;
  TbLimits lim;
  memset(&lim, 0, sizeof lim);
  lim.steps = g_bake_steps / 2;
  lim.cells = 4 * (room / 8) + 4096;
  lim.lit_of = bake_lit_of;
  lim.rep_of = bake_rep_of;
  lim.ctx = c;
  TbResult r;
  int ok = tb_eval(nt, v, &lim, &r);
  g_bake_steps -= r.steps;
  if (!ok) bake_trace(c, w, lv->name, "as written", r.why, r.why_node);
  else if (r.root.k != TB_ARR) { ok = 0; bake_trace(c, w, lv->name, "as written", "a value that is not an Array", v); }
  /* (the constant Array: the builtin class, not a constant of the program's) */
  if (ok && r.names_array) {
    const char *bn = const_node_builtin_name(c, r.names_array - 1);
    if (!bn || !sp_streq(bn, "Array")) { ok = 0; bake_trace(c, w, lv->name, "as written", "an Array that is not the core class", v); }
  }
  const char *which = NULL;
  if (ok && bake_ran_changed(c, par, &r, &which)) {
    ok = 0;
    bake_trace(c, w, lv->name, "as written: the program changes a core method the value takes", which, v);
  }
  BakedTable t;
  memset(&t, 0, sizeof t);
  long long loose = 0;   /* the Floats of general Arrays, among t.fv */
  if (ok) {
    BakeWalk bw;
    memset(&bw, 0, sizeof bw);
    bw.r = &r; bw.t = &t;
    bw.state = sp_xcalloc((size_t)r.narr + 1, 1);
    bw.leaf = sp_xcalloc((size_t)r.narr + 1, 1);
    bw.ref = sp_xcalloc((size_t)r.narr + 1, sizeof *bw.ref);
    ok = bw_table(&bw, st);
    if (!ok) bake_trace(c, w, lv->name, "as written", bw.why, v);
    loose = bw.nfs;
    free(bw.state); free(bw.leaf); free(bw.ref); free(bw.fs); free(bw.fsat);
  }
  tb_result_free(&r);
  /* a table with no Integer or Float array in it has nothing to keep as
     data: its Arrays would be built on the heap either way */
  if (ok && t.nir + t.nfr == 0) { ok = 0; bake_trace(c, w, lv->name, "as written", "no Integer or Float array in it", v); }
  /* one of general Arrays above all is built on the heap from a list as
     long as the code that computes it is short */
  if (ok && t.nprog > BAKE_PROG_FREE && t.nprog > t.niv + t.nfv - loose) {
    ok = 0; bake_trace(c, w, lv->name, "as written", "more of it in general Arrays than in Integer and Float arrays", v);
  }
  /* (each list is written with an element more than it has: bake_list) */
  long long bytes = (t.nir ? 8 * (t.niv + 1) + 4 * (3LL * t.niruns + 1) : 0) + (t.nfr ? 4 * (3LL * t.nfruns + 1) : 0) +
                    (t.nfv ? 8 * (t.nfv + 1) : 0) + (t.prog ? 8 * (t.nprog + 1) : 0);
  int root = w;
  while (par[root] >= 0) root = par[root];
  for (int f = 1; f < nt_nroots(nt); f++) if (nt_root(nt, f) == root) t.again = again[f];
  if (ok && t.again && g_nagain >= BAKE_AGAIN) {
    ok = 0; bake_trace(c, w, lv->name, "as written", "one of many tables in files that may run again", v);
  }
  if (ok && bytes > room) { ok = 0; bake_trace(c, w, lv->name, "as written", "more table data than --bake allows", v); }
  if (ok && !decide_node(nt, w, "bake-table", lv->name)) ok = 0;
  if (!ok) { baked_table_free(&t); return 0; }
  t.node = w; t.index = g_nbaked;
  if (g_nbaked == g_cbaked) { g_cbaked = g_cbaked * 2 + 8; g_baked = sp_xrealloc(g_baked, sizeof *g_baked * (size_t)g_cbaked); }
  g_baked[g_nbaked++] = t;
  g_nagain += t.again;
  g_baked_of[w] = g_nbaked;
  g_baked_bytes += bytes;
  if (getenv("SPINEL_BAKE_TRACE"))
    fprintf(stderr, "bake: %s: baked, %lld Integer and %lld Float arrays, %lld bytes of data\n",
            lv->name, t.nir, t.nfr, bytes);
  return 1;
}

void an_bake_tables(Compiler *c, int (*skip)(int node)) {
  an_bake_free();
  if (!c || !c->nt || c->nt->count <= 0 || g_opt_bake_bytes <= 0) return;
  /* The records hold 64-bit Integers; a 32-bit target's program is not
     given any (and lib/sp_array.h turns the form off where the C is
     compiled for one anyway). */
  extern int sp_target_int_bits;
  if (sp_target_int_bits != 64) return;
  g_bake_steps = BAKE_STEPS;
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  g_baked_of_n = nt->count;
  g_baked_of = sp_xcalloc((size_t)nt->count, sizeof *g_baked_of);
  unsigned char *again = bake_again_files(nt, par);
  for (int w = 0; w < nt->count; w++) {
    if (nt_kind(nt, w) != NK_ConstantWriteNode) continue;
    if (skip && skip(w)) continue;
    if (cg_scope_unemitted(c, w)) continue;
    /* once, as a rule: a statement of the top level or of a class body there
       (a file that may run again: bake_again_files) */
    if (!nt_in_top_or_class_body(nt, par, w)) continue;
    bake_one(c, par, w, again);
  }
  free(again);
}
