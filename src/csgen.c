/* csgen.c -- the C# (.NET) back end.
 *
 * Runs after analyze_program, in place of the C emission: it reads the same
 * node table and the same inferred types the C code generator reads, and
 * writes one C# file that a small runtime (lib/dotnet/SpinelRt.cs) completes.
 * The output builds with `dotnet build` / `dotnet publish -p:PublishAot=true`.
 *
 * Typed values map onto .NET types directly (Integer -> long, Float ->
 * double, a typed Array -> List<T>, a typed Hash -> Dictionary<K,V>, a
 * program class -> a C# class); a value the analysis widened (TY_POLY) is
 * an object, and operations on it go through the runtime's dynamic helpers.
 *
 * Ruby is expression-oriented and C# is not: an expression that needs
 * statements (an `if` used for its value, a block-taking builtin) writes
 * them ahead of the statement that uses it, into a temporary.
 *
 * Anything this back end does not cover yet is a diagnostic, not a guess:
 * csgen_program returns NULL and names the constructs it refused.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "compiler.h"
#include "analyze.h"
#include "call_plan.h"
/* the oint (nilable Integer/Float) facts, from codegen_util.c */
int slot_is_oint(const LocalVar *lv);
int civ_is_oint(Compiler *c, int cid, int iv);
int node_has_oint_form(Compiler *c, int node);

