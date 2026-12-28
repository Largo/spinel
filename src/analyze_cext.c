/* The recorder's literal declaration contract becomes ordinary Ruby AST
 * before scope registration. Method lookup, reachability and call plans then
 * see the same definitions as Ruby-written methods. */
#include "analyze_internal.h"
#include "codegen_internal.h"
#include "cext_bridge.h"
#include <ctype.h>
#include "builtin_ops.h"

/* The builtin classes and modules the extensions' C names (__cext_class_value): a value their stubs can be sent to */
static const char **class_values;
static int n_class_values, c_class_values;
int cext_class_values(const char *const **names) {
  *names = class_values;
  return n_class_values;
}

static const char *text(Compiler *c, int site, int n) {
  if (nt_kind(c->nt, n) != NK_StringNode)
    unsupported_feature(c, site, "C extension declarations require literal strings");
  return nt_str(c->nt, n, "content");
}
static long long integer(Compiler *c, int site, int n) {
  if (nt_kind(c->nt, n) == NK_IntegerNode) return nt_int(c->nt, n, "value", 0);
  if (nt_kind(c->nt, n) == NK_CallNode && nt_name_is(c->nt, n, SYM_UMINUS))
    return -integer(c, site, nt_ref(c->nt, n, "receiver"));
  unsupported_feature(c, site, "C extension declarations require literal integers");
}
static int boolean(Compiler *c, int site, int n) {
  if (nt_kind(c->nt, n) == NK_TrueNode) return 1;
  if (nt_kind(c->nt, n) == NK_FalseNode) return 0;
  unsupported_feature(c, site, "C extension declarations require literal booleans");
}
static void need(Compiler *c, int site, int actual, int expected) {
  if (actual != expected) unsupported_feature(c, site, "invalid C extension declaration argument count");
}
static void path(Compiler *c, int site, const char *s) {
  const char *p = s;
  for (;;) {
    if (!p || !isupper((unsigned char)*p))
      unsupported_feature(c, site, "invalid C extension constant path");
    while (isalnum((unsigned char)*p) || *p == '_') p++;
    if (!*p) return;
    if (p[0] != ':' || p[1] != ':')
      unsupported_feature(c, site, "invalid C extension constant path");
    p += 2;
  }
}
static void symbol(Buf *b, const char *s) {
  buf_puts(b, ":'");
  for (const char *p = s; *p; p++) {
    if (*p == '\'' || *p == '\\') buf_puts(b, "\\");
    buf_putn(b, p, 1);
  }
  buf_puts(b, "'");
}
static void name_add(char ***names, int *count, const char *name) {
  *names = sp_xrealloc(*names, sizeof(char *) * (size_t)(*count + 1));
  (*names)[(*count)++] = name ? sp_xstrdup(name) : NULL;
}
static void graft(Compiler *c, int site, Buf *b, int ext, int slot, int arity) {
  NodeTable *nt = (NodeTable *)c->nt;
  NodeTable *tmp = sp_parse_snippet(b->p ? b->p : "nil");
  if (!tmp) unsupported_feature(c, site, "invalid recorder declaration");
  int st = nt_ref(tmp, tmp->root_id, "statements");
  int ns = 0; const int *nodes = nt_arr(tmp, st, "body", &ns);
  if (ns != 1) unsupported_feature(c, site, "recorder declaration must produce one statement");
  int root = comp_import_subtree(c, tmp, nodes[0]);
  nt_free(tmp);
  if (root < 0) unsupported_feature(c, site, "cannot import recorder declaration");
  int line = nt_int(nt, site, "node_line", 1), file = nt_int(nt, site, "node_file", -1);
  for (int i = root; i < nt->count; i++) {
    nt_node_set_int(nt, i, "node_line", line);
    if (file >= 0) nt_node_set_int(nt, i, "node_file", file);
    if (nt_kind(nt, i) == NK_CallNode) {
      const char *name = nt_str(nt, i, "name");
      if (name && !strncmp(name, "__cext_", 7)) nt_node_set_int(nt, i, "cext_synthetic", 1);
    }
    if (slot >= 0 && nt_kind(nt, i) == NK_ParametersNode) nt_node_set_int(nt, i, "cext_arity", arity);
    if (slot >= 0 && nt_kind(nt, i) == NK_ArrayNode) nt_node_set_int(nt, i, "cext_args", 1);
    if (slot >= 0 && nt_kind(nt, i) == NK_DefNode) {
      nt_node_set_int(nt, i, "cext_extension", ext + 1);
      nt_node_set_int(nt, i, "cext_function", slot);
      nt_node_set_int(nt, i, "cext_arity", arity);
    }
  }
  elab_swap_nodes(c, site, root);
  nt_node_reset(nt, root, "NilNode");
  free(b->p);
  memset(b, 0, sizeof(*b));
}
/* The builtin constants an extension's C may look up by a name it holds (__cext_constant_names) */
static char **cext_const_names;
static int n_cext_const_names;
int cext_names_constant(const char *name) {
  for (int i = 0; i < n_cext_const_names; i++) if (sp_streq(cext_const_names[i], name)) return 1;
  return 0;
}
/* Does an extension define a class or module of this name, at the top level or in another? */
int cext_declares_class(const Compiler *c, const char *name) {
  for (int q = 0; q < c->n_cext_classes; q++) {
    const char *path = c->cext_classes[q].path, *last = NULL;
    if (c->cext_classes[q].extension < 0) continue;
    for (const char *p = path; (p = strstr(p, "::")); p += 2) last = p + 2;
    if (sp_streq(last ? last : path, name)) return 1;
  }
  return 0;
}
/* The methods an extension defines when the program calls one of its own (Oj.mimic_JSON), tools/cext-record.rb
   late_definitions: each has a def in a method that C runs at that moment, so it is there from then on. */
typedef struct { char *owner, *name, *define; int extension, singleton, arity, slot, used; } CextLate;
static CextLate *cext_late;
static int n_cext_late;
static int late_used(const char *define) {
  for (int i = 0; i < n_cext_late; i++) if (sp_streq(cext_late[i].define, define)) return cext_late[i].used;
  return 0;
}
/* Does the program name a method that makes them, `Oj.mimic_JSON` or, of an instance, `Oj::Encoder#optimize`? A private
   one, a module function's (`private Oj#mimic_JSON`), is called without a receiver where the module is mixed in. One that
   does not has no use of the defs: they are kept out of what C can reach. */
static int late_mixes_in(const NodeTable *nt, const char *leaf, size_t len) {
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *word = nt_str(nt, id, "name");
    if (!word || !(sp_streq(word, "include") || sp_streq(word, "extend") || sp_streq(word, "prepend"))) continue;
    int n = 0; const int *av = nt_call_args(nt, id, &n);
    for (int i = 0; i < n; i++) {
      const char *mod = nt_is_const_ref_kind(nt_kind(nt, av[i])) ? nt_str(nt, av[i], "name") : NULL;
      if (mod && strlen(mod) == len && !strncmp(mod, leaf, len)) return 1;
    }
  }
  return 0;
}
static int late_named(const NodeTable *nt, const char *method) {
  const int bare = !strncmp(method, "private ", 8);
  if (bare) method += 8;
  const char *dot = strrchr(method, '.'), *at = dot ? dot : strchr(method, '#');
  if (!at) return 0;
  const char *leaf = at;
  while (leaf > method && leaf[-1] != ':') leaf--;
  if (bare && !late_mixes_in(nt, leaf, (size_t)(at - leaf))) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int r = nt_ref(nt, id, "receiver");
    if ((r < 0 || (bare && nt_kind(nt, r) == NK_SelfNode)) != bare || !sp_streq(nt_str(nt, id, "name"), at + 1)) continue;
    if (!dot) return 1;
    const char *rn = r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) ? nt_str(nt, r, "name") : NULL;
    if (rn && strlen(rn) == (size_t)(at - leaf) && !strncmp(rn, leaf, strlen(rn))) return 1;
  }
  return 0;
}
static int late_in_body_of(const NodeTable *nt, const int *par, int id, const char *leaf) {
  int q = par[id];
  while (q >= 0 && !nt_is_class_or_mod_kind(nt_kind(nt, q)) && nt_kind(nt, q) != NK_DefNode) q = par[q];
  int path = q >= 0 && nt_kind(nt, q) != NK_DefNode ? nt_ref(nt, q, "constant_path") : -1;
  return path >= 0 && nt_str(nt, path, "name") && sp_streq(nt_str(nt, path, "name"), leaf);
}
/* Is a def the program does not need, of method name in owner, one that would change what its calls of the name mean:
   owner a builtin class, or one the program or a library gives the name in a body of its own (JSON.generate beside the
   json library)? Any other def stays where it is, never made: a call of the name is then a method not defined yet. */
static int late_replaces(const NodeTable *nt, const char *owner, const char *name) {
  const char *leaf = owner, *part;
  while ((part = strstr(leaf, "::"))) leaf = part + 2;
  if (leaf == owner && is_builtin_reopen(owner)) return 1;
  const int *par = nt_parents(nt);
  NT_FOREACH_KIND(nt, NK_DefNode, id)
    if (nt_int(nt, id, "cext_function", -1) < 0 && sp_streq(nt_str(nt, id, "name"), name) && late_in_body_of(nt, par, id, leaf)) return 1;
  NT_FOREACH_KIND(nt, NK_SymbolNode, id)   /* (`attr_accessor :name`, `alias name other`) */
    if (nt_str(nt, id, "value") && sp_streq(nt_str(nt, id, "value"), name) && late_in_body_of(nt, par, id, leaf)) return 1;
  return 0;
}
int cext_late_count(int extension) {
  int n = 0;
  for (int i = 0; i < n_cext_late; i++) n += cext_late[i].extension == extension;
  return n;
}
int cext_late_slot(int extension, int slot) {
  for (int i = 0; i < n_cext_late; i++) if (cext_late[i].extension == extension && cext_late[i].slot == slot) return 1;
  return 0;
}
void emit_cext_late(int extension, Buf *b) {
  buf_printf(b, "static const sp_cext_late _sp_cext_late_%d[] = {", extension);
  for (int i = 0; i < n_cext_late; i++) {
    const CextLate *l = &cext_late[i];
    if (l->extension != extension) continue;
    buf_puts(b, "{"); emit_str_literal(b, l->owner); buf_puts(b, ", "); emit_str_literal(b, l->name);
    buf_puts(b, ", "); emit_str_literal(b, l->define);
    buf_printf(b, ", %d, %d, %d}, ", l->singleton, l->arity, l->slot);
  }
  buf_puts(b, "};\n");
}
/* Does module or class header `id` of the program open the constant path `want`? */
static int header_opens(Compiler *c, int id, const char *want) {
  const NodeTable *nt = c->nt;
  const int *parent = comp_parent_map(c);
  size_t end = strlen(want);   /* what is not matched yet, read from the leaf outwards */
  for (int q = id; q >= 0; q = parent[q]) {
    if (!nt_is_class_or_mod_kind(nt_kind(nt, q))) continue;
    for (int cp = nt_ref(nt, q, "constant_path"); cp >= 0; cp = nt_ref(nt, cp, "parent")) {
      const char *leaf = nt_str(nt, cp, "name");
      size_t n = leaf ? strlen(leaf) : 0;
      if (!n || n > end || memcmp(want + end - n, leaf, n) || (n < end && (end < n + 3 || want[end - n - 1] != ':'))) return 0;
      if (n == end) end = 0;
      else end -= n + 2;
      if (nt_kind(nt, cp) == NK_ConstantReadNode) break;
      if (nt_ref(nt, cp, "parent") < 0) return end == 0;   /* (`module ::A`) */
      if (!end) return 0;
    }
    if (!end) {
      for (int up = parent[q]; up >= 0; up = parent[up])
        if (nt_is_class_or_mod_kind(nt_kind(nt, up))) return 0;
      return 1;
    }
  }
  return 0;
}
static int program_module(Compiler *c, const char *name) {
  NT_FOREACH_KIND(c->nt, NK_ModuleNode, id) if (header_opens(c, id, name)) return 1;
  return 0;
}
static int owner_module(const Compiler *c, const char *name) {
  for (int i = c->n_cext_classes - 1; i >= 0; i--)
    if (sp_streq(c->cext_classes[i].path, name)) return c->cext_classes[i].module;
  return is_builtin_module_const_name(name);
}
static void owner_open(Compiler *c, int site, Buf *b, const char *name) {
  path(c, site, name);
  buf_printf(b, "%s %s\n", owner_module(c, name) ? "module" : "class", name);
}
/* 1 for Rational, 2 for Complex, both for Numeric, 0 for another constant */
static int numeric_class_bits(const NodeTable *nt, int cp) {
  const char *cn = cp >= 0 && nt_is_const_ref_kind(nt_kind(nt, cp)) ? nt_str(nt, cp, "name") : NULL;
  return !cn ? 0 : sp_streq(cn, "Rational") ? 1 : sp_streq(cn, "Complex") ? 2 : sp_streq(cn, "Numeric") ? 3 : 0;
}
/* ...of the class that ClassNode id of the program opens: `class Numeric` in a module's or a class's body is a class of
   its own, and one of builtins/numeric.rb, which a subclass of Numeric loads, is not the program's */
