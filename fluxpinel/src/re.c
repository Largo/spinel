/* re.c -- Regexp and MatchData in the walker.

   A Regexp is a compiled pattern of the runtime (mrb_regexp_pattern),
   boxed with SP_BUILTIN_REGEX. The runtime allocates a pattern with malloc
   and never frees it, as in the AOT code. A literal compiles when the
   walker first evaluates it, and answers the same pattern after that.

   The match registers ($~, $1, ...) are the registers of the runtime. A
   method whose body can match saves the registers of its caller on entry
   and puts them back on exit (sp_re_frame), as spinel codegen does.

   spinel emits the String methods that take a Regexp, and the forms with
   a block or a Hash, from codegen code. Fluxpinel writes them here on the
   runtime helpers. A MatchData answers most methods through the generated
   wrappers. */

#include "fluxpinel.h"

#define FX_IS(s) (!strcmp(name, (s)))
#define FX_STOP() do { if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; } } while (0)

static int fx_is_regexp(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_REGEX && v.v.p;
}

static int fx_is_md(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MATCHDATA && v.v.p;
}

static sp_RbVal fx_re_box(mrb_regexp_pattern *p) {
  return sp_box_obj(p, SP_BUILTIN_REGEX);
}

/* A runtime string as a new String value in its encoding, or nil for NULL. */
static sp_RbVal fx_re_str(const char *s) {
  SP_GC_ROOT_STR(s);
  if (!s) return sp_box_nil();
  sp_RbVal v = fx_new_string((const uint8_t *)s, sp_str_byte_len(s));
  if (sp_str_is_binary(s) && fx_is_string(v)) {
    sp_String *ns = (sp_String *)v.v.p;
    ns->binary = 1;
    ns->enc = sp_str_enc_tag(s);
    sp_fd_publish(ns);
  }
  return v;
}

static sp_RbVal fx_re_md(sp_MatchData *m) {
  return m ? sp_box_obj(m, SP_BUILTIN_MATCHDATA) : sp_box_nil();
}

/* sp_re_matchdata sets the captures but not the positions that $~ reads,
   so a MatchData that a match answers sets the registers again. */
static sp_MatchData *fx_re_md_set(sp_MatchData *m) {
  SP_GC_ROOT(m);
  if (m) sp_re_set_last_match(m->pat, m->source, m->caps, m->ncap * 2);
  return m;
}

/* A copy of the bytes of a String. $~ keeps the subject, so a match reads
   a copy that a later change to the receiver (slice!, a block) cannot reach. */
static const char *fx_re_subject(sp_RbVal r, const char *name) {
  const char *s = sp_poly_recv_s(r, name);
  size_t n = sp_str_byte_len(s);
  char *d = sp_str_alloc(n);
  memcpy(d, s, n);
  d[n] = 0;
  return sp_str_bin_like(s, d);   /* a binary String matches by bytes */
}

/* ---- literals ---- */

/* `\X`, a grapheme cluster. The engine of spinel refuses it: spinel carries
   no grapheme-break tables (docs/limitations.md of spinel). Fluxpinel reads
   it as this spelling, from the tables that the engine has (the general
   categories, Extended_Pictographic) and the ranges of the flags, the
   Hangul jamo, the variation selectors, the skin tones and the tags. It
   gives the answer of CRuby for the clusters in use: combining marks,
   emoji ZWJ sequences, flags, CR LF. The rules of UAX #29 for Prepend and
   for the Indic conjuncts are not in it. An atomic group, as the `\R` of
   the engine, so that a quantifier after it binds the whole. */
static const char fx_re_grapheme[] =
  "(?>\\r\\n"
  "|[\\u{1F1E6}-\\u{1F1FF}]{2}"
  "|[\\u1100-\\u115F\\uA960-\\uA97F]+(?:[\\uAC00-\\uD7A3]|[\\u1160-\\u11A7\\uD7B0-\\uD7C6]+)?[\\u11A8-\\u11FF\\uD7CB-\\uD7FB]*"
  "|(?m:.)(?:\\u200D\\p{Extended_Pictographic}|\\p{M}|\\p{Cf}|[\\uFE00-\\uFE0F]|[\\u{1F3FB}-\\u{1F3FF}]"
  "|[\\u{E0020}-\\u{E007F}]|[\\u{E0100}-\\u{E01EF}])*)";

/* The source with each `\X` outside a character class spelled out, or
   NULL when it has none. Inside a class `\X` is the letter, as in CRuby. */
static char *fx_re_expand_x(const char *src, int64_t len) {
  int depth = 0, found = 0;
  for (int64_t i = 0; i < len; i++) {
    if (src[i] == '\\' && i + 1 < len) {
      if (!depth && src[i + 1] == 'X') found++;
      i++;
    } else if (src[i] == '[') {
      depth++;
    } else if (src[i] == ']' && depth) {
      depth--;
    }
  }
  if (!found) return NULL;
  char *out = malloc((size_t)len + (size_t)found * sizeof fx_re_grapheme + 1), *o = out;
  depth = 0;
  for (int64_t i = 0; i < len; i++) {
    if (src[i] == '\\' && i + 1 < len) {
      if (!depth && src[i + 1] == 'X') {
        memcpy(o, fx_re_grapheme, sizeof fx_re_grapheme - 1);
        o += sizeof fx_re_grapheme - 1;
      } else {
        *o++ = src[i];
        *o++ = src[i + 1];
      }
      i++;
      continue;
    }
    if (src[i] == '[') depth++;
    else if (src[i] == ']' && depth) depth--;
    *o++ = src[i];
  }
  *o = 0;
  return out;
}

/* re_compile of the engine, with `\X` spelled out. A pattern is never
   freed, and neither is the spelled source. */
static mrb_regexp_pattern *fx_re_compile(const char *src, int64_t len, uint32_t flags) {
  char *x = fx_re_expand_x(src, len);
  return re_compile(x ? x : src, x ? (int64_t)strlen(x) : len, flags);
}

/* The pattern of an escaped String (sp_re_escape), for a sub or a gsub with a
   block and for a scan. The last one of each slot is kept, so that a loop
   compiles it once. One that another replaces is not freed, as a MatchData
   can still name it. */
static mrb_regexp_pattern *fx_re_of_string(const char *src) {
  static struct { char *src; size_t len; uint32_t flags; mrb_regexp_pattern *pat; } memo[256], *e;
  const size_t len = sp_str_byte_len(src);
  const uint32_t flags = sp_re_union_str_flag(src);   /* the String's encoding; a broken one raises RegexpError */
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < len; i++) h = (h ^ (unsigned char)src[i]) * 16777619u;
  e = &memo[(h ^ h >> 16) & 255];
  if (e->pat && e->len == len && e->flags == flags && !memcmp(e->src, src, len)) return e->pat;
  mrb_regexp_pattern *p = re_compile(src, (int64_t)len, flags);
  char *copy = malloc(len + 1);
  if (!copy) sp_oom_die();
  memcpy(copy, src, len);
  free(e->src);
  e->src = copy;
  e->len = len;
  e->flags = flags;
  e->pat = p;
  return p;
}

/* String#grapheme_clusters */
static sp_RbVal fx_re_graphemes(const char *s) { return sp_box_poly_array(sp_str_gclusters_poly(s)); }

/* The engine flags of a literal, as re_engine_flags of codegen maps them. */
static uint32_t fx_re_flags(const pm_node_t *n) {
  uint32_t f = 0;
  if (PM_NODE_FLAG_P(n, PM_REGULAR_EXPRESSION_FLAGS_IGNORE_CASE)) f |= 1;
  if (PM_NODE_FLAG_P(n, PM_REGULAR_EXPRESSION_FLAGS_EXTENDED)) f |= 8;
  if (PM_NODE_FLAG_P(n, PM_REGULAR_EXPRESSION_FLAGS_MULTI_LINE)) f |= 6;
  if (PM_NODE_FLAG_P(n, PM_REGULAR_EXPRESSION_FLAGS_UTF_8)) f |= SP_RE_F_FIXEDENCODING;
  if (PM_NODE_FLAG_P(n, PM_REGULAR_EXPRESSION_FLAGS_EUC_JP)) f |= SP_RE_F_FIXEDENCODING | SP_RE_F_ENC_EUCJP;
  if (PM_NODE_FLAG_P(n, PM_REGULAR_EXPRESSION_FLAGS_WINDOWS_31J)) f |= SP_RE_F_FIXEDENCODING | SP_RE_F_ENC_SJIS;
  if (PM_NODE_FLAG_P(n, PM_REGULAR_EXPRESSION_FLAGS_ASCII_8BIT)) f |= SP_RE_F_NOENCODING;
  return f;
}

/* /re/ and /#{x}/. An interpolated literal compiles at each evaluation,
   but once with /o. */