/* ---- a string builder ---- */
typedef struct { char *p; size_t n, cap; } SB;
static void sb_putn(SB *b, const char *s, size_t n) {
  if (b->n + n + 1 > b->cap) {
    size_t nc = b->cap ? b->cap * 2 : 256;
    while (nc < b->n + n + 1) nc *= 2;
    b->p = realloc(b->p, nc); b->cap = nc;
  }
  memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
}
static void sb_put(SB *b, const char *s) { sb_putn(b, s, strlen(s)); }
static void sb_vprintf(SB *b, const char *fmt, va_list ap) {
  va_list ap2; va_copy(ap2, ap);
  int n = vsnprintf(NULL, 0, fmt, ap2); va_end(ap2);
  char *t = malloc((size_t)n + 1);
  vsnprintf(t, (size_t)n + 1, fmt, ap);
  sb_putn(b, t, (size_t)n); free(t);
}
static void sb_printf(SB *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void sb_printf(SB *b, const char *fmt, ...) { va_list ap; va_start(ap, fmt); sb_vprintf(b, fmt, ap); va_end(ap); }
static char *fmt(const char *f, ...) __attribute__((format(printf, 1, 2)));
static char *fmt(const char *f, ...) {
  SB b = {0}; va_list ap; va_start(ap, f); sb_vprintf(&b, f, ap); va_end(ap);
  if (!b.p) return strdup("");
  return b.p;
}

/* ---- emitter state ---- */
typedef struct {
  Compiler *c;
  const NodeTable *nt;
  SB *out;          /* statements go here */
  int ind;
  Scope *scope;     /* the method (or top level) being emitted */
  int cls;          /* its class, -1 at the top level */
  int cmeth;        /* a class method: no instance self */
  int tmp;          /* temp counter */
  int lam;          /* > 0 inside a C# lambda (a block): `next` returns */
  int ret_void;     /* the current method returns nothing */
  /* the innermost value-block: `next v` sets this and jumps */
  const char *bv_var, *bv_label;
  SB diag;          /* refusals */
  int ndiag;
  char **scope_names; /* per scope: the C# method name */
  unsigned char *boot_file; /* per file: a Spinel boot library (its Ruby builtins) */
  unsigned char *file_done; /* per file: its top level already emitted */
  int nfiles;
  SB *decls;        /* Top's static fields (globals, constants) */
  int nlr_used;     /* the method being emitted has a block that `return`s */
  int ret_nullable; /* the method's Integer/Float return can be nil */
  int nb;           /* an expression just emitted may be a C# long?/double? (a nilable Integer) */
  char **declared; int ndeclared;
} CG;

static void line(CG *g, const char *f, ...) __attribute__((format(printf, 2, 3)));
static void line(CG *g, const char *f, ...) {
  for (int i = 0; i < g->ind; i++) sb_put(g->out, "  ");
  va_list ap; va_start(ap, f); sb_vprintf(g->out, f, ap); va_end(ap);
  sb_put(g->out, "\n");
}

static void refuse(CG *g, int id, const char *what) {
  int ln = (int)nt_int(g->nt, id, "node_line", 0);
  sb_printf(&g->diag, "  line %d: %s\n", ln, what);
  g->ndiag++;
}

static const char *K(CG *g, int id) { return id >= 0 ? g->nt->nodes[id].type : "(none)"; }
static int is(CG *g, int id, const char *k) { return id >= 0 && g->nt->nodes[id].type && sp_streq(g->nt->nodes[id].type, k); }

/* ---- names ---- */
static const char *cs_keywords[] = {
  "abstract","as","base","bool","break","byte","case","catch","char","checked","class","const","continue",
  "decimal","default","delegate","do","double","else","enum","event","explicit","extern","false","finally",
  "fixed","float","for","foreach","goto","if","implicit","in","int","interface","internal","is","lock","long",
  "namespace","new","null","object","operator","out","override","params","private","protected","public",
  "readonly","ref","return","sbyte","sealed","short","sizeof","stackalloc","static","string","struct","switch",
  "this","throw","true","try","typeof","uint","ulong","unchecked","unsafe","ushort","using","virtual","void",
  "volatile","while","var","value", NULL };

/* a Ruby identifier as a C# one: ? ! = and operators spelled out */
static char *ident(const char *s) {
  SB b = {0};
  for (const char *p = s; *p; p++) {
    if (isalnum((unsigned char)*p) || *p == '_') sb_putn(&b, p, 1);
    else if (*p == '?') sb_put(&b, "_p");
    else if (*p == '!') sb_put(&b, "_bang");
    else if (*p == '=') sb_put(&b, "_set");
    else if (*p == '@') ;
    else if (*p == '$') sb_put(&b, "g_");
    else if (*p == '+') sb_put(&b, "op_plus");
    else if (*p == '-') sb_put(&b, "op_minus");
    else if (*p == '*') sb_put(&b, "op_mul");
    else if (*p == '/') sb_put(&b, "op_div");
    else if (*p == '%') sb_put(&b, "op_mod");
    else if (*p == '<') sb_put(&b, "op_lt");
    else if (*p == '>') sb_put(&b, "op_gt");
    else if (*p == '[') sb_put(&b, "op_aref");
    else if (*p == ']') ;
    else sb_printf(&b, "_%02x", (unsigned char)*p);
  }
  if (!b.p) return strdup("_");
  for (int i = 0; cs_keywords[i]; i++)
    if (sp_streq(cs_keywords[i], b.p)) { char *r = fmt("@%s", b.p); free(b.p); return r; }
  return b.p;
}
static char *local_name(const char *s) { char *i = ident(s); if (i[0] == '@') return i; char *r = fmt("l_%s", i); free(i); return r; }
static char *ivar_name(const char *s) { char *i = ident(s); char *r = fmt("iv_%s", i[0] == '@' ? i + 1 : i); free(i); return r; }
static char *class_name(CG *g, int ci) {
  ClassInfo *k = &g->c->classes[ci];
  char *i = ident(k->c_name ? k->c_name : k->name);
  char *r = fmt("R_%s", i); free(i); return r;
}

/* ---- types ---- */
static char *cs_ty(CG *g, TyKind t) {
  if (ty_is_object(t)) {
    int ci = ty_object_class(t);
    if (ci >= 0 && ci < g->c->nclasses) return class_name(g, ci);
    return strdup("object");
  }
  if (ty_is_obj_array(t)) {
    int ci = ty_obj_array_class(t);
    if (ci >= 0 && ci < g->c->nclasses) { char *n = class_name(g, ci); char *r = fmt("List<%s>", n); free(n); return r; }
    return strdup("List<object>");
  }
  switch (t) {
    case TY_INT: return strdup("long");
    case TY_FLOAT: return strdup("double");
    case TY_BOOL: return strdup("bool");
    case TY_STRING: case TY_STRBUF: return strdup("RStr");
    case TY_SYMBOL: return strdup("RSym");
    case TY_BIGINT: return strdup("System.Numerics.BigInteger");
    case TY_INT_ARRAY: return strdup("List<long>");
    case TY_FLOAT_ARRAY: return strdup("List<double>");
    case TY_STR_ARRAY: return strdup("List<RStr>");
    case TY_POLY_ARRAY: return strdup("List<object>");
    case TY_INT_ARRAY_ARRAY: return strdup("List<List<long>>");
    case TY_FLOAT_ARRAY_ARRAY: return strdup("List<List<double>>");
    case TY_STR_INT_HASH: return strdup("RHash<RStr,long>");
    case TY_STR_STR_HASH: return strdup("RHash<RStr,RStr>");
    case TY_INT_INT_HASH: return strdup("RHash<long,long>");
    case TY_INT_STR_HASH: return strdup("RHash<long,RStr>");
    case TY_SYM_POLY_HASH: return strdup("RHash<RSym,object>");
    case TY_STR_POLY_HASH: return strdup("RHash<RStr,object>");
    case TY_POLY_POLY_HASH: return strdup("RHash<object,object>");
    case TY_RANGE: return strdup("RRange");
    case TY_PROC: return strdup("RProc");
    default: return strdup("object");
  }
}
static int ty_void(TyKind t);
/* a local's / parameter's C# type: a nilable Integer or Float slot is long? / double? */
static char *slot_ty(CG *g, LocalVar *lv) {
  if (!lv) return strdup("object");
  char *t = cs_ty(g, lv->type);
  if ((lv->type == TY_INT || lv->type == TY_FLOAT) && slot_is_oint(lv)) { char *r = fmt("%s?", t); free(t); return r; }
  return t;
}
static int ivar_nullable(CG *g, int ci, int ix) {
  if (ci < 0 || ix < 0) return 0;
  TyKind t = g->c->classes[ci].ivar_types[ix];
  return (t == TY_INT || t == TY_FLOAT) && civ_is_oint(g->c, ci, ix);
}
static int slot_nullable(LocalVar *lv) { return lv && (lv->type == TY_INT || lv->type == TY_FLOAT) && slot_is_oint(lv); }
static int ty_void(TyKind t) { return t == TY_VOID || t == TY_UNKNOWN || t == TY_NIL; }
static TyKind T(CG *g, int id) { return id >= 0 ? infer_type(g->c, id) : TY_NIL; }
static TyKind elem_ty(CG *g, TyKind t) {
  (void)g;
  if (ty_is_obj_array(t)) return ty_object(ty_obj_array_class(t));
  switch (t) {
    case TY_INT_ARRAY: return TY_INT;
    case TY_FLOAT_ARRAY: return TY_FLOAT;
    case TY_STR_ARRAY: return TY_STRING;
    case TY_INT_ARRAY_ARRAY: return TY_INT_ARRAY;
    case TY_FLOAT_ARRAY_ARRAY: return TY_FLOAT_ARRAY;
    case TY_RANGE: return TY_INT;
    default: return TY_POLY;
  }
}
static int ty_array(TyKind t) {
  return ty_is_obj_array(t) || t == TY_INT_ARRAY || t == TY_FLOAT_ARRAY || t == TY_STR_ARRAY || t == TY_POLY_ARRAY ||
         t == TY_INT_ARRAY_ARRAY || t == TY_FLOAT_ARRAY_ARRAY;
}
static int ty_hash(TyKind t) {
  return t == TY_STR_INT_HASH || t == TY_STR_STR_HASH || t == TY_INT_INT_HASH || t == TY_INT_STR_HASH ||
         t == TY_SYM_POLY_HASH || t == TY_STR_POLY_HASH || t == TY_POLY_POLY_HASH;
}
static TyKind hash_key_ty(TyKind t) {
  switch (t) {
    case TY_STR_INT_HASH: case TY_STR_STR_HASH: case TY_STR_POLY_HASH: return TY_STRING;
    case TY_INT_INT_HASH: case TY_INT_STR_HASH: return TY_INT;
    case TY_SYM_POLY_HASH: return TY_SYMBOL;
    default: return TY_POLY;
  }
}
static TyKind hash_val_ty(TyKind t) {
  switch (t) {
    case TY_STR_INT_HASH: case TY_INT_INT_HASH: return TY_INT;
    case TY_STR_STR_HASH: case TY_INT_STR_HASH: return TY_STRING;
    default: return TY_POLY;
  }
}
static int ty_str(TyKind t) { return t == TY_STRING || t == TY_STRBUF; }

/* the C# default value of a type, for declarations */
static const char *cs_default(TyKind t) {
  switch (t) {
    case TY_INT: return "0";
    case TY_FLOAT: return "0.0";
    case TY_BOOL: return "false";
    case TY_RANGE: return "default";
    case TY_BIGINT: return "default";
    default: return "null";
  }
}

/* convert an expression of type `from` to type `to` (boxing / unboxing) */
static char *conv(CG *g, char *e, TyKind from, TyKind to) {
  if (from == to) return e;
  char *fct = cs_ty(g, from);
  int fobj = ty_void(from) || from == TY_POLY || sp_streq(fct, "object");
  free(fct);
  int tobj = to == TY_POLY || ty_void(to);
  if (tobj) {
    if (from == TY_STRBUF || from == TY_STRING) return e;
    char *r = fmt("(object)(%s)", e); free(e); return r;
  }
  if (ty_str(from) && ty_str(to)) return e;
  if (from == TY_INT && to == TY_FLOAT) { char *r = fmt("(double)(%s)", e); free(e); return r; }
  if (from == TY_INT && to == TY_BIGINT) { char *r = fmt("((System.Numerics.BigInteger)(%s))", e); free(e); return r; }
  if (from == TY_BIGINT && to == TY_INT) { char *r = fmt("Rt.BigToLong(%s)", e); free(e); return r; }
  if (fobj && to == TY_BIGINT) { char *r = fmt("Rt.ToBig(%s)", e); free(e); return r; }
  if (fobj || ty_is_object(to)) {
    if (from == TY_NIL) { char *r = fmt("default(%s)", cs_ty(g, to)); free(e); return r; }
    char *ct = cs_ty(g, to);
    char *r;
    if (to == TY_INT) r = fmt("Rt.ToLong(%s)", e);
    else if (to == TY_FLOAT) r = fmt("Rt.ToDouble(%s)", e);
    else if (to == TY_BOOL) r = fmt("Rt.Truthy(%s)", e);
    else if (ty_array(to)) { char *et = cs_ty(g, elem_ty(g, to)); r = fmt("Rt.AsList<%s>(%s)", et, e); free(et); }
    else r = fmt("((%s)(%s))", ct, e);
    free(ct); free(e); return r;
  }
  return e;
}

/* ---- scope lookup ---- */
static Scope *scope_by_def(CG *g, int def) {
  for (int i = 0; i < g->c->nscopes; i++) if (g->c->scopes[i].def_node == def) return &g->c->scopes[i];
  return NULL;
}
static LocalVar *lvar(CG *g, const char *name) { return g->scope ? scope_local(g->scope, name) : NULL; }

/* forward */
static char *expr_slot(CG *g, int v, TyKind t, int nullable);
static char *type_test(CG *g, const char *v, int cls_node);
static char *cond(CG *g, int id);
static char *expr(CG *g, int id);
static char *expr_as(CG *g, int id, TyKind want);
static void stmt(CG *g, int id);
static void stmts(CG *g, int id);
static void stmts_value(CG *g, int id, const char *dst, TyKind dt, int is_ret);

static char *new_tmp(CG *g, TyKind t) {
  char *ct = cs_ty(g, t);
  char *n = fmt("t%d", ++g->tmp);
  line(g, "%s %s = %s;", ct, n, cs_default(t));
  free(ct);
  return n;
}

/* the value nodes of a call's ArgumentsNode */
static const int *call_args(CG *g, int id, int *n) {
  int a = nt_ref(g->nt, id, "arguments");
  *n = 0;
  if (a < 0) return NULL;
  return nt_arr(g->nt, a, "arguments", n);
}

/* ---- literals ---- */
static char *cs_string_lit(const char *s, size_t n) {
  SB b = {0};
  sb_put(&b, "\"");
  for (size_t i = 0; i < n; i++) {
    unsigned char ch = (unsigned char)s[i];
    if (ch == '"') sb_put(&b, "\\\"");
    else if (ch == '\\') sb_put(&b, "\\\\");
    else if (ch == '\n') sb_put(&b, "\\n");
    else if (ch == '\t') sb_put(&b, "\\t");
    else if (ch == '\r') sb_put(&b, "\\r");
    else if (ch < 0x20 || ch == 0x7f) sb_printf(&b, "\\u%04x", ch);
    else sb_putn(&b, (const char *)&ch, 1);
  }
  sb_put(&b, "\"");
  return b.p;
}

/* ---- blocks ---- */
/* The parameter names of a BlockNode, in order. */
static int block_params(CG *g, int blk, const char **out, int cap) {
  int n = 0;
  int bp = nt_ref(g->nt, blk, "parameters");
  if (bp < 0) return 0;
  if (is(g, bp, "NumberedParametersNode")) {
    int m = (int)nt_int(g->nt, bp, "maximum", 1);
    static const char *nps[] = { "_1", "_2", "_3", "_4", "_5", "_6", "_7", "_8", "_9" };
    for (int i = 0; i < m && n < cap; i++) out[n++] = nps[i];
    return n;
  }
  if (is(g, bp, "ItParametersNode")) { out[n++] = "it"; return n; }
  int pn = nt_ref(g->nt, bp, "parameters");
  if (pn < 0) return 0;
  int nr = 0; const int *rq = nt_arr(g->nt, pn, "requireds", &nr);
  for (int i = 0; i < nr && n < cap; i++) {
    const char *nm = nt_str(g->nt, rq[i], "name");
    out[n++] = nm ? nm : "_";
  }
  return n;
}

/* Assign a block parameter from a C# expression of type `from`. */
static void bind_param(CG *g, const char *name, const char *val, TyKind from) {
  LocalVar *lv = lvar(g, name);
  char *ln = local_name(name);
  if (!lv) {
    /* a parameter the scope does not list (a numbered one): local to the block */
    char *ct = cs_ty(g, from);
    line(g, "%s %s = %s;", ct, ln, val);
    free(ct); free(ln);
    return;
  }
  TyKind lt = lv ? lv->type : from;
  char *v = conv(g, strdup(val), from, lt);
  line(g, "%s = %s;", ln, v);
  free(v); free(ln);
}

/* Emit a block body as statements in a loop; its value (if wanted) goes to dst. */
static void block_body(CG *g, int blk, const char *dst, TyKind dt) {
  int body = nt_ref(g->nt, blk, "body");
  if (dst) {
    const char *sv = g->bv_var, *sl = g->bv_label;
    char *lab = fmt("next%d", ++g->tmp);
    g->bv_var = dst; g->bv_label = lab;
    line(g, "{");
    g->ind++;
    stmts_value(g, body, dst, dt, 0);
    g->ind--;
    line(g, "}");
    line(g, "%s: ;", lab);
    g->bv_var = sv; g->bv_label = sl;
    free(lab);
  } else {
    const char *sv = g->bv_var, *sl = g->bv_label;
    g->bv_var = NULL; g->bv_label = NULL;
    stmts(g, body);
    g->bv_var = sv; g->bv_label = sl;
  }
}

/* The type a block's value has: the type of its last statement. */
static TyKind block_value_ty(CG *g, int blk) {
  int body = nt_ref(g->nt, blk, "body");
  if (body < 0) return TY_NIL;
  if (is(g, body, "StatementsNode")) {
    int n = 0; const int *b = nt_arr(g->nt, body, "body", &n);
    return n ? T(g, b[n - 1]) : TY_NIL;
  }
  return T(g, body);
}

/* foreach over a receiver, binding up to two block parameters */
static void open_each(CG *g, const char *recv, TyKind rt, int blk, int with_index) {
  const char *ps[4]; int np = block_params(g, blk, ps, 4);
  TyKind et = elem_ty(g, rt);
  char *ety = cs_ty(g, et);
  char *it = fmt("e%d", ++g->tmp);
  if (with_index) {
    char *ix = fmt("i%d", g->tmp);
    line(g, "long %s = 0;", ix);
    line(g, "foreach (%s %s in %s) {", ety, it, recv);
    g->ind++;
    if (np > 0) bind_param(g, ps[0], it, et);
    if (np > 1) bind_param(g, ps[1], ix, TY_INT);
    line(g, "%s++;", ix);  /* incremented up front: `next` must not skip it */
    free(ix);
  } else {
    line(g, "foreach (%s %s in %s) {", ety, it, recv);
    g->ind++;
    if (np > 0) bind_param(g, ps[0], it, et);
  }
  free(it); free(ety);
}

/* ---- calls ---- */

/* Is parameter `name` of callee a keyword one? Its default node (or -2 when required) through *dflt. */
static int param_keyword(CG *g, Scope *callee, const char *name, int *dflt) {
  int def = callee->def_node;
  int pn = def >= 0 ? nt_ref(g->nt, def, "parameters") : -1;
  if (pn < 0) return 0;
  int nk = 0; const int *kws = nt_arr(g->nt, pn, "keywords", &nk);
  for (int i = 0; i < nk; i++) {
    const char *kn = nt_str(g->nt, kws[i], "name");
    if (kn && sp_streq(kn, name)) {
      *dflt = is(g, kws[i], "OptionalKeywordParameterNode") ? nt_ref(g->nt, kws[i], "value") : -2;
      return 1;
    }
  }
  return 0;
}

static char *args_list(CG *g, const int *argv, int argc, Scope *callee) {
  SB b = {0};
  sb_put(&b, "");
  /* a trailing keyword hash is matched to the keyword parameters by name */
  int kwh = -1;
  if (argc > 0 && is(g, argv[argc - 1], "KeywordHashNode")) { kwh = argv[argc - 1]; argc--; }
  int pos = 0, first = 1;
  for (int p = 0; callee && p < callee->nparams; p++) {
    const char *pname = callee->pnames[p];
    LocalVar *lv = scope_local(callee, pname);
    TyKind want = lv ? lv->type : TY_POLY;
    int dflt = -1;
    char *a = NULL;
    if (param_keyword(g, callee, pname, &dflt)) {
      int ne = 0; const int *els = kwh >= 0 ? nt_arr(g->nt, kwh, "elements", &ne) : NULL;
      for (int i = 0; i < ne; i++) {
        int key = nt_ref(g->nt, els[i], "key");
        const char *kn = is(g, key, "SymbolNode") ? nt_str(g->nt, key, "value") : NULL;
        if (kn && sp_streq(kn, pname)) a = expr_as(g, nt_ref(g->nt, els[i], "value"), want);
      }
      if (!a && dflt >= 0) a = expr_as(g, dflt, want);
      if (!a) { refuse(g, kwh >= 0 ? kwh : callee->def_node, fmt("missing keyword: %s", pname)); a = strdup(cs_default(want)); }
    } else if (pos < argc) {
      a = expr_slot(g, argv[pos++], want, slot_nullable(lv));
    } else if (callee->pdefault && callee->pdefault[p] >= 0) {
      a = expr_as(g, callee->pdefault[p], want);
    } else if (callee->rest_idx == p) {
      char *ct = cs_ty(g, want); a = fmt("new %s()", ct); free(ct);
    } else continue;
    sb_printf(&b, "%s%s", first ? "" : ", ", a);
    first = 0;
    free(a);
  }
  if (!callee) for (int i = 0; i < argc; i++) {
    char *a = expr(g, argv[i]);
    sb_printf(&b, "%s%s", i ? ", " : "", a); free(a);
  }
  return b.p ? b.p : strdup("");
}

static int class_of_const(CG *g, int id) {
  if (!is(g, id, "ConstantReadNode") && !is(g, id, "ConstantPathNode")) return -1;
  return const_node_class_index(g->c, id);
}

/* A call to a program method: scope index or -1. */
static int user_target(CG *g, int id, int cls, const char *name, unsigned flags) {
  int mi = call_target(g->c, id, cls, name, flags, NULL);
  if (mi >= 0 && mi < g->c->nscopes && g->scope_names[mi]) return mi;
  return -1;
}

static char *call_user(CG *g, int id, const char *recv, int mi, const int *argv, int argc) {
  Scope *s = &g->c->scopes[mi];
  char *al = args_list(g, argv, argc, s);
  int blk = nt_ref(g->nt, id, "block");
  if (blk >= 0 && is(g, blk, "BlockNode")) {
    /* a block to a yielding method: a C# lambda */
    const char *ps[8]; int np = block_params(g, blk, ps, 8);
    SB lam = {0};
    sb_put(&lam, "(");
    for (int i = 0; i < np; i++) sb_printf(&lam, "%sobject a%d_%d", i ? ", " : "", g->tmp + 1, i);
    sb_put(&lam, ") => {\n");
    SB *so = g->out; int si = g->ind;
    g->out = &lam; g->ind = si + 2;
    int base = ++g->tmp;
    for (int i = 0; i < np; i++) {
      char *an = fmt("a%d_%d", base, i);
      bind_param(g, ps[i], an, TY_POLY);
      free(an);
    }
    g->lam++;
    char *bv = fmt("bv%d", ++g->tmp);
    line(g, "object %s = null;", bv);
    const char *sv = g->bv_var, *sl = g->bv_label;
    g->bv_var = NULL; g->bv_label = NULL;
    int body = nt_ref(g->nt, blk, "body");
    stmts_value(g, body, bv, TY_POLY, 0);
    g->bv_var = sv; g->bv_label = sl;
    line(g, "return %s;", bv);
    free(bv);
    g->lam--;
    g->out = so; g->ind = si;
    for (int i = 0; i < si + 1; i++) sb_put(&lam, "  ");
    sb_put(&lam, "}");
    SB fty = {0};
    sb_put(&fty, "Func<");
    for (int i = 0; i < np; i++) sb_put(&fty, "object, ");
    sb_put(&fty, "object>");
    char *al2 = fmt("%s%snew RProc((%s)(%s))", al, *al ? ", " : "", fty.p, lam.p);
    free(fty.p);
    free(al); free(lam.p); al = al2;
  } else if (blk >= 0 && is(g, blk, "BlockArgumentNode")) {
    char *e = expr(g, nt_ref(g->nt, blk, "expression"));
    char *al2 = fmt("%s%s%s", al, *al ? ", " : "", e);
    free(al); free(e); al = al2;
  } else if (s->blk_param || s->yields) {
    char *al2 = fmt("%s%snull", al, *al ? ", " : "");
    free(al); al = al2;
  }
  char *r;
  if ((s->ret == TY_INT || s->ret == TY_FLOAT) && (s->ret_nullable_int || s->ret_rbs_nilable)) g->nb = 1;
  if (recv) r = fmt("%s.%s(%s)", recv, g->scope_names[mi], al);
  else if (s->class_id >= 0 && s->is_cmethod) { char *cn = class_name(g, s->class_id); r = fmt("%s.%s(%s)", cn, g->scope_names[mi], al); free(cn); }
  else if (s->class_id >= 0) r = fmt("this.%s(%s)", g->scope_names[mi], al);
  else r = fmt("Top.%s(%s)", g->scope_names[mi], al);
  free(al);
  return r;
}

static const char *binop_cs(const char *name) {
  static const char *ops[][2] = {
    {"+","+"},{"-","-"},{"*","*"},{"<","<"},{">",">"},{"<=","<="},{">=",">="},{"==","=="},{"!=","!="},
    {"&","&"},{"|","|"},{"^","^"},{NULL,NULL} };
  for (int i = 0; ops[i][0]; i++) if (sp_streq(ops[i][0], name)) return ops[i][1];
  return NULL;
}

/* numeric operators on typed operands */
static char *numeric_call(CG *g, int id, int recv, TyKind rt, const char *name, const int *argv, int argc) {
  TyKind res = T(g, id);
  if (argc == 0) {
    char *r = expr(g, recv), *o = NULL;
    if (sp_streq(name, "-@")) o = fmt("(-(%s))", r);
    else if (sp_streq(name, "+@")) o = fmt("(%s)", r);
    else if (sp_streq(name, "~")) o = fmt("(~(%s))", r);
    else if (sp_streq(name, "to_i") || sp_streq(name, "to_int") || sp_streq(name, "truncate"))
      o = rt == TY_FLOAT ? fmt("Rt.F2I(%s)", r) : fmt("(%s)", r);
    else if (sp_streq(name, "to_f")) o = fmt("((double)(%s))", r);
    else if (sp_streq(name, "to_s") || sp_streq(name, "inspect")) o = fmt("Rt.ToS(%s)", r);
    else if (sp_streq(name, "abs")) o = fmt("Math.Abs(%s)", r);
    else if (sp_streq(name, "floor")) o = rt == TY_FLOAT ? fmt("Rt.F2I(Math.Floor(%s))", r) : fmt("(%s)", r);
    else if (sp_streq(name, "ceil")) o = rt == TY_FLOAT ? fmt("Rt.F2I(Math.Ceiling(%s))", r) : fmt("(%s)", r);
    else if (sp_streq(name, "round")) o = rt == TY_FLOAT ? fmt("Rt.F2I(Math.Round(%s, MidpointRounding.AwayFromZero))", r) : fmt("(%s)", r);
    else if (sp_streq(name, "zero?")) o = fmt("((%s) == 0)", r);
    else if (sp_streq(name, "even?")) o = fmt("(((%s) & 1) == 0)", r);
    else if (sp_streq(name, "odd?")) o = fmt("(((%s) & 1) != 0)", r);
    else if (sp_streq(name, "succ") || sp_streq(name, "next")) o = fmt("((%s) + 1)", r);
    else if (sp_streq(name, "pred")) o = fmt("((%s) - 1)", r);
    else if (sp_streq(name, "chr")) o = fmt("Rt.Chr(%s)", r);
    else if (sp_streq(name, "nan?")) o = fmt("double.IsNaN(%s)", r);
    else if (sp_streq(name, "hash")) o = fmt("((long)(%s).GetHashCode())", r);
    else if (sp_streq(name, "bit_length")) o = fmt("Rt.BitLength(%s)", r);
    free(r);
    return o;
  }
  if (argc != 1) return NULL;
  int arg = argv[0];
  TyKind at = T(g, arg);
  if (!(at == TY_INT || at == TY_FLOAT)) {
    if (sp_streq(name, "==") || sp_streq(name, "!=")) {
      char *l = expr_as(g, recv, TY_POLY), *r = expr_as(g, arg, TY_POLY);
      char *o = fmt("(%sRt.Eq(%s, %s))", name[0] == '!' ? "!" : "", l, r);
      free(l); free(r); return o;
    }
    return NULL;
  }
  int flt = rt == TY_FLOAT || at == TY_FLOAT;
  TyKind w = flt ? TY_FLOAT : TY_INT;
  if ((sp_streq(name, "==") || sp_streq(name, "!=")) && rt == at) {
    /* nil == 1 is false, not an error: C#'s lifted == on long? says the same */
    char *l = expr(g, recv), *r = expr(g, arg);
    char *o = fmt("(%s %s %s)", l, name, r);
    free(l); free(r);
    return o;
  }
  char *l = expr_as(g, recv, w), *r = expr_as(g, arg, w);
  char *o = NULL;
  const char *op = binop_cs(name);
  if (op) o = fmt("(%s %s %s)", l, op, r);
  else if (sp_streq(name, "/")) o = flt ? fmt("(%s / %s)", l, r) : fmt("Rt.IDiv(%s, %s)", l, r);
  else if (sp_streq(name, "%") || sp_streq(name, "modulo")) o = flt ? fmt("Rt.FMod(%s, %s)", l, r) : fmt("Rt.IMod(%s, %s)", l, r);
  else if (sp_streq(name, "<<")) o = fmt("Rt.Shl(%s, %s)", l, r);
  else if (sp_streq(name, ">>")) o = fmt("Rt.Shr(%s, %s)", l, r);
  else if (sp_streq(name, "**")) o = res == TY_FLOAT || flt ? fmt("Math.Pow(%s, %s)", l, r) : fmt("Rt.IPow(%s, %s)", l, r);
  else if (sp_streq(name, "<=>")) o = fmt("Rt.Cmp(%s, %s)", l, r);
  else if (sp_streq(name, "fdiv")) o = fmt("((double)(%s) / (double)(%s))", l, r);
  else if (sp_streq(name, "div")) o = fmt("Rt.IDiv(%s, %s)", l, r);
  else if (sp_streq(name, "pow")) o = fmt("Rt.IPow(%s, %s)", l, r);
  else if (sp_streq(name, "gcd")) o = fmt("Rt.Gcd(%s, %s)", l, r);
  else if (sp_streq(name, "[]")) o = fmt("(((%s) >> (int)(%s)) & 1)", l, r);
  else if (sp_streq(name, "round") && flt) o = fmt("Rt.RoundTo(%s, %s)", l, r);
  free(l); free(r);
  return o;
}

/* integer iteration: times / upto / downto / step */
static char *int_iter(CG *g, int id, int recv, const char *name, const int *argv, int argc, int blk) {
  const char *ps[2]; int np = block_params(g, blk, ps, 2);
  char *r = expr_as(g, recv, TY_INT);
  char *iv = fmt("i%d", ++g->tmp);
  if (sp_streq(name, "times") && argc == 0) {
    char *lim = fmt("n%d", g->tmp);
    line(g, "long %s = %s;", lim, r);
    line(g, "for (long %s = 0; %s < %s; %s++) {", iv, iv, lim, iv);
    free(lim);
  } else if ((sp_streq(name, "upto") || sp_streq(name, "downto")) && argc == 1) {
    char *a = expr_as(g, argv[0], TY_INT);
    char *lim = fmt("n%d", g->tmp);
    line(g, "long %s = %s;", lim, a);
    if (name[0] == 'u') line(g, "for (long %s = %s; %s <= %s; %s++) {", iv, r, iv, lim, iv);
    else line(g, "for (long %s = %s; %s >= %s; %s--) {", iv, r, iv, lim, iv);
    free(a); free(lim);
  } else if (sp_streq(name, "step") && argc == 2 && T(g, argv[1]) == TY_INT) {
    char *a = expr_as(g, argv[0], TY_INT), *st = expr_as(g, argv[1], TY_INT);
    char *lim = fmt("n%d", g->tmp), *sv = fmt("s%d", g->tmp);
    line(g, "long %s = %s, %s = %s;", lim, a, sv, st);
    line(g, "for (long %s = %s; %s > 0 ? %s <= %s : %s >= %s; %s += %s) {", iv, r, sv, iv, lim, iv, lim, iv, sv);
    free(a); free(st); free(lim); free(sv);
  } else { free(r); free(iv); return NULL; }
  g->ind++;
  if (np > 0) bind_param(g, ps[0], iv, TY_INT);
  block_body(g, blk, NULL, TY_NIL);
  g->ind--;
  line(g, "}");
  (void)id;
  char *o = fmt("%s", r);
  free(iv); free(r);
  return o;
}

/* Iterating builtins over arrays / ranges / hashes, written as loops. */
static char *iter_call(CG *g, int id, int recv, TyKind rt, const char *name, const int *argv, int argc, int blk) {
  (void)argv;
  TyKind res = T(g, id);
  int arr = ty_array(rt) || rt == TY_RANGE;
  if (!arr && !ty_hash(rt)) return NULL;
  char *r = expr(g, recv);
  if (T(g, recv) == TY_POLY) { char *x = fmt("Rt.AsList<object>(%s)", r); free(r); r = x; }
  if (rt == TY_RANGE) { char *x = fmt("%s.Each()", r); free(r); r = x; }
  char *rv = fmt("r%d", ++g->tmp);
  {
    char *ct = cs_ty(g, rt == TY_RANGE ? TY_RANGE : rt);
    line(g, "var %s = %s;", rv, r);
    free(ct);
  }
  free(r);
  TyKind et = elem_ty(g, rt);
  if (ty_hash(rt)) {
    if (!(sp_streq(name, "each") || sp_streq(name, "each_pair")) || argc) { free(rv); return NULL; }
    const char *ps[2]; int np = block_params(g, blk, ps, 2);
    char *kv = fmt("kv%d", ++g->tmp);
    line(g, "foreach (var %s in %s) {", kv, rv);
    g->ind++;
    char *k = fmt("%s.Key", kv), *v = fmt("%s.Value", kv);
    if (np > 0) bind_param(g, ps[0], k, hash_key_ty(rt));
    if (np > 1) bind_param(g, ps[1], v, hash_val_ty(rt));
    free(k); free(v);
    block_body(g, blk, NULL, TY_NIL);
    g->ind--;
    line(g, "}");
    free(kv);
    return rv;
  }
  if ((sp_streq(name, "each") || sp_streq(name, "each_with_index")) && argc == 0) {
    open_each(g, rv, rt, blk, name[4] == '_');
    block_body(g, blk, NULL, TY_NIL);
    g->ind--;
    line(g, "}");
    return rv;
  }
  if (argc) { free(rv); return NULL; }
  /* value-producing iterations */
  TyKind bt = block_value_ty(g, blk);
  char *bv = NULL;
  char *acc = NULL;
  if (sp_streq(name, "map") || sp_streq(name, "collect") || sp_streq(name, "flat_map")) {
    TyKind ret_et = elem_ty(g, res);
    char *ct = cs_ty(g, res);
    acc = fmt("acc%d", ++g->tmp);
    line(g, "var %s = new %s();", acc, ct);
    free(ct);
    bv = new_tmp(g, ret_et);
    open_each(g, rv, rt, blk, 0);
    block_body(g, blk, bv, ret_et);
    line(g, "%s.Add(%s);", acc, bv);
  } else if (sp_streq(name, "select") || sp_streq(name, "filter") || sp_streq(name, "reject") ||
             sp_streq(name, "count") || sp_streq(name, "any?") || sp_streq(name, "all?") ||
             sp_streq(name, "find") || sp_streq(name, "detect") || sp_streq(name, "none?")) {
    bv = new_tmp(g, bt == TY_BOOL ? TY_BOOL : TY_POLY);
    int cnt = sp_streq(name, "count");
    int sel = name[0] == 's' || name[0] == 'f' && name[1] == 'i' && name[2] == 'l';
    int rej = name[0] == 'r';
    int fnd = sp_streq(name, "find") || sp_streq(name, "detect");
    if (cnt) { acc = fmt("acc%d", ++g->tmp); line(g, "long %s = 0;", acc); }
    else if (sel || rej) { char *ct = cs_ty(g, rt == TY_RANGE ? TY_INT_ARRAY : rt); acc = fmt("acc%d", ++g->tmp); line(g, "var %s = new %s();", acc, ct); free(ct); }
    else if (fnd) { acc = new_tmp(g, et); }
    else { acc = fmt("acc%d", ++g->tmp); line(g, "bool %s = %s;", acc, name[1] == 'l' || name[0] == 'n' ? "true" : "false"); }
    char *ev = fmt("e%d", g->tmp + 1);
    open_each(g, rv, rt, blk, 0);
    block_body(g, blk, bv, bt == TY_BOOL ? TY_BOOL : TY_POLY);
    char *test = bt == TY_BOOL ? strdup(bv) : fmt("Rt.Truthy(%s)", bv);
    if (cnt) line(g, "if (%s) %s++;", test, acc);
    else if (sel) line(g, "if (%s) %s.Add(%s);", test, acc, ev);
    else if (rej) line(g, "if (!(%s)) %s.Add(%s);", test, acc, ev);
    else if (fnd) line(g, "if (%s) { %s = %s; break; }", test, acc, ev);
    else if (name[0] == 'a' && name[1] == 'n') line(g, "if (%s) { %s = true; break; }", test, acc);
    else if (name[0] == 'n') line(g, "if (%s) { %s = false; break; }", test, acc);
    else line(g, "if (!(%s)) { %s = false; break; }", test, acc);
    free(test); free(ev);
  } else if (sp_streq(name, "sum")) {
    acc = new_tmp(g, res);
    bv = new_tmp(g, res);
    open_each(g, rv, rt, blk, 0);
    block_body(g, blk, bv, res);
    line(g, "%s += %s;", acc, bv);
  } else if (sp_streq(name, "sort_by") || sp_streq(name, "min_by") || sp_streq(name, "max_by")) {
    char *ety = cs_ty(g, et);
    char *kt = cs_ty(g, bt);
    char *lam_out = fmt("kf%d", ++g->tmp);
    /* a key function as a lambda: its parameter binds the block's */
    const char *ps[1]; int np = block_params(g, blk, ps, 1);
    line(g, "Func<%s, %s> %s = (%s ka) => {", ety, kt, lam_out, ety);
    g->ind++; g->lam++;
    if (np) bind_param(g, ps[0], "ka", et);
    bv = new_tmp(g, bt);
    block_body(g, blk, bv, bt);
    line(g, "return %s;", bv);
    g->lam--; g->ind--;
    line(g, "};");
    char *o = fmt("Rt.%s(%s, %s)", sp_streq(name, "sort_by") ? "SortBy" : name[1] == 'i' ? "MinBy" : "MaxBy", rv, lam_out);
    free(ety); free(kt); free(lam_out); free(bv); free(rv);
    return o;
  } else { free(rv); return NULL; }
  g->ind--;
  line(g, "}");
  free(bv); free(rv);
  return acc;
}

static char *array_call(CG *g, int id, int recv, TyKind rt, const char *name, const int *argv, int argc) {
  TyKind et = elem_ty(g, rt);
  char *r = expr(g, recv);
  char *o = NULL;
  if (argc == 0) {
    if (sp_streq(name, "length") || sp_streq(name, "size")) o = fmt("((long)%s.Count)", r);
    else if (sp_streq(name, "empty?")) o = fmt("(%s.Count == 0)", r);
    else if (sp_streq(name, "first")) o = fmt("Rt.First(%s)", r);
    else if (sp_streq(name, "last")) o = fmt("Rt.Last(%s)", r);
    else if (sp_streq(name, "pop")) o = fmt("Rt.Pop(%s)", r);
    else if (sp_streq(name, "shift")) o = fmt("Rt.Shift(%s)", r);
    else if (sp_streq(name, "sum")) o = fmt("Rt.Sum(%s)", r);
    else if (sp_streq(name, "min")) o = fmt("Rt.Min(%s)", r);
    else if (sp_streq(name, "max")) o = fmt("Rt.Max(%s)", r);
    else if (sp_streq(name, "sort")) o = fmt("Rt.Sort(%s)", r);
    else if (sp_streq(name, "reverse")) o = fmt("Rt.Reverse(%s)", r);
    else if (sp_streq(name, "reverse!")) o = fmt("Rt.ReverseBang(%s)", r);
    else if (sp_streq(name, "sort!")) o = fmt("Rt.SortBang(%s)", r);
    else if (sp_streq(name, "dup") || sp_streq(name, "clone")) o = fmt("new %s(%s)", cs_ty(g, rt), r);
    else if (sp_streq(name, "to_a") || sp_streq(name, "to_ary")) o = fmt("%s", r);
    else if (sp_streq(name, "uniq")) o = fmt("Rt.Uniq(%s)", r);
    else if (sp_streq(name, "compact")) o = fmt("Rt.Compact(%s)", r);
    else if (sp_streq(name, "flatten")) o = fmt("Rt.Flatten(%s)", r);
    else if (sp_streq(name, "join")) o = fmt("Rt.Join(%s, RStr.Empty)", r);
    else if (sp_streq(name, "inspect") || sp_streq(name, "to_s")) o = fmt("Rt.Inspect(%s)", r);
    else if (sp_streq(name, "clear")) o = fmt("Rt.Clear(%s)", r);
    else if (sp_streq(name, "hash")) o = fmt("Rt.Hash(%s)", r);
  } else if (argc == 1) {
    char *a;
    if (sp_streq(name, "[]")) {
      if (T(g, argv[0]) == TY_RANGE) { a = expr(g, argv[0]); o = fmt("Rt.Slice(%s, %s)", r, a); }
      else { a = expr_as(g, argv[0], TY_INT); o = fmt("Rt.At(%s, %s)", r, a); }
    } else if (sp_streq(name, "<<") || sp_streq(name, "push") || sp_streq(name, "append")) {
      a = expr_as(g, argv[0], et); o = fmt("Rt.Push(%s, %s)", r, a);
    } else if (sp_streq(name, "unshift") || sp_streq(name, "prepend")) {
      a = expr_as(g, argv[0], et); o = fmt("Rt.Unshift(%s, %s)", r, a);
    } else if (sp_streq(name, "include?")) {
      a = expr_as(g, argv[0], et); o = fmt("%s.Contains(%s)", r, a);
    } else if (sp_streq(name, "index")) {
      a = expr_as(g, argv[0], et); o = fmt("Rt.Index(%s, %s)", r, a); g->nb = 1;
    } else if (sp_streq(name, "join")) {
      a = expr_as(g, argv[0], TY_STRING); o = fmt("Rt.Join(%s, %s)", r, a);
    } else if (sp_streq(name, "first")) {
      a = expr_as(g, argv[0], TY_INT); o = fmt("Rt.FirstN(%s, %s)", r, a);
    } else if (sp_streq(name, "fill")) {
      a = expr_as(g, argv[0], et); o = fmt("Rt.Fill(%s, %s)", r, a);
    } else if (sp_streq(name, "+")) {
      a = expr(g, argv[0]); o = fmt("Rt.Concat(%s, %s)", r, a);
    } else if (sp_streq(name, "concat")) {
      a = expr(g, argv[0]); o = fmt("Rt.ConcatBang(%s, %s)", r, a);
    } else if (sp_streq(name, "==")) {
      a = expr(g, argv[0]); o = fmt("Rt.Eq(%s, %s)", r, a);
    } else if (sp_streq(name, "delete_at")) {
      a = expr_as(g, argv[0], TY_INT); o = fmt("Rt.DeleteAt(%s, %s)", r, a);
    } else if (sp_streq(name, "*") && T(g, argv[0]) == TY_INT) {
      a = expr_as(g, argv[0], TY_INT); o = fmt("Rt.Repeat(%s, %s)", r, a);
    } else return free(r), NULL;
    free(a);
  } else if (argc == 2 && sp_streq(name, "[]=")) {
    char *a = expr_as(g, argv[0], TY_INT), *v = expr_as(g, argv[1], et);
    o = fmt("Rt.ASet(%s, %s, %s)", r, a, v);
    free(a); free(v);
  } else if (argc == 2 && sp_streq(name, "[]")) {
    char *a = expr_as(g, argv[0], TY_INT), *v = expr_as(g, argv[1], TY_INT);
    o = fmt("Rt.Slice(%s, %s, %s)", r, a, v);
    free(a); free(v);
  }
  free(r);
  if (o && et == TY_POLY && argc <= 1 && (sp_streq(name, "[]") || sp_streq(name, "first") || sp_streq(name, "last") ||
                                         sp_streq(name, "pop") || sp_streq(name, "shift")))
    o = conv(g, o, TY_POLY, T(g, id));
  return o;
}

static char *hash_call(CG *g, int id, int recv, TyKind rt, const char *name, const int *argv, int argc) {
  TyKind kt = hash_key_ty(rt), vt = hash_val_ty(rt);
  char *r = expr(g, recv), *o = NULL;
  if (argc == 0) {
    if (sp_streq(name, "length") || sp_streq(name, "size") || sp_streq(name, "count")) o = fmt("((long)%s.Count)", r);
    else if (sp_streq(name, "empty?")) o = fmt("(%s.Count == 0)", r);
    else if (sp_streq(name, "keys")) o = fmt("%s.KeyList()", r);
    else if (sp_streq(name, "values")) o = fmt("%s.ValueList()", r);
  } else if (argc == 1) {
    char *k = expr_as(g, argv[0], kt);
    if (sp_streq(name, "[]")) o = fmt("%s.Get(%s)", r, k);
    else if (sp_streq(name, "key?") || sp_streq(name, "has_key?") || sp_streq(name, "include?") || sp_streq(name, "member?")) o = fmt("%s.ContainsKey(%s)", r, k);
    else if (sp_streq(name, "delete")) o = fmt("%s.Delete(%s)", r, k);
    else if (sp_streq(name, "fetch")) o = fmt("%s.Fetch(%s)", r, k);
    free(k);
  } else if (argc == 2) {
    char *k = expr_as(g, argv[0], kt);
    if (sp_streq(name, "[]=") || sp_streq(name, "store")) { char *v = expr_as(g, argv[1], vt); o = fmt("%s.Set(%s, %s)", r, k, v); free(v); }
    else if (sp_streq(name, "fetch")) { char *v = expr_as(g, argv[1], vt); o = fmt("%s.Fetch(%s, %s)", r, k, v); free(v); }
    free(k);
  }
  free(r);
  /* an untyped value read back where the analysis knows its type */
  if (o && argc >= 1 && (sp_streq(name, "[]") || sp_streq(name, "fetch") || sp_streq(name, "delete")))
    o = conv(g, o, vt, T(g, id));
  return o;
}

static char *string_call(CG *g, int id, int recv, TyKind rt, const char *name, const int *argv, int argc) {
  (void)rt; (void)id;
  char *r = expr(g, recv), *o = NULL;
  if (argc == 0) {
    static const char *m0[][2] = {
      {"length","Length"},{"size","Length"},{"bytesize","Bytesize"},{"to_i","ToI"},{"to_f","ToF"},{"to_s","Self"},
      {"to_str","Self"},{"to_sym","ToSym"},{"upcase","Upcase"},{"downcase","Downcase"},{"capitalize","Capitalize"},
      {"reverse","Reverse"},{"strip","Strip"},{"lstrip","Lstrip"},{"rstrip","Rstrip"},{"chomp","Chomp"},{"chop","Chop"},
      {"chars","Chars"},{"bytes","Bytes"},{"empty?","IsEmpty"},{"inspect","Inspect"},{"dup","Dup"},{"+@","Dup"},
      {"split","Split"},{"lines","Lines"},{"ord","Ord"},{"hash","HashCode"},{"freeze","Self"},{"succ","Succ"},
      {"upcase!","UpcaseBang"},{"downcase!","DowncaseBang"},{"strip!","StripBang"},{"chomp!","ChompBang"},
      {"b","Dup"},{"sum","ByteSum"},{"each_byte","Bytes"},{NULL,NULL} };
    for (int i = 0; m0[i][0]; i++) if (sp_streq(m0[i][0], name)) { o = fmt("%s.%s()", r, m0[i][1]); break; }
  } else if (argc == 1) {
    TyKind at = T(g, argv[0]);
    char *a = NULL;
    if (sp_streq(name, "+")) { a = expr_as(g, argv[0], TY_STRING); o = fmt("RStr.Concat(%s, %s)", r, a); }
    else if (sp_streq(name, "<<") || sp_streq(name, "concat")) {
      a = at == TY_INT ? expr(g, argv[0]) : expr_as(g, argv[0], TY_STRING);
      o = fmt("%s.Append(%s)", r, a);
    }
    else if (sp_streq(name, "*")) { a = expr_as(g, argv[0], TY_INT); o = fmt("%s.Times(%s)", r, a); }
    else if (sp_streq(name, "==") || sp_streq(name, "eql?")) { a = expr(g, argv[0]); o = fmt("Rt.Eq(%s, %s)", r, a); }
    else if (sp_streq(name, "!=")) { a = expr(g, argv[0]); o = fmt("(!Rt.Eq(%s, %s))", r, a); }
    else if (sp_streq(name, "<=>")) { a = expr_as(g, argv[0], TY_STRING); o = fmt("((long)%s.CompareTo(%s))", r, a); }
    else if (sp_streq(name, "<") || sp_streq(name, ">") || sp_streq(name, "<=") || sp_streq(name, ">=")) {
      a = expr_as(g, argv[0], TY_STRING); o = fmt("(%s.CompareTo(%s) %s 0)", r, a, name);
    }
    else if (sp_streq(name, "[]")) {
      if (at == TY_INT) { a = expr_as(g, argv[0], TY_INT); o = fmt("%s.At(%s)", r, a); }
      else if (at == TY_RANGE) { a = expr(g, argv[0]); o = fmt("%s.Slice(%s)", r, a); }
    }
    else if (sp_streq(name, "%")) { a = expr_as(g, argv[0], TY_POLY); o = fmt("Rt.Format(%s, %s)", r, a); }
    else if (sp_streq(name, "getbyte")) { a = expr_as(g, argv[0], TY_INT); o = fmt("%s.Getbyte(%s)", r, a); g->nb = 1; }
    else {
      static const char *m1[][2] = {
        {"include?","Include"},{"start_with?","StartWith"},{"end_with?","EndWith"},{"index","Index"},
        {"split","Split"},{"center","Center"},{"ljust","Ljust"},{"rjust","Rjust"},{"count","Count"},
        {"delete","Delete"},{"squeeze","Squeeze"},{"each_char","EachChar"},{NULL,NULL} };
      for (int i = 0; m1[i][0]; i++) if (sp_streq(m1[i][0], name)) {
        a = at == TY_INT ? expr_as(g, argv[0], TY_INT) : expr_as(g, argv[0], TY_STRING);
        o = fmt("%s.%s(%s)", r, m1[i][1], a);
        if (sp_streq(name, "index")) g->nb = 1;
        break;
      }
    }
    free(a);
  } else if (argc == 2) {
    char *a = NULL, *b = NULL;
    if (sp_streq(name, "[]") || sp_streq(name, "byteslice")) { a = expr_as(g, argv[0], TY_INT); b = expr_as(g, argv[1], TY_INT); o = fmt("%s.Slice(%s, %s)", r, a, b); }
    else if (sp_streq(name, "setbyte")) { a = expr_as(g, argv[0], TY_INT); b = expr_as(g, argv[1], TY_INT); o = fmt("%s.Setbyte(%s, %s)", r, a, b); }
    else if (sp_streq(name, "index")) { a = expr_as(g, argv[0], TY_STRING); b = expr_as(g, argv[1], TY_INT); o = fmt("%s.Index(%s, %s)", r, a, b); g->nb = 1; }
    else if (sp_streq(name, "gsub") || sp_streq(name, "sub") || sp_streq(name, "tr")) {
      a = expr(g, argv[0]); b = expr_as(g, argv[1], TY_STRING);
      o = fmt("%s.%s(%s, %s)", r, name[0] == 'g' ? "Gsub" : name[0] == 's' ? "Sub" : "Tr", a, b);
    }
    else if (sp_streq(name, "center") || sp_streq(name, "ljust") || sp_streq(name, "rjust")) {
      a = expr_as(g, argv[0], TY_INT); b = expr_as(g, argv[1], TY_STRING);
      o = fmt("%s.%s(%s, %s)", r, name[0] == 'c' ? "Center" : name[0] == 'l' ? "Ljust" : "Rjust", a, b);
    }
    free(a); free(b);
  }
  free(r);
  return o;
}

/* receiver-less Kernel calls */
static char *kernel_call(CG *g, int id, const char *name, const int *argv, int argc) {
  if (sp_streq(name, "puts") || sp_streq(name, "print") || sp_streq(name, "p")) {
    const char *fn = name[0] == 'p' && name[1] == 'u' ? "Puts" : name[1] == 0 ? "P" : "Print";
    if (argc == 0) { line(g, "Rt.%s();", fn); return strdup("null"); }
    char *last = NULL;
    for (int i = 0; i < argc; i++) {
      char *a = expr(g, argv[i]);
      line(g, "Rt.%s(%s);", fn, a);
      if (i == argc - 1) last = a; else free(a);
    }
    free(last);
    return strdup("null");
  }
  if ((sp_streq(name, "Integer") || sp_streq(name, "Float")) && argc >= 1) {
    char *a = expr(g, argv[0]);
    char *o = fmt("Rt.%s(%s)", name, a);
    free(a); return o;
  }
  if ((sp_streq(name, "format") || sp_streq(name, "sprintf") || sp_streq(name, "printf")) && argc >= 1) {
    SB b = {0};
    char *f = expr_as(g, argv[0], TY_STRING);
    sb_printf(&b, "Rt.Format(%s, new object[] {", f); free(f);
    for (int i = 1; i < argc; i++) { char *a = expr_as(g, argv[i], TY_POLY); sb_printf(&b, "%s%s", i > 1 ? ", " : " ", a); free(a); }
    sb_put(&b, " })");
    if (name[0] == 'p') { line(g, "Rt.Print(%s);", b.p); free(b.p); return strdup("null"); }
    return b.p;
  }
  if (sp_streq(name, "rand") && argc <= 1) {
    if (!argc) return strdup("Rt.Rand()");
    char *a = expr(g, argv[0]); char *o = fmt("Rt.Rand(%s)", a); free(a); return o;
  }
  if (sp_streq(name, "srand")) { char *a = argc ? expr(g, argv[0]) : strdup("0"); char *o = fmt("Rt.Srand(%s)", a); free(a); return o; }
  if (sp_streq(name, "raise")) {
    char *a = argc ? expr(g, argv[argc - 1]) : strdup("\"unhandled exception\"");
    line(g, "throw new RubyError(Rt.ToS(%s).ToString());", a); free(a);
    return strdup("null");
  }
  if (sp_streq(name, "require") || sp_streq(name, "require_relative")) return strdup("null");
  if ((sp_streq(name, "enum_for") || sp_streq(name, "to_enum"))) return strdup("Rt.NotImplemented(\"Enumerator\")");
  if (sp_streq(name, "putc") && argc == 1) { char *a = expr(g, argv[0]); line(g, "Rt.Putc(%s);", a); return a; }
  if (sp_streq(name, "block_given?")) return strdup("(blk != null)");
  if (sp_streq(name, "loop") && nt_ref(g->nt, id, "block") >= 0) {
    line(g, "while (true) {");
    g->ind++;
    block_body(g, nt_ref(g->nt, id, "block"), NULL, TY_NIL);
    g->ind--;
    line(g, "}");
    return strdup("null");
  }
  return NULL;
}

/* `v is T` for a class constant (is_a? / when): NULL when not a class */
static char *type_test(CG *g, const char *v, int cls_node) {
  const char *cn = is(g, cls_node, "ConstantReadNode") ? nt_str(g->nt, cls_node, "name") : NULL;
  if (!cn) return NULL;
  static const char *bt[][2] = {
    {"Integer","long"},{"Float","double"},{"String","RStr"},{"Symbol","RSym"},{"Array","System.Collections.IList"},
    {"Hash","IRHash"},{"Range","RRange"},{"Proc","RProc"},{"TrueClass","bool"},{"FalseClass","bool"},{NULL,NULL} };
  if (sp_streq(cn, "Numeric")) return fmt("(%s is long || %s is double)", v, v);
  if (sp_streq(cn, "NilClass")) return fmt("(%s == null)", v);
  if (sp_streq(cn, "Object") || sp_streq(cn, "BasicObject") || sp_streq(cn, "Kernel")) return fmt("(%s != null || true)", v);
  if (sp_streq(cn, "TrueClass")) return fmt("(%s is bool b%d && b%d)", v, ++g->tmp, g->tmp);
  if (sp_streq(cn, "FalseClass")) return fmt("(%s is bool b%d && !b%d)", v, ++g->tmp, g->tmp);
  for (int i = 0; bt[i][0]; i++) if (sp_streq(bt[i][0], cn)) return fmt("(%s is %s)", v, bt[i][1]);
  int ci = class_of_const(g, cls_node);
  if (ci >= 0 && !g->c->classes[ci].is_builtin_const) { char *n = class_name(g, ci); char *o = fmt("(%s is %s)", v, n); free(n); return o; }
  return NULL;
}

/* `pattern === v` for a when clause */
static char *case_test(CG *g, const char *v, TyKind vt, int pat) {
  char *t = type_test(g, v, pat);
  if (t) return t;
  TyKind pt = T(g, pat);
  if (is(g, pat, "RangeNode") && (vt == TY_INT || vt == TY_POLY)) {
    char *r = expr(g, pat); char *o = fmt("%s.Includes(%s)", r, v); free(r); return o;
  }
  if (vt == TY_INT && pt == TY_INT) { char *p = expr(g, pat); char *o = fmt("(%s == %s)", v, p); free(p); return o; }
  char *p = expr_as(g, pat, TY_POLY);
  char *o = fmt("Rt.Eq(%s, (object)%s)", p, v);
  free(p); return o;
}

/* case/when: as statements, the value (if wanted) into dst */
static void case_stmt(CG *g, int id, const char *dst, TyKind dt, int is_ret) {
  const NodeTable *nt = g->nt;
  int pred = nt_ref(nt, id, "predicate");
  TyKind vt = pred >= 0 ? T(g, pred) : TY_BOOL;
  char *v = NULL;
  if (pred >= 0) {
    char *e = expr(g, pred);
    char *ct = cs_ty(g, vt);
    v = fmt("cv%d", ++g->tmp);
    line(g, "%s %s = %s;", ct, v, e);
    free(ct); free(e);
  }
  int n = 0; const int *conds = nt_arr(nt, id, "conditions", &n);
  for (int i = 0; i < n; i++) {
    int w = conds[i];
    int m = 0; const int *pats = nt_arr(nt, w, "conditions", &m);
    SB test = {0};
    for (int j = 0; j < m; j++) {
      char *t = v ? case_test(g, v, vt, pats[j]) : cond(g, pats[j]);
      sb_printf(&test, "%s%s", j ? " || " : "", t);
      free(t);
    }
    line(g, "%sif (%s) {", i ? "} else " : "", test.p ? test.p : "false");
    free(test.p);
    g->ind++;
    if (dst || is_ret) stmts_value(g, nt_ref(nt, w, "statements"), dst, dt, is_ret);
    else stmts(g, nt_ref(nt, w, "statements"));
    g->ind--;
  }
  int el = nt_ref(nt, id, "else_clause");
  line(g, "}%s", n ? " else {" : "");
  if (!n) line(g, "{");
  g->ind++;
  if (el >= 0) {
    if (dst || is_ret) stmts_value(g, nt_ref(nt, el, "statements"), dst, dt, is_ret);
    else stmts(g, nt_ref(nt, el, "statements"));
  } else if (is_ret && !g->ret_void) line(g, "return %s;", cs_default(dt));
  else if (dst && !ty_void(dt)) line(g, "%s = %s;", dst, cs_default(dt));
  g->ind--;
  line(g, "}");
  free(v);
}

static char *call(CG *g, int id) {
  const NodeTable *nt = g->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int argc = 0; const int *argv = call_args(g, id, &argc);
  int blk = nt_ref(nt, id, "block");
  int has_blk = blk >= 0 && is(g, blk, "BlockNode");
  if (!name) { refuse(g, id, "a call with no name"); return strdup("null"); }

  if (recv < 0 || is(g, recv, "SelfNode")) {
    /* a program method: of this class first, then a top-level function */
    int mi = -1;
    if (g->cls >= 0) mi = user_target(g, id, g->cls, name, g->cmeth ? CT_CMETHOD : 0);
    if (mi < 0) mi = user_target(g, id, -1, name, CT_TOP);
    if (mi >= 0) {
      Scope *s = &g->c->scopes[mi];
      if (s->class_id >= 0 && !s->is_cmethod && g->cmeth) {
        refuse(g, id, "an instance method called from a class method"); return strdup("null");
      }
      return call_user(g, id, s->class_id >= 0 && !s->is_cmethod ? "this" : NULL, mi, argv, argc);
    }
    if (recv < 0) {
      char *k = kernel_call(g, id, name, argv, argc);
      if (k) return k;
    }
    /* an attr on self */
    if (g->cls >= 0 && !g->cmeth) {
      char ivn[256]; snprintf(ivn, sizeof ivn, "@%s", name);
      size_t nl = strlen(name);
      if (argc == 0 && comp_ivar_index(&g->c->classes[g->cls], ivn) >= 0) {
        if (ivar_nullable(g, g->cls, comp_ivar_index(&g->c->classes[g->cls], ivn))) g->nb = 1;
        char *iv = ivar_name(ivn); char *o = fmt("this.%s", iv); free(iv); return o;
      }
      if (argc == 1 && nl > 1 && name[nl - 1] == '=') {
        snprintf(ivn, sizeof ivn, "@%.*s", (int)(nl - 1), name);
        if (comp_ivar_index(&g->c->classes[g->cls], ivn) >= 0) {
          int ix = comp_ivar_index(&g->c->classes[g->cls], ivn);
          char *iv = ivar_name(ivn);
          char *v = expr_as(g, argv[0], g->c->classes[g->cls].ivar_types[ix]);
          line(g, "this.%s = %s;", iv, v);
          if (ivar_nullable(g, g->cls, ix)) g->nb = 1;
          char *o = fmt("this.%s", iv);
          free(iv); free(v); return o;
        }
      }
    }
    if (recv >= 0 && is(g, recv, "SelfNode")) goto typed;
    refuse(g, id, fmt("call of `%s` (no receiver) not supported", name));
    return strdup("null");
  }

  /* Class.method / Class.new / Math.x */
  {
    int ci = class_of_const(g, recv);
    const char *cn = is(g, recv, "ConstantReadNode") ? nt_str(nt, recv, "name") : NULL;
    if (cn && sp_streq(cn, "Math") && argc >= 1) {
      static const char *mf[][2] = { {"sqrt","Sqrt"},{"sin","Sin"},{"cos","Cos"},{"tan","Tan"},{"atan","Atan"},
        {"exp","Exp"},{"log","Log"},{"log2","Log2"},{"log10","Log10"},{"atan2","Atan2"},{"hypot","Hypot"},
        {"pow","Pow"},{"cbrt","Cbrt"},{"asin","Asin"},{"acos","Acos"},{"floor","Floor"},{NULL,NULL} };
      for (int i = 0; mf[i][0]; i++) if (sp_streq(mf[i][0], name)) {
        char *a = expr_as(g, argv[0], TY_FLOAT);
        char *o;
        if (argc == 2) { char *b = expr_as(g, argv[1], TY_FLOAT); o = sp_streq(name, "hypot") ? fmt("Math.Sqrt(%s * %s + %s * %s)", a, a, b, b) : fmt("Math.%s(%s, %s)", mf[i][1], a, b); free(b); }
        else o = fmt("Math.%s(%s)", mf[i][1], a);
        free(a); return o;
      }
    }
    if (cn && sp_streq(cn, "Enumerator") && sp_streq(name, "new")) {
      /* an external Enumerator (a builtin called without a block): not in this back end yet; raises if reached */
      return strdup("Rt.NotImplemented(\"Enumerator\")");
    }
    if (cn && sp_streq(cn, "Process") && sp_streq(name, "clock_gettime")) return strdup("Rt.Clock()");
    if (cn && sp_streq(cn, "Array") && sp_streq(name, "new")) {
      TyKind rt = T(g, id);
      if (!ty_array(rt)) rt = TY_POLY_ARRAY;
      char *ct = cs_ty(g, rt);
      TyKind et = elem_ty(g, rt);
      char *o;
      if (argc == 0) o = fmt("new %s()", ct);
      else if (has_blk) {
        char *n = expr_as(g, argv[0], TY_INT);
        char *acc = fmt("acc%d", ++g->tmp);
        line(g, "var %s = new %s();", acc, ct);
        char *bv = new_tmp(g, et);
        char *iv = fmt("i%d", ++g->tmp);
        line(g, "for (long %s = 0; %s < %s; %s++) {", iv, iv, n, iv);
        g->ind++;
        const char *ps[1]; int np = block_params(g, blk, ps, 1);
        if (np) bind_param(g, ps[0], iv, TY_INT);
        block_body(g, blk, bv, et);
        line(g, "%s.Add(%s);", acc, bv);
        g->ind--;
        line(g, "}");
        free(n); free(bv); free(iv);
        o = acc;
      } else {
        char *n = expr_as(g, argv[0], TY_INT);
        char *v = argc > 1 ? expr_as(g, argv[1], et) : strdup(cs_default(et));
        o = fmt("Rt.NewArray<%s>(%s, %s)", cs_ty(g, et), n, v);
        free(n); free(v);
      }
      free(ct);
      return o;
    }
    if (cn && sp_streq(cn, "Hash") && sp_streq(name, "new")) {
      TyKind rt = T(g, id);
      if (!ty_hash(rt)) rt = TY_POLY_POLY_HASH;
      char *ct = cs_ty(g, rt);
      char *o;
      if (argc == 1) { char *d = expr_as(g, argv[0], hash_val_ty(rt)); o = fmt("new %s(%s)", ct, d); free(d); }
      else o = fmt("new %s()", ct);
      free(ct); return o;
    }
    if (ci >= 0 && ci < g->c->nclasses && !g->c->classes[ci].is_builtin_const) {
      if (sp_streq(name, "new")) {
        int init = user_target(g, id, ci, "initialize", 0);
        char *cnm = class_name(g, ci);
        char *o;
        if (init >= 0) {
          char *al = args_list(g, argv, argc, &g->c->scopes[init]);
          o = fmt("%s.@new(%s)", cnm, al);
          free(al);
        } else if (g->c->classes[ci].is_struct) {
          ClassInfo *kk = &g->c->classes[ci];
          SB al = {0};
          for (int i = 0; i < argc && i < kk->nivars; i++) { char *a = expr_as(g, argv[i], kk->ivar_types[i]); sb_printf(&al, "%s%s", i ? ", " : "", a); free(a); }
          o = fmt("%s.@new(%s)", cnm, al.p ? al.p : "");
          free(al.p);
        } else o = fmt("new %s()", cnm);
        free(cnm);
        return o;
      }
      int mi = user_target(g, id, ci, name, CT_CMETHOD);
      if (mi >= 0) { char *cnm = class_name(g, ci); char *o = call_user(g, id, cnm, mi, argv, argc); free(cnm); return o; }
    }
    if (cn && sp_streq(cn, "ARGV") && sp_streq(name, "[]") && argc == 1) {
      char *a = expr_as(g, argv[0], TY_INT); char *o = fmt("Rt.ArgvAt(%s)", a); free(a); return o;
    }
  }

  if ((is(g, recv, "GlobalVariableReadNode") || is(g, recv, "ConstantReadNode")) && argc <= 1) {
    const char *gn = nt_str(nt, recv, "name");
    int err = gn && (sp_streq(gn, "$stderr") || sp_streq(gn, "STDERR"));
    int out = gn && (sp_streq(gn, "$stdout") || sp_streq(gn, "STDOUT"));
    if ((err || out) && (sp_streq(name, "puts") || sp_streq(name, "print") || sp_streq(name, "write"))) {
      char *a = argc ? expr(g, argv[0]) : strdup("");
      line(g, "Rt.%s%s(%s);", err ? "Err" : "", name[0] == 'p' && name[1] == 'u' ? "Puts" : "Print", a);
      free(a); return strdup("null");
    }
    if ((err || out) && (sp_streq(name, "flush") || sp_streq(name, "sync="))) return strdup("null");
  }

typed:;
  TyKind rt = T(g, recv);
  if (rt == TY_POLY && has_blk && (sp_streq(name, "each") || sp_streq(name, "map") || sp_streq(name, "each_with_index") ||
                                    sp_streq(name, "select") || sp_streq(name, "sum") || sp_streq(name, "count"))) {
    char *o = iter_call(g, id, recv, TY_POLY_ARRAY, name, argv, argc, blk);
    if (o) return o;
  }
  if (ty_is_object(rt)) {
    int ci = ty_object_class(rt);
    int mi = user_target(g, id, ci, name, 0);
    if (mi >= 0) {
      char *r = expr(g, recv);
      char *o = call_user(g, id, r, mi, argv, argc);
      free(r); return o;
    }
    /* attr_reader / writer */
    char ivn[256]; size_t nl = strlen(name);
    if (argc == 0) {
      snprintf(ivn, sizeof ivn, "@%s", name);
      int ix = comp_ivar_index(&g->c->classes[ci], ivn);
      if (ix >= 0) { char *r = expr(g, recv); char *iv = ivar_name(ivn); char *o = fmt("%s.%s", r, iv); free(r); free(iv); if (ivar_nullable(g, ci, ix)) g->nb = 1; return o; }
    } else if (argc == 1 && nl > 1 && name[nl - 1] == '=') {
      snprintf(ivn, sizeof ivn, "@%.*s", (int)(nl - 1), name);
      int ix = comp_ivar_index(&g->c->classes[ci], ivn);
      if (ix >= 0) {
        char *r = expr(g, recv); char *iv = ivar_name(ivn);
        char *v = expr_as(g, argv[0], g->c->classes[ci].ivar_types[ix]);
        line(g, "%s.%s = %s;", r, iv, v);
        if (ivar_nullable(g, ci, ix)) g->nb = 1;
        char *o = fmt("%s.%s", r, iv);
        free(r); free(iv); free(v); return o;
      }
    }
    if (sp_streq(name, "==") || sp_streq(name, "!=") || sp_streq(name, "equal?")) {
      char *l = expr(g, recv), *r = expr(g, argv[0]);
      char *o = fmt("(%s(object)%s == (object)%s))", name[0] == '!' ? "!(" : "(", l, r);
      free(l); free(r); return o;
    }
    if (sp_streq(name, "nil?")) { char *l = expr(g, recv); char *o = fmt("(%s == null)", l); free(l); return o; }
  }
  if (rt == TY_BIGINT || ((rt == TY_INT) && T(g, id) == TY_BIGINT)) {
    char *o = NULL;
    char *r = expr_as(g, recv, TY_BIGINT);
    if (argc == 1) {
      char *a = expr_as(g, argv[0], T(g, argv[0]) == TY_FLOAT ? TY_FLOAT : TY_BIGINT);
      o = fmt("Rt.BigOp(\"%s\", %s, %s)", name, r, a);
      free(a);
    } else if (argc == 0 && (sp_streq(name, "to_s") || sp_streq(name, "inspect"))) o = fmt("new RStr(%s.ToString())", r);
    else if (argc == 0 && sp_streq(name, "-@")) o = fmt("(-%s)", r);
    else if (argc == 0 && sp_streq(name, "to_i")) o = strdup(r);
    else if (argc == 0 && sp_streq(name, "to_f")) o = fmt("((double)%s)", r);
    free(r);
    if (o) {
      TyKind res = T(g, id);
      if (strncmp(o, "Rt.BigOp", 8) == 0) {
        char *x = NULL;
        if (res == TY_INT) x = fmt("Rt.ToLong(%s)", o);
        else if (res == TY_BOOL) x = fmt("Rt.Truthy(%s)", o);
        else if (res == TY_FLOAT) x = fmt("Rt.ToDouble(%s)", o);
        else if (res == TY_BIGINT) x = fmt("Rt.ToBig(%s)", o);
        if (x) { free(o); o = x; }
      }
      return o;
    }
  }
  if (rt == TY_INT || rt == TY_FLOAT) {
    if (has_blk && rt == TY_INT) { char *o = int_iter(g, id, recv, name, argv, argc, blk); if (o) return o; }
    char *o = numeric_call(g, id, recv, rt, name, argv, argc);
    if (o) return o;
  }
  if (has_blk) {
    char *o = iter_call(g, id, recv, rt, name, argv, argc, blk);
    if (o) return o;
  }
  if (ty_array(rt)) { char *o = array_call(g, id, recv, rt, name, argv, argc); if (o) return o; }
  if (ty_hash(rt)) { char *o = hash_call(g, id, recv, rt, name, argv, argc); if (o) return o; }
  if (ty_str(rt)) { char *o = string_call(g, id, recv, rt, name, argv, argc); if (o) return o; }
  if (rt == TY_RANGE && argc == 0) {
    char *r = expr(g, recv); char *o = NULL;
    if (sp_streq(name, "to_a")) o = fmt("%s.ToA()", r);
    else if (sp_streq(name, "sum")) o = fmt("%s.Sum()", r);
    else if (sp_streq(name, "first") || sp_streq(name, "begin")) o = fmt("%s.Lo", r);
    else if (sp_streq(name, "size") || sp_streq(name, "count")) o = fmt("%s.Size()", r);
    free(r); if (o) return o;
  }
  if (rt == TY_SYMBOL && argc == 0 && (sp_streq(name, "to_s") || sp_streq(name, "name"))) {
    char *r = expr(g, recv); char *o = fmt("%s.ToRStr()", r); free(r); return o;
  }
  if (argc == 1 && (sp_streq(name, "is_a?") || sp_streq(name, "kind_of?") || sp_streq(name, "instance_of?"))) {
    char *r = expr_as(g, recv, TY_POLY);
    char *t = type_test(g, r, argv[0]);
    free(r);
    if (t) return t;
  }
  /* generic: equality, nil?, to_s, ! on anything */
  if (argc == 0 && sp_streq(name, "nil?")) { char *r = expr_as(g, recv, TY_POLY); char *o = fmt("(%s == null)", r); free(r); return o; }
  if (argc == 0 && sp_streq(name, "!")) { char *r = expr_as(g, recv, TY_POLY); char *o = fmt("(!Rt.Truthy(%s))", r); free(r); return o; }
  if (argc == 0 && (sp_streq(name, "to_s") || sp_streq(name, "inspect"))) {
    char *r = expr_as(g, recv, TY_POLY); char *o = fmt("Rt.%s(%s)", name[0] == 't' ? "ToS" : "Inspect", r); free(r); return o;
  }
  if (argc == 1 && (sp_streq(name, "==") || sp_streq(name, "!="))) {
    char *l = expr_as(g, recv, TY_POLY), *r = expr_as(g, argv[0], TY_POLY);
    char *o = fmt("(%sRt.Eq(%s, %s))", name[0] == '!' ? "!" : "", l, r);
    free(l); free(r); return o;
  }
  if (rt == TY_POLY) {
    /* dynamic: operators through the runtime, methods through Send */
    char *r = expr_as(g, recv, TY_POLY);
    SB b = {0};
    sb_printf(&b, "Rt.Send(%s, \"%s\"", r, name);
    for (int i = 0; i < argc; i++) { char *a = expr_as(g, argv[i], TY_POLY); sb_printf(&b, ", %s", a); free(a); }
    sb_put(&b, ")");
    free(r);
    if (!has_blk) { TyKind t = T(g, id); return ty_void(t) || t == TY_POLY ? b.p : conv(g, b.p, TY_POLY, t); }
    free(b.p);
  }
  refuse(g, id, fmt("`%s` on a %s receiver", name, ty_name(rt)));
  return strdup("null");
}

/* ---- expressions ---- */

static char *array_lit(CG *g, int id, TyKind t);
/* the value of node v for a slot of type t, nullable when the slot is */
static char *expr_slot(CG *g, int v, TyKind t, int nullable) {
  if (!nullable) return expr_as(g, v, t);
  TyKind vt = T(g, v);
  if (vt == TY_NIL) return strdup("null");
  if (vt == t) return expr(g, v);
  if (vt == TY_POLY) { char *e = expr(g, v); char *ct = cs_ty(g, t); char *r = fmt("((%s?)(%s))", ct, e); free(ct); free(e); return r; }
  return expr_as(g, v, t);
}
static char *hash_lit(CG *g, int id, TyKind t);
static char *expr_as(CG *g, int id, TyKind want) {
  TyKind t = T(g, id);
  /* a literal takes the type its slot wants: `[]` widened to an object array */
  if (is(g, id, "ArrayNode") && ty_array(want) && want != t) return array_lit(g, id, want);
  if (is(g, id, "HashNode") && ty_hash(want) && want != t) return hash_lit(g, id, want);
  int snb = g->nb; g->nb = 0;
  char *e = expr(g, id);
  int nb = g->nb || ((t == TY_INT || t == TY_FLOAT) && node_has_oint_form(g->c, id));
  g->nb = snb || nb;
  if (nb && (want == TY_INT || want == TY_FLOAT) && t != TY_POLY) {
    char *x = fmt("Rt.V(%s)", e); free(e); e = x;
    g->nb = snb;
  }
  if (ty_array(t) && ty_array(want) && t != want) { char *ct = cs_ty(g, elem_ty(g, want)); char *r = fmt("Rt.CastList<%s>(%s)", ct, e); free(ct); free(e); return r; }
  return conv(g, e, t, want);
}

static char *cond(CG *g, int id) {
  TyKind t = T(g, id);
  char *e = expr(g, id);
  if (t == TY_BOOL) return e;
  if (t == TY_INT || t == TY_FLOAT) {
    if (node_has_oint_form(g->c, id) || g->nb) { char *r = fmt("((%s) != null)", e); free(e); return r; }
    free(e); return strdup("true");
  }
  if (t == TY_NIL) { free(e); return strdup("false"); }
  char *r = fmt("Rt.Truthy(%s)", e); free(e); return r;
}

/* an if/unless/ternary used for its value */
static char *if_value(CG *g, int id, int unless) {
  TyKind t = T(g, id);
  if (ty_void(t)) t = TY_POLY;
  char *tv = new_tmp(g, t);
  char *c = cond(g, nt_ref(g->nt, id, "predicate"));
  line(g, "if (%s%s%s) {", unless ? "!(" : "", c, unless ? ")" : "");
  free(c);
  g->ind++;
  stmts_value(g, nt_ref(g->nt, id, "statements"), tv, t, 0);
  g->ind--;
  int el = nt_ref(g->nt, id, unless ? "else_clause" : "subsequent");
  if (el < 0) el = nt_ref(g->nt, id, "else_clause");
  if (el >= 0) {
    line(g, "} else {");
    g->ind++;
    if (is(g, el, "ElseNode")) stmts_value(g, nt_ref(g->nt, el, "statements"), tv, t, 0);
    else { char *v = expr_as(g, el, t); line(g, "%s = %s;", tv, v); free(v); }
    g->ind--;
  }
  line(g, "}");
  return tv;
}

static int simple_expr(CG *g, int id) {
  /* an expression that writes no statements ahead of itself */
  SB tmp = {0}; SB *so = g->out; int st = g->tmp, nd = g->ndiag; size_t dn = g->diag.n;
  g->out = &tmp;
  char *e = expr(g, id);
  free(e);
  int simple = tmp.n == 0;
  g->out = so; g->tmp = st; g->ndiag = nd; g->diag.n = dn; if (g->diag.p) g->diag.p[dn] = 0;
  free(tmp.p);
  return simple;
}

static char *expr(CG *g, int id) {
  const NodeTable *nt = g->nt;
  if (id < 0) return strdup("null");
  const char *k = K(g, id);
  if (sp_streq(k, "IntegerNode")) {
    const char *v = nt->nodes[id].content;
    long long iv = nt_int(nt, id, "value", 0);
    if (v && *v) return fmt("%sL", v);
    return fmt("%lldL", iv);
  }
  if (sp_streq(k, "FloatNode")) {
    const char *v = nt->nodes[id].content;
    if (!v) v = nt_str(nt, id, "value");
    return fmt("%s", v && strchr(v, '.') ? v : v ? fmt("%s.0", v) : "0.0");
  }
  if (sp_streq(k, "StringNode")) {
    const char *s = nt_str(nt, id, "unescaped");
    size_t n = s ? nt_str_len(nt, id, "unescaped") : 0;
    if (!s) { s = nt_str(nt, id, "content"); n = s ? nt_str_len(nt, id, "content") : 0; }
    char *lit = cs_string_lit(s ? s : "", n);
    char *r = fmt("new RStr(%s)", lit); free(lit); return r;
  }
  if (sp_streq(k, "SymbolNode")) {
    const char *s = nt_str(nt, id, "value");
    char *lit = cs_string_lit(s ? s : "", s ? strlen(s) : 0);
    char *r = fmt("RSym.Of(%s)", lit); free(lit); return r;
  }
  if (sp_streq(k, "InterpolatedStringNode") || sp_streq(k, "InterpolatedSymbolNode")) {
    int n = 0; const int *parts = nt_arr(nt, id, "parts", &n);
    SB b = {0};
    sb_put(&b, "RStr.Build(");
    for (int i = 0; i < n; i++) {
      char *p;
      if (is(g, parts[i], "EmbeddedStatementsNode")) {
        int st = nt_ref(nt, parts[i], "statements");
        int m = 0; const int *body = st >= 0 ? nt_arr(nt, st, "body", &m) : NULL;
        p = m ? expr_as(g, body[m - 1], TY_POLY) : strdup("\"\"");
      } else p = expr_as(g, parts[i], TY_POLY);
      sb_printf(&b, "%s%s", i ? ", " : "", p);
      free(p);
    }
    sb_put(&b, ")");
    if (sp_streq(k, "InterpolatedSymbolNode")) { char *r = fmt("RSym.Of(%s.ToString())", b.p); free(b.p); return r; }
    return b.p;
  }
  if (sp_streq(k, "NilNode")) return strdup("null");
  if (sp_streq(k, "TrueNode")) return strdup("true");
  if (sp_streq(k, "FalseNode")) return strdup("false");
  if (sp_streq(k, "SelfNode")) return strdup(g->cls >= 0 && !g->cmeth ? "this" : "Rt.Main");
  if (sp_streq(k, "ParenthesesNode")) {
    int b = nt_ref(nt, id, "body");
    if (b < 0) return strdup("null");
    if (is(g, b, "StatementsNode")) {
      int n = 0; const int *body = nt_arr(nt, b, "body", &n);
      for (int i = 0; i + 1 < n; i++) stmt(g, body[i]);
      return n ? expr(g, body[n - 1]) : strdup("null");
    }
    return expr(g, b);
  }
  if (sp_streq(k, "StatementsNode")) {
    int n = 0; const int *body = nt_arr(nt, id, "body", &n);
    for (int i = 0; i + 1 < n; i++) stmt(g, body[i]);
    return n ? expr(g, body[n - 1]) : strdup("null");
  }
  if (sp_streq(k, "LocalVariableReadNode")) {
    /* a read the analysis narrowed (`v` inside `if v.is_a?(String)`) is cast from the slot's type */
    const char *name = nt_str(nt, id, "name");
    LocalVar *lv = lvar(g, name);
    char *ln = local_name(name);
    TyKind nt_t = T(g, id);
    if (slot_nullable(lv)) g->nb = 1;
    if (lv && lv->type != nt_t && !ty_void(nt_t)) {
      char *dct = cs_ty(g, lv->type);
      int decl_obj = sp_streq(dct, "object");
      free(dct);
      if (decl_obj) return conv(g, ln, TY_POLY, nt_t);
    }
    return ln;
  }
  if (sp_streq(k, "LocalVariableWriteNode") || sp_streq(k, "LocalVariableOperatorWriteNode") ||
      sp_streq(k, "LocalVariableOrWriteNode") || sp_streq(k, "LocalVariableAndWriteNode")) {
    const char *name = nt_str(nt, id, "name");
    LocalVar *lv = lvar(g, name);
    TyKind lt = lv ? lv->type : T(g, id);
    char *ln = local_name(name);
    int val = nt_ref(nt, id, "value");
    if (sp_streq(k, "LocalVariableWriteNode")) {
      char *v = expr_slot(g, val, lt, slot_nullable(lv));
      line(g, "%s = %s;", ln, v); free(v);
    } else if (k[13] == 'O' && k[14] == 'p') {
      const char *op = nt_str(nt, id, "binary_operator");
      if (!op) op = nt_str(nt, id, "operator");
      char opn[8]; snprintf(opn, sizeof opn, "%s", op ? op : "+");
      size_t ol = strlen(opn); if (ol && opn[ol - 1] == '=') opn[ol - 1] = 0;
      TyKind vt = T(g, val);
      if ((lt == TY_INT || lt == TY_FLOAT) && (vt == TY_INT || vt == TY_FLOAT) && binop_cs(opn)) {
        char *v = expr_as(g, val, lt);
        line(g, "%s %s= %s;", ln, opn, v); free(v);
      } else if (lt == TY_INT && sp_streq(opn, "/")) { char *v = expr_as(g, val, TY_INT); line(g, "%s = Rt.IDiv(%s, %s);", ln, ln, v); free(v); }
      else if (lt == TY_INT && sp_streq(opn, "%")) { char *v = expr_as(g, val, TY_INT); line(g, "%s = Rt.IMod(%s, %s);", ln, ln, v); free(v); }
      else if (lt == TY_INT && (sp_streq(opn, "<<") || sp_streq(opn, ">>") || sp_streq(opn, "**"))) {
        char *v = expr_as(g, val, TY_INT);
        line(g, "%s = Rt.%s(%s, %s);", ln, opn[0] == '<' ? "Shl" : opn[0] == '>' ? "Shr" : "IPow", ln, v); free(v);
      }
      else if (lt == TY_BIGINT) { char *v = expr_as(g, val, T(g, val) == TY_FLOAT ? TY_FLOAT : TY_BIGINT); line(g, "%s = Rt.ToBig(Rt.BigOp(\"%s\", %s, %s));", ln, opn, ln, v); free(v); }
      else if (ty_str(lt) && sp_streq(opn, "+")) { char *v = expr_as(g, val, TY_STRING); line(g, "%s = RStr.Concat(%s, %s);", ln, ln, v); free(v); }
      else if (ty_str(lt) && sp_streq(opn, "<<")) { char *v = expr_as(g, val, TY_STRING); line(g, "%s.Append(%s);", ln, v); free(v); }
      else if (ty_array(lt) && sp_streq(opn, "+")) { char *v = expr(g, val); line(g, "%s = Rt.Concat(%s, %s);", ln, ln, v); free(v); }
      else if (lt == TY_POLY) { char *v = expr_as(g, val, TY_POLY); line(g, "%s = Rt.Send(%s, \"%s\", %s);", ln, ln, opn, v); free(v); }
      else refuse(g, id, fmt("`%s=` on a %s local", opn, ty_name(lt)));
    } else {
      int orw = k[15] == 'r' || strstr(k, "OrWrite") != NULL;
      char *v = expr_as(g, val, lt);
      line(g, "if (%sRt.Truthy(%s)) %s = %s;", orw ? "!" : "", ln, ln, v);
      free(v);
    }
    if (slot_nullable(lv)) g->nb = 1;
    return ln;
  }
  if (sp_streq(k, "InstanceVariableReadNode")) {
    const char *name = nt_str(nt, id, "name");
    char *iv = ivar_name(name);
    char *r = g->cmeth && g->cls >= 0 ? fmt("%s.s_%s", class_name(g, g->cls), iv) : fmt("this.%s", iv); free(iv);
    if (g->cls >= 0) {
      int ix = comp_ivar_index(&g->c->classes[g->cls], name);
      TyKind dt = ix >= 0 ? g->c->classes[g->cls].ivar_types[ix] : TY_POLY;
      TyKind nt_t = T(g, id);
      if (ivar_nullable(g, g->cls, ix)) g->nb = 1;
      char *dct = cs_ty(g, dt);
      int decl_obj = sp_streq(dct, "object");
      free(dct);
      if (decl_obj && dt != nt_t && !ty_void(nt_t)) return conv(g, r, TY_POLY, nt_t);
    }
    return r;
  }
  if (sp_streq(k, "InstanceVariableWriteNode") || sp_streq(k, "InstanceVariableOperatorWriteNode") ||
      sp_streq(k, "InstanceVariableOrWriteNode")) {
    const char *name = nt_str(nt, id, "name");
    if (g->cls < 0) { refuse(g, id, "an ivar at the top level"); return strdup("null"); }
    ClassInfo *ci = &g->c->classes[g->cls];
    int ix = comp_ivar_index(ci, name);
    TyKind it = ix >= 0 ? ci->ivar_types[ix] : TY_POLY;
    char *iv0 = ivar_name(name);
    char *iv = g->cmeth ? fmt("%s.s_%s", class_name(g, g->cls), iv0) : strdup(iv0);
    free(iv0);
    int val = nt_ref(nt, id, "value");
    char *v = k[16] == 'W' ? expr_slot(g, val, it, !g->cmeth && ivar_nullable(g, g->cls, ix)) : expr_as(g, val, it);
    const char *th = g->cmeth ? "" : "this.";
    if (k[16] == 'W') line(g, "%s%s = %s;", th, iv, v);
    else if (k[16] == 'O' && k[17] == 'p') {
      const char *op = nt_str(nt, id, "binary_operator");
      char opn[8]; snprintf(opn, sizeof opn, "%s", op ? op : "+");
      size_t ol = strlen(opn); if (ol && opn[ol - 1] == '=') opn[ol - 1] = 0;
      if ((it == TY_INT || it == TY_FLOAT) && binop_cs(opn)) line(g, "%s%s %s= %s;", th, iv, opn, v);
      else if (ty_str(it) && sp_streq(opn, "+")) line(g, "%s%s = RStr.Concat(%s%s, %s);", th, iv, th, iv, v);
      else if (ty_array(it) && sp_streq(opn, "+")) line(g, "%s%s = Rt.Concat(%s%s, %s);", th, iv, th, iv, v);
      else refuse(g, id, "ivar op-write");
    } else line(g, "if (!Rt.Truthy(%s%s)) %s%s = %s;", th, iv, th, iv, v);
    free(v);
    if (!g->cmeth && ivar_nullable(g, g->cls, ix)) g->nb = 1;
    char *r = fmt("%s%s", th, iv); free(iv); return r;
  }
  if (sp_streq(k, "GlobalVariableReadNode")) {
    char *n = ident(nt_str(nt, id, "name")); char *r = fmt("Top.%s", n); free(n); return r;
  }
  if (sp_streq(k, "GlobalVariableWriteNode")) {
    char *n = ident(nt_str(nt, id, "name"));
    char *v = expr_as(g, nt_ref(nt, id, "value"), T(g, id));
    line(g, "Top.%s = %s;", n, v); free(v);
    char *r = fmt("Top.%s", n); free(n); return r;
  }
  if (sp_streq(k, "ConstantReadNode")) {
    const char *n = nt_str(nt, id, "name");
    if (sp_streq(n, "ARGV")) return strdup("Rt.ARGV");
    int ci = class_of_const(g, id);
    if (ci >= 0) { char *cn = class_name(g, ci); char *r = fmt("typeof(%s)", cn); free(cn); return r; }
    char *in = ident(n); char *r = fmt("Top.K_%s", in); free(in); return r;
  }
  if (sp_streq(k, "ConstantWriteNode")) {
    char *in = ident(nt_str(nt, id, "name"));
    char *v = expr(g, nt_ref(nt, id, "value"));
    line(g, "Top.K_%s = %s;", in, v); free(v);
    char *r = fmt("Top.K_%s", in); free(in); return r;
  }
  if (sp_streq(k, "CallNode")) return call(g, id);
  if (sp_streq(k, "AndNode") || sp_streq(k, "OrNode")) {
    int l = nt_ref(nt, id, "left"), r = nt_ref(nt, id, "right");
    TyKind t = T(g, id);
    int and = k[0] == 'A';
    if (t == TY_BOOL || (T(g, l) == TY_BOOL && T(g, r) == TY_BOOL)) {
      char *a = cond(g, l);
      if (simple_expr(g, r)) {
        char *b = cond(g, r);
        char *o = fmt("(%s %s %s)", a, and ? "&&" : "||", b);
        free(a); free(b); return o;
      }
      char *tv = new_tmp(g, TY_BOOL);
      line(g, "%s = %s;", tv, a); free(a);
      line(g, "if (%s%s) {", and ? "" : "!", tv);
      g->ind++;
      char *b = cond(g, r);
      line(g, "%s = %s;", tv, b); free(b);
      g->ind--;
      line(g, "}");
      return tv;
    }
    /* value-returning and/or: through a temp */
    if (ty_void(t)) t = TY_POLY;
    char *tv = new_tmp(g, t);
    char *a = expr_as(g, l, t);
    line(g, "%s = %s;", tv, a); free(a);
    char *test = t == TY_BOOL ? strdup(tv) : fmt("Rt.Truthy(%s)", tv);
    line(g, "if (%s%s) {", and ? "" : "!", test); free(test);
    g->ind++;
    char *b = expr_as(g, r, t);
    line(g, "%s = %s;", tv, b); free(b);
    g->ind--;
    line(g, "}");
    return tv;
  }
  if (sp_streq(k, "IfNode") || sp_streq(k, "UnlessNode")) {
    int unless = k[0] == 'U';
    int st = nt_ref(nt, id, "statements");
    int el = nt_ref(nt, id, unless ? "else_clause" : "subsequent");
    if (el < 0) el = nt_ref(nt, id, "else_clause");
    /* a ternary when both arms are single simple expressions */
    int sv = -1, ev = -1;
    if (st >= 0 && is(g, st, "StatementsNode")) { int n = 0; const int *b = nt_arr(nt, st, "body", &n); if (n == 1) sv = b[0]; }
    if (el >= 0 && is(g, el, "ElseNode")) { int es = nt_ref(nt, el, "statements"); if (es >= 0) { int n = 0; const int *b = nt_arr(nt, es, "body", &n); if (n == 1) ev = b[0]; } }
    TyKind t = T(g, id);
    if (sv >= 0 && ev >= 0 && !ty_void(t) && simple_expr(g, sv) && simple_expr(g, ev) && simple_expr(g, nt_ref(nt, id, "predicate"))) {
      char *c = cond(g, nt_ref(nt, id, "predicate"));
      char *a = expr_as(g, sv, t), *b = expr_as(g, ev, t);
      char *o = unless ? fmt("(%s ? %s : %s)", c, b, a) : fmt("(%s ? %s : %s)", c, a, b);
      free(c); free(a); free(b); return o;
    }
    return if_value(g, id, unless);
  }
  if (sp_streq(k, "ArrayNode")) return array_lit(g, id, T(g, id));
  if (sp_streq(k, "HashNode")) return hash_lit(g, id, T(g, id));
  if (0) {
    TyKind t = T(g, id);
    TyKind et = elem_ty(g, t);
    char *ct = cs_ty(g, t);
    int n = 0; const int *el = nt_arr(nt, id, "elements", &n);
    SB b = {0};
    sb_printf(&b, "new %s {", ct);
    for (int i = 0; i < n; i++) { char *e = expr_as(g, el[i], et); sb_printf(&b, "%s%s", i ? ", " : " ", e); free(e); }
    sb_put(&b, n ? " }" : "}");
    free(ct);
    return b.p;
  }
  if (0) {
    TyKind t = T(g, id);
    char *ct = cs_ty(g, t);
    int n = 0; const int *el = nt_arr(nt, id, "elements", &n);
    char *tv = fmt("h%d", ++g->tmp);
    line(g, "var %s = new %s();", tv, ct);
    for (int i = 0; i < n; i++) {
      if (!is(g, el[i], "AssocNode")) { refuse(g, el[i], "a hash splat"); continue; }
      char *kk = expr_as(g, nt_ref(nt, el[i], "key"), hash_key_ty(t));
      char *vv = expr_as(g, nt_ref(nt, el[i], "value"), hash_val_ty(t));
      line(g, "%s.Set(%s, %s);", tv, kk, vv);
      free(kk); free(vv);
    }
    free(ct);
    return tv;
  }
  if (sp_streq(k, "RangeNode")) {
    char *l = expr_as(g, nt_ref(nt, id, "left"), TY_INT), *r = expr_as(g, nt_ref(nt, id, "right"), TY_INT);
    char *o = fmt("new RRange(%s, %s, %s)", l, r, nt_range_excl(nt, id) ? "true" : "false");
    free(l); free(r); return o;
  }
  if (sp_streq(k, "WhileNode") || sp_streq(k, "UntilNode") || sp_streq(k, "ReturnNode") ||
      sp_streq(k, "BreakNode") || sp_streq(k, "NextNode") || sp_streq(k, "DefNode") ||
      sp_streq(k, "ClassNode") || sp_streq(k, "ModuleNode")) {
    stmt(g, id);
    return strdup("null");
  }
  if (sp_streq(k, "YieldNode")) {
    int argc = 0; int a = nt_ref(nt, id, "arguments");
    const int *argv = a >= 0 ? nt_arr(nt, a, "arguments", &argc) : NULL;
    SB b = {0};
    sb_put(&b, "blk.Call(");
    for (int i = 0; i < argc; i++) { char *e = expr_as(g, argv[i], TY_POLY); sb_printf(&b, "%s%s", i ? ", " : "", e); free(e); }
    sb_put(&b, ")");
    TyKind t = T(g, id);
    if (!ty_void(t) && t != TY_POLY) { char *r = conv(g, b.p, TY_POLY, t); return r; }
    return b.p;
  }
  if (sp_streq(k, "IndexOperatorWriteNode")) {
    int r = nt_ref(nt, id, "receiver");
    TyKind rt = T(g, r);
    int ac = 0; const int *av = call_args(g, id, &ac);
    const char *op = nt_str(nt, id, "binary_operator");
    char opn[8]; snprintf(opn, sizeof opn, "%s", op ? op : "+");
    size_t ol = strlen(opn); if (ol && opn[ol - 1] == '=') opn[ol - 1] = 0;
    if (ac != 1 || !(ty_array(rt) || ty_hash(rt))) { refuse(g, id, "an index op-write on this receiver"); return strdup("null"); }
    TyKind kt = ty_hash(rt) ? hash_key_ty(rt) : TY_INT, vt = ty_hash(rt) ? hash_val_ty(rt) : elem_ty(g, rt);
    char *re = expr(g, r), *ke = expr_as(g, av[0], kt);
    char *rv = fmt("x%d", ++g->tmp), *kv = fmt("k%d", g->tmp);
    char *rct = cs_ty(g, rt), *kct = cs_ty(g, kt);
    line(g, "%s %s = %s; %s %s = %s;", rct, rv, re, kct, kv, ke);
    char *cur = ty_hash(rt) ? fmt("%s.Get(%s)", rv, kv) : fmt("Rt.At(%s, %s)", rv, kv);
    char *v = expr_as(g, nt_ref(nt, id, "value"), vt);
    char *nv;
    if ((vt == TY_INT || vt == TY_FLOAT) && binop_cs(opn)) nv = fmt("(%s %s %s)", cur, opn, v);
    else if (ty_str(vt) && sp_streq(opn, "+")) nv = fmt("RStr.Concat(%s, %s)", cur, v);
    else if (ty_str(vt) && sp_streq(opn, "<<")) nv = fmt("%s.Append(%s)", cur, v);
    else if (vt == TY_POLY) nv = fmt("Rt.Send(%s, \"%s\", %s)", cur, opn, v);
    else { refuse(g, id, fmt("index `%s=`", opn)); nv = strdup(cur); }
    char *o = ty_hash(rt) ? fmt("%s.Set(%s, %s)", rv, kv, nv) : fmt("Rt.ASet(%s, %s, %s)", rv, kv, nv);
    free(re); free(ke); free(rv); free(kv); free(rct); free(kct); free(cur); free(v); free(nv);
    return o;
  }
  if (sp_streq(k, "ConstantPathNode")) {
    int par = nt_ref(nt, id, "parent");
    const char *n = nt_str(nt, id, "name");
    const char *pn = is(g, par, "ConstantReadNode") ? nt_str(nt, par, "name") : NULL;
    if (pn && sp_streq(pn, "Math") && n && sp_streq(n, "PI")) return strdup("Math.PI");
    if (pn && sp_streq(pn, "Math") && n && sp_streq(n, "E")) return strdup("Math.E");
    if (pn && sp_streq(pn, "Float") && n && sp_streq(n, "INFINITY")) return strdup("double.PositiveInfinity");
    if (pn && sp_streq(pn, "Float") && n && sp_streq(n, "NAN")) return strdup("double.NaN");
    int ci = class_of_const(g, id);
    if (ci >= 0) { char *cn = class_name(g, ci); char *r = fmt("typeof(%s)", cn); free(cn); return r; }
    char *in = ident(n ? n : "_"); char *r = fmt("Top.K_%s", in); free(in); return r;
  }
  if (sp_streq(k, "CaseNode")) {
    TyKind t = T(g, id);
    if (ty_void(t)) t = TY_POLY;
    char *tv = new_tmp(g, t);
    case_stmt(g, id, tv, t, 0);
    return tv;
  }
  if (sp_streq(k, "DefinedNode")) { refuse(g, id, "defined?"); return strdup("null"); }
  refuse(g, id, fmt("expression %s", k));
  return strdup("null");
}

static char *array_lit(CG *g, int id, TyKind t) {
  const NodeTable *nt = g->nt;
  if (!ty_array(t)) t = TY_POLY_ARRAY;
  TyKind et = elem_ty(g, t);
  char *ct = cs_ty(g, t);
  int n = 0; const int *el = nt_arr(nt, id, "elements", &n);
  SB b = {0};
  sb_printf(&b, "new %s {", ct);
  for (int i = 0; i < n; i++) {
    if (is(g, el[i], "SplatNode")) { refuse(g, el[i], "a splat in an array literal"); continue; }
    char *e = expr_as(g, el[i], et); sb_printf(&b, "%s%s", i ? ", " : " ", e); free(e);
  }
  sb_put(&b, n ? " }" : "}");
  free(ct);
  return b.p;
}

static char *hash_lit(CG *g, int id, TyKind t) {
  const NodeTable *nt = g->nt;
  if (!ty_hash(t)) t = TY_POLY_POLY_HASH;
  char *ct = cs_ty(g, t);
  int n = 0; const int *el = nt_arr(nt, id, "elements", &n);
  char *tv = fmt("h%d", ++g->tmp);
  line(g, "var %s = new %s();", tv, ct);
  for (int i = 0; i < n; i++) {
    if (!is(g, el[i], "AssocNode")) { refuse(g, el[i], "a hash splat"); continue; }
    char *kk = expr_as(g, nt_ref(nt, el[i], "key"), hash_key_ty(t));
    char *vv = expr_as(g, nt_ref(nt, el[i], "value"), hash_val_ty(t));
    line(g, "%s.Set(%s, %s);", tv, kk, vv);
    free(kk); free(vv);
  }
  free(ct);
  return tv;
}

/* ---- statements ---- */

/* Emit statements; the last one's value goes to dst (or is returned). */
static void stmts_value(CG *g, int id, const char *dst, TyKind dt, int is_ret) {
  if (id < 0) {
    if (is_ret && !g->ret_void) line(g, "return %s;", cs_default(dt));
    else if (dst && !ty_void(dt)) line(g, "%s = %s;", dst, cs_default(dt));
    return;
  }
  int n = 1; const int *body = &id;
  if (is(g, id, "StatementsNode")) body = nt_arr(g->nt, id, "body", &n);
  for (int i = 0; i + 1 < n; i++) stmt(g, body[i]);
  if (n == 0) { stmts_value(g, -1, dst, dt, is_ret); return; }
  int last = body[n - 1];
  const char *k = K(g, last);
  if (sp_streq(k, "ReturnNode") || sp_streq(k, "BreakNode") || sp_streq(k, "NextNode") ||
      sp_streq(k, "WhileNode") || sp_streq(k, "UntilNode")) {
    stmt(g, last);
    if (!sp_streq(k, "ReturnNode") && !sp_streq(k, "BreakNode") && !sp_streq(k, "NextNode")) {
      if (is_ret && !g->ret_void) line(g, "return %s;", cs_default(dt));
      else if (dst && !ty_void(dt)) line(g, "%s = %s;", dst, cs_default(dt));
    }
    return;
  }
  if (sp_streq(k, "CaseNode") && (is_ret || dst)) { case_stmt(g, last, dst, dt, is_ret); return; }
  if ((sp_streq(k, "IfNode") || sp_streq(k, "UnlessNode")) && (is_ret || dst)) {
    /* push the value into each arm instead of a temp */
    int unless = k[0] == 'U';
    char *c = cond(g, nt_ref(g->nt, last, "predicate"));
    line(g, "if (%s%s%s) {", unless ? "!(" : "", c, unless ? ")" : ""); free(c);
    g->ind++;
    stmts_value(g, nt_ref(g->nt, last, "statements"), dst, dt, is_ret);
    g->ind--;
    int el = nt_ref(g->nt, last, unless ? "else_clause" : "subsequent");
    if (el < 0) el = nt_ref(g->nt, last, "else_clause");
    line(g, "} else {");
    g->ind++;
    if (el >= 0 && is(g, el, "ElseNode")) stmts_value(g, nt_ref(g->nt, el, "statements"), dst, dt, is_ret);
    else stmts_value(g, el, dst, dt, is_ret);
    g->ind--;
    line(g, "}");
    return;
  }
  if (is_ret) {
    if (g->ret_void) { stmt(g, last); line(g, "return;"); }
    else { char *e = expr_slot(g, last, dt, g->ret_nullable); line(g, "return %s;", e); free(e); }
  } else if (dst && !ty_void(dt)) {
    char *e = expr_as(g, last, dt); line(g, "%s = %s;", dst, e); free(e);
  } else stmt(g, last);
}

static void stmts(CG *g, int id) {
  if (id < 0) return;
  if (is(g, id, "StatementsNode")) {
    int n = 0; const int *body = nt_arr(g->nt, id, "body", &n);
    for (int i = 0; i < n; i++) stmt(g, body[i]);
  } else stmt(g, id);
}

static int expr_has_effect(const char *s) {
  /* C# rejects a bare expression statement that is not a call/assignment */
  size_t n = strlen(s);
  return n && s[n - 1] == ')' && strncmp(s, "(", 1) != 0 && strncmp(s, "new RStr", 8) != 0 && strncmp(s, "RSym.Of", 7) != 0;
}

static void stmt(CG *g, int id) {
  const NodeTable *nt = g->nt;
  if (id < 0) return;
  const char *k = K(g, id);
  if (sp_streq(k, "WhileNode") || sp_streq(k, "UntilNode")) {
    char *c = cond(g, nt_ref(nt, id, "predicate"));
    int post = nt_loop_post(nt, id);
    if (!simple_expr(g, nt_ref(nt, id, "predicate"))) {
      free(c);
      line(g, "while (true) {");
      g->ind++;
      if (!post) { char *c2 = cond(g, nt_ref(nt, id, "predicate")); line(g, "if (%s(%s)) break;", k[0] == 'W' ? "!" : "", c2); free(c2); }
      stmts(g, nt_ref(nt, id, "statements"));
      if (post) { char *c2 = cond(g, nt_ref(nt, id, "predicate")); line(g, "if (%s(%s)) break;", k[0] == 'W' ? "!" : "", c2); free(c2); }
      g->ind--;
      line(g, "}");
      return;
    }
    if (post) line(g, "do {");
    else line(g, "while (%s%s%s) {", k[0] == 'U' ? "!(" : "", c, k[0] == 'U' ? ")" : "");
    g->ind++;
    const char *sv = g->bv_var, *sl = g->bv_label;
    g->bv_var = NULL; g->bv_label = NULL;
    stmts(g, nt_ref(nt, id, "statements"));
    g->bv_var = sv; g->bv_label = sl;
    g->ind--;
    if (post) line(g, "} while (%s%s%s);", k[0] == 'U' ? "!(" : "", c, k[0] == 'U' ? ")" : "");
    else line(g, "}");
    free(c);
    return;
  }
  if (sp_streq(k, "IfNode") || sp_streq(k, "UnlessNode")) {
    int unless = k[0] == 'U';
    char *c = cond(g, nt_ref(nt, id, "predicate"));
    line(g, "if (%s%s%s) {", unless ? "!(" : "", c, unless ? ")" : ""); free(c);
    g->ind++;
    stmts(g, nt_ref(nt, id, "statements"));
    g->ind--;
    int el = nt_ref(nt, id, unless ? "else_clause" : "subsequent");
    if (el < 0) el = nt_ref(nt, id, "else_clause");
    if (el >= 0) {
      line(g, "} else {");
      g->ind++;
      if (is(g, el, "ElseNode")) stmts(g, nt_ref(nt, el, "statements"));
      else stmt(g, el);
      g->ind--;
    }
    line(g, "}");
    return;
  }
  if (sp_streq(k, "CaseNode")) { case_stmt(g, id, NULL, TY_NIL, 0); return; }
  if (sp_streq(k, "ReturnNode")) {
    int a = nt_ref(nt, id, "arguments");
    int argc = 0; const int *argv = a >= 0 ? nt_arr(nt, a, "arguments", &argc) : NULL;
    if (g->lam) {
      /* a `return` in a block returns from the method the block was written in:
         thrown out of the lambda, caught by that method's frame */
      char *e = argc ? expr_as(g, argv[0], TY_POLY) : strdup("null");
      line(g, "throw new RNonLocalReturn(nlr_frame, %s);", e); free(e);
      g->nlr_used = 1;
      return;
    }
    if (g->ret_void) {
      if (argc) stmt(g, argv[0]);
      line(g, "return;");
    } else {
      TyKind rt = g->scope ? g->scope->ret : TY_POLY;
      char *e = argc ? expr_slot(g, argv[0], rt, g->ret_nullable) : strdup(g->ret_nullable ? "null" : cs_default(rt));
      line(g, "return %s;", e); free(e);
    }
    return;
  }
  if (sp_streq(k, "BreakNode")) {
    if (nt_ref(nt, id, "arguments") >= 0) refuse(g, id, "break with a value");
    line(g, "break;");
    return;
  }
  if (sp_streq(k, "NextNode")) {
    int a = nt_ref(nt, id, "arguments");
    if (g->bv_label) {
      if (a >= 0) {
        int argc = 0; const int *argv = nt_arr(nt, a, "arguments", &argc);
        if (argc) { char *e = expr(g, argv[0]); line(g, "%s = %s;", g->bv_var, e); free(e); }
      }
      line(g, "goto %s;", g->bv_label);
    } else if (g->lam) {
      line(g, "return null;");
    } else line(g, "continue;");
    return;
  }
  if (sp_streq(k, "DefNode")) return;  /* emitted apart */
  if (sp_streq(k, "ClassNode") || sp_streq(k, "ModuleNode")) {
    /* the body's statements other than defs run where the class is opened, self the class */
    int ci = const_node_class_index(g->c, nt_ref(nt, id, "constant_path"));
    if (ci < 0) return;
    int sc = g->cls, sm = g->cmeth;
    g->cls = ci; g->cmeth = 1;
    stmts(g, nt_ref(nt, id, "body"));
    g->cls = sc; g->cmeth = sm;
    return;
  }
  if (sp_streq(k, "LoadNode")) {
    /* a required file runs its top level here, once */
    int t = (int)nt_int(nt, id, "target_file", -1);
    if (t > 0 && t < g->nfiles && !g->boot_file[t] && !g->file_done[t] && t < nt_nroots(nt)) {
      g->file_done[t] = 1;
      stmts(g, nt_ref(nt, nt_root(nt, t), "statements"));
    }
    return;
  }
  if (sp_streq(k, "ConstantWriteNode")) {
    int v = nt_ref(nt, id, "value");
    if (is(g, v, "CallNode") && nt_str(nt, v, "name") && sp_streq(nt_str(nt, v, "name"), "new")) {
      int r = nt_ref(nt, v, "receiver");
      const char *rn = is(g, r, "ConstantReadNode") ? nt_str(nt, r, "name") : NULL;
      if (rn && (sp_streq(rn, "Struct") || sp_streq(rn, "Class") || sp_streq(rn, "Data"))) return;
    }
  }
  if (sp_streq(k, "CallNode")) {
    const char *name = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 && name && (sp_streq(name, "attr_accessor") || sp_streq(name, "attr_reader") || sp_streq(name, "attr_writer") ||
                             sp_streq(name, "private") || sp_streq(name, "public") || sp_streq(name, "protected") ||
                             sp_streq(name, "include") || sp_streq(name, "extend") || sp_streq(name, "module_function")))
      return;
  }
  if (sp_streq(k, "MultiWriteNode")) {
    int n = 0; const int *lefts = nt_arr(nt, id, "lefts", &n);
    int val = nt_ref(nt, id, "value");
    int vn = 0; const int *vals = is(g, val, "ArrayNode") ? nt_arr(nt, val, "elements", &vn) : NULL;
    if (vals && vn == n) {
      char **tmps = calloc((size_t)n, sizeof *tmps);
      for (int i = 0; i < n; i++) {
        TyKind t = T(g, vals[i]);
        char *e = expr(g, vals[i]);
        char *ct = strdup("var");
        tmps[i] = fmt("m%d", ++g->tmp);
        line(g, "%s %s = %s;", ct, tmps[i], e);
        free(e); free(ct);
        (void)t;
      }
      for (int i = 0; i < n; i++) {
        const char *lk = K(g, lefts[i]);
        TyKind vt = T(g, vals[i]);
        if (sp_streq(lk, "LocalVariableTargetNode")) {
          const char *nm = nt_str(nt, lefts[i], "name");
          LocalVar *lv = lvar(g, nm); char *ln = local_name(nm);
          char *v = conv(g, strdup(tmps[i]), vt, lv ? lv->type : vt);
          line(g, "%s = %s;", ln, v); free(v); free(ln);
        } else if (sp_streq(lk, "InstanceVariableTargetNode") && g->cls >= 0) {
          const char *nm = nt_str(nt, lefts[i], "name");
          int ix = comp_ivar_index(&g->c->classes[g->cls], nm);
          char *iv = ivar_name(nm);
          char *v = conv(g, strdup(tmps[i]), vt, ix >= 0 ? g->c->classes[g->cls].ivar_types[ix] : TY_POLY);
          line(g, "this.%s = %s;", iv, v); free(v); free(iv);
        } else if (sp_streq(lk, "IndexTargetNode")) {
          int r = nt_ref(nt, lefts[i], "receiver");
          TyKind rt = T(g, r);
          int ac = 0; const int *av = call_args(g, lefts[i], &ac);
          char *re = expr(g, r);
          char *ix = ac ? expr_as(g, av[0], TY_INT) : strdup("0");
          char *v = conv(g, strdup(tmps[i]), vt, elem_ty(g, rt));
          line(g, "Rt.ASet(%s, %s, %s);", re, ix, v);
          free(re); free(ix); free(v);
        } else refuse(g, lefts[i], fmt("multiple assignment to %s", lk));
      }
      for (int i = 0; i < n; i++) free(tmps[i]);
      free(tmps);
      return;
    }
    refuse(g, id, "multiple assignment from a non-literal");
    return;
  }
  char *e = expr(g, id);
  if (expr_has_effect(e)) line(g, "%s;", e);
  else if (strchr(e, '(') && strncmp(e, "new RStr(", 9) && strncmp(e, "RSym.Of(", 8) && strncmp(e, "typeof(", 7)) line(g, "_ = %s;", e);
  else if (getenv("SPINEL_CS_DEBUG")) fprintf(stderr, "dropped statement %d %s: %s\n", id, k, e);
  free(e);
}