static int numeric_class_opened(const NodeTable *nt, int id) {
  int cp = nt_ref(nt, id, "constant_path"), bits = numeric_class_bits(nt, cp);
  if (!bits || nt_int(nt, id, "node_bi", 0)) return 0;
  if (nt_kind(nt, cp) == NK_ConstantPathNode) return nt_ref(nt, cp, "parent") < 0 ? bits : 0;
  NT_FOREACH_KIND(nt, NK_ModuleNode, m) if (nt_subtree_contains(nt, m, id)) return 0;
  NT_FOREACH_KIND(nt, NK_ClassNode, k) if (k != id && nt_subtree_contains(nt, k, id)) return 0;
  return bits;
}
static int to_int_name(const char *s, int with_to_i) {
  return s && (sp_streq(s, "to_int") || (with_to_i && sp_streq(s, "to_i")));
}
static int class_edit_word(const char *s) {
  static const char *const w[] = { "prepend", "include", "class_eval", "module_eval", "class_exec", "module_exec", "define_method",
                                   "alias_method", "undef_method", "remove_method", "send", "__send__", "public_send", NULL };
  for (int i = 0; s && w[i]; i++) if (sp_streq(s, w[i])) return 1;
  return 0;
}
/* Is statement id of a class body `undef to_int` or `undef_method :to_int`? */
static int undefs_to_int(const NodeTable *nt, int id) {
  int n = 0; const int *av = NULL;
  if (nt_kind(nt, id) == NK_UndefNode) av = nt_arr(nt, id, "names", &n);
  else if (nt_kind(nt, id) == NK_CallNode && nt_ref(nt, id, "receiver") < 0 && nt_str(nt, id, "name") &&
           sp_streq(nt_str(nt, id, "name"), "undef_method")) av = nt_call_args(nt, id, &n);
  for (int i = 0; av && i < n; i++)
    if (nt_kind(nt, av[i]) == NK_SymbolNode && to_int_name(nt_str(nt, av[i], "value"), 0)) return 1;
  return 0;
}
/* Does the program define to_int in the body of `class Rational`, `class Complex` or `class Numeric`? Which of them do is
   told in cext_to_int_own, and which undefine it in cext_to_int_undef. What else changes the to_int of one is told in
   cext_to_int_edits: a def of to_i, which Numeric#to_int calls, a def that is no plain statement of the body, an alias,
   and a mixin or an eval where the program has a to_int or a to_i. */
static int numeric_defs_to_int(Compiler *c) {
  const NodeTable *nt = c->nt;
  int own = 0, spelled = 0, edits = 0, undef = 0;
  NT_FOREACH_KIND(nt, NK_DefNode, d) spelled |= !nt_int(nt, d, "node_bi", 0) && to_int_name(nt_str(nt, d, "name"), 1);
  NT_FOREACH_KIND(nt, NK_SymbolNode, d) spelled |= !nt_int(nt, d, "node_bi", 0) && to_int_name(nt_str(nt, d, "value"), 1);
  if (!spelled) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id)
    if (class_edit_word(nt_str(nt, id, "name"))) edits |= numeric_class_bits(nt, nt_ref(nt, id, "receiver"));
  NT_FOREACH_KIND(nt, NK_ClassNode, id) {
    int bits = numeric_class_opened(nt, id), body = nt_ref(nt, id, "body"), n = 0, cls = bits == 3 ? 4 : bits;
    if (!bits || body < 0) continue;
    const int *st = nt_arr(nt, body, "body", &n);
    for (int i = 0; i < n; i++)
      if (nt_kind(nt, st[i]) == NK_DefNode && nt_ref(nt, st[i], "receiver") < 0) {
        if (to_int_name(nt_str(nt, st[i], "name"), 0)) own |= cls;
        else if (cls != 4 && to_int_name(nt_str(nt, st[i], "name"), 1)) edits |= bits;   /* (each has a to_i before Numeric's) */
      }
      else if (undefs_to_int(nt, st[i])) undef |= cls;
      else if (nt_kind(nt, st[i]) != NK_DefNode) {
        NT_FOREACH_KIND(nt, NK_DefNode, d)
          if (to_int_name(nt_str(nt, d, "name"), 1) && nt_subtree_contains(nt, st[i], d)) edits |= bits;
        NT_FOREACH_KIND(nt, NK_SymbolNode, d)
          if (to_int_name(nt_str(nt, d, "value"), 1) && nt_subtree_contains(nt, st[i], d)) edits |= bits;
        const char *word = nt_kind(nt, st[i]) == NK_CallNode ? nt_str(nt, st[i], "name") : NULL;
        if (class_edit_word(word) && nt_ref(nt, st[i], "receiver") < 0) edits |= bits;
      }
  }
  if (own & undef) edits |= ((own & undef) & 4) ? 3 : own & undef;   /* the later of the two holds */
  c->cext_to_int_edits = edits; c->cext_to_int_own = own; c->cext_to_int_undef = undef;
  return own;
}
/* NUM2LONG and its kin send such a to_int, so it gets the stub that a send in the extension's own C has, declared after
   the first extension's header. */
static void declare_to_int_stub(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!numeric_defs_to_int(c)) return;
  int at = -1, st = -1;
  NT_FOREACH_KIND(nt, NK_StatementsNode, id) {
    int n = 0; const int *body = nt_arr(nt, id, "body", &n);
    for (int i = 0; i < n; i++) {
      const char *name = nt_kind(nt, body[i]) == NK_CallNode ? nt_str(nt, body[i], "name") : NULL;
      if (name && sp_streq(name, "__cext_extension") && (at < 0 || body[i] < at)) { at = body[i]; st = id; }
    }
  }
  if (at < 0) return;
  NodeTable *tmp = sp_parse_snippet("__cext_stub(0, \"to_int\", 0)");
  int n = 0; const int *roots = tmp ? nt_arr(tmp, nt_ref(tmp, tmp->root_id, "statements"), "body", &n) : NULL;
  int stub = n == 1 ? comp_import_subtree(c, tmp, roots[0]) : -1;
  if (tmp) nt_free(tmp);
  if (stub < 0) unsupported_feature(c, at, "cannot declare the C extension stub of to_int");
  int nb = 0; const int *body = nt_arr(nt, st, "body", &nb);
  int *grown = sp_xmalloc(sizeof(int) * (size_t)(nb + 1)), k = 0;
  for (int i = 0; i < nb; i++) { grown[k++] = body[i]; if (body[i] == at) grown[k++] = stub; }
  nt_node_set_arr(nt, st, "body", grown, k);
  free(grown);
}
/* Does Object's to_int, where desugar_builtin_reopen_methods puts the def of `class Rational`, test self for cn? */
static int object_to_int_tests(Compiler *c, const char *cn) {
  const NodeTable *nt = c->nt;
  int oc = comp_core_class(c, CORE_OBJECT), mi = oc >= 0 ? comp_method_in_class(c, oc, "to_int") : -1;
  if (mi < 0) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int n = 0; const int *av = id < c->node_cap && c->nscope[id] == mi ? nt_call_args(nt, id, &n) : NULL;
    if (n == 1 && nt_str(nt, id, "name") && sp_streq(nt_str(nt, id, "name"), "is_a?") &&
        nt_kind(nt, nt_ref(nt, id, "receiver")) == NK_SelfNode && nt_kind(nt, av[0]) == NK_ConstantReadNode &&
        sp_streq(nt_str(nt, av[0], "name"), cn)) return 1;
  }
  return 0;
}
/* How NUM2LONG and its kin convert a value of the builtin class cn (sp_cext.h), NULL for the builtin's own to_int */
static const char *numeric_to_int_route(Compiler *c, const char *cn, int bit) {
  if (c->cext_to_int_edits & bit) return "SP_CEXT_TO_INT_REFUSED";
  if ((c->cext_to_int_own & bit) && object_to_int_tests(c, cn)) return "SP_CEXT_TO_INT_SENT";
  if (c->cext_to_int_undef & bit) return "SP_CEXT_TO_INT_NONE";
  return c->cext_to_int_own & 4 ? "SP_CEXT_TO_INT_SENT" : c->cext_to_int_undef & 4 ? "SP_CEXT_TO_INT_NONE" : NULL;
}
void emit_cext_to_int_routes(Compiler *c, Buf *b) {
  const char *r = numeric_to_int_route(c, "Rational", 1), *x = numeric_to_int_route(c, "Complex", 2);
  if (r) buf_printf(b, "sp_cext_rational_to_int = %s;\n", r);
  if (x) buf_printf(b, "sp_cext_complex_to_int = %s;\n", x);
}
/* The def of a C function: method `slot` of extension ext, named after graft. Its body hands C the arguments. */
static void method_def(Buf *b, int singleton, const char *visibility, int arity, int ext, int slot) {
  if (!singleton && !sp_streq(visibility, "public")) buf_printf(b, "%s ", visibility);
  buf_printf(b, "def %s__cext_method(", singleton ? "self." : "");
  /* Fixed arguments must use ordinary arity validation; the double-underscore
   * convention exempts compiler forwarding slots from those checks. */
  if (arity < 0) buf_puts(b, "*__cext_args");
  else for (int j = 0; j < arity; j++) buf_printf(b, "%s_cext_a%d", j ? ", " : "", j);
  buf_puts(b, arity == 0 ? "&__cext_block)\n" : ", &__cext_block)\n");
  buf_printf(b, "__cext_invoke(%d, %d, self, ", ext, slot);
  if (arity < 0) buf_puts(b, "__cext_args");
  else {
    buf_puts(b, "[");
    for (int j = 0; j < arity; j++) buf_printf(b, "%s_cext_a%d", j ? ", " : "", j);
    buf_puts(b, "]");
  }
  buf_puts(b, ", __cext_block)\nend\n");
}
/* `__cext_late_method` in `Owner.module_eval do ... end` of its method: the def alone, there before the passes that read
   a class_eval, where desugar_cext_decls runs after them. Its slot follows those Init fills. */