static sp_RbVal fx_re_literal(FxFrame *f, const pm_node_t *n) {
  mrb_regexp_pattern *p = fx_side(n)->re;
  if (p) return fx_re_box(p);
  /* (the node of a literal in a condition has the same fields) */
  if (PM_NODE_TYPE_P(n, PM_REGULAR_EXPRESSION_NODE) || PM_NODE_TYPE_P(n, PM_MATCH_LAST_LINE_NODE)) {
    const pm_string_t *s = &((const pm_regular_expression_node_t *)n)->unescaped;
    p = fx_re_compile((const char *)pm_string_source(s), (int64_t)pm_string_length(s), fx_re_flags(n));
    fx_side(n)->re = p;
    return fx_re_box(p);
  }
  sp_RbVal src = fx_interpolate(f, &((const pm_interpolated_regular_expression_node_t *)n)->parts);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(src);
  const char *s = sp_poly_recv_s(src, "Regexp");
  p = fx_re_compile(s, (int64_t)sp_str_byte_len(s), fx_re_flags(n));
  if (PM_NODE_FLAG_P(n, PM_REGULAR_EXPRESSION_FLAGS_ONCE)) fx_side(n)->re = p;
  return fx_re_box(p);
}

/* ---- the match registers ---- */

static sp_RbVal fx_re_last(void) {
  return fx_re_md(sp_re_last_matchdata());
}

/* $~ = v: the match v, or nil, in the registers of the scope. */
static void fx_re_set_last(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) { sp_re_clear_last_match(); return; }
  if (v.tag != SP_TAG_OBJ || v.cls_id != SP_BUILTIN_MATCHDATA || !v.v.p)
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected MatchData)", fx_conv_name(v)));
  sp_MatchData *m = (sp_MatchData *)v.v.p;
  if (m->pat) fx_re_md_set(m);
  else sp_re_set_lit_match(m->source, m->caps[0], m->caps[1]);
}

/* $1, $2, ... */
static sp_RbVal fx_re_nth(int n) {
  if (n <= 0) return sp_box_nil();
  if (n < 10) return fx_re_str(sp_re_captures[n]);
  sp_MatchData *m = sp_re_last_matchdata();
  SP_GC_ROOT(m);
  return m ? fx_re_str(sp_MatchData_aref(m, n)) : sp_box_nil();
}

/* $&, $`, $' and $+. */
static sp_RbVal fx_re_backref(const char *g) {
  switch (g[1]) {
  case '&': return fx_re_str(sp_re_match_str);
  case '`': return fx_re_str(sp_re_pre_match());
  case '\'': return fx_re_str(sp_re_post_match());
  case '+': return fx_re_str(sp_re_last_paren_match());
  default: return sp_box_nil();
  }
}

/* /(?<name>..)/ =~ s: a match sets the local of each group, a miss sets
   them to nil. */
static sp_RbVal fx_re_match_write(FxFrame *f, const pm_match_write_node_t *w) {
  sp_RbVal v = fx_call(f, w->call);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  for (size_t i = 0; i < w->targets.size; i++) {
    const pm_local_variable_target_node_t *t = (const pm_local_variable_target_node_t *)w->targets.nodes[i];
    sp_RbVal g = sp_box_nil();
    if (v.tag != SP_TAG_NIL) g = fx_re_str(sp_re_named_capture(sp_re_last_pat, sp_sym_to_s(fx_sym(t->name))));
    *fx_local(f, (const pm_node_t *)t, t->name, t->depth) = g;
  }
  return v;
}

static int fx_re_is_match_gvar(const char *name) {
  const char *g = fx_gvar_canon(name);
  return !strcmp(g, "$~") || !strcmp(g, "$&") || !strcmp(g, "$`") || !strcmp(g, "$'") || !strcmp(g, "$+");
}

/* What a scan of a method body keeps. */
typedef struct {
  int hit;              /* the method needs registers of its own */
  const FxMethod *m;    /* for the constants of the body */
} FxReScan;

/* The names whose calls set or read $~, and those of an eval, which can. */
static int fx_re_family(const char *s) {
  static const char *const names[] = { "=~", "!~", "match", "last_match", "scan", "gsub", "gsub!", "sub", "sub!", "grep", "grep_v",
                                       "slice_before", "slice_after", NULL };
  for (int i = 0; names[i]; i++) if (!strcmp(s, names[i])) return 1;
  return 0;
}
static int fx_re_eval_name(const char *s) {
  return !strcmp(s, "eval") || !strcmp(s, "instance_eval") || !strcmp(s, "class_eval") || !strcmp(s, "module_eval");
}

/* The value of the constant that n names in the scopes nest and cref, as it is now: 0 for none, and for the nil of an
   autoload. No code runs. */
static int fx_const_now(const FxNest *nest, const FxClass *cref, const pm_node_t *n, sp_RbVal *out) {
  if (PM_NODE_TYPE_P(n, PM_CONSTANT_READ_NODE)) {
    if (!fx_const_lookup_load(nest, cref, fx_sym(((const pm_constant_read_node_t *)n)->name), out, 0)) return 0;
  } else {
    if (!PM_NODE_TYPE_P(n, PM_CONSTANT_PATH_NODE)) return 0;
    const pm_constant_path_node_t *p = (const pm_constant_path_node_t *)n;
    FxClass *scope = L.object;
    if (p->parent) {
      sp_RbVal v;
      if (!fx_const_now(nest, cref, p->parent, &v) || !(scope = fx_class_value(v))) return 0;
    }
    if (!fx_const_scoped_peek(scope, fx_sym(p->name), out)) return 0;
  }
  return out->tag != SP_TAG_NIL;
}
static int fx_re_const(const FxMethod *m, const pm_node_t *n, sp_RbVal *out) {
  FxClass *in = m->lexical ? m->lexical : m->owner;
  return fx_const_now(m->nest ? m->nest : fx_nest_kept(in), in, n, out);
}

/* Whether the === of the value of n can set $~, which that of a Regexp does. */
static int fx_re_can_eqq(const FxMethod *m, const pm_node_t *n) {
  sp_RbVal v;
  switch (PM_NODE_TYPE(n)) {
  case PM_INTEGER_NODE: case PM_FLOAT_NODE: case PM_RATIONAL_NODE: case PM_IMAGINARY_NODE: case PM_STRING_NODE:
  case PM_INTERPOLATED_STRING_NODE: case PM_SYMBOL_NODE: case PM_INTERPOLATED_SYMBOL_NODE: case PM_RANGE_NODE: case PM_NIL_NODE:
  case PM_TRUE_NODE: case PM_FALSE_NODE: case PM_LAMBDA_NODE: case PM_ARRAY_NODE: case PM_HASH_NODE:
    return 0;
  case PM_CONSTANT_READ_NODE: case PM_CONSTANT_PATH_NODE:
    if (!fx_re_const(m, n, &v)) return 1;
    return fx_is_regexp(v) || fx_is_fx_object(v);
  case PM_SPLAT_NODE: {
    const pm_node_t *x = ((const pm_splat_node_t *)n)->expression;
    if (x && PM_NODE_TYPE_P(x, PM_ARRAY_NODE)) {
      const pm_node_list_t *e = &((const pm_array_node_t *)x)->elements;
      for (size_t i = 0; i < e->size; i++) if (fx_re_can_eqq(m, e->nodes[i])) return 1;
      return 0;
    }
    if (!x || !fx_re_const(m, x, &v) || v.tag != SP_TAG_OBJ || v.cls_id != SP_BUILTIN_POLY_ARRAY || !v.v.p) return 1;
    const sp_PolyArray *a = (const sp_PolyArray *)v.v.p;
    if (a->len > 64) return 1;
    for (sp_int i = 0; i < a->len; i++) if (fx_is_regexp(a->data[i]) || fx_is_fx_object(a->data[i])) return 1;
    return 0;
  }
  default:
    return 1;
  }
}

/* A pattern of case/in, `=>` or `in`: ^x and a constant are asked with ===. */
static bool fx_re_visit_pattern(const pm_node_t *n, void *data) {
  FxReScan *sc = data;
  switch (PM_NODE_TYPE(n)) {
  case PM_PINNED_VARIABLE_NODE: case PM_PINNED_EXPRESSION_NODE:
    sc->hit = 1;
    return false;
  case PM_CONSTANT_READ_NODE: case PM_CONSTANT_PATH_NODE:
    if (fx_re_can_eqq(sc->m, n)) sc->hit = 1;
    return false;
  default:
    return !sc->hit;
  }
}

/* Reads a node of a method body into the FxReScan data: whether it needs registers of its own, for a Regexp literal, a read
   of $~, a call of a method of the match family, a === that can be a Regexp's or an eval of a text. The searches that can
   also take a Regexp are not among those: nearly all of them are h[k], with no Regexp near, and a search in a method with no
   registers gets some for its own time alone (fx_re_string). A nested def has its own frame, and a block or a lambda that is
   written here has its $~ in this one, also when it runs after the method returns. */