/* ---- methods and classes ---- */

static void declare_locals(CG *g, Scope *s, int skip_params) {
  for (int i = 0; i < s->nlocals; i++) {
    LocalVar *lv = &s->locals[i];
    if (!lv->name || lv->name[0] == '@' || lv->name[0] == '$') continue;
    int is_param = 0;
    for (int p = 0; p < s->nparams; p++) if (sp_streq(s->pnames[p], lv->name)) is_param = 1;
    if (skip_params && is_param) continue;
    if (s->blk_param && sp_streq(s->blk_param, lv->name)) continue;
    char *ct = slot_ty(g, lv);
    char *ln = local_name(lv->name);
    line(g, "%s %s = %s;", ct, ln, slot_nullable(lv) || lv->maybe_unset ? (slot_nullable(lv) ? "null" : cs_default(lv->type)) : cs_default(lv->type));
    free(ct); free(ln);
  }
}

static void emit_method(CG *g, int si, int in_class) {
  Scope *s = &g->c->scopes[si];
  g->scope = s;
  g->cls = s->class_id;
  g->cmeth = s->is_cmethod;
  TyKind rt = s->ret;
  int is_init = sp_streq(s->name, "initialize");
  g->ret_void = ty_void(rt) || is_init;
  SB params = {0};
  for (int p = 0; p < s->nparams; p++) {
    LocalVar *lv = scope_local(s, s->pnames[p]);
    char *ct = slot_ty(g, lv);
    char *ln = local_name(s->pnames[p]);
    sb_printf(&params, "%s%s %s", p ? ", " : "", ct, ln);
    free(ct); free(ln);
  }
  if (s->blk_param || s->yields) sb_printf(&params, "%sRProc blk", s->nparams ? ", " : "");
  char *rct = g->ret_void ? strdup("void") : cs_ty(g, rt);
  g->ret_nullable = !g->ret_void && (rt == TY_INT || rt == TY_FLOAT) && (s->ret_nullable_int || s->ret_rbs_nilable);
  if (g->ret_nullable) { char *x = fmt("%s?", rct); free(rct); rct = x; }
  const char *stat = (!in_class || s->is_cmethod) ? "static " : "";
  line(g, "public %s%s %s(%s) {", stat, rct, g->scope_names[si], params.p ? params.p : "");
  g->ind++;
  if (s->blk_param && *s->blk_param) { char *bn = local_name(s->blk_param); line(g, "RProc %s = blk;", bn); free(bn); }
  declare_locals(g, s, 1);
  int def = s->def_node;
  int body = def >= 0 ? nt_ref(g->nt, def, "body") : -1;
  /* the body into a buffer of its own: a non-local return found in it wraps it */
  SB bodybuf = {0}; SB *so = g->out;
  g->out = &bodybuf; g->nlr_used = 0;
  g->ind++;
  if (body >= 0 && is(g, body, "BeginNode")) { refuse(g, body, "begin/rescue in a method body"); body = nt_ref(g->nt, body, "statements"); }
  stmts_value(g, body, NULL, rt, 1);
  g->ind--;
  g->out = so;
  if (g->nlr_used) {
    char *rc = g->ret_void ? strdup("") : conv(g, strdup("nlr.Value"), TY_POLY, rt);
    line(g, "object nlr_frame = new object();");
    line(g, "try {");
    if (bodybuf.p) sb_put(g->out, bodybuf.p);
    line(g, "} catch (RNonLocalReturn nlr) when (nlr.Frame == nlr_frame) {");
    if (g->ret_void) line(g, "  return;"); else line(g, "  return %s;", rc);
    line(g, "}");
    free(rc);
  } else if (bodybuf.p) {
    /* undo the extra indent */
    char *p = bodybuf.p;
    while (*p) { char *nl = strchr(p, '\n'); size_t n = nl ? (size_t)(nl - p + 1) : strlen(p); if (n >= 2 && p[0] == ' ' && p[1] == ' ') sb_putn(g->out, p + 2, n - 2); else sb_putn(g->out, p, n); p += n; }
  }
  free(bodybuf.p);
  g->ind--;
  line(g, "}");
  free(rct); free(params.p);
}