void desugar_cext_late_decls(Compiler *c) {
  if (!c->nt->has_cext_decls) return;
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, ext = -1, used = 0;
  char tag[128] = "";
  for (int site = 0; site < n0; site++) {
    const char *name = nt_kind(nt, site) == NK_CallNode && nt_ref(nt, site, "receiver") < 0 ? nt_str(nt, site, "name") : NULL;
    if (!name || strncmp(name, "__cext_", 7)) continue;
    int ac = 0; const int *av = nt_call_args(nt, site, &ac);
    if (sp_streq(name, "__cext_extension")) {
      need(c, site, ac, 3);
      ext++;
      snprintf(tag, sizeof tag, "%s", text(c, site, av[0]));
      for (char *p = tag; *p; p++) if (!isalnum((unsigned char)*p)) *p = '_';
    } else if (sp_streq(name, "__cext_late")) {
      used = 0;
      for (int m = 0; m < ac && !used; m++) used = late_named(nt, text(c, site, av[m]));
    } else if (sp_streq(name, "__cext_late_method")) {
      need(c, site, ac, 6);
      if (ext < 0) unsupported_feature(c, site, "C extension declaration precedes its manifest header");
      const char *scope = text(c, site, av[2]);
      const int arity = (int)integer(c, site, av[4]), slot = (int)integer(c, site, av[5]);
      const int singleton = sp_streq(scope, "singleton"), private_def = sp_streq(text(c, site, av[3]), "private");
      if (arity < -2 || arity > 15 || (private_def && singleton)) unsupported_feature(c, site, "unsupported C extension arity or visibility");
      char define[256];
      snprintf(define, sizeof define, "__late_cext_%s_%d", tag, slot);
      cext_late = sp_xrealloc(cext_late, sizeof(CextLate) * (size_t)(n_cext_late + 1));
      cext_late[n_cext_late++] = (CextLate){sp_xstrdup(text(c, site, av[0])), sp_xstrdup(text(c, site, av[1])), sp_xstrdup(define),
                                            ext, singleton, arity, slot, used};
      if (!used && late_replaces(nt, cext_late[n_cext_late - 1].owner, cext_late[n_cext_late - 1].name)) {
        int eval = nt_parents(nt)[site];
        while (eval >= 0 && nt_kind(nt, eval) != NK_CallNode) eval = nt_parents(nt)[eval];
        nt_node_reset_keep_loc(nt, site, "NilNode");
        if (eval >= 0) nt_node_reset_keep_loc(nt, eval, "NilNode");
        continue;
      }
      Buf b = {0};
      method_def(&b, singleton, text(c, site, av[3]), arity, ext, slot);
      const int imported = nt->count;
      graft(c, site, &b, ext, slot, arity);
      for (int j = imported; j <= nt->count; j++) {
        const int d = j < nt->count ? j : site;
        if (nt_kind(nt, d) == NK_DefNode) nt_node_set_str(nt, d, "name", cext_late[n_cext_late - 1].name);
      }
    }
  }
  /* (the constant in front of the def's module_eval is the one C defines on: the record takes it for that class, though
     C may set constants it does not see, lr_body_const) */
  for (int id = 0; id < n0 && n_cext_late; id++) {
    const char *name = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
    int block = name && is_class_eval_family(name) ? nt_ref(nt, id, "block") : -1, n = 0;
    int body = block >= 0 ? nt_ref(nt, block, "body") : -1;
    const int *st = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
    int def = n == 1 ? st[0] : -1, ac = 0;
    if (nt_kind(nt, def) == NK_CallNode) {   /* `private def` */
      const int *av = nt_call_args(nt, def, &ac);
      def = ac == 1 ? av[0] : -1;
    }
    if (def >= 0 && nt_int(nt, def, "cext_function", -1) >= 0 && nt_ref(nt, id, "receiver") >= 0)
      nt_node_set_int(nt, nt_ref(nt, id, "receiver"), "cext_owner", 1);
  }
  if (n_cext_late) comp_grow_node_arrays(c);
}
/* Is name a function every object has as a private method: Kernel's (`Rational`, `format`), or a def at the top level of
   the program or a library (`BigDecimal`)? A call with a receiver does not name it; a send does, as rb_funcall. */