static bool fx_re_visit(const pm_node_t *n, void *data) {
  FxReScan *sc = data;
  if (sc->hit || PM_NODE_TYPE_P(n, PM_DEF_NODE)) return false;
  switch (PM_NODE_TYPE(n)) {
  case PM_REGULAR_EXPRESSION_NODE:
  case PM_INTERPOLATED_REGULAR_EXPRESSION_NODE:
  case PM_MATCH_LAST_LINE_NODE:
  case PM_INTERPOLATED_MATCH_LAST_LINE_NODE:
  case PM_MATCH_WRITE_NODE:
  case PM_NUMBERED_REFERENCE_READ_NODE:
  case PM_BACK_REFERENCE_READ_NODE:
    sc->hit = 1;
    return false;
  case PM_GLOBAL_VARIABLE_READ_NODE:
    if (fx_re_is_match_gvar(sp_sym_to_s(fx_sym(((const pm_global_variable_read_node_t *)n)->name)))) {
      sc->hit = 1;
      return false;
    }
    return true;
  case PM_GLOBAL_VARIABLE_WRITE_NODE:
    if (fx_re_is_match_gvar(sp_sym_to_s(fx_sym(((const pm_global_variable_write_node_t *)n)->name)))) {
      sc->hit = 1;
      return false;
    }
    return true;
  case PM_GLOBAL_VARIABLE_OR_WRITE_NODE:
    if (fx_re_is_match_gvar(sp_sym_to_s(fx_sym(((const pm_global_variable_or_write_node_t *)n)->name)))) {
      sc->hit = 1;
      return false;
    }
    return true;
  case PM_GLOBAL_VARIABLE_AND_WRITE_NODE:
    if (fx_re_is_match_gvar(sp_sym_to_s(fx_sym(((const pm_global_variable_and_write_node_t *)n)->name)))) {
      sc->hit = 1;
      return false;
    }
    return true;
  case PM_GLOBAL_VARIABLE_OPERATOR_WRITE_NODE:
    if (fx_re_is_match_gvar(sp_sym_to_s(fx_sym(((const pm_global_variable_operator_write_node_t *)n)->name)))) {
      sc->hit = 1;
      return false;
    }
    return true;
  case PM_GLOBAL_VARIABLE_TARGET_NODE:
    if (fx_re_is_match_gvar(sp_sym_to_s(fx_sym(((const pm_global_variable_target_node_t *)n)->name)))) {
      sc->hit = 1;
      return false;
    }
    return true;
  case PM_CALL_NODE: {
    const char *s = sp_sym_to_s(fx_sym(((const pm_call_node_t *)n)->name));
    /* match? sets nothing, and neither does a literal that is its receiver or its argument alone */
    if (!strcmp(s, "match?")) {
      const pm_call_node_t *c = (const pm_call_node_t *)n;
      const pm_arguments_node_t *a = c->arguments;
      if (c->receiver && !PM_NODE_TYPE_P(c->receiver, PM_REGULAR_EXPRESSION_NODE)) pm_visit_node(c->receiver, fx_re_visit, data);
      for (size_t i = 0; a && i < a->arguments.size; i++)
        if (!PM_NODE_TYPE_P(a->arguments.nodes[i], PM_REGULAR_EXPRESSION_NODE)) pm_visit_node(a->arguments.nodes[i], fx_re_visit, data);
      if (c->block) pm_visit_node(c->block, fx_re_visit, data);
      return false;
    }
    const pm_call_node_t *c = (const pm_call_node_t *)n;
    const pm_node_t *first = c->arguments ? c->arguments->arguments.nodes[0] : NULL;
    if (fx_re_family(s) || (!strcmp(s, "===") && c->receiver && fx_re_can_eqq(sc->m, c->receiver)) ||
        /* any?(pattern) */
        (first && (!strcmp(s, "any?") || !strcmp(s, "all?") || !strcmp(s, "none?") || !strcmp(s, "one?")) &&
         !PM_NODE_TYPE_P(first, PM_KEYWORD_HASH_NODE) && fx_re_can_eqq(sc->m, first)) ||
        (first ? fx_re_eval_name(s) : !strcmp(s, "binding")) ||   /* (an eval of it can match) */
        /* send("match", x): the name of a Symbol is found below */
        (first && PM_NODE_TYPE_P(first, PM_STRING_NODE) && (!strcmp(s, "send") || !strcmp(s, "__send__") || !strcmp(s, "public_send")))) {
      sc->hit = 1;
      return false;
    }
    return true;
  }
  /* send(:match, x), method(:last_match), inject(:=~) */
  case PM_SYMBOL_NODE: {
    const pm_string_t *t = &((const pm_symbol_node_t *)n)->unescaped;
    char name[16];
    const size_t len = pm_string_length(t);
    if (len >= sizeof name) return false;
    memcpy(name, pm_string_source(t), len);
    name[len] = 0;
    if (fx_re_family(name) || fx_re_eval_name(name) || !strcmp(name, "binding")) sc->hit = 1;
    return false;
  }
  case PM_CASE_NODE:
    if (!((const pm_case_node_t *)n)->predicate) return true;
    for (size_t i = 0; i < ((const pm_case_node_t *)n)->conditions.size; i++) {
      const pm_node_t *w = ((const pm_case_node_t *)n)->conditions.nodes[i];
      const pm_node_list_t *l = PM_NODE_TYPE_P(w, PM_WHEN_NODE) ? &((const pm_when_node_t *)w)->conditions : NULL;
      for (size_t k = 0; l && k < l->size; k++) if (fx_re_can_eqq(sc->m, l->nodes[k])) { sc->hit = 1; return false; }
    }
    return true;
  case PM_IN_NODE:
    pm_visit_node(((const pm_in_node_t *)n)->pattern, fx_re_visit_pattern, data);
    return !sc->hit;
  case PM_MATCH_PREDICATE_NODE:
    pm_visit_node(((const pm_match_predicate_node_t *)n)->pattern, fx_re_visit_pattern, data);
    return !sc->hit;
  case PM_MATCH_REQUIRED_NODE:
    pm_visit_node(((const pm_match_required_node_t *)n)->pattern, fx_re_visit_pattern, data);
    return !sc->hit;
  default:
    return true;
  }
}

/* Whether the body of the method m can set or read the registers of $~, which then has its own: 1 no, 2 yes. */
static int fx_re_matches(const FxMethod *m) {
  FxDef *w = m->def;
  if (!w->matches || w->gvar_gen != (fx_gvar_alias_gen & FX_GVAR_GEN_MASK)) {
    FxReScan sc = { 0, m };
    const pm_def_node_t *d = fx_def_node(w);
    if (d->body) pm_visit_node(d->body, fx_re_visit, &sc);
    if (d->parameters) pm_visit_child_nodes((const pm_node_t *)d->parameters, fx_re_visit, &sc);
    w->gvar_gen = fx_gvar_alias_gen & FX_GVAR_GEN_MASK;
    w->matches = sc.hit ? 2 : 1;
  }
  return w->matches;
}

/* Saves the registers into rf and clears them when the method m needs its own. Answers whether it did; the caller then
   calls sp_re_frame_pop. */
static int fx_re_frame_enter(const FxMethod *m, sp_re_frame *rf) {
  if (fx_re_matches(m) != 2) return 0;
  sp_re_frame_push_fresh(rf);
  return 1;
}

/* Whether the code that runs now is in a method with no registers of its
   own (fx_re_frame_enter): it reads no $~, and a match it made would be its
   caller's. A block is in the method it was written in. The text of an eval
   can read what it found: it is in none. */
static int fx_re_in_callers(void) {
  const FxFrameStack *s = fx_fs();
  int d = s->depth - 1;
  while (d >= 0 && !s->fr[d].f) d--;
  const FxMethod *m = d >= 0 ? fx_frame_bt_method(s->fr[d].f) : NULL;
  if (!m || (m->kind == FX_M_DEF && m->def->matches == 2)) return 0;
  for (const FxFrame *f = s->fr[d].f; f; f = f->parent)
    if (f->eval_top) return 0;
  return 1;
}

/* The methods that a block can call and leave the registers alone, as long as they are the builtin ones. After NULL,
   what those call of the program's: the conversions, the hash of an Array operator, the hooks of a missing name. */
static const char *const fx_re_quiet_names[] = {
  "+", "-", "*", "/", "**", "+@", "-@", "!", "<", "<=", ">", ">=", "==", "!=", "<=>", ">>", "&", "|", "^", "to_i", "to_f",
  "size", "length", "class", "succ", "pred", "abs", "zero?", "nil?", "empty?", "even?", "odd?", "freeze", NULL,
  "coerce", "to_str", "to_ary", "to_int", "eql?", "hash", "method_missing", "respond_to?", "respond_to_missing?",
  "const_missing", "require" };