static int scope_emitted(Compiler *c, int i) {
  Scope *s = &c->scopes[i];
  if (i == 0 || s->def_node < 0 || !s->name) return 0;
  if (s->class_id >= 0 && c->classes[s->class_id].is_builtin_const) return 0;
  const char *k = c->nt->nodes[s->def_node].type;
  if (!k || !sp_streq(k, "DefNode")) return 0;
  return s->reachable;
}

char *csgen_program(Compiler *c) {
  CG g; memset(&g, 0, sizeof g);
  g.c = c; g.nt = c->nt;
  SB out = {0};
  g.out = &out;
  g.nfiles = c->nt->nfiles > 0 ? c->nt->nfiles : 1;
  if (nt_nroots(c->nt) > g.nfiles) g.nfiles = nt_nroots(c->nt);
  g.boot_file = calloc((size_t)g.nfiles + 1, 1);
  g.file_done = calloc((size_t)g.nfiles + 1, 1);
  {
    const NodeTable *nt = c->nt;
    for (int id = 0; id < nt->count; id++)
      if (nt->nodes[id].type && sp_streq(nt->nodes[id].type, "LoadNode") && nt_int(nt, id, "boot", 0)) {
        int t = (int)nt_int(nt, id, "target_file", -1);
        if (t > 0 && t < g.nfiles) g.boot_file[t] = 1;
      }
  }
  /* name every emitted method; a clash inside one class takes the scope index */
  g.scope_names = calloc((size_t)c->nscopes, sizeof(char *));
  for (int i = 0; i < c->nscopes; i++) {
    if (!scope_emitted(c, i)) continue;
    char *base = ident(c->scopes[i].name);
    int clash = 0;
    for (int j = 0; j < i; j++)
      if (g.scope_names[j] && c->scopes[j].class_id == c->scopes[i].class_id &&
          c->scopes[j].is_cmethod == c->scopes[i].is_cmethod && sp_streq(c->scopes[j].name, c->scopes[i].name)) clash = 1;
    if (clash) { g.scope_names[i] = fmt("%s__%d", base[0] == '@' ? base + 1 : base, i); free(base); }
    else if (base[0] == '@') { g.scope_names[i] = fmt("m_%s", base + 1); free(base); }
    else g.scope_names[i] = base;
  }

  if (getenv("SPINEL_CS_DEBUG")) {
    for (int ci = 0; ci < c->nclasses; ci++) {
      ClassInfo *k = &c->classes[ci];
      fprintf(stderr, "class %d %s def=%d(%s) parent=%d builtin=%d struct=%d inst=%d nivars=%d nreaders=%d\n", ci, k->name, k->def_node,
              k->def_node >= 0 ? c->nt->nodes[k->def_node].type : "-", k->parent, k->is_builtin_const, k->is_struct, k->instantiated, k->nivars, k->nreaders);
      for (int i = 0; i < k->nivars; i++) fprintf(stderr, "   %s : %s\n", k->ivars[i], ty_name(k->ivar_types[i]));
    }
    for (int i = 0; i < c->nscopes; i++) {
      Scope *s = &c->scopes[i];
      fprintf(stderr, "scope %d %s cls=%d cm=%d def=%d reach=%d ret=%s np=%d yields=%d blk=%s\n", i, s->name ? s->name : "(top)", s->class_id, s->is_cmethod,
              s->def_node, s->reachable, ty_name(s->ret), s->nparams, s->yields, s->blk_param ? s->blk_param : "-");
      for (int j = 0; j < s->nlocals; j++) fprintf(stderr, "   %s : %s\n", s->locals[j].name, ty_name(s->locals[j].type));
    }
  }
  sb_put(&out, "// Generated by spinel --emit-cs. Do not edit.\n");
  sb_put(&out, "using System;\nusing System.Collections.Generic;\nusing SpinelRt;\n\n");

  /* classes */
  for (int ci = 0; ci < c->nclasses; ci++) {
    ClassInfo *k = &c->classes[ci];
    if (k->is_builtin_const || k->def_node < 0) continue;
    int is_mod = is(&g, k->def_node, "ModuleNode");
    if (!is(&g, k->def_node, "ClassNode") && !k->is_struct && !is_mod) continue;
    if (g.boot_file && g.boot_file[(int)nt_int(c->nt, k->def_node, "node_file", 0)] && !k->instantiated) continue;
    char *cn = class_name(&g, ci);
    char *pn = k->parent >= 0 && !c->classes[k->parent].is_builtin_const ? class_name(&g, k->parent) : strdup("RObject");
    line(&g, "public class %s : %s {", cn, pn);
    g.ind++;
    for (int i = 0; i < k->nivars; i++) {
      /* a field the parent declares is inherited */
      int inherited = 0;
      for (int p = k->parent; p >= 0; p = c->classes[p].parent)
        if (comp_ivar_index(&c->classes[p], k->ivars[i]) >= 0) inherited = 1;
      if (inherited) continue;
      char *ct = cs_ty(&g, k->ivar_types[i]);
      char *iv = ivar_name(k->ivars[i]);
      int side = k->ivar_side ? k->ivar_side[i] : IVS_INST;
      if (side & IVS_CLASS) line(&g, "public static %s s_%s = %s;", ct, iv, cs_default(k->ivar_types[i]));
      int onull = (k->ivar_types[i] == TY_INT || k->ivar_types[i] == TY_FLOAT) && civ_is_oint(c, ci, i);
      if (!side || (side & IVS_INST)) line(&g, "public %s%s %s = %s;", ct, onull ? "?" : "", iv, onull ? "null" : cs_default(k->ivar_types[i]));
      free(ct); free(iv);
    }
    if (k->is_struct) {
      SB ps = {0}, as = {0};
      for (int i = 0; i < k->nivars; i++) {
        char *ct = cs_ty(&g, k->ivar_types[i]); char *iv = ivar_name(k->ivars[i]);
        sb_printf(&ps, "%s%s a%d = %s", i ? ", " : "", ct, i, cs_default(k->ivar_types[i]));
        sb_printf(&as, " o.%s = a%d;", iv, i);
        free(ct); free(iv);
      }
      line(&g, "public static %s @new(%s) { var o = new %s();%s return o; }", cn, ps.p ? ps.p : "", cn, as.p ? as.p : "");
      free(ps.p); free(as.p);
    }
    /* the factory `new` calls: allocate, then initialize */
    for (int i = 0; i < c->nscopes; i++) {
      if (!g.scope_names[i] || c->scopes[i].class_id != ci || c->scopes[i].is_cmethod) continue;
      if (!sp_streq(c->scopes[i].name, "initialize")) continue;
      Scope *s = &c->scopes[i];
      SB ps = {0}, as = {0};
      for (int p = 0; p < s->nparams; p++) {
        LocalVar *lv = scope_local(s, s->pnames[p]);
        char *ct = cs_ty(&g, lv ? lv->type : TY_POLY);
        sb_printf(&ps, "%s%s a%d", p ? ", " : "", ct, p);
        sb_printf(&as, "%sa%d", p ? ", " : "", p);
        free(ct);
      }
      line(&g, "public static %s @new(%s) { var o = new %s(); o.%s(%s); return o; }", cn, ps.p ? ps.p : "", cn,
           g.scope_names[i], as.p ? as.p : "");
      free(ps.p); free(as.p);
    }
    for (int i = 0; i < c->nscopes; i++) {
      if (!g.scope_names[i] || c->scopes[i].class_id != ci) continue;
      emit_method(&g, i, 1);
    }
    /* the dynamic entry: a call on a receiver the analysis left untyped (Rt.Send) */
    line(&g, "public override object Send(string name, object[] a) {");
    g.ind++;
    line(&g, "switch (name) {");
    g.ind++;
    for (int i = 0; i < c->nscopes; i++) {
      Scope *s = &c->scopes[i];
      if (!g.scope_names[i] || s->class_id != ci || s->is_cmethod || sp_streq(s->name, "initialize")) continue;
      if (s->blk_param || s->yields) continue;
      int dup = 0;
      for (int j = 0; j < i; j++) if (g.scope_names[j] && c->scopes[j].class_id == ci && !c->scopes[j].is_cmethod && sp_streq(c->scopes[j].name, s->name)) dup = 1;
      if (dup) continue;
      SB call = {0};
      sb_printf(&call, "this.%s(", g.scope_names[i]);
      for (int p = 0; p < s->nparams; p++) {
        LocalVar *lv = scope_local(s, s->pnames[p]);
        char *ai = fmt("(a.Length > %d ? a[%d] : null)", p, p);
        char *cv = conv(&g, ai, TY_POLY, lv ? lv->type : TY_POLY);
        sb_printf(&call, "%s%s", p ? ", " : "", cv);
        free(cv);
      }
      sb_put(&call, ")");
      if (ty_void(s->ret) || sp_streq(s->name, "initialize")) line(&g, "case \"%s\": %s; return null;", s->name, call.p);
      else line(&g, "case \"%s\": return (object)%s;", s->name, call.p);
      free(call.p);
    }
    for (int i = 0; i < k->nivars; i++) {
      const char *rn = k->ivars[i] + 1;
      int has_m = 0;
      for (int j = 0; j < c->nscopes; j++) if (g.scope_names[j] && c->scopes[j].class_id == ci && sp_streq(c->scopes[j].name, rn)) has_m = 1;
      int reader = k->is_struct, writer = k->is_struct;
      for (int r = 0; r < k->nreaders; r++) if (sp_streq(k->readers[r], rn)) reader = 1;
      for (int r = 0; r < k->nwriters; r++) if (sp_streq(k->writers[r], rn)) writer = 1;
      char *iv = ivar_name(k->ivars[i]);
      if (reader && !has_m) line(&g, "case \"%s\": return (object)this.%s;", rn, iv);
      if (writer) {
        char *cv = conv(&g, strdup("a[0]"), TY_POLY, k->ivar_types[i]);
        line(&g, "case \"%s=\": this.%s = %s; return a[0];", rn, iv, cv);
        free(cv);
      }
      free(iv);
    }
    g.ind--;
    line(&g, "}");
    line(&g, "return base.Send(name, a);");
    g.ind--;
    line(&g, "}");
    line(&g, "public override string ClassName => \"%s\";", k->name);
    g.ind--;
    line(&g, "}");
    free(cn); free(pn);
  }

  /* top-level functions and the main program */
  line(&g, "public static class Top {");
  g.ind++;
  /* globals and constants */
  {
    const NodeTable *nt = c->nt;
    for (int id = 0; id < nt->count; id++) {
      const char *k = nt->nodes[id].type;
      if (!k) continue;
      int gw = sp_streq(k, "GlobalVariableWriteNode") || sp_streq(k, "GlobalVariableOperatorWriteNode") || sp_streq(k, "GlobalVariableOrWriteNode");
      if (gw || sp_streq(k, "ConstantWriteNode")) {
        int fl = (int)nt_int(nt, id, "node_file", 0);
        if (fl > 0 && fl < g.nfiles && g.boot_file[fl]) continue;
        char *n0 = ident(nt_str(nt, id, "name"));
        char *n = gw ? n0 : fmt("K_%s", n0);
        if (!gw) free(n0);
        int seen = 0;
        for (int d = 0; d < g.ndeclared; d++) if (sp_streq(g.declared[d], n)) seen = 1;
        if (seen) { free(n); continue; }
        g.declared = realloc(g.declared, sizeof(char *) * (size_t)(g.ndeclared + 1));
        g.declared[g.ndeclared++] = n;
        TyKind t = gw ? T(&g, id) : T(&g, nt_ref(nt, id, "value"));
        if (gw) { LocalVar *gv = NULL; (void)gv; }
        char *ct = cs_ty(&g, t);
        line(&g, "public static %s %s;", ct, n); free(ct);
      }
    }
  }
  for (int i = 0; i < c->nscopes; i++) {
    if (!g.scope_names[i] || c->scopes[i].class_id >= 0) continue;
    emit_method(&g, i, 0);
  }
  line(&g, "public static void Main(string[] args) {");
  g.ind++;
  line(&g, "Rt.Init(args);");
  g.scope = &c->scopes[0];
  g.cls = -1; g.cmeth = 0; g.ret_void = 1;
  declare_locals(&g, &c->scopes[0], 0);
  line(&g, "try {");
  g.ind++;
  g.file_done[0] = 1;
  stmts(&g, nt_ref(c->nt, nt_root(c->nt, 0), "statements"));
  g.ind--;
  line(&g, "} finally { Rt.Flush(); }");
  g.ind--;
  line(&g, "}");
  g.ind--;
  line(&g, "}");

  if (g.ndiag) {
    fprintf(stderr, "spinel --emit-cs: %d construct(s) the C# back end does not cover yet:\n%s", g.ndiag, g.diag.p);
    if (!getenv("SPINEL_CS_FORCE")) { free(out.p); return NULL; }
  }
  return out.p;
}