static int cext_function_name(const NodeTable *nt, const char *name) {
  if (is_kernel_module_function(name) || kernel_private_method(name)) return 1;
  int n = 0;
  const int *files = nt_nodes_of_kind(nt, NK_ProgramNode, &n);
  for (int i = 0; i < n; i++) {
    int body = nt_ref(nt, files[i], "statements"), count = 0;
    const int *st = body >= 0 ? nt_arr(nt, body, "body", &count) : NULL;
    for (int j = 0; j < count; j++)
      if (nt_kind(nt, st[j]) == NK_DefNode && nt_ref(nt, st[j], "receiver") < 0 &&
          sp_streq(nt_str(nt, st[j], "name"), name)) return 1;
  }
  return 0;
}
/* The receiver and name of a stub's call, up to its arguments: a node renamed after the parse (__cext_target) or a send */
static void stub_target(const NodeTable *nt, Buf *b, const char *key) {
  if (!cext_function_name(nt, key)) { buf_puts(b, "r.__cext_target("); return; }
  buf_puts(b, "r.__send__("); symbol(b, key); buf_puts(b, ", ");
}
/* Does Init, from site on, give a subclass of cn an allocator? */
static int subclass_allocates(Compiler *c, int site, const char *cn, int depth) {
  const NodeTable *nt = c->nt;
  for (int id = site; depth < 8 && id < nt->count; id++) {
    const char *name = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
    if (!name || !sp_streq(name, "__cext_class")) continue;
    int n = 0; const int *av = nt_call_args(nt, id, &n);
    if (n < 2 || !sp_streq(nt_str(nt, av[1], "content"), cn)) continue;
    const char *sub = nt_str(nt, av[0], "content");
    for (int a = id; a < nt->count; a++) {
      const char *an = nt_kind(nt, a) == NK_CallNode ? nt_str(nt, a, "name") : NULL;
      if (!an || !sp_streq(an, "__cext_allocator")) continue;
      int m = 0; const int *aa = nt_call_args(nt, a, &m);
      if (m > 0 && sp_streq(nt_str(nt, aa[0], "content"), sub)) return 1;
    }
    if (subclass_allocates(c, id, sub, depth + 1)) return 1;
  }
  return 0;
}
void desugar_cext_decls(Compiler *c) {
  if (!c->nt->has_cext_decls) return;
  declare_to_int_stub(c);
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, ext = -1;
  for (int site = 0; site < n0; site++) {
    if (nt_kind(nt, site) != NK_CallNode || nt_ref(nt, site, "receiver") >= 0) continue;
    const char *name0 = nt_str(nt, site, "name");
    if (!name0 || strncmp(name0, "__cext_", 7) || nt_int(nt, site, "cext_synthetic", 0)) continue;   /* (one in a late method's def) */
    char *name = sp_xstrdup(name0);
    int an = nt_ref(nt, site, "arguments"), ac = 0;
    const int *av0 = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
    int *av = sp_xmalloc(sizeof(int) * (size_t)(ac + 1));
    if (ac) memcpy(av, av0, sizeof(int) * (size_t)ac);
    Buf b = {0}; int slot = -1, arity = 0;
    if (sp_streq(name, "__cext_extension")) {
      need(c, site, ac, 3);
      const char *en = text(c, site, av[0]), *init = text(c, site, av[1]);
      if (integer(c, site, av[2]) != 1) unsupported_feature(c, site, "unsupported C extension manifest version");
      if (strncmp(init, "Init_", 5)) unsupported_feature(c, site, "invalid C extension initializer");
      for (const char *p = init; *p; p++)
        if (!isalnum((unsigned char)*p) && *p != '_') unsupported_feature(c, site, "invalid C extension initializer");
      for (int q = 0; q < c->n_cext_extensions; q++)
        if (sp_streq(c->cext_extensions[q].name, en) || sp_streq(c->cext_extensions[q].init, init))
          unsupported_feature(c, site, "two C extensions of one name or with one initializer");
      ext = c->n_cext_extensions++;
      c->cext_extensions = sp_xrealloc(c->cext_extensions, sizeof(CextExtension) * (size_t)c->n_cext_extensions);
      c->cext_extensions[ext] = (CextExtension){sp_xstrdup(en), sp_xstrdup(init), 0, 0};
      buf_printf(&b, "__cext_init(%d)", ext);
    } else {
      if (ext < 0) unsupported_feature(c, site, "C extension declaration precedes its manifest header");
      if (sp_streq(name, "__cext_reference")) {
        need(c, site, ac, 1);
        const char *cn=text(c,site,av[0]);path(c,site,cn);
        int q=c->n_cext_classes++;
        c->cext_classes=sp_xrealloc(c->cext_classes,sizeof(CextClass)*(size_t)c->n_cext_classes);
        c->cext_classes[q]=(CextClass){sp_xstrdup(cn),program_module(c,cn),-1,-1,site};
        buf_printf(&b,"%s\n",cn);
      } else if (sp_streq(name, "__cext_constant_names")) {
        /* C's strings that may name a constant: a const_get of a computed name reads the builtins the program writes
           (cg_builtin_name_written), and these count as written */
        buf_puts(&b, "nil");
        for (int m = 0; m < ac; m++) {
          char segs[256]; snprintf(segs, sizeof segs, "%s", text(c, site, av[m]));
          for (char *s = segs, *next; s; s = next) {
            if ((next = strstr(s, "::"))) { *next = 0; next += 2; }
            if (!is_builtin_toplevel_const(s) || cext_names_constant(s)) continue;
            cext_const_names = sp_xrealloc(cext_const_names, sizeof(char *) * (size_t)(n_cext_const_names + 1));
            cext_const_names[n_cext_const_names++] = sp_xstrdup(s);
          }
        }
      } else if (sp_streq(name, "__cext_class") || sp_streq(name, "__cext_module")) {
        int mod = sp_streq(name, "__cext_module"); need(c, site, ac, mod ? 1 : 2);
        const char *cn = text(c, site, av[0]); path(c, site, cn);
        const char *parent = mod ? NULL : text(c, site, av[1]); if (parent) path(c, site, parent);
        int q = c->n_cext_classes++;
        c->cext_classes = sp_xrealloc(c->cext_classes, sizeof(CextClass) * (size_t)c->n_cext_classes);
        c->cext_classes[q] = (CextClass){sp_xstrdup(cn), mod, ext, -1, site};
        const int io_subclass = parent && io_family_name(parent);
        buf_printf(&b, "%s %s", mod ? "module" : "class", cn);
        if (parent) buf_printf(&b, " < %s", parent);
        buf_puts(&b, "\n");
        if (io_subclass) {
          /* the runtime has no IO of another class: the class stands, with what C defines on it, and what would make an
             instance raises (unicorn's Waiter, raindrops' InetDiagSocket) */
          static const char *const makers[] = { "new", "allocate", "open", "for_fd", "popen", "pipe", "pair", "socketpair", NULL };
          for (int m = 0; makers[m]; m++)
            buf_printf(&b, "def self.%s(*)\nraise NotImplementedError, \"%s.%s: a C extension's subclass of %s has no instances yet\"\nend\n",
                       makers[m], cn, makers[m], parent);
        }
        buf_puts(&b, "end\n");
      } else if (sp_streq(name, "__cext_struct")) {
        if (ac < 3) need(c, site, ac, 3);
        const char *cn = text(c, site, av[0]), *anonymous = text(c, site, av[1]);
        path(c, site, cn); path(c, site, anonymous);
        int q = c->n_cext_classes++;
        c->cext_classes = sp_xrealloc(c->cext_classes, sizeof(CextClass) * (size_t)c->n_cext_classes);
        c->cext_classes[q] = (CextClass){sp_xstrdup(cn), 0, ext, -1, site, sp_xstrdup(anonymous)};
        buf_printf(&b, "%s = Struct.new(", cn);
        for (int m = 3; m < ac; m++) {
          if (m > 3) buf_puts(&b, ", ");
          symbol(&b, text(c, site, av[m]));
        }
        buf_puts(&b, ")\n");
        /* the bridge keeps the value of the constant Init bound it to, which this line defines */
        if (boolean(c, site, av[2])) {
          const char *key = strrchr(cn, ':');
          name_add(&c->cext_extensions[ext].constant_names, &c->cext_extensions[ext].constants, key ? key + 1 : cn);
        }
      } else if (sp_streq(name, "__cext_late")) {
        buf_puts(&b, "nil");
      } else if (sp_streq(name, "__cext_method")) {
        need(c, site, ac, 6);
        const char *cn = text(c, site, av[0]); (void)text(c, site, av[1]);
        const char *scope = text(c, site, av[2]), *vis = text(c, site, av[3]);
        arity = (int)integer(c, site, av[4]); slot = (int)integer(c, site, av[5]);
        if (arity < -2 || arity > 15 || slot != c->cext_extensions[ext].slots)
          unsupported_feature(c, site, "unsupported C extension arity or registration order");
        name_add(&c->cext_extensions[ext].slot_names, &c->cext_extensions[ext].slots, text(c, site, av[1]));
        if (!sp_streq(scope, "instance") && !sp_streq(scope, "singleton")) unsupported_feature(c, site, "invalid C extension method scope");
        int prot = sp_streq(vis, "protected") && sp_streq(scope, "instance");
        if (!sp_streq(vis, "private") && !sp_streq(vis, "public") && !prot) unsupported_feature(c, site, "invalid C extension visibility");
        owner_open(c, site, &b, cn);
        method_def(&b, sp_streq(scope, "singleton"), vis, arity, ext, slot);
        if (sp_streq(vis, "private") && sp_streq(scope, "singleton")) {
          buf_puts(&b, "private_class_method "); symbol(&b, text(c, site, av[1])); buf_puts(&b, "\n");
        }
        buf_puts(&b, "end\n");
      } else if (sp_streq(name, "__cext_allocator")) {
        need(c, site, ac, 2); const char *cn = text(c, site, av[0]);
        int alloc = (int)integer(c, site, av[1]);
        if (alloc != c->cext_extensions[ext].slots) unsupported_feature(c, site, "invalid C extension allocator registration order");
        name_add(&c->cext_extensions[ext].slot_names, &c->cext_extensions[ext].slots, NULL);
        int found = 0;
        for (int q = 0; q < c->n_cext_classes; q++) if (sp_streq(c->cext_classes[q].path, cn)) {
          c->cext_classes[q].allocator = alloc; c->cext_classes[q].extension = ext; found = 1;
        }
        if (!found) unsupported_feature(c, site, "C extension allocator needs a manifest class");
        buf_puts(&b, "nil");
      } else if (sp_streq(name, "__cext_undef_allocator")) {
        /* No allocator: instances come only from TypedData_Make_Struct /
         * TypedData_Wrap_Struct in C, and Ruby's new and allocate raise as
         * CRuby's do for a class whose allocator is undefined. */
        need(c, site, ac, 1); const char *cn = text(c, site, av[0]);
        int found = 0;
        for (int q = 0; q < c->n_cext_classes; q++) if (sp_streq(c->cext_classes[q].path, cn) && !c->cext_classes[q].module) {
          c->cext_classes[q].allocator = -2; c->cext_classes[q].extension = ext; found = 1;
        }
        if (!found) unsupported_feature(c, site, "C extension allocator needs a manifest class");
        /* (Numo::DFloat < Numo::NArray has one: it would inherit these, and sp_cext_allocate raises for cn alone) */
        if (subclass_allocates(c, site, cn, 0)) buf_puts(&b, "nil");
        else {
          owner_open(c, site, &b, cn);
          buf_printf(&b, "def self.allocate\nraise TypeError, \"allocator undefined for %s\"\nend\n"
                         "def self.new(*)\nraise TypeError, \"allocator undefined for %s\"\nend\n"
                         "def dup\nraise TypeError, \"allocator undefined for %s\"\nend\n"
                         "def clone(freeze: nil)\nraise TypeError, \"allocator undefined for %s\"\nend\nend\n", cn, cn, cn, cn);
        }
      } else if (sp_streq(name, "__cext_data_class")) {
        /* A class of the extension with no word about its allocator, where the extension wraps data: the layout, and
         * Ruby's own allocation. (rb_define_class("Range", ...) reopens the builtin class, whose layout is its own.) */
        need(c, site, ac, 1); const char *cn = text(c, site, av[0]);
        int found = builtin_class_id(cn) != 0;
        for (int q = 0; !found && q < c->n_cext_classes; q++) if (sp_streq(c->cext_classes[q].path, cn) && !c->cext_classes[q].module) {
          c->cext_classes[q].allocator = -3; c->cext_classes[q].extension = ext; found = 1;
        }
        if (!found) unsupported_feature(c, site, "C extension data layout needs a manifest class");
        buf_puts(&b, "nil");
      } else if (sp_streq(name, "__cext_undef_method")) {
        /* initialize / initialize_copy of a class without an allocator: new,
         * allocate, dup and clone raise before either could run, so their
         * absence is not observable. */
        need(c, site, ac, 2);
        const char *cn = text(c, site, av[0]), *mn = text(c, site, av[1]);
        int undefined_allocator = 0;
        for (int q = 0; q < c->n_cext_classes; q++)
          if (sp_streq(c->cext_classes[q].path, cn) && c->cext_classes[q].allocator == -2)
            undefined_allocator = !subclass_allocates(c, site, cn, 0);
        if (undefined_allocator && (sp_streq(mn, "initialize") || sp_streq(mn, "initialize_copy"))) buf_puts(&b, "nil");
        else {
          owner_open(c, site, &b, cn);
          buf_puts(&b, "undef "); symbol(&b, mn); buf_puts(&b, "\nend\n");
        }
      } else if (sp_streq(name, "__cext_singleton_undef_method")) {
        need(c, site, ac, 2); owner_open(c, site, &b, text(c, site, av[0]));
        buf_puts(&b, "class << self\nundef "); symbol(&b, text(c, site, av[1])); buf_puts(&b, "\nend\nend\n");
      } else if (sp_streq(name, "__cext_singleton_alias")) {
        need(c, site, ac, 3); owner_open(c, site, &b, text(c, site, av[0]));
        buf_puts(&b, "class << self\nalias_method "); symbol(&b, text(c, site, av[1])); buf_puts(&b, ", "); symbol(&b, text(c, site, av[2]));
        buf_puts(&b, "\nend\nend\n");
      } else if (sp_streq(name, "__cext_alias")) {
        need(c, site, ac, 3); owner_open(c, site, &b, text(c, site, av[0]));
        buf_puts(&b, "alias_method "); symbol(&b, text(c, site, av[1])); buf_puts(&b, ", "); symbol(&b, text(c, site, av[2])); buf_puts(&b, "\nend\n");
      } else if (sp_streq(name, "__cext_attribute") || sp_streq(name, "__cext_singleton_attribute")) {
        const int own = sp_streq(name, "__cext_singleton_attribute");
        need(c, site, ac, 4); owner_open(c, site, &b, text(c, site, av[0]));
        if (own) buf_puts(&b, "class << self\n");
        int r = boolean(c, site, av[2]), w = boolean(c, site, av[3]);
        if (r || w) { buf_printf(&b, "attr_%s ", r && w ? "accessor" : r ? "reader" : "writer"); symbol(&b, text(c, site, av[1])); }
        buf_puts(&b, own ? "\nend\nend\n" : "\nend\n");
      } else if (sp_streq(name, "__cext_include") || sp_streq(name, "__cext_extend") || sp_streq(name, "__cext_prepend")) {
        need(c, site, ac, 2); owner_open(c, site, &b, text(c, site, av[0]));
        const char *mod = text(c, site, av[1]); path(c, site, mod);
        buf_printf(&b, "%s %s\nend\n", name + 7, mod);
      } else if (sp_streq(name, "__cext_ivar") || sp_streq(name, "__cext_eval") || sp_streq(name, "__cext_constant_reads")) {
        need(c, site, ac, sp_streq(name, "__cext_constant_reads") ? 0 : 1);
        buf_puts(&b, "nil");
      } else if (sp_streq(name, "__cext_method_names")) {
        need(c, site, ac, 0);
        c->cext_extensions[ext].asks_name = 1;
        buf_puts(&b, "nil");
      } else if (sp_streq(name, "__cext_class_value")) {
        need(c, site, ac, 1);
        const char *cn = text(c, site, av[0]);
        int seen = 0;
        for (int k = 0; k < n_class_values; k++) seen |= sp_streq(class_values[k], cn);
        if (!seen) {
          class_values = ffi_grow(class_values, n_class_values, &c_class_values, 16, sizeof *class_values);
          class_values[n_class_values++] = sp_xstrdup(cn);
        }
        buf_puts(&b, "nil");
      } else if (sp_streq(name, "__cext_link")) {
        /* A bundled package's extension, built by make (packages/<pkg>/
           build/cext): the archive to link, relative to the declaration
           file, and the libraries it needs (`;`-separated). The driver takes
           the `_mt` variant of the archive for a threaded program. */
        need(c, site, ac, 2);
        const char *archive = text(c, site, av[0]), *libs = text(c, site, av[1]);
        const char *file = nt_file_path(nt, (int)nt_int(nt, site, "node_file", -1));
        /* root-relative, as native_obj's paths are (the driver resolves them
           beside lib/, RUN_ONE_TEST from the tree's root): from the file's
           last "packages/" on, with the archive's `..` folded */
        const char *pk = NULL;
        for (const char *q = file; q && (q = strstr(q, "/packages/")); q++) pk = q + 1;
        char path[2048];
        if (archive[0] == '/' || !pk) snprintf(path, sizeof path, "%s", archive);
        else {
          const char *slash = strrchr(pk, '/');
          snprintf(path, sizeof path, "%.*s/%s", (int)(slash - pk), pk, archive);
          /* fold each "seg/../" */
          for (char *dd; (dd = strstr(path, "/../")); ) {
            char *seg = dd;
            while (seg > path && seg[-1] != '/') seg--;
            memmove(seg, dd + 4, strlen(dd + 4) + 1);
          }
        }
        int seen = 0;
        for (int k = 0; k < c->n_native_objs; k++) if (sp_streq(c->native_objs[k].path, path)) seen = 1;
        if (!seen) {
          c->native_objs = ffi_grow(c->native_objs, c->n_native_objs, &c->c_native_objs, 8, sizeof(NativeObj));
          int oi = c->n_native_objs++;
          c->native_objs[oi].mod = sp_xstrdup("cext");
          c->native_objs[oi].path = sp_xstrdup(path);
          c->native_objs[oi].feat = sp_xstrdup("");
        }
        if (libs[0]) {
          int li = -1;
          for (int k = 0; k < c->n_ffi_libs; k++) if (sp_streq(c->ffi_libs[k].mod, "cext")) li = k;
          if (li < 0) {
            c->ffi_libs = ffi_grow(c->ffi_libs, c->n_ffi_libs, &c->c_ffi_libs, 8, sizeof(FfiLib));
            c->ffi_libs[c->n_ffi_libs].mod = sp_xstrdup("cext");
            c->ffi_libs[c->n_ffi_libs].names = sp_xstrdup(libs);
            c->n_ffi_libs++;
          }
          else ffi_semi_append(&c->ffi_libs[li].names, libs);
        }
        buf_puts(&b, "nil");
      } else if (sp_streq(name, "__cext_stub")) {
        need(c, site, ac == 4 ? 3 : ac, 3);
        /* CEXT_BLOCK beside the kind: the send hands on a block. The plain send
         * is a stub of its own, as few builtins take one. */
        int kind = (int)integer(c, site, av[0]), argc = (int)integer(c, site, av[2]), takes_block = (kind & CEXT_BLOCK) != 0;
        const char *key = text(c, site, av[1]);
        kind &= ~CEXT_BLOCK;
        if (kind == CEXT_IVAR_SET_ID) c->cext_sets_named = 1;
        /* (the code of a CEXT_CODE stub where it is not the key itself: the recorder's ARITY) */
        const char *code = ac > 3 && kind == CEXT_CODE ? text(c, site, av[3]) : key;
        const int named = cext_stub_named(kind), fixed = cext_stub_argc(kind);
        if (kind < 0 || kind > CEXT_CONST_DEFINED || argc < 0 || (fixed >= 0 && argc != fixed) ||
            (takes_block && kind != CEXT_SEND && kind != CEXT_SEND_ID && kind != CEXT_SPREAD && kind != CEXT_SPREAD_ID))
          unsupported_feature(c, site, "invalid C extension dispatch stub");
        int idx = c->n_cext_stubs++;
        c->cext_stubs = sp_xrealloc(c->cext_stubs, sizeof(CextStub) * (size_t)c->n_cext_stubs);
        c->cext_stubs[idx] = (CextStub){sp_xstrdup(key), kind, argc, takes_block, site};
        buf_printf(&b, "def __cext_dispatch_%d(r", idx);
        if (named) buf_puts(&b, ", name");
        const int spread_kw = kind == CEXT_SEND_KW && !argc;
        for (int j = 0; j < (spread_kw ? 2 : argc); j++) buf_printf(&b, ", a%d", j);
        /* an `initialize` of the program is compiled to return nothing: sent
         * for its effect, as rb_obj_call_init asks for it, it answers nil */
        const int effect = sp_streq(key, "initialize") && (kind == CEXT_SEND || kind == CEXT_SEND_KW || kind == CEXT_SPREAD);
        buf_puts(&b, takes_block ? ", &block)\n__cext_box(block)\n" : ")\n");
        if (!effect) buf_puts(&b, "__cext_box(");
        const char *const blk = takes_block ? ", &block" : "";
        if (kind == CEXT_ALLOCATE) {
          /* A blank instance, with no arguments or forwarded block. */
          buf_puts(&b, "r.allocate");
        } else if (kind == CEXT_SEND_ID) {
          /* An ID the extension computed from a Symbol: sent as Ruby sends a
           * computed name, over the methods the program defines. */
          buf_puts(&b, "r.__send__(name");
          for (int j = 0; j < argc; j++) buf_printf(&b, ", a%d", j);
          buf_printf(&b, "%s)", blk);
        } else if (kind == CEXT_SEND_KW) {
          stub_target(nt, &b, key);
          for (int j = 0; j < argc - 1; j++) buf_printf(&b, "a%d, ", j);
          if (spread_kw) buf_puts(&b, "*a0, **a1)");
          else buf_printf(&b, "**a%d)", argc - 1);
        } else if (kind == CEXT_SEND) {
          stub_target(nt, &b, key);
          for (int j = 0; j < argc; j++) buf_printf(&b, "%sa%d", j ? ", " : "", j);
          buf_printf(&b, "%s)", takes_block && !argc ? "&block" : blk);
        } else if (kind == CEXT_SPREAD) {
          /* a spread send: the arguments as one Array (rb_apply, and a
           * rb_funcallv whose count the extension computes) */
          stub_target(nt, &b, key); buf_printf(&b, "*a0%s)", blk);
        } else if (kind == CEXT_SPREAD_ID) {
          /* ...of a name the extension computed as well */
          buf_printf(&b, "r.__send__(name, *a0%s)", blk);
        } else if (kind == CEXT_IVAR_GET || kind == CEXT_IVAR_SET) {
          buf_printf(&b, "r.instance_variable_%s(", kind == CEXT_IVAR_GET ? "get" : "set"); symbol(&b, key);
          buf_puts(&b, kind == CEXT_IVAR_GET ? ")" : ", a0)");
        } else if (kind == CEXT_CONST_GET) {
          path(c, site, key); buf_printf(&b, "r.const_get("); symbol(&b, key); buf_puts(&b, ")");
        } else if (kind == CEXT_IVAR_GET_ID) buf_puts(&b, "r.instance_variable_get(name)");
        else if (kind == CEXT_IVAR_SET_ID) buf_puts(&b, "r.instance_variable_set(name, a0)");
        else if (kind == CEXT_IVAR_DEFINED) buf_puts(&b, "r.instance_variable_defined?(name)");
        else if (kind == CEXT_CONST_GET_ID) buf_puts(&b, "r.const_get(name)");
        else if (kind == CEXT_CONST_DEFINED) buf_puts(&b, "r.const_defined?(name)");
        else if (!strncmp(key, "__late_cext_", 12) && !late_used(key))
          buf_puts(&b, "begin\nraise NotImplementedError, \"C extension method definitions the program does not name\"\nr\nend");
        else buf_printf(&b, "begin\n%s\nend", code);   /* CEXT_EVAL, and CEXT_CODE over r and a0... */
        buf_puts(&b, effect ? "\n__cext_box(nil)\nend\n" : ")\nend\n");
      } else if (sp_streq(name, "__cext_literal_id")) {
        need(c, site, ac, 1); symbol(&b, text(c, site, av[0]));
      } else if (sp_streq(name, "__cext_funcall_arity")) {
        need(c, site, ac, 1); (void)integer(c, site, av[0]); buf_puts(&b, "nil");
      } else if (sp_streq(name, "__cext_constant")) {
        need(c, site, ac, 6);
        const char *cn = text(c, site, av[0]), *key = text(c, site, av[1]);
        path(c, site, cn); path(c, site, key);
        if (strstr(key, "::")) unsupported_feature(c, site, "C extension constant key must be a single name");
        int idx = c->cext_extensions[ext].constants;
        name_add(&c->cext_extensions[ext].constant_names, &c->cext_extensions[ext].constants, key);
        if (!sp_streq(cn, "Object")) owner_open(c, site, &b, cn);
        /* (END and BEGIN are words of the grammar where an assignment starts: written after it, below) */
        const char *word = sp_streq(key, "END") || sp_streq(key, "BEGIN") ? "Cext_constant" : key;
        buf_printf(&b, "%s = __cext_constant_value(%d, %d)\n", word, ext, idx);
        if (!sp_streq(cn, "Object")) buf_puts(&b, "end\n");
      } else unsupported_feature(c, site, "unknown C extension declaration");
    }
    int imported = nt->count;
    graft(c, site, &b, ext, slot, arity);
    if (sp_streq(name, "__cext_class")) nt_node_set_int(nt, site, "cext_class", 1);
    if (sp_streq(name, "__cext_stub")) {
      nt_node_set_int(nt, site, "cext_extension", ext + 1);
      nt_node_set_int(nt, site, "cext_stub", c->n_cext_stubs);
      CextStub *stub = &c->cext_stubs[c->n_cext_stubs - 1];
      for (int j = imported; j < nt->count; j++) if (nt_kind(nt, j) == NK_CallNode &&
          nt_str(nt, j, "name") && sp_streq(nt_str(nt, j, "name"), "__cext_target")) {
        nt_node_set_str(nt, j, "name", stub->key);
        /* CRuby's rb_funcall is a function call (CALL_FCALL): it reaches a private method */
        nt_set_ignore_visibility(nt, j, 1);
      }
      for (int j = imported; j < nt->count; j++) if (nt_kind(nt, j) == NK_DefNode) {
        nt_node_set_int(nt, j, "cext_extension", ext + 1);
        nt_node_set_int(nt, j, "cext_stub", c->n_cext_stubs);
      }
    }
    if (sp_streq(name, "__cext_constant"))
      for (int j = imported; j < nt->count; j++)
        if (nt_kind(nt, j) == NK_ConstantWriteNode) nt_node_set_str(nt, j, "name", text(c, site, av[1]));
    if (slot >= 0) {
      const char *mn = text(c, site, av[1]);
      for (int j = imported; j < nt->count; j++)
        if (nt_kind(nt, j) == NK_DefNode) nt_node_set_str(nt, j, "name", mn);
    }
    free(av); free(name);
  }
  if (c->n_cext_extensions) comp_grow_node_arrays(c);
}
int cext_scope(const Compiler *c, int mi) {
  return c->n_cext_extensions && mi >= 0 && mi < c->nscopes && c->scopes[mi].def_node >= 0 &&
    nt_int(c->nt, c->scopes[mi].def_node, "cext_extension", 0) != 0;
}
/* Is call id in a stub C calls Ruby through? */
int cext_stub_call(Compiler *c, int id) {
  const Scope *s = c->n_cext_stubs ? comp_scope_of(c, id) : NULL;
  return s && s->def_node >= 0 && nt_int(c->nt, s->def_node, "cext_stub", 0) != 0;
}
/* The stub of a C method of fixed arity. Its body is the call and nothing
   else, and the call roots the arguments and the block for itself
   (emit_cext_call), so the stub's frame does not. */