#define FX_RE_NQUIET (sizeof fx_re_quiet_names / sizeof *fx_re_quiet_names)

/* Set for good once the program gives one of these names a method that is not as quiet itself */
static int fx_re_loud;

/* The index of the name s in fx_re_quiet_names, or -1. */
static int fx_re_quiet(sp_sym s, int callable) {
  static sp_sym syms[FX_RE_NQUIET];
  static int known;
  if (!known) {
    for (size_t i = 0; i < FX_RE_NQUIET; i++) syms[i] = fx_re_quiet_names[i] ? sp_sym_intern(fx_re_quiet_names[i]) : -1;
    known = 1;
  }
  for (size_t i = 0; i < FX_RE_NQUIET; i++) {
    if (!fx_re_quiet_names[i] && callable) return -1;
    if (fx_re_quiet_names[i] && syms[i] == s) return (int)i;
  }
  return -1;
}

/* The nodes of a block that leave the registers alone: values that are no Regexp, variables, conditions and loops,
   and calls of quiet methods (touch becomes 1). Any other node counts as one that can match (2). */
static bool fx_re_visit_block(const pm_node_t *n, void *data) {
  int *touch = data;
  pm_constant_id_t name = PM_CONSTANT_ID_UNSET;
  if (*touch == 2) return false;
  switch (PM_NODE_TYPE(n)) {
  case PM_STATEMENTS_NODE: case PM_ARGUMENTS_NODE: case PM_PARENTHESES_NODE:
  case PM_INTEGER_NODE: case PM_FLOAT_NODE: case PM_STRING_NODE:
  case PM_NIL_NODE: case PM_TRUE_NODE: case PM_FALSE_NODE: case PM_SELF_NODE: case PM_ARRAY_NODE:
  case PM_LOCAL_VARIABLE_READ_NODE: case PM_LOCAL_VARIABLE_WRITE_NODE: case PM_LOCAL_VARIABLE_AND_WRITE_NODE:
  case PM_LOCAL_VARIABLE_OR_WRITE_NODE: case PM_IT_LOCAL_VARIABLE_READ_NODE:
  case PM_INSTANCE_VARIABLE_READ_NODE: case PM_INSTANCE_VARIABLE_WRITE_NODE: case PM_INSTANCE_VARIABLE_AND_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_OR_WRITE_NODE:
  case PM_IF_NODE: case PM_UNLESS_NODE: case PM_ELSE_NODE: case PM_WHILE_NODE: case PM_UNTIL_NODE:
  case PM_AND_NODE: case PM_OR_NODE: case PM_RETURN_NODE: case PM_NEXT_NODE: case PM_BREAK_NODE:
  case PM_BLOCK_NODE: case PM_LAMBDA_NODE: case PM_BLOCK_PARAMETERS_NODE:
  case PM_NUMBERED_PARAMETERS_NODE: case PM_IT_PARAMETERS_NODE: case PM_BLOCK_LOCAL_VARIABLE_NODE:
  case PM_REQUIRED_PARAMETER_NODE: case PM_OPTIONAL_PARAMETER_NODE: case PM_REST_PARAMETER_NODE:
    return true;
  case PM_BLOCK_PARAMETER_NODE: case PM_REQUIRED_KEYWORD_PARAMETER_NODE: case PM_OPTIONAL_KEYWORD_PARAMETER_NODE:
  case PM_KEYWORD_REST_PARAMETER_NODE:
    return true;
  /* const_missing */
  case PM_CONSTANT_READ_NODE: case PM_CONSTANT_PATH_NODE:
    *touch = 1;
    return true;
  /* to_ary, for two parameters or a pattern */
  case PM_PARAMETERS_NODE: {
    const pm_parameters_node_t *ps = (const pm_parameters_node_t *)n;
    if (ps->rest || ps->requireds.size + ps->optionals.size + ps->posts.size > 1) *touch = 1;
    return true;
  }
  case PM_IMPLICIT_REST_NODE: case PM_MULTI_TARGET_NODE:
    *touch = 1;
    return true;
  case PM_LOCAL_VARIABLE_OPERATOR_WRITE_NODE:
    name = ((const pm_local_variable_operator_write_node_t *)n)->binary_operator;
    break;
  case PM_INSTANCE_VARIABLE_OPERATOR_WRITE_NODE:
    name = ((const pm_instance_variable_operator_write_node_t *)n)->binary_operator;
    break;
  case PM_CALL_NODE: {
    const pm_call_node_t *c = (const pm_call_node_t *)n;
    name = c->name;
    /* (Array#* with a String is a join, which calls to_s) */
    if (!strcmp(sp_sym_to_s(fx_sym(name)), "*") && c->arguments && c->arguments->arguments.size == 1 &&
        PM_NODE_TYPE_P(c->arguments->arguments.nodes[0], PM_INTEGER_NODE)) {
      *touch = 1;
      return true;
    }
    break;
  }
  default: break;
  }
  if (name != PM_CONSTANT_ID_UNSET) {
    const sp_sym m = fx_sym(name);
    if (strcmp(sp_sym_to_s(m), "*") && fx_re_quiet(m, 1) >= 0) {
      *touch = 1;
      return true;
    }
  }
  *touch = 2;
  return false;
}

/* Called for each method that a class gets. */
static void fx_re_note_method(const FxMethod *m) {
  if (fx_re_loud || m->kind == FX_M_READER || m->kind == FX_M_WRITER || m->kind == FX_M_UNDEF || fx_re_quiet(m->name, 0) < 0) return;
  int touch = m->kind != FX_M_DEF || !m->def ? 2 : 0;
  if (!touch) pm_visit_child_nodes((const pm_node_t *)fx_def_node(m->def), fx_re_visit_block, &touch);
  if (touch == 2) fx_re_loud = 1, L.ops = 0;
}

/* Whether the block of node n can touch the registers. A call of one that cannot leaves them as they are, which saves
   the switch to those of its home. */
static int fx_re_block_touches(const pm_node_t *n) {
  FxSide *side = fx_side(n);
  if (!side->re_touch) {
    int touch = 0;
    pm_visit_child_nodes(n, fx_re_visit_block, &touch);
    side->re_touch = (uint8_t)(touch + 1);
  }
  return side->re_touch + fx_re_loud >= 3;
}

/* ---- Regexp ---- */

static int fx_is_kwhash(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.v.p == L.kwhash && v.v.p;
}

/* Regexp.timeout: whole nanoseconds as in CRuby, 0 for nil. A value
   past the largest count is the largest count. */
static uint64_t fx_re_timeout_ns;

