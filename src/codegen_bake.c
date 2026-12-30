/* Baked tables: the emitter. Which constants are baked, and with what, is
 * decided in analyze_bake.c; what the program does with the data is in
 * lib/sp_array.h. Nothing here asks a type.
 *
 * A baked constant write is printed in both forms, and the C compiler
 * keeps one:
 *
 *   if (SP_STATIC_TABLES) {
 *     cst_K = (sp_PolyArray *)SP_STATIC_TAB_MAKE(...);
 *   }
 *   else {
 *     ...the statement as written...
 *   }
 *
 * because the C may be compiled for a target the data does not fit (a
 * 32-bit one, a wasm module), which is known only there. The data itself
 * is file-scope objects, one set per table, printed after the runtime's
 * include once the program's text is whole (cg_bake_emit_defs): only for
 * the tables whose first form is in that text, so that a statement printed
 * and dropped leaves nothing behind. They are inside `#if SP_STATIC_TABLES`,
 * and SP_STATIC_TAB_MAKE drops its arguments where that is 0, so a target
 * that does not use the data does not compile it either.
 *
 * The elements are written as a string of 32-bit characters, two to an
 * element, low half first: a C compiler builds a node for every number of
 * a list (gcc 13 takes 2.6 s for the two million of optcarrot's tile
 * table, and 4 s under -flto) and reads a string of the same data in a
 * few tenths of a second. The string is the first member of a union whose
 * other member is the array the program uses, so nothing is read through
 * a pointer of another type.
 */
#include <inttypes.h>
#include <string.h>

#include "analyze_bake.h"
#include "codegen_internal.h"
#include "sp_xalloc.h"

/* the baked constant write being printed, and which of its two forms (1 the
   table, 2 the statement as written) */
static int g_bake_node = -1, g_bake_arm;

void cg_bake_prepare(Compiler *c) {
  g_bake_node = -1; g_bake_arm = 0;
  /* An extension unit is one of several in a process, each with constants
     of its own; its tables stay as written. */
  if (g_ext_init_name) { an_bake_free(); return; }
  an_bake_tables(c, cg_const_node_pruned);
}

int cg_bake_wraps(int id) {
  return id != g_bake_node && an_baked_table(id) != NULL;
}

void cg_bake_arm(int id, int arm, int *sv_node, int *sv_arm) {
  *sv_node = g_bake_node; *sv_arm = g_bake_arm;
  g_bake_node = id; g_bake_arm = arm;
}
void cg_bake_arm_end(int sv_node, int sv_arm) {
  g_bake_node = sv_node; g_bake_arm = sv_arm;
}

/* The value of constant write `id` as its baked table, where this is the
   table's form of the statement: the call that makes it, cast to the slot's
   C type `ctype`. 0 where the value is to be printed as written. */
int cg_bake_value(int id, const char *ctype, Buf *b) {
  if (id != g_bake_node || g_bake_arm != 1) return 0;
  const BakedTable *t = an_baked_table(id);
  if (!t) return 0;
  int k = t->index;
  buf_printf(b, "(%s *)SP_STATIC_TAB_MAKE(", ctype);
  if (t->nir) buf_printf(b, "sp_static_tab_a%d, sp_static_tab_i%d.v, ", k, k); else buf_puts(b, "NULL, NULL, ");
  buf_printf(b, "sp_static_tab_r%d, %d, ", k, t->niruns);
  if (t->nfr) buf_printf(b, "sp_static_tab_b%d, ", k); else buf_puts(b, "NULL, ");
  if (t->nfv) buf_printf(b, "sp_static_tab_f%d.v, ", k); else buf_puts(b, "NULL, ");
  if (t->nfruns) buf_printf(b, "sp_static_tab_q%d, %d, ", k, t->nfruns); else buf_puts(b, "NULL, 0, ");
  if (t->prog) buf_printf(b, "sp_static_tab_p%d, ", k); else buf_puts(b, "NULL, ");
  buf_printf(b, "%d, %lld)", t->root_kind, t->root);
  return 1;
}

/* A row of numbers, a line of the C a couple of thousand characters long:
   a table of millions of numbers is then thousands of lines, not millions. */
static void bake_wrap(Buf *b, size_t *line_at) {
  if (b->len - *line_at > 2000) { buf_puts(b, "\n"); *line_at = b->len; }
}

/* A number of a run list or of a table's program. One past 32 bits is
   cast: an initializer that does not fit its type is a warning. */
static void bake_int(Buf *b, long long v) {
  if (v >= INT32_MIN && v <= INT32_MAX) buf_printf(b, "%lld,", v);
  else if (v == INT64_MIN) buf_puts(b, "(sp_int)(-9223372036854775807LL-1),");
  else buf_printf(b, "(sp_int)%lldLL,", v);
}

