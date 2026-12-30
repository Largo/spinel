/* Baked tables: the emitter. Which constants are baked, and with what, is
 * decided in analyze_bake.c; what the program does with the data is in
 * lib/sp_array.h. Nothing here asks a type.
 *
 * A baked constant write is printed in both forms:
 *
 *   if (SP_STATIC_TABLES) {
 *     cst_K = (sp_PolyArray *)SP_STATIC_TAB_MAKE(...);
 *   }
 *   else {
 *     ...the statement as written...
 *   }
 *
 * because the C may be compiled for a target the data does not fit (a
 * 32-bit one, a wasm module), which is known only there. Where the
 * statement may run again (BakedTable.again: a required file whose top
 * level raises is run anew by the next require) the test is
 * SP_STATIC_TAB_ONCE(sp_static_tab_d0): there is one set of records, which
 * the first run's Arrays still are, so only the first run takes the table.
 * That test is not a constant, and the C compiler then builds both forms,
 * so no other statement has it. The data itself is file-scope objects, one set per table, printed after the runtime's
 * include once the program's text is whole (cg_bake_emit_defs): only for
 * the tables whose first form is in that text, so that a statement printed
 * and dropped leaves nothing behind. They are inside `#if SP_STATIC_TABLES`,
 * and the two macros drop their arguments where that is 0, so a target
 * that does not use the data does not compile it either.
 *
 * Every list of a table is written as a string of 32-bit characters, two
 * to a 64-bit number, low half first: a C compiler builds a node for every number of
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

/* The test in front of the table's form of constant write `id`. */
void cg_bake_test(int id, Buf *b) {
  const BakedTable *t = an_baked_table(id);
  if (t->again) buf_printf(b, "SP_STATIC_TAB_ONCE(sp_static_tab_d%d)", t->index);
  else buf_puts(b, "SP_STATIC_TABLES");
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
  if (t->niruns) buf_printf(b, "sp_static_tab_r%d.v, %d, ", k, t->niruns); else buf_puts(b, "NULL, 0, ");
  if (t->nfr) buf_printf(b, "sp_static_tab_b%d, ", k); else buf_puts(b, "NULL, ");
  if (t->nfv) buf_printf(b, "sp_static_tab_f%d.v, ", k); else buf_puts(b, "NULL, ");
  if (t->nfruns) buf_printf(b, "sp_static_tab_q%d.v, %d, ", k, t->nfruns); else buf_puts(b, "NULL, 0, ");
  if (t->prog) buf_printf(b, "sp_static_tab_p%d.v, ", k); else buf_puts(b, "NULL, ");
  buf_printf(b, "%d, %lld)", t->root_kind, t->root);
  return 1;
}

static void bake_word(Buf *b, uint32_t w) {
  if (w) buf_printf(b, "\\x%" PRIx32, w); else buf_puts(b, "\\0");
}

/* One list of table `k`, `n` numbers of `bytes` (4 or 8) each: a union of
   the string that holds them and the array `elem v[n + 1]` the program
   reads (one element more than the data: an empty array at the end still
   points into its table's own storage, and the string's end has room).
   `qual` is "const " for a list the program only reads. Every character is
   an escape, so none runs into the next, and a piece of the string ends at
   a line's end, a couple of thousand characters on, for the next line to
   go on. */
static void bake_list(Buf *b, const char *qual, char which, int k, const char *elem, const void *v, long long n, int bytes) {
  buf_printf(b, "union sp_static_tab_w%c%d { uint_least32_t w[%lld]; %s v[%lld]; };\n", which, k, (n + 1) * (bytes / 4), elem, n + 1);
  buf_printf(b, "static %sunion sp_static_tab_w%c%d sp_static_tab_%c%d = { U\"", qual, which, k, which, k);
  size_t at = b->len;
  for (long long i = 0; i < n; i++) {
    if (bytes == 8) {
      uint64_t x;
      memcpy(&x, (const char *)v + 8 * i, 8);   /* (a Float by its bits: the exact double) */
      bake_word(b, (uint32_t)x);
      bake_word(b, (uint32_t)(x >> 32));
    }
    else bake_word(b, (uint32_t)((const int *)v)[i]);
    if (b->len - at > 2000 && i + 1 < n) { buf_puts(b, "\"\nU\""); at = b->len; }
  }
  buf_puts(b, "\" };\n");
}

static void bake_table_defs(const BakedTable *t, Buf *b) {
  int k = t->index;
  _Static_assert(sizeof *t->iv == 8 && sizeof *t->fv == 8 && sizeof *t->prog == 8 && sizeof *t->iruns == 4, "the lists' widths");
  if (t->again) buf_printf(b, "static unsigned char sp_static_tab_d%d;\n", k);
  if (t->nir) {
    bake_list(b, "", 'i', k, "sp_int", t->iv, t->niv, 8);
    buf_printf(b, "static sp_static_ints sp_static_tab_a%d[%lld];\n", k, t->nir);
    bake_list(b, "const ", 'r', k, "int32_t", t->iruns, 3LL * t->niruns, 4);
  }
  if (t->nfv) bake_list(b, "", 'f', k, "sp_float", t->fv, t->nfv, 8);
  if (t->nfr) {
    buf_printf(b, "static sp_static_floats sp_static_tab_b%d[%lld];\n", k, t->nfr);
    bake_list(b, "const ", 'q', k, "int32_t", t->fruns, 3LL * t->nfruns, 4);
  }
  if (t->prog) bake_list(b, "const ", 'p', k, "sp_int", t->prog, t->nprog, 8);
}

/* The data of every table the program's text makes, for after the
   runtime's include. Its size is given in front, as a comment the driver
   reads: the driver picks how to build the C by its size, and data is not
   code to be split or optimized. (The comment starts a line, which no text
   of the program's own does: a string literal's line ends are escapes.) */
void cg_bake_emit_defs(Buf *defs, const char *text) {
  int n = an_baked_count();
  if (n <= 0 || !text) { an_bake_free(); return; }
  unsigned char *live = sp_xcalloc((size_t)n, 1);
  int any = 0;
  /* (its records: every table has an Integer or a Float one) */
  static const char tag[] = "sp_static_tab_";
  for (const char *p = strstr(text, tag); p; p = strstr(p + 1, tag)) {
    const char *d = p + sizeof tag;
    if ((d[-1] != 'a' && d[-1] != 'b') || *d < '0' || *d > '9') continue;
    long k = strtol(d, NULL, 10);
    if (k >= 0 && k < n && !live[k]) { live[k] = 1; any = 1; }
  }
  if (any) {
    Buf d = {0};
    for (int k = 0; k < n; k++) if (live[k]) bake_table_defs(an_baked_at(k), &d);
    buf_printf(defs, "\n/* SPINEL_BAKED_BYTES: %zu */\n#if SP_STATIC_TABLES\n", d.len);
    if (d.p) buf_puts(defs, d.p);
    buf_puts(defs, "#endif\n");
    free(d.p);
  }
  free(live);
  an_bake_free();
}