/* Regexp.new, .compile, .escape, .quote, .union, .last_match, .timeout and .timeout=. */
static int fx_re_class(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  FxClass *k = fx_class_value(r);
  if (!k || strcmp(k->name, "Regexp")) return 0;
  if (FX_IS("try_convert")) return fx_try_convert_call(argc, argv, "to_regexp", "Regexp", fx_is_regexp, out);
  if ((FX_IS("new") || FX_IS("compile")) && argc == 0) fx_arity_error(0, 1, 1, 0);
  if ((FX_IS("new") || FX_IS("compile")) && argc >= 1) {
    if (fx_is_kwhash(argv[argc - 1])) argc--;   /* timeout: has no effect */
    if (argc < 1 || argc > 2) return 0;
    sp_RbVal p = argv[0];
    /* a Regexp keeps its source and options, and the second argument does not count */
    if (fx_is_regexp(p)) {
      *out = fx_re_box(fx_re_compile(sp_re_source(p.v.p), (int64_t)sp_re_source_len(p.v.p), sp_re_raw_flags(p.v.p)));
      return 1;
    }
    const char *s = sp_poly_arg_str_chk(p);
    SP_GC_ROOT_STR(s);
    uint32_t fl = (argc == 2 ? sp_re_opts_from_poly(argv[1]) : 0) | sp_re_union_str_flag(s);
    *out = fx_re_box(fx_re_compile(s, (int64_t)(s ? sp_str_byte_len(s) : 0), fl));
    return 1;
  }
  if ((FX_IS("escape") || FX_IS("quote")) && argc == 1) {
    sp_RbVal a = argv[0];
    if (a.tag == SP_TAG_SYM) a = fx_re_str(sp_sym_to_s((sp_sym)a.v.i));
    SP_GC_ROOT_RBVAL(a);
    *out = fx_re_str(sp_re_escape(sp_poly_arg_str_chk(a)));
    return 1;
  }
  if (FX_IS("union")) {
    /* union(a, b, ...) or union([a, b, ...]): a String joins escaped, a
       Regexp by its (?on-off:src) form. A Symbol alone joins by its name. */
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    if (argc == 1 && fx_is_array(argv[0])) {
      for (sp_int i = 0; i < sp_poly_length(argv[0]); i++) sp_PolyArray_push(a, sp_poly_arr_get(argv[0], i));
    } else {
      for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
    }
    if (a->len == 1 && a->data[0].tag == SP_TAG_SYM)
      sp_PolyArray_set(a, 0, fx_re_str(sp_sym_to_s((sp_sym)a->data[0].v.i)));
    for (sp_int i = 0; i < a->len; i++) {
      sp_RbVal v = a->data[i];
      if (fx_is_string(v) || fx_is_regexp(v)) continue;
      sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String",
                                           v.tag == SP_TAG_NIL ? "nil" : sp_poly_class_name(v)));
    }
    *out = fx_re_box(sp_re_union_array(a));
    return 1;
  }
  if (FX_IS("timeout") && argc == 0) {
    *out = fx_re_timeout_ns ? sp_box_float((double)fx_re_timeout_ns / 1e9) : sp_box_nil();
    return 1;
  }
  if (FX_IS("timeout=") && argc == 1) {
    sp_RbVal a = argv[0];
    if (a.tag == SP_TAG_NIL) {
      fx_re_timeout_ns = 0;
    } else {
      if (a.tag != SP_TAG_INT && a.tag != SP_TAG_FLT && a.tag != SP_TAG_BIGINT && !sp_poly_is_rat_kind(a))
        sp_raise_cls("TypeError", sp_sprintf("no implicit conversion to float from %s",
                                             fx_is_string(a) ? "string" : sp_poly_class_name(a)));
      double t = sp_poly_to_f_with_rational(a);
      if (t <= 0.0) sp_raise_cls("ArgumentError", sp_sprintf("invalid timeout: %s", sp_poly_to_s(a)));
      double ns = t * 1e9;
      fx_re_timeout_ns = t != t ? 0 : ns >= 18446744073709551615.0 ? UINT64_MAX : (uint64_t)ns;
    }
    *out = a;
    return 1;
  }
  if (FX_IS("last_match") && argc <= 1) {
    sp_RbVal m = fx_re_last();
    SP_GC_ROOT_RBVAL(m);
    *out = argc == 0 || m.tag == SP_TAG_NIL ? m : sp_poly_md_group((sp_MatchData *)m.v.p, argv[0]);
    return 1;
  }
  if (FX_IS("linear_time?")) {
    if (argc < 1 || argc > 2) fx_arity_error(argc, 1, 1, 0);
    if (!fx_is_regexp(argv[0])) {
      const char *s = sp_poly_arg_str_chk(argv[0]);
      SP_GC_ROOT_STR(s);
      uint32_t fl = argc == 2 ? sp_re_opts_from_poly(argv[1]) : 0;
      (void)fx_re_compile(s, (int64_t)(s ? sp_str_byte_len(s) : 0), fl);
    }
    *out = sp_box_bool(sp_poly_re_linear_time(argv[0]));
    return 1;
  }
  return 0;
}

/* match, match? and =~ of a String or a Regexp. The Regexp side is the
   pattern, and the other side is the subject. */
static int fx_re_matcher(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out) {
  int test = FX_IS("match?");
  if (!(FX_IS("=~") && argc == 1) && !((FX_IS("match") || test) && (argc == 1 || argc == 2))) return 0;
  sp_RbVal a = argv[0];
  SP_GC_ROOT_RBVAL(a);
  if (name[0] == '=' && fx_is_string(r) && !fx_is_regexp(a)) {
    /* str =~ obj calls obj =~ str */
    if (fx_is_string(a)) sp_raise_cls("TypeError", "wrong argument type String (expected Regexp)");
    *out = a.tag == SP_TAG_NIL ? sp_box_nil() : fx_send(a, "=~", 1, &r);
    return 1;
  }
  /* a Regexp does not match nil, and the miss clears $~ */
  if (fx_is_regexp(r) && a.tag == SP_TAG_NIL) {
    if (!test) sp_re_clear_last_match();
    *out = test ? sp_box_bool(0) : sp_box_nil();
    return 1;
  }
  sp_poly_match_check(r, name, 1, &a);
  if (argc == 2 && argv[1].tag != SP_TAG_INT) fx_gap(sp_sprintf("%s with a position that is not an Integer", name));
  /* the subject that $~ keeps is a copy of a String that can change */
  SP_GC_ROOT_RBVAL(r);
  if (!test && r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_STRBUF) r = sp_box_str_fresh(fx_re_subject(r, name));
  if (!test && a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_STRBUF) a = sp_box_str_fresh(fx_re_subject(a, name));
  if (name[0] == '=') {
    sp_oint i = sp_poly_match_index(r, a);
    *out = sp_box_oint(i);
    return 1;
  }
  if (test) {
    *out = sp_box_bool(argc == 2 ? sp_poly_match_p_at(r, a, argv[1].v.i) : sp_poly_match_p(r, a));
    return 1;
  }
  *out = fx_re_md(fx_re_md_set(argc == 2 ? sp_poly_match_data_at(r, a, argv[1].v.i) : sp_poly_match_data(r, a)));
  if (blk && out->tag != SP_TAG_NIL) *out = fx_y1(blk, *out);
  return 1;
}

static int fx_re_regexp(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                          sp_RbVal *out) {
  if (fx_re_matcher(r, name, argc, argv, blk, out)) return 1;
  if (FX_IS("===") && argc == 1) {
    *out = sp_box_bool(sp_re_case_eq((mrb_regexp_pattern *)r.v.p, argv[0]));
    return 1;
  }
  return 0;
}

/* ---- String ---- */

/* The answer of sub, gsub and their bang forms: a bang form changes the
   receiver, or answers nil when nothing matched. */
static int fx_re_subst_done(sp_RbVal r, int bang, int matched, const char *res, sp_RbVal *out) {
  SP_GC_ROOT_STR(res);
  if (!bang) { *out = fx_re_str(res); return 1; }
  if (!matched) { *out = sp_box_nil(); return 1; }
  if (r.tag != SP_TAG_OBJ) fx_gap("a bang method on a String that cannot change");
  /* the bytes and the encoding of the result together, in either direction */
  sp_String_set_bin_enc((sp_String *)r.v.p, res);
  *out = r;
  return 1;
}

/* The text that a block or a Hash gives for a match. */
static const char *fx_re_text(sp_RbVal v) {
  if (fx_is_string(v)) return sp_poly_recv_s(v, "to_s");
  v = fx_send(v, "to_s", 0, NULL);
  return fx_is_string(v) ? sp_poly_recv_s(v, "to_s") : sp_poly_to_s(v);
}

/* sub, gsub, sub! and gsub! with a block or a Hash. Before each block call,
   $~ is the match. */
/* One piece of the result of a substitution: its bytes go onto acc after
   the encoding so far takes it in by the rule of String#+ (sp_str_enc_step:
   1 binary, 0 UTF-8), which raises Encoding::CompatibilityError for a piece
   of high bytes in the other encoding beside high bytes so far, as CRuby's
   rb_enc_cr_str_buf_cat does for the receiver's pieces and the
   replacements alike. p can point into the middle of a String, so the
   bytes go in with sp_fd_append_len: sp_String_append_n reads the header
   of its argument for the encoding. */
static void fx_re_subst_piece(int *st, sp_String *acc, const char *p, size_t n, int bin) {
  *st = sp_str_enc_step(*st, sp_String_cstr(acc), (size_t)acc->len, p, n, bin);
  sp_fd_append_len(acc, p, (int64_t)n);
}