int cext_fixed_call(const Compiler *c, int mi) {
  return cext_scope(c, mi) && nt_int(c->nt, c->scopes[mi].def_node, "cext_function", -1) >= 0 &&
    nt_int(c->nt, c->scopes[mi].def_node, "cext_arity", -1) >= 0;
}
static int constant_owned_in_chain(Compiler *c, int owner, const char *key) {
  if (owner == CG_NONE) return 0;
  if (const_owned_by_class(c, owner, key)) return 1;
  for (int cid = owner, n = 0; cid >= 0 && n < c->nclasses; n++, cid = c->classes[cid].parent)
    if (const_owned_by_class(c, cid, key)) return 1;
  return const_owned_by_class(c, comp_core_class(c, CORE_OBJECT), key);
}
static void builtin_constant_read(Compiler *c, int call, int mi) {
  NodeTable *nt = (NodeTable *)c->nt;
  int ac; const int *av = nt_call_args(nt, call, &ac);
  if (ac != 1 || nt_kind(nt, av[0]) != NK_SymbolNode) return;
  const char *key = nt_str(nt, av[0], "value");
  int recv = nt_ref(nt, call, "receiver");
  int owner = const_get_recv_class(c, call, recv);
  /* the receiver's spelling for the builtin test below: a class's name, or a
     constant receiver's own (Object not reopened, a builtin module) */
  const char *oname = owner >= 0 ? c->classes[owner].name : owner != CG_NONE ? nt_str(nt, recv, "name") : NULL;
  int value = -1;
  int cls;
  const char *source = const_get_resolve(c, owner, key, &cls);
  if (source && !constant_owned_in_chain(c, owner, key)) {
    nt_node_set_int(nt, call, "cext_const_missing", 1); return;
  }
  if (source) {
    value = nt_new_node(nt, "ConstantReadNode"); nt_node_set_str(nt, value, "name", source);
  } else if (cls >= 0 && !sp_streq(class_ruby_name(c, cls), key)) {
    return;   /* (a class of the program's own under the name of a builtin one, Trilogy::EOFError) */
  } else if (
      (builtin_class_id(key) || is_builtin_module_const_name(key) || is_builtin_exception_name(key))) {
    value = nt_new_node(nt, "ConstantReadNode"); nt_node_set_str(nt, value, "name", key);
  } else if (oname && (builtin_class_id(oname) || is_builtin_module_const_name(oname))) {
    value = nt_new_node(nt, "ConstantPathNode"); nt_node_set_str(nt, value, "name", key);
    nt_node_set_ref(nt, value, "parent", recv);
    comp_grow_node_arrays(c); c->nscope[value] = mi;
    if (!infer_cext_builtin_constant(c, value)) value = -1;
  }
  if (value >= 0) {
    comp_grow_node_arrays(c); c->nscope[value] = mi;
    nt_node_set_int(nt, call, "cext_const_node", value + 1);
  }
}
void cext_resolve_constant(Compiler *c, int call) {
  if (nt_int(c->nt, call, "cext_const_node", 0)) return;
  int ac; const int *av = nt_call_args(c->nt, call, &ac);
  if (ac != 1 || nt_kind(c->nt, av[0]) != NK_SymbolNode) return;
  const char *key = nt_str(c->nt, av[0], "value");
  int recv = nt_ref(c->nt, call, "receiver");
  int cls;
  if (!const_get_resolve(c, const_get_recv_class(c, call, recv), key, &cls)) return;
  Scope *scope = comp_scope_of(c, call);
  if (scope) builtin_constant_read(c, call, (int)(scope - c->scopes));
}
/* `r == Outer` for the builtin class or module `name` that is Outer::key */
static void nested_constant_arm(Buf *body, const char *name, const char *key, const char *const *listed) {
  const char *leaf = strrchr(name, ':');
  if (!leaf || !sp_streq(leaf + 1, key)) return;
  char *outer = sp_xstrdup(name);
  outer[leaf - name - 1] = '\0';
  int done = 0;
  for (int i = 0; listed[i]; i++) done |= sp_streq(listed[i], outer);
  if (!done && builtin_class_known(outer)) {
    buf_printf(body, "elsif r == %s\n__cext_box(%s.const_get(", outer, outer);
    symbol(body, key); buf_puts(body, "))\n");
  }
  free(outer);
}
/* `CN.const_get(:KEY)`, or for a name C computes (a constant receiver has an arm for each constant it reaches,
   desugar_dynamic_const_get_arms) `CN.const_get(name)` and the tests of rb_const_defined and rb_const_defined_at */