/* The elements of a table, `n` of 64 bits each: a union of the string
   that holds them and the array `elem v[n + 1]` the program reads (one
   element more than the data: an empty array at the end still points into
   its table's own storage, and the string's end has room). Every
   character is an escape, so none runs into the next, and a piece of the
   string ends at a line's end for the next line to go on. */
static void bake_words(Buf *b, char which, int k, const char *elem, const uint64_t *v, long long n) {
  buf_printf(b, "union sp_static_tab_w%c%d { uint_least32_t w[%lld]; %s v[%lld]; };\n", which, k, 2 * n + 2, elem, n + 1);
  buf_printf(b, "static union sp_static_tab_w%c%d sp_static_tab_%c%d = { U\"", which, k, which, k);
  size_t at = b->len;
  for (long long i = 0; i < n; i++) {
    uint32_t lo = (uint32_t)v[i], hi = (uint32_t)(v[i] >> 32);
    if (lo) buf_printf(b, "\\x%" PRIx32, lo); else buf_puts(b, "\\0");
    if (hi) buf_printf(b, "\\x%" PRIx32, hi); else buf_puts(b, "\\0");
    if (b->len - at > 2000 && i + 1 < n) { buf_puts(b, "\"\nU\""); at = b->len; }
  }
  buf_puts(b, "\" };\n");
}

static void bake_table_defs(const BakedTable *t, Buf *b) {
  int k = t->index;
  size_t at;
  if (t->nir) {
    uint64_t *w = sp_xcalloc((size_t)t->niv + 1, sizeof *w);
    for (long long i = 0; i < t->niv; i++) w[i] = (uint64_t)t->iv[i];
    bake_words(b, 'i', k, "sp_int", w, t->niv);
    free(w);
    buf_printf(b, "static sp_static_ints sp_static_tab_a%d[%lld];\n", k, t->nir);
  }
  buf_printf(b, "static const int32_t sp_static_tab_r%d[%d] = {", k, t->niruns ? 3 * t->niruns : 3);
  for (int i = 0; i < 3 * t->niruns; i++) buf_printf(b, "%d,", t->iruns[i]);
  if (!t->niruns) buf_puts(b, "0,0,0,");
  buf_puts(b, "};\n");
  if (t->nfv) {
    /* (a Float by its bits: the exact double, whatever the C library
       would print or read) */
    uint64_t *w = sp_xcalloc((size_t)t->nfv + 1, sizeof *w);
    for (long long i = 0; i < t->nfv; i++) memcpy(&w[i], &t->fv[i], sizeof w[i]);
    bake_words(b, 'f', k, "sp_float", w, t->nfv);
    free(w);
  }
  if (t->nfr) {
    buf_printf(b, "static sp_static_floats sp_static_tab_b%d[%lld];\n", k, t->nfr);
    buf_printf(b, "static const int32_t sp_static_tab_q%d[%d] = {", k, 3 * t->nfruns);
    for (int i = 0; i < 3 * t->nfruns; i++) buf_printf(b, "%d,", t->fruns[i]);
    buf_puts(b, "};\n");
  }
  if (t->prog) {
    buf_printf(b, "static const sp_int sp_static_tab_p%d[%lld] = {\n", k, t->nprog);
    at = b->len;
    for (long long i = 0; i < t->nprog; i++) { bake_int(b, t->prog[i]); bake_wrap(b, &at); }
    buf_puts(b, "};\n");
  }
}

/* The data of every table the program's text makes, for after the
   runtime's include. Its size is given in front, as a comment the driver
   reads: the driver picks how to build the C by its size, and data is not
   code to be split or optimized. */
void cg_bake_emit_defs(Buf *defs, const char *text) {
  int n = an_baked_count();
  if (n <= 0 || !text) { an_bake_free(); return; }
  unsigned char *live = sp_xcalloc((size_t)n, 1);
  int any = 0;
  static const char tag[] = "sp_static_tab_r";
  for (const char *p = strstr(text, tag); p; p = strstr(p + 1, tag)) {
    const char *d = p + sizeof tag - 1;
    if (*d < '0' || *d > '9') continue;
    long k = strtol(d, NULL, 10);
    if (k >= 0 && k < n && !live[k]) { live[k] = 1; any = 1; }
  }
  if (any) {
    Buf d = {0};
    for (int k = 0; k < n; k++) if (live[k]) bake_table_defs(an_baked_at(k), &d);
    buf_printf(defs, "/* SPINEL_BAKED_BYTES: %zu */\n#if SP_STATIC_TABLES\n", d.len);
    if (d.p) buf_puts(defs, d.p);
    buf_puts(defs, "#endif\n");
    free(d.p);
  }
  free(live);
  an_bake_free();
}