static int fx_re_subst_each(sp_RbVal r, const char *name, sp_RbVal pv, sp_RbVal hash, const FxBlock *blk,
                              sp_RbVal *out) {
  int once = name[0] == 's', bang = name[strlen(name) - 1] == '!';
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(pv);
  SP_GC_ROOT_RBVAL(hash);
  mrb_regexp_pattern *pat;
  if (fx_is_regexp(pv)) {
    pat = (mrb_regexp_pattern *)pv.v.p;
  } else {
    const char *ps = sp_re_escape(sp_poly_arg_str_chk(pv));
    pat = fx_re_of_string(ps);
  }
  const char *s = fx_re_subject(r, name);
  SP_GC_ROOT_STR(s);
  sp_String *acc = sp_String_new("");
  SP_GC_ROOT(acc);
  /* the encoding of the result so far (fx_re_subst_piece), from the
     receiver's; an ASCII-only receiver takes a replacement's, as CRuby's
     block form has it */
  int sbin = sp_str_is_binary(s) ? 1 : 0, st = sbin, named = 0;   /* named: sp_str_tag_step of the replacements */
  sp_RbVal m = sp_box_nil(), v = sp_box_nil();
  SP_GC_ROOT_RBVAL(m);
  SP_GC_ROOT_RBVAL(v);
  int64_t slen = (int64_t)sp_str_byte_len(s), pos = 0;
  /* (room for the groups of the pattern: up to 31 fit in fix) */
  const int ncaps = sp_re_ncaps(pat);
  int fix[SP_RE_INLINE_CAPS];
  int *wide = ncaps > SP_RE_INLINE_CAPS ? (int *)sp_gc_alloc(sizeof(int) * (size_t)ncaps, NULL, NULL) : NULL;
  SP_GC_ROOT(wide);
  int *caps = wide ? wide : fix;
  int matched = 0;
  sp_re_kept_match last = {0};
  SP_GC_ROOT_STR(last.str);
  SP_GC_ROOT(last.big);
  sp_re_clear_last_match();
  while (pos <= slen) {
    int n = sp_re_exec_ck(pat, s, slen, pos, caps, ncaps, sp_str_is_binary(s));
    if (n <= 0 || caps[0] < 0) break;
    matched = 1;
    int b = caps[0], e = caps[1];
    fx_re_subst_piece(&st, acc, s + pos, (size_t)(b - pos), sbin);
    sp_re_set_last_match(pat, s, caps, n);
    if (!once) sp_re_keep_match(&last);
    m = fx_new_string_like(s, (const uint8_t *)s + b, (size_t)(e - b));
    if (blk) v = fx_y1(blk, m);
    else if (!fx_fast_call(hash, fx_ops.aref, 1, &m, &v)) v = fx_send(hash, "[]", 1, &m);
    FX_STOP();
    const char *t = fx_re_text(v);
    fx_re_subst_piece(&st, acc, t, sp_str_byte_len(t), sp_str_is_binary(t));
    if (SP_UNLIKELY(sp_enc_ops_p != NULL)) named = sp_str_tag_step(named, t);
    pos = e;
    if (b == e) {
      /* a match of no width keeps the next character and steps past it */
      if (e < slen) fx_re_subst_piece(&st, acc, s + e, 1, sbin);
      pos = e + 1;
    }
    if (once) break;
  }
  if (pos < slen) fx_re_subst_piece(&st, acc, s + pos, (size_t)(slen - pos), sbin);
  /* gsub leaves $~ at its own last match, whatever the block matched; sub
     leaves the match of the block */
  sp_re_put_back_match(&last);
  /* the result, a String of its own, binary when the pieces made it so */
  size_t rl = (size_t)acc->len;
  char *res = sp_str_alloc(rl);
  if (rl) memcpy(res, sp_String_cstr(acc), rl);
  res[rl] = 0;
  if (st == 1) { sp_str_mark_binary(res); if (sbin) sp_str_bin_like(s, res); else sp_str_tag_end(res, named); }
  return fx_re_subst_done(r, bang, matched, res, out);
}

/* A bang method on a frozen String raises, also where nothing matches: gsub! before it reads its arguments, and sub!
   after. One that a conversion freezes later raises at the write. */
static inline void fx_re_subst_frozen(sp_RbVal r, const char *name) {
  if (r.tag == SP_TAG_OBJ && SP_UNLIKELY(sp_String_is_frozen((sp_String *)r.v.p))) fx_str_mut(r, name);
}

static int fx_re_is_subst(const char *name) { return FX_IS("sub") || FX_IS("gsub") || FX_IS("sub!") || FX_IS("gsub!"); }

/* sub, gsub and their bang forms; tested: the arguments are Strings by the to_str of objects, and the test for a frozen
   String is done (fx_re_subst_objs) */
static int fx_re_subst(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out, int tested) {
  if (!fx_re_is_subst(name)) return 0;
  const int once = name[0] == 's', bang = name[once ? 3 : 4] == '!';
  if (bang && !once && !tested && argc > 0) fx_re_subst_frozen(r, name);
  const int each = argc == 2 ? fx_is_hash(argv[1]) : argc == 1 && blk;
  if (bang && once && !tested && each && (fx_is_string(argv[0]) || fx_is_regexp(argv[0]))) fx_re_subst_frozen(r, name);
  if (each) return fx_re_subst_each(r, name, argv[0], argc == 2 ? argv[1] : sp_box_nil(), argc == 2 ? NULL : blk, out);
  /* gsub and gsub! with a pattern alone: the Enumerator of the call */
  if (argc == 1 && name[0] == 'g') {
    if (bang) fx_str_mut(r, name);
    sp_RbVal ea[2] = { sp_box_sym(sp_sym_intern(name)), argv[0] };
    *out = fx_to_enum(r, 2, ea);
    return 1;
  }
  if (argc == 0 && name[0] == 'g') sp_raise_cls("ArgumentError", "wrong number of arguments (given 0, expected 1..2)");
  if (argc != 2) return 0;
  const char *s = fx_re_subject(r, name);
  SP_GC_ROOT_STR(s);
  const char *rep = sp_poly_arg_str_chk(argv[1]);
  if (bang && once && !tested && (fx_is_string(argv[0]) || fx_is_regexp(argv[0]))) fx_re_subst_frozen(r, name);
  sp_re_sub_matched = 0;
  const char *res = sp_poly_pat_gsub(argv[0], s, rep, once);
  return fx_re_subst_done(r, bang, sp_re_sub_matched, res, out);
}

/* The same with an object of the program among the arguments: the replacement converts before the pattern. */
static int fx_re_subst_objs(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  const int once = name[0] == 's', bang = name[once ? 3 : 4] == '!';
  if (bang && !once) fx_re_subst_frozen(r, name);
  sp_RbVal conv[2] = { argv[0], argc == 2 ? argv[1] : sp_box_nil() };
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(conv[0]);
  SP_GC_ROOT_RBVAL(conv[1]);
  if (argc == 2 && !fx_is_hash(conv[1])) {
    if (fx_is_fx_object(conv[1])) conv[1] = fx_to_str_arg(conv[1]);
    (void)sp_poly_arg_str_chk(conv[1]);
  }
  if (fx_is_fx_object(conv[0])) conv[0] = fx_to_str_arg(conv[0]);
  if (bang && once && (fx_is_string(conv[0]) || fx_is_regexp(conv[0]))) fx_re_subst_frozen(r, name);
  return fx_re_subst(r, name, argc, conv, blk, out, 1);
}

/* scan with a block: each match, or the groups of each match, with $~ set.
   As rb_str_scan does, each turn searches the subject as it is then, from
   the end of the last match: the block can change its bytes, or its
   encoding. A block that changes its length raises. */
static int fx_re_scan_each(sp_RbVal r, sp_RbVal pv, const FxBlock *blk, sp_RbVal *out) {
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(pv);
  mrb_regexp_pattern *pat = (mrb_regexp_pattern *)pv.v.p;
  const char *s = sp_poly_recv_s(r, "scan");
  SP_GC_ROOT_STR(s);
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  const int64_t len = (int64_t)sp_str_byte_len(s);
  /* last: the start of the search of the last match */
  int64_t pos = 0, last = -1;
  /* (room for the groups of the pattern: up to 31 fit in fix) */
  const int ncaps = sp_re_ncaps(pat);
  int fix[SP_RE_INLINE_CAPS];
  int *wide = ncaps > SP_RE_INLINE_CAPS ? (int *)sp_gc_alloc(sizeof(int) * (size_t)ncaps, NULL, NULL) : NULL;
  SP_GC_ROOT(wide);
  int *caps = wide ? wide : fix;
  while (pos <= len) {
    s = sp_poly_recv_s(r, "scan");
    int n = sp_re_exec_ck(pat, s, len, pos, caps, ncaps, sp_str_is_binary(s));
    if (n <= 0 || caps[0] < 0) break;
    sp_re_set_last_match(pat, s, caps, n);
    int pairs = (n > ncaps ? ncaps : n) / 2;
    if (pairs <= 1) {
      v = fx_new_string_like(s, (const uint8_t *)s + caps[0], (size_t)(caps[1] - caps[0]));
    } else {
      sp_PolyArray *row = sp_PolyArray_new();
      v = sp_box_poly_array(row);
      for (int g = 1; g < pairs; g++)
        sp_PolyArray_push(row, caps[g * 2] < 0 ? sp_box_nil()
                                               : fx_new_string_like(s, (const uint8_t *)s + caps[g * 2],
                                                                 (size_t)(caps[g * 2 + 1] - caps[g * 2])));
    }
    last = pos;
    pos = caps[1];
    if (caps[0] == caps[1]) pos++;
    fx_y1(blk, v);
    FX_STOP();
    if ((int64_t)sp_str_byte_len(sp_poly_recv_s(r, "scan")) != len) sp_raise_cls("RuntimeError", "string modified");
  }
  /* $~ is the last match, which the search runs again for, since the block
     can match on its own; with no match, nil */
  if (last < 0) {
    sp_re_clear_last_match();
  } else {
    s = sp_poly_recv_s(r, "scan");
    int n = sp_re_exec_ck(pat, s, len, last, caps, ncaps, sp_str_is_binary(s));
    if (n > 0 && caps[0] >= 0) sp_re_set_last_match(pat, s, caps, n);
    else sp_re_clear_last_match();
  }
  *out = r;
  return 1;
}