static void constant_stub_read(Buf *b, const CextStub *stub, const char *cn) {
  if (stub->kind == CEXT_CONST_GET) { buf_printf(b, "__cext_box(%s.const_get(", cn); symbol(b, stub->key); buf_puts(b, "))\n"); }
  else if (stub->kind == CEXT_CONST_GET_ID) buf_printf(b, "__cext_box(%s.const_get(name))\n", cn);
  else if (sp_streq(cn, "Object")) buf_puts(b, "__cext_box(Object.const_defined?(name))\n");
  /* (its constants are the runtime's, which `constants` does not list) */
  else if (sp_streq(cn, "Encoding")) buf_puts(b, "__cext_box(Encoding.const_defined?(name) && (a0 || !Object.const_defined?(name)))\n");
  else buf_printf(b, "__cext_box(a0 ? %s.const_defined?(name) : %s.constants(false).include?(name))\n", cn, cn);
}
/* The stubs of rb_cvar_get, rb_cvar_defined and rb_cvar_set: the class variables of a class the run time gives are asked
   of each class of the program that has one. */
static int cvar_stub_p(const CextStub *stub) {
  return stub->kind == CEXT_SEND && !stub->block &&
         ((stub->argc == 1 && (sp_streq(stub->key, "class_variable_get") || sp_streq(stub->key, "class_variable_defined?"))) ||
          (stub->argc == 2 && sp_streq(stub->key, "class_variable_set")));
}
static int class_sees_cvars_of(const Compiler *c, int k, int owner) {
  for (int p = k; p >= 0; p = c->classes[p].parent) {
    if (p == owner) return 1;
    for (int i = 0; i < c->classes[p].nincluded_mods; i++) if (c->classes[p].included_mods[i] == owner) return 1;
  }
  return 0;
}
static void cvar_stub_body(Compiler *c, Buf *b, const CextStub *stub) {
  static const NodeKind writes[] = {NK_ClassVariableWriteNode, NK_ClassVariableOrWriteNode, NK_ClassVariableTargetNode};
  const int set = stub->argc == 2;
  buf_printf(b, "def __cext_constant_stub(r, a0%s)\n", set ? ", a1" : "");
  /* the names the program writes and the class of each write: the class variables themselves are found by the inference */
  int n = 0, cap = 0, *owners = NULL;
  const char **names = NULL;
  for (int w = 0; w < 3; w++) NT_FOREACH_KIND(c->nt, writes[w], id) {
    const char *name = nt_str(c->nt, id, "name");
    int owner = holder_cvar_class_in_body(c, id), q = 0;
    if (owner < 0 && holder_cbody(c, id) >= 0) owner = holder_cvar_class(c, id, holder_cbody(c, id));   /* (under an if) */
    while (q < n && !(owners[q] == owner && sp_streq(names[q], name))) q++;
    if (owner < 0 || !name || q < n) continue;
    if (n == cap) {
      cap = cap ? 2 * cap : 16;
      names = sp_xrealloc(names, sizeof *names * (size_t)cap); owners = sp_xrealloc(owners, sizeof *owners * (size_t)cap);
    }
    names[n] = name; owners[n++] = owner;
  }
  for (int k = 0; k < c->nclasses; k++) {
    const char *cn = class_ruby_name(c, k);
    int seen = 0;
    for (int i = 0; cn && i < n; i++) {
      if (!class_sees_cvars_of(c, k, owners[i])) continue;
      if (!seen++) buf_printf(b, "if r == __cext_class_key(\"%s\")\n", cn);
      if (set) buf_printf(b, "return __cext_box(%s.class_variable_set(:%s, a1)) if a0 == :%s\n", cn, names[i], names[i]);
    }
    if (seen && !set) buf_printf(b, "return __cext_box(%s.%s(a0))\n", cn, stub->key);
    if (seen) buf_puts(b, "end\n");
  }
  free(names); free(owners);
  if (sp_streq(stub->key, "class_variable_defined?")) buf_puts(b, "__cext_box(false)");
  else if (set) buf_puts(b, "raise NotImplementedError, \"#{r} has no class variable #{a0} in the program's text\"\n__cext_box(nil)");
  else buf_puts(b, "raise NameError, \"uninitialized class variable #{a0} in #{r}\"\n__cext_box(nil)");
  buf_puts(b, "\nend");
}
/* The builtin class or module that path names a constant of (Encoding, for Encoding::UTF_8) */
static int value_constant_of(const char *path, char *of, size_t size) {
  const size_t n = strcspn(path, ":");
  if (!path[n] || strchr(path + n + 2, ':') || n >= size) return 0;
  memcpy(of, path, n); of[n] = 0;
  return is_builtin_toplevel_const(of);
}
static void constant_stub_body(Compiler *c, Buf *b, const CextStub *stub) {
  const int literal = stub->kind == CEXT_CONST_GET;
  buf_printf(b, "def __cext_constant_stub(r%s%s)\n", literal ? "" : ", name", stub->kind == CEXT_CONST_DEFINED ? ", a0" : "");
  int opened = 0;
  for (int k = 0; k < c->nclasses; k++) {
    const char *cn = class_ruby_name(c, k);
    if (!cn) continue;
    buf_printf(b, "%s r == __cext_class_key(\"%s\")\n", opened++ ? "elsif" : "if", cn);
    constant_stub_read(b, stub, cn);
  }
  static const char *const core[] = {"Object", "BasicObject", "Class", "Module", "String", "Array", "Hash", "Integer", "Float", "IO", "File",
    "Process", "Math", "Encoding", "Enumerator", "Errno", "Thread", NULL};
  for (int i = 0; core[i]; i++) {
    buf_printf(b, "%s r == %s\n", opened++ ? "elsif" : "if", core[i]);
    constant_stub_read(b, stub, core[i]);
  }
  for (int i = 0; i < c->n_cext_stubs; i++) {
    const char *cn = c->cext_stubs[i].key;
    if (c->cext_stubs[i].kind != CEXT_CONST_GET || (!builtin_class_id(cn) && !is_builtin_module_const_name(cn))) continue;
    buf_printf(b, "elsif r == %s\n", cn);
    constant_stub_read(b, stub, cn);
  }
  /* (a builtin whose constant Init reads: Encoding::UTF_8) */
  for (int i = 0; i < c->n_cext_classes; i++) {
    const CextClass *cc = &c->cext_classes[i];
    char of[80];
    if (cc->extension >= 0 || !value_constant_of(cc->path, of, sizeof of) || str_in(of, core)) continue;
    buf_printf(b, "elsif r == %s\n", of);
    constant_stub_read(b, stub, of);
  }
  /* (a class of a builtin's: Encoding's CompatibilityError) */
#define NESTED_ARM(ID, NAME, NUM, FLAGS) if (literal) nested_constant_arm(b, NAME, stub->key, core);
  SP_BUILTIN_CLASSES(NESTED_ARM)
#undef NESTED_ARM
  if (opened) buf_puts(b, "else\n");
  if (literal) constant_stub_read(b, stub, "Object");
  else buf_printf(b, "__cext_box(r.%s(name))\n", stub->kind == CEXT_CONST_GET_ID ? "const_get" : "const_defined?");
  if (opened) buf_puts(b, "end");
  buf_puts(b, "\nend");
}
/* cvar: the class variables' stubs, which need the classes' parents and modules (inherit_cext_layouts), else the constants' */
static void lower_constant_stub(Compiler *c, int mi, int cvar) {
  Scope *sc = &c->scopes[mi];
  int index = nt_int(c->nt, sc->def_node, "cext_stub", 0) - 1;
  if (index < 0 || nt_int(c->nt, sc->def_node, "cext_const_lowered", 0)) return;
  const CextStub *stub = &c->cext_stubs[index];
  const int literal = stub->kind == CEXT_CONST_GET;
  if (cvar != cvar_stub_p(stub)) return;
  if (!literal && !cvar && stub->kind != CEXT_CONST_GET_ID && stub->kind != CEXT_CONST_DEFINED) return;
  Buf body = {0};
  if (cvar) cvar_stub_body(c, &body, stub);
  else constant_stub_body(c, &body, stub);
  NodeTable *tmp = sp_parse_snippet(body.p);
  if (!tmp) unsupported_feature(c, sc->def_node, "invalid C extension constant stub");
  int st = nt_ref(tmp, tmp->root_id, "statements"), n = 0;
  const int *roots = nt_arr(tmp, st, "body", &n);
  int start = c->nt->count;
  int tmp_body = n == 1 ? nt_ref(tmp, roots[0], "body") : -1;
  int root = tmp_body >= 0 ? comp_import_subtree(c, tmp, tmp_body) : -1;
  nt_free(tmp); free(body.p);
  if (root < 0) unsupported_feature(c, sc->def_node, "invalid C extension constant stub");
  nt_node_set_ref((NodeTable *)c->nt, sc->def_node, "body", root); { sc->body = root; comp_touch_scope(sc->idx); }
  nt_node_set_int((NodeTable *)c->nt, sc->def_node, "cext_const_lowered", 1);
  comp_grow_node_arrays(c);
  for (int id = start; id < c->nt->count; id++) {
    c->nscope[id] = mi;
    if (literal && nt_kind(c->nt, id) == NK_CallNode && nt_name_is(c->nt, id, SYM_CONST_GET)) {
      nt_node_set_int((NodeTable *)c->nt, id, "cext_const_read", 1);
      builtin_constant_read(c, id, mi);
    }
    if (nt_kind(c->nt, id) == NK_CallNode && nt_str(c->nt, id, "name") &&
        (sp_streq(nt_str(c->nt, id, "name"), "__cext_box") || sp_streq(nt_str(c->nt, id, "name"), "__cext_class_key")))
      nt_node_set_int((NodeTable *)c->nt, id, "cext_synthetic", 1);
  }
}
/* Does the Method (or a Proc made of it) that `node` answers stay with Ruby code, whose own calls of it show what it is
   called with? `depth` bounds a chain of locals. */