/* str[re], str[re, group], str.slice(...). */
static sp_RbVal fx_re_aref(const char *s, int argc, sp_RbVal *argv) {
  sp_MatchData *m = fx_re_md_set(sp_re_matchdata((mrb_regexp_pattern *)argv[0].v.p, s));
  SP_GC_ROOT(m);
  if (!m) return sp_box_nil();
  return sp_poly_md_group(m, argc == 2 ? argv[1] : sp_box_int(0));
}

/* The methods of a String that search it for the Regexp argv[0], with no block. drop: nothing reads the registers after it. */
static int fx_re_search(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out, int drop) {
  mrb_regexp_pattern *pat = (mrb_regexp_pattern *)argv[0].v.p;
  const char *s = fx_re_subject(r, name);
  SP_GC_ROOT_STR(s);
  if (FX_IS("scan") && argc == 1) {
    *out = sp_box_poly_array(sp_re_scan_poly(pat, s));
    return 1;
  }
  if (FX_IS("split") && (argc == 1 || (argc == 2 && argv[1].tag == SP_TAG_INT))) {
    const sp_int limit = argc == 2 ? argv[1].v.i : 0;
    sp_StrArray *a = drop ? sp_re_split_untracked(pat, s, limit) : sp_re_split_limit(pat, s, limit);
    *out = fx_box_poly_arr(sp_box_nullable_obj((void *)a, SP_BUILTIN_STR_ARRAY));
    return 1;
  }
  if ((FX_IS("[]") || FX_IS("slice")) && (argc == 1 || argc == 2)) {
    *out = fx_re_aref(s, argc, argv);
    return 1;
  }
  /* s[re] = v and s[re, n] = v: the span of the match, or of its group n */
  if (FX_IS("[]=") && (argc == 2 || argc == 3)) {
    fx_str_mut(r, name);
    sp_MatchData *m = fx_re_md_set(sp_re_matchdata(pat, s));
    SP_GC_ROOT(m);
    if (!m) sp_raise_cls("IndexError", "regexp not matched");
    sp_int g = argc == 3 ? sp_poly_arg_int_chk(argv[1]) : 0;
    sp_oint b = sp_MatchData_begin(m, g), e = sp_MatchData_end(m, g);
    if (b.nil) sp_raise_cls("IndexError", sp_sprintf("regexp group %lld not matched", (long long)g));
    sp_poly_splice(r, b.v, e.v - b.v, argv[argc - 1]);
    *out = argv[argc - 1];
    return 1;
  }
  /* index(re, pos) sets $~, as CRuby's does */
  if (FX_IS("index") && (argc == 1 || (argc == 2 && argv[1].tag == SP_TAG_INT))) {
    sp_MatchData *m = fx_re_md_set(sp_re_matchdata_at(pat, s, argc == 2 ? argv[1].v.i : 0));
    *out = m ? sp_box_oint(sp_MatchData_begin(m, 0)) : sp_box_nil();
    return 1;
  }
  if (FX_IS("rindex") && argc == 1) {
    *out = sp_box_oint(sp_re_rindex_opt(pat, s));
    return 1;
  }
  if (FX_IS("rindex") && argc == 2 && argv[1].tag == SP_TAG_INT) {
    *out = sp_box_oint(sp_re_rindex_from_opt(pat, s, argv[1].v.i));
    return 1;
  }
  /* byteindex(re, pos) and byterindex(re, pos): a byte offset; with no
     pos, byterindex starts at the end */
  if ((FX_IS("byteindex") || FX_IS("byterindex")) && (argc == 1 || (argc == 2 && argv[1].tag == SP_TAG_INT))) {
    int rev = name[4] == 'r';
    sp_int from = argc == 2 ? argv[1].v.i : rev ? (sp_int)sp_str_byte_len(s) : 0;
    *out = sp_box_oint(rev ? sp_re_byterindex_opt(pat, s, from) : sp_re_byteindex_opt(pat, s, from));
    return 1;
  }
  if ((FX_IS("partition") || FX_IS("rpartition")) && argc == 1) {
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    if (name[0] == 'r') {
      sp_StrArray *p = sp_re_rpartition(pat, s);
      SP_GC_ROOT(p);
      for (sp_int i = 0; i < p->len; i++) sp_PolyArray_push(a, fx_re_str(SP_SEB(p->data[i])));
    } else {
      sp_MatchData *m = fx_re_md_set(sp_re_matchdata(pat, s));
      SP_GC_ROOT(m);
      if (!m) {
        sp_PolyArray_push(a, fx_re_str(s));
        sp_PolyArray_push(a, fx_re_str(""));
        sp_PolyArray_push(a, fx_re_str(""));
      } else {
        sp_PolyArray_push(a, fx_re_str(sp_MatchData_pre_match(m)));
        sp_PolyArray_push(a, fx_re_str(sp_MatchData_aref(m, 0)));
        sp_PolyArray_push(a, fx_re_str(sp_MatchData_post_match(m)));
      }
    }
    *out = sp_box_poly_array(a);
    return 1;
  }
  if (FX_IS("slice!") && argc == 1) {
    if (r.tag != SP_TAG_OBJ) fx_gap("a bang method on a String that cannot change");
    const char *rest = NULL;
    SP_GC_ROOT_STR(rest);
    const char *got = sp_str_slice_re(pat, s, &rest);
    SP_GC_ROOT_STR(got);
    if (got) sp_String_set_bin((sp_String *)r.v.p, rest);
    *out = fx_re_str(got);
    return 1;
  }
  if (FX_IS("[]=") && argc == 2) {
    if (r.tag != SP_TAG_OBJ) fx_gap("a bang method on a String that cannot change");
    const char *res = sp_str_splice_re(pat, s, sp_poly_arg_str_chk(argv[1]));
    SP_GC_ROOT_STR(res);
    sp_String_set_bin((sp_String *)r.v.p, res);
    *out = argv[1];
    return 1;
  }
  return 0;
}

/* The last searches of methods with no registers of their own. Nothing in such a method reads $~, but the binding of a block
   of it can be asked for it, in a method that the block is given to: then the search runs again (fx_re_again). */
static struct { uint64_t serial; const char *name; sp_RbVal v[3]; int argc; } fx_re_gone[4];
static unsigned fx_re_ngone;
/* The serial of the method that the code in the frame f is written in */
static uint64_t fx_re_method_serial(const FxFrame *f) {
  while (f->parent) f = f->parent;
  return f->serial;
}
static void fx_re_note(sp_RbVal r, const char *name, int argc, const sp_RbVal *argv) {
  const FxFrameStack *s = fx_fs();
  int d = s->depth - 1;
  while (d >= 0 && !s->fr[d].f) d--;
  if (d < 0 || argc > 2) return;
  const int write = FX_IS("[]=");
  if (write || FX_IS("slice!")) {   /* (the search again, in what the String was) */
    r = fx_re_str(fx_re_subject(r, name));
    argc -= write;
    name = "[]";
  }
  const uint64_t serial = fx_re_method_serial(s->fr[d].f);
  unsigned i = fx_re_ngone;
  for (unsigned k = 0; k < 4; k++) if (fx_re_gone[k].serial == serial) i = k;
  if (i == fx_re_ngone) fx_re_ngone = (fx_re_ngone + 1) & 3;
  fx_re_gone[i].serial = serial;
  fx_re_gone[i].name = name;   /* (the text of a symbol) */
  fx_re_gone[i].v[0] = r;
  for (int k = 0; k < argc; k++) fx_re_gone[i].v[1 + k] = argv[k];
  fx_re_gone[i].argc = argc;
}
static void fx_re_gone_mark(void) {
  for (int i = 0; i < 4; i++) for (int k = 0; fx_re_gone[i].serial && k <= fx_re_gone[i].argc; k++) sp_mark_rbval(fx_re_gone[i].v[k]);
}
/* Ahead of an eval in the binding of a scope in the frame f: gives it registers in rf, with what the last search of the
   method left, and answers 1. 0: the method has its own, or it did not search. */
static int fx_re_again(const FxFrame *f, sp_re_frame *rf) {
  const uint64_t serial = fx_re_method_serial(f);
  int i = 0;
  while (i < 4 && fx_re_gone[i].serial != serial) i++;
  if (i == 4) return 0;
  sp_RbVal v[3] = { fx_re_gone[i].v[0], fx_re_gone[i].v[1], fx_re_gone[i].v[2] }, out;
  const char *name = fx_re_gone[i].name;
  const int argc = fx_re_gone[i].argc;
  sp_re_frame_push_fresh(rf);
  if (FX_IS("start_with?")) (void)sp_poly_str_affix(v[0], 1, argc, v + 1);
  else (void)fx_re_search(v[0], name, argc, v + 1, &out, 0);
  return 1;
}

/* The methods of a String with a Regexp, a block or a Hash. */
static int fx_re_string(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                          sp_RbVal *out) {
  if (fx_re_matcher(r, name, argc, argv, blk, out)) return 1;
  if (fx_re_subst(r, name, argc, argv, blk, out, 0)) return 1;
  /* scan with a String pattern finds the String itself, as CRuby does: the
     pattern is the String escaped, as the String forms of sub and gsub
     take it */
  sp_RbVal strpat[1];
  if (FX_IS("scan") && argc == 1 && fx_is_string(argv[0])) {
    const char *ps = sp_re_escape(sp_poly_arg_str_chk(argv[0]));
    SP_GC_ROOT_STR(ps);
    strpat[0] = fx_re_box(fx_re_of_string(ps));
    SP_GC_ROOT_RBVAL(strpat[0]);
    argv = strpat;
  }
  if (argc < 1 || !fx_is_regexp(argv[0])) return 0;
  if (blk) return FX_IS("scan") && argc == 1 && fx_re_scan_each(r, argv[0], blk, out);
  const int drop = fx_re_in_callers();
  if (drop) fx_re_note(r, name, argc, argv);
  if (!drop || FX_IS("split")) return fx_re_search(r, name, argc, argv, out, drop);
  /* the registers are those of a caller */
  sp_re_frame rf;
  sp_re_frame_push_fresh(&rf);
  const int did = fx_re_search(r, name, argc, argv, out, 1);
  sp_re_frame_pop(&rf);
  return did;
}

/* String#start_with? and end_with?, where a Regexp sets the registers. */
static sp_RbVal fx_re_affix(sp_RbVal r, int start, int argc, sp_RbVal *argv) {
  int any = 0;
  for (int i = 0; i < argc; i++) any |= fx_is_regexp(argv[i]);
  sp_re_frame rf;
  if (any && !fx_re_in_callers()) any = 0;
  if (any) {
    if (start) fx_re_note(r, "start_with?", argc, argv);
    sp_re_frame_push_fresh(&rf);
  }
  const int is = sp_poly_str_affix(r, start, argc, argv);
  if (any) sp_re_frame_pop(&rf);
  return sp_box_bool(is);
}

/* ---- MatchData ---- */

/* The methods that the generated wrappers do not answer. */
static int fx_re_md_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  sp_MatchData *m = (sp_MatchData *)r.v.p;
  SP_GC_ROOT(m);
  if (FX_IS("[]") && argc == 1 && fx_is_range(argv[0])) {
    const sp_Range *g = (const sp_Range *)argv[0].v.p;
    /* (nil for a start past the groups) */
    *out = sp_box_nullable_obj(sp_MatchData_aref_range(m, g->nobeg ? INTPTR_MIN : g->first, g->noend ? INTPTR_MAX : g->last,
                                                       (int)g->excl), SP_BUILTIN_POLY_ARRAY);
    return 1;
  }
  if (FX_IS("[]") && argc == 1) { *out = sp_poly_md_group(m, argv[0]); return 1; }
  if (FX_IS("[]") && argc == 2 && argv[0].tag == SP_TAG_INT && argv[1].tag == SP_TAG_INT) {
    sp_PolyArray *a = sp_MatchData_aref_len(m, argv[0].v.i, argv[1].v.i);
    *out = a ? sp_box_poly_array(a) : sp_box_nil();
    return 1;
  }
  /* the subject, frozen as CRuby answers it (the row answers a new String) */
  if (FX_IS("string") && argc == 0) { *out = fx_box_str_frozen(sp_MatchData_string(m)); return 1; }
  /* values_at with no argument is a row of the table */
  if (argc >= 1 && FX_IS("values_at")) {
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (int i = 0; i < argc; i++) {
      if (!fx_is_range(argv[i])) { sp_PolyArray_push(a, sp_poly_md_group(m, argv[i])); continue; }
      /* a Range of groups; a group past the last is nil */
      sp_int beg, end;
      fx_range_span(argv[i], m->ncap, &beg, &end);
      for (sp_int j = beg; j < end; j++) sp_PolyArray_push(a, fx_re_str(sp_MatchData_aref(m, j)));
    }
    *out = sp_box_poly_array(a);
    return 1;
  }
  /* named_captures(symbolize_names: true) */
  if (FX_IS("named_captures") && argc == 1 && fx_is_kwhash(argv[0])) {
    sp_RbVal key = sp_box_sym(sp_sym_intern("symbolize_names"));
    sp_RbVal sym = fx_send(argv[0], "[]", 1, &key);
    if (sp_poly_truthy(sym)) *out = fx_box_poly_hash(sp_box_obj(sp_md_named_captures_sym(m), SP_BUILTIN_SYM_POLY_HASH));
    else *out = fx_box_poly_hash(sp_box_obj(sp_md_named_captures(m), SP_BUILTIN_STR_POLY_HASH));
    return 1;
  }
  return 0;
}

/* ---- Enumerable ---- */

/* grep and grep_v: the elements that pattern === takes, or does not take.
   A block maps them. */
static int fx_re_grep(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                        sp_RbVal *out) {
  if (!(FX_IS("grep") || FX_IS("grep_v")) || argc != 1) return 0;
  FxSeq s;
  SP_GC_ROOT_RBVAL(r);
  if (!fx_seq_open(r, &s)) return 0;
  FX_SEQ_ROOT(s);
  int keep = name[4] == 0;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_RbVal v = sp_box_nil(), w = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  SP_GC_ROOT_RBVAL(w);
  while (fx_seq_next(&s, &v)) {
    if (fx_when_hit(argv[0], &v) != keep) continue;
    w = blk ? fx_y1(blk, v) : v;
    if (L.ctl != FX_CTL_NONE && s.walk) fx_walk_leave(s.src);
    FX_STOP();
    sp_PolyArray_push(a, w);
  }
  *out = sp_box_poly_array(a);
  return 1;
}

/* ---- dispatch ---- */

/* The calls that this file answers. Answers 1 and sets *out when it
   handles the call. */
static int fx_re_call(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                        sp_RbVal *out) {
  if (r.tag == SP_TAG_CLASS) return (!blk || FX_IS("try_convert")) && fx_re_class(r, name, argc, argv, out);
  /* obj !~ x is the negation of obj =~ x, for any receiver */
  if (FX_IS("!~") && argc == 1 && !blk) {
    *out = sp_box_bool(!sp_poly_truthy(fx_send(r, "=~", 1, argv)));
    return 1;
  }
  if (fx_is_regexp(r)) return fx_re_regexp(r, name, argc, argv, blk, out);
  if (fx_is_string(r)) return fx_re_string(r, name, argc, argv, blk, out);
  /* a Symbol matches as its name */
  if (r.tag == SP_TAG_SYM && (FX_IS("=~") || FX_IS("match") || FX_IS("match?") || FX_IS("[]") || FX_IS("slice"))) {
    int any = 0;
    for (int i = 0; i < argc; i++) any |= fx_is_regexp(argv[i]);
    /* sym[i], sym[range] and sym[str] are the name's; the table has
       sym[start, len] */
    if (!any && (!(FX_IS("[]") || FX_IS("slice")) || argc == 2)) return 0;
    sp_RbVal s = fx_re_str(sp_sym_to_s((sp_sym)r.v.i));
    SP_GC_ROOT_RBVAL(s);
    if (!any) { *out = fx_send(s, name, argc, argv); return 1; }
    return fx_re_string(s, name, argc, argv, blk, out);
  }
  if (fx_is_md(r)) return !blk && fx_re_md_core(r, name, argc, argv, out);
  return fx_re_grep(r, name, argc, argv, blk, out);
}

static void fx_re_init(void) {
  /* a pattern that does not compile raises RegexpError */
  sp_re_set_error_handler(sp_re_default_error_handler);
  /* gsub, sub and scan leave $~ at their last match */
  sp_re_track_last = 1;
  FxClass *k = fx_builtin("Regexp");
  fx_const_set(k, sp_sym_intern("IGNORECASE"), sp_box_int(1));
  fx_const_set(k, sp_sym_intern("EXTENDED"), sp_box_int(2));
  fx_const_set(k, sp_sym_intern("MULTILINE"), sp_box_int(4));
}

#undef FX_IS
#undef FX_STOP