static int method_object_stays(Compiler *c, const int *par, int node, int depth) {
  static const char *const own[] = { "call", "()", "[]", "===", "bind_call", "name", "original_name", "owner", "receiver",
    "arity", "parameters", "source_location", "inspect", "to_s", "hash", "==", "eql?", NULL };
  static const char *const more[] = { "unbind", "bind", "to_proc", "super_method", "dup", "clone", NULL };
  static const char *const iterators[] = { "each", "each_with_index", "each_index", "each_with_object", "each_slice", "each_cons",
    "each_entry", "each_pair", "each_key", "each_value", "each_char", "each_line", "each_byte", "reverse_each", "map", "map!",
    "collect", "collect!", "flat_map", "collect_concat", "filter_map", "select", "select!", "filter", "filter!", "reject",
    "reject!", "delete_if", "keep_if", "find", "detect", "find_all", "find_index", "index", "all?", "any?", "none?", "one?",
    "count", "sum", "inject", "reduce", "min_by", "max_by", "minmax_by", "sort_by", "sort_by!", "sort", "sort!", "min", "max",
    "group_by", "partition", "chunk_while", "slice_when", "uniq", "take_while", "drop_while", "to_h", "transform_values",
    "transform_keys", "times", "upto", "downto", "step", "then", "tap", "yield_self", NULL };
  const NodeTable *nt = c->nt;
  const int up = depth < 5 ? par[node] : -1;
  const char *name = up >= 0 ? nt_str(nt, up, "name") : NULL;
  switch (nt_kind(nt, up)) {
    case NK_CallNode:
      if (!name || nt_ref(nt, up, "receiver") != node) return 0;
      return str_in(name, own) || (str_in(name, more) && method_object_stays(c, par, up, depth + 1));
    case NK_BlockArgumentNode: {   /* a builtin iterator's block */
      const int call = par[up];
      name = nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
      return name && str_in(name, iterators) && an_scopes_named_first(c, name) < 0;
    }
    case NK_LocalVariableWriteNode: {   /* a statement, and each local of the name is read as a Method that stays */
      const int st = par[up];
      int n = 0; const int *body = nt_kind(nt, st) == NK_StatementsNode ? nt_arr(nt, st, "body", &n) : NULL;
      if (!name || !n || body[n - 1] == up) return 0;
      NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, r)
        if (sp_streq(nt_str(nt, r, "name"), name) && !method_object_stays(c, par, r, depth + 1)) return 0;
      return 1;
    }
    default: return 0;
  }
}
/* C calls a Method that it is given, as a block or as a value, with what it likes, and the program shows no such call: a
   method of the program that such a Method is made of has parameters for any value. */
static void open_method_object_params(Compiler *c) {
  const NodeTable *nt = c->nt;
  const int *par = NULL;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    const char *made = an == 1 && str_in(nt_str(nt, id, "name"), method_object_maker_names) ? an_literal_name(nt, av[0]) : NULL;
    if (!made || an_scopes_named_first(c, made) < 0) continue;
    if (!par) par = nt_parents((NodeTable *)nt);
    if (method_object_stays(c, par, id, 0)) continue;
    for (int mi = an_scopes_named_first(c, made); mi >= 0; mi = an_scopes_named_next(c, made, mi)) {
      Scope *s = &c->scopes[mi];
      if (cext_scope(c, mi) || nt_kind(nt, s->def_node) != NK_DefNode || nt_int(nt, s->def_node, "node_bi", 0)) continue;
      for (int p = 0; p < s->nparams; p++) {
        LocalVar *lv = scope_local(s, s->pnames[p]);
        if (!lv || lv->rbs_seeded || p == s->rest_idx || p == s->kwrest_idx || (s->blk_param && sp_streq(s->blk_param, s->pnames[p]))) continue;
        lv_set_type(lv, TY_POLY);
        lv->poly_dispatch_widened = 1;
      }
    }
  }
}
/* May the constant of path, which names no class, hold a value (JSON::NaN, Encoding::UTF_8)? The declaration reads it,
   which raises where it does not exist. */
static int value_constant(Compiler *c, const char *path) {
  const char *name = strrchr(path, ':');
  name = name ? name + 1 : path;
  NT_FOREACH_KIND(c->nt, NK_ConstantWriteNode, id) if (sp_streq(nt_str(c->nt, id, "name"), name)) return 1;
  NT_FOREACH_KIND(c->nt, NK_ConstantPathWriteNode, id) {
    int target = nt_ref(c->nt, id, "target");
    if (target >= 0 && sp_streq(nt_str(c->nt, target, "name"), name)) return 1;
  }
  char of[80];
  return value_constant_of(path, of, sizeof of);
}
void register_cext_layouts(Compiler *c) {
  if (!c->n_cext_extensions) return;
  for (int mi = 0; mi < c->nscopes; mi++) if (cext_scope(c, mi)) {
    Scope *s = &c->scopes[mi];
    if (nt_int(c->nt, s->def_node, "cext_stub", 0)) {
      s->is_ext_entry = 1; lower_constant_stub(c, mi, 0);
      /* (one whose send is refused, and raises where it runs, returns no less) */
      scope_set_ret(s, TY_POLY); s->ret_rbs_seeded = 1;
    }
    for (int p = 0; p < s->nparams; p++) {
      LocalVar *lv = scope_local(s, s->pnames[p]);
      if (lv) lv_set_type(lv, p == s->rest_idx ? TY_POLY_ARRAY : TY_POLY);
    }
  }
  open_method_object_params(c);
  /* A Ruby method C may call publishes an opaque VALUE. Pin its return
   * before inference, so ordinary callers and call plans see that same box;
   * only methods named by the literal send table cross this boundary. */
  for (int q = 0; q < c->n_cext_stubs; q++) {
    CextStub *stub = &c->cext_stubs[q];
    if (stub->kind != CEXT_SEND && stub->kind != CEXT_SPREAD) continue;
    for (int mi = 1; mi < c->nscopes; mi++) {
      Scope *s = &c->scopes[mi];
      if (s->class_id < 0 || !s->name || !sp_streq(s->name, stub->key)) continue;
      scope_set_ret(s, TY_POLY); s->ret_rbs_seeded = 1;
    }
  }
  for (int q = 0; q < c->n_cext_classes; q++) {
    CextClass *cc = &c->cext_classes[q];
    int cid = -1;
    for (int k = 0; k < c->nclasses; k++) {
      const char *ruby_name = class_ruby_name(c, k);
      if (ruby_name && sp_streq(ruby_name, cc->path)) { cid = k; break; }
    }
    /* (a class declared in a file no live require reaches, dropped under
       `require "sqlite3"` in an untaken RUBY_ENGINE
       branch; nothing makes it, and nothing of it runs) */
    if (cid < 0 && prog_node_in_dropped_file(c, cc->site)) continue;
    if (cid < 0 && cc->extension < 0 && value_constant(c, cc->path)) continue;
    /* (a builtin socket class C reads, Socket: a constant the emitter answers without a class of the program's) */
    if (cid < 0 && cc->extension < 0 && io_family_name(cc->path)) continue;
    /* (a builtin that Init only names: rb_const_get(rb_cEncoding, "CompatibilityError")) */
    if (cid < 0 && cc->extension < 0 && builtin_class_known(cc->path)) continue;
    if (cid < 0) {
      char msg[400]; snprintf(msg, sizeof msg, "C extension class was not registered: %s", cc->path);
      unsupported_feature(c, cc->site, msg);
    }
    /* -2: the allocator is undefined, so instances come only from
     * TypedData_Make_Struct / TypedData_Wrap_Struct; the layout is the same.
     * -3: Ruby allocates (__cext_data_class) */
    if (cc->allocator >= 0 || cc->allocator < -1) {
      c->classes[cid].cext_layout = 1;
      c->classes[cid].instantiated = 1; comp_instantiated_gen++; comp_touch_class(cid);
      c->classes[cid].cext_extension = cc->extension + 1;
      c->classes[cid].cext_allocator = cc->allocator >= 0 ? cc->allocator : cc->allocator == -3 ? CEXT_PLAIN_ALLOCATOR : -1;
    }
  }
}

void inherit_cext_layouts(Compiler *c) {
  for (int mi = 0; mi < c->nscopes; mi++) if (cext_scope(c, mi)) lower_constant_stub(c, mi, 1);
  for (int round = 0; round < c->nclasses; round++) {
    int changed = 0;
    for (int k = 0; k < c->nclasses; k++) {
      ClassInfo *ci = &c->classes[k];
      if (ci->cext_extension || ci->parent < 0) continue;
      ClassInfo *parent = &c->classes[ci->parent];
      if (!parent->cext_extension) continue;
      ci->cext_extension = parent->cext_extension;
      ci->cext_allocator = parent->cext_allocator;
      changed = 1;
    }
    if (!changed) break;
  }
  for (int k = 0; k < c->nclasses; k++) if (c->classes[k].cext_extension) {
    if (c->classes[k].ary_root > 0 || class_is_exc_subclass(c, k))
      unsupported_feature(c, c->classes[k].def_node, "TypedData cannot use an embedded builtin layout");
    int top = k;
    while (c->classes[top].parent >= 0) top = c->classes[top].parent;
    for (int q = 0; q < c->nclasses; q++)
      for (int a = q; a >= 0; a = c->classes[a].parent)
        if (a == top) { c->classes[q].cext_layout = 1; break; }
  }
}

static void known_name(char ***names, int *count, const char *name) {
  if (!name) return;
  for (int i = 0; i < *count; i++) if (sp_streq((*names)[i], name)) return;
  *names = sp_xrealloc(*names, sizeof(char *) * (size_t)(*count + 1));
  (*names)[(*count)++] = sp_xstrdup(name);
}
static void emit_missing_cext_send(Compiler *c, Buf *b) {
  char **names = NULL; int count = 0;
  for (int i = 0; i < c->nscopes; i++) if (c->scopes[i].class_id >= 0)
    known_name(&names, &count, c->scopes[i].name);
  for (int i = 0; i < bop_row_count(); i++)   /* an internal row is the compiler's, not a method */
    if (!(bop_row(i)->flags & BOPF_INTERNAL)) known_name(&names, &count, bop_row(i)->name);
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    for (int j = 0; j < ci->naliases; j++) known_name(&names, &count, ci->alias_new[j]);
    for (int j = 0; j < ci->nreaders; j++) known_name(&names, &count, ci->readers[j]);
    for (int j = 0; j < ci->nwriters; j++) {
      Buf name = {0}; buf_printf(&name, "%s=", ci->writers[j]);
      known_name(&names, &count, name.p); free(name.p);
    }
  }
  buf_printf(b, "if (kind == %d || kind == %d) { static const char *const known[] = {\n", CEXT_SEND, CEXT_SEND_KW);
  for (int i = 0; i < count; i++) { emit_str_literal(b, names[i]); buf_puts(b, ",\n"); free(names[i]); }
  free(names);
  buf_puts(b, "NULL}; for (int i = 0; known[i]; i++) if (!strcmp(key, known[i]))\n"
              "sp_raise_cls(\"NotImplementedError\", sp_sprintf(\"C extension called %s with %d argument%s, \"\n"
              "\"a call that the scan of its source did not find\", key, argc, argc == 1 ? \"\" : \"s\")); }\n");
}
/* The dispatcher switches on this before it compares a name: an extension may
 * send a hundred names, and rb_funcall in a loop compared them all. The same
 * expression is written into the program (emit_cext_dispatch). */
static unsigned dispatch_name_hash(const char *s) {
  size_t n = strlen(s);
  return n ? ((unsigned char)s[0] * 7u + (unsigned char)s[n / 2] * 5u + (unsigned char)s[n - 1] * 3u + (unsigned)n) & 255 : 0;
}
/* the method index and hash of each literal name's stub, for the two switches */
typedef struct { int mi; unsigned hash; } DispatchCase;
static int by_hash(const void *a, const void *b) {
  const DispatchCase *x = a, *y = b;
  if (x->hash != y->hash) return x->hash < y->hash ? -1 : 1;
  return (x->mi > y->mi) - (x->mi < y->mi);
}
static CextStub *scope_stub(Compiler *c, int mi) {
  Scope *sc = &c->scopes[mi];
  int idx = sc->def_node >= 0 ? nt_int(c->nt, sc->def_node, "cext_stub", 0) - 1 : -1;
  return idx < 0 ? NULL : &c->cext_stubs[idx];
}
/* does the stub take a count of arguments that no other stub of the name has? */
static int stub_spreads(const CextStub *stub) {
  return stub->kind == CEXT_SPREAD || (stub->kind == CEXT_SEND_KW && !stub->argc);
}
/* `return stub(r[, name], argv...[, block]);` spread: the arguments as one Array, but for the keywords */
static void emit_stub_call(Compiler *c, Buf *b, int mi, int spread) {
  const CextStub *stub = scope_stub(c, mi);
  const char *method = mc_method(c, &c->scopes[mi]);
  const int keywords = stub->kind == CEXT_SEND_KW;
  if (spread)
    buf_printf(b, "{ sp_PolyArray *spread = sp_PolyArray_new(); SP_GC_ROOT(spread);\n"
                  "for (int i = 0; i < argc%s; i++) sp_PolyArray_push(spread, argv[i]);\n", keywords ? " - 1" : "");
  buf_printf(b, "return %s(r%s", method, cext_stub_named(stub->kind) ? ", sp_box_sym(sp_sym_intern(key))" : "");
  if (spread) buf_printf(b, ", sp_box_poly_array(spread)%s", keywords ? ", argv[argc - 1]" : "");
  else for (int j = 0; j < stub->argc; j++) buf_printf(b, ", argv[%d]", j);
  buf_printf(b, "%s);%s\n", stub->block ? ", block" : "", spread ? " }" : "");
}
/* The stubs of a literal name, with or without a block. spread: the sends
 * with a count no stub has, through the stub that takes an Array; otherwise
 * each stub for its own kind and count */
static void emit_literal_stubs(Compiler *c, Buf *b, int block, int spread) {
  DispatchCase *cases = sp_xmalloc(sizeof *cases * (size_t)(c->nscopes + 1));
  int n = 0;
  for (int mi = 1; mi < c->nscopes; mi++) {
    const CextStub *stub = scope_stub(c, mi);
    if (!stub || stub->block != block || stub_spreads(stub) != spread ||
        cext_stub_named(stub->kind) || stub->kind == CEXT_ALLOCATE) continue;
    cases[n++] = (DispatchCase){mi, dispatch_name_hash(stub->key)};
  }
  if (n) {
    qsort(cases, (size_t)n, sizeof *cases, by_hash);
    buf_puts(b, "switch (hash) {\n");
    for (int i = 0; i < n; i++) {
      const CextStub *stub = scope_stub(c, cases[i].mi);
      if (!i || cases[i].hash != cases[i - 1].hash) buf_printf(b, "%scase %u:\n", i ? "break;\n" : "", cases[i].hash);
      if (stub->kind == CEXT_SPREAD) buf_printf(b, "if (kind == %d && !strcmp(key, ", CEXT_SEND);
      else buf_printf(b, "if (kind == %d && argc %s %d && !strcmp(key, ", stub->kind, spread ? ">" : "==", stub->argc);
      emit_str_literal(b, stub->key);
      buf_puts(b, ")) ");
      emit_stub_call(c, b, cases[i].mi, spread);
    }
    buf_puts(b, "break;\ndefault: break; }\n");
  }
  free(cases);
}
/* The stubs of a name the extension computes, one kind of them: a name no
 * literal stub holds comes here. */
static void emit_named_stubs(Compiler *c, Buf *b, int block, int stub_kind, int from_kind) {
  for (int mi = 1; mi < c->nscopes; mi++) {
    const CextStub *stub = scope_stub(c, mi);
    if (!stub || stub->kind != stub_kind || stub->block != block) continue;
    const int spread = stub_kind == CEXT_SPREAD_ID;
    if (spread) buf_printf(b, "if (kind == %d) ", from_kind);
    else buf_printf(b, "if (kind == %d && argc == %d) ", from_kind, stub->argc);
    emit_stub_call(c, b, mi, spread);
  }
}
/* the sends with, and without, a block: a literal name and count, a computed
 * name, and either with a count that has no stub, through a spread */
static void emit_sends(Compiler *c, Buf *b, int block) {
  emit_literal_stubs(c, b, block, 0);
  emit_named_stubs(c, b, block, CEXT_SEND_ID, CEXT_SEND);
  emit_literal_stubs(c, b, block, 1);
  emit_named_stubs(c, b, block, CEXT_SPREAD_ID, CEXT_SEND);
}
/* Stubs have ordinary call plans and representations; this table only adapts
 * the boxed external ABI to their permanently boxed parameters. */
void emit_cext_dispatch(Compiler *c, Buf *b) {
  if (!c->n_cext_extensions) return;
  /* rb_obj_alloc uses the Class allocation primitive even when the class
     overrides .allocate. The stub above keeps the possible layouts live. */
  int alloc = 0, blocks = 0;
  for (int i = 0; i < c->n_cext_stubs; i++) {
    alloc |= c->cext_stubs[i].kind == CEXT_ALLOCATE;
    blocks |= c->cext_stubs[i].block;
  }
  if (alloc) buf_puts(b, "static sp_RbVal sp_cls_allocate(sp_RbVal);\n");
  buf_puts(b, "static sp_RbVal _sp_cext_dispatch(int kind, const char *key, sp_RbVal r, int argc, const sp_RbVal *argv, sp_Proc *block) {\n");
  if (alloc) buf_printf(b, "if (kind == %d) return sp_cls_allocate(r);\n", CEXT_ALLOCATE);
  buf_puts(b, "const size_t len = key ? strlen(key) : 0; const unsigned char *const name = (const unsigned char *)key;\n"
              "const unsigned hash = len ? (name[0] * 7u + name[len / 2] * 5u + name[len - 1] * 3u + (unsigned)len) & 255 : 0;\n(void)hash;\n");
  if (blocks) {
    buf_puts(b, "if (block) {\n");
    emit_sends(c, b, 1);
    buf_puts(b, "}\nelse {\n");
  }
  emit_sends(c, b, 0);
  if (blocks) buf_puts(b, "}\n");
  emit_named_stubs(c, b, 0, CEXT_IVAR_GET_ID, CEXT_IVAR_GET);
  emit_named_stubs(c, b, 0, CEXT_IVAR_SET_ID, CEXT_IVAR_SET);
  emit_named_stubs(c, b, 0, CEXT_IVAR_DEFINED, CEXT_IVAR_DEFINED);
  emit_named_stubs(c, b, 0, CEXT_CONST_GET_ID, CEXT_CONST_GET);
  emit_named_stubs(c, b, 0, CEXT_CONST_DEFINED, CEXT_CONST_DEFINED);
  emit_missing_cext_send(c, b);
  buf_puts(b, "sp_raise_cls(\"NoMethodError\", \"C extension dispatch has no compiled stub\");\n}\n");
}

/* C spells the ID of a one-character operator as the character
   (rb_funcall(a, '+', 1, b)), so those Symbols stand at that place of the
   table, the rest of its start filled with names no program writes. Before
   any place has been read: the analysis only adds names. */
void cext_place_operator_symbols(Compiler *c) {
  char **names = c->symbols;
  size_t *lens = c->symbol_lens;
  const int n = c->nsymbols;
  c->symbols = NULL; c->symbol_lens = NULL;
  c->nsymbols = c->csymbols = 0;
  for (int i = 0; i < 127; i++) {
    char name[8];
    if (i && strchr("+-*/%<>!~^&|`", i)) snprintf(name, sizeof name, "%c", i);
    else snprintf(name, sizeof name, "\001%d", i);
    comp_sym_intern(c, name);
  }
  for (int i = 0; i < n; i++) { comp_sym_intern_n(c, names[i], lens[i]); free(names[i]); }
  free(names); free(lens);
}
