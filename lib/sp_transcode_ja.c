/* sp_transcode_ja.c -- the conversion tables of one group of East Asian
   encodings (sp_transcode.h). A program links this file when it calls
   sp_tc_use_ja. */
#include <string.h>
#include "sp_transcode.h"
#include "sp_transcode_mb_ja.h"

/* ---- ISO-2022-JP and its kin: JIS codes behind escape sequences ----

   CRuby converts these in steps: ISO-2022-JP to stateless-ISO-2022-JP to
   EUC-JP (each step moves bytes), and EUC-JP to UTF-8 (a table); CP50220 and
   CP50221 go to CP51932 the same way. An error names the step it is in, with
   the bytes that step reads. Here a reader answers the EUC bytes of a
   character and the table does the rest, so a failure past the first step is
   told in the state (sp_tc_state.hop). */
enum { JP_ASCII, JP_KANA, JP_78, JP_83 };   /* sp_tc_state.s: what the escape sequence before chose */
typedef int (*jp_read_fn)(sp_tc_state *st, const uint8_t *p, size_t n, uint8_t *euc, int *ne, int *elen, int *again);
typedef int (*jp_write_fn)(sp_tc_state *st, const uint8_t *euc, int ne, uint8_t *out);
typedef struct {
  const char *name, *hub;      /* the encoding, and the EUC one its characters are read in */
  jp_read_fn read;
  jp_write_fn write;
  sp_tc_fin_fn fin;
  const char *via[2], *evia[2];
  uint8_t ascii, hop;          /* hop: the steps from it to the hub */
} jp_enc;

static int jp_bad(int *elen, int *again, int n, int more) { *elen = n; *again = more; return SP_TC_BAD; }
#define JP_IN(b, lo, hi) ((b) >= (lo) && (b) <= (hi))
/* an escape sequence at p, 3 bytes long, or what stands for it */
static int jp_escape(sp_tc_state *st, const uint8_t *p, size_t n, int kana, int *elen, int *again) {
  if (n < 2) return SP_TC_MORE;
  if (p[1] != '(' && p[1] != '$') return jp_bad(elen, again, 1, 1);
  if (n < 3) return SP_TC_MORE;
  if (p[1] == '(') {
    if (p[2] == 'B' || p[2] == 'J') st->s = JP_ASCII;
    else if (p[2] == 'I' && kana) st->s = JP_KANA;
    else return jp_bad(elen, again, 2, 1);
  }
  else if (p[2] == '@') st->s = JP_78;
  else if (p[2] == 'B') st->s = JP_83;
  else return jp_bad(elen, again, 2, 1);
  return 3;
}
/* the two bytes of a JIS code */
static int jp_two(const uint8_t *p, size_t n, uint8_t *euc, int *ne, int *elen, int *again) {
  if (n < 2) return SP_TC_MORE;
  if (!JP_IN(p[1], 0x21, 0x7E)) return jp_bad(elen, again, 1, 1);
  euc[0] = p[0] | 0x80; euc[1] = p[1] | 0x80; *ne = 2;
  return 2;
}
static int jp_read_2022(sp_tc_state *st, const uint8_t *p, size_t n, uint8_t *euc, int *ne, int *elen, int *again) {
  uint8_t b = p[0];
  *ne = 0;
  if (b == 0x1B) return jp_escape(st, p, n, 0, elen, again);
  if (b >= 0x80 || b == 0x0E || b == 0x0F) return jp_bad(elen, again, 1, 0);
  if (st->s == JP_ASCII) { euc[0] = b; *ne = 1; return 1; }
  if (!JP_IN(b, 0x21, 0x7E)) return jp_bad(elen, again, 1, 0);
  return jp_two(p, n, euc, ne, elen, again);
}
static int jp_read_5022x(sp_tc_state *st, const uint8_t *p, size_t n, uint8_t *euc, int *ne, int *elen, int *again) {
  uint8_t b = p[0];
  *ne = 0;
  if (b == 0x1B) return jp_escape(st, p, n, 1, elen, again);
  if (b == 0x0E || b == 0x0F) { st->s = b == 0x0E ? JP_KANA : JP_ASCII; return 1; }
  switch (st->s) {
    case JP_ASCII:
      if (b < 0x80) { euc[0] = b; *ne = 1; return 1; }
      if (!JP_IN(b, 0xA1, 0xDF)) {
        if (b > 0x92) break;
        /* (one of these passes the first step, and is invalid in CP51932) */
        int lead = b == 0x8E;
        st->hop = 1; st->nb = 1; st->b[0] = b;
        return lead && n < 2 ? SP_TC_MORE : jp_bad(elen, again, 1, lead);
      }
      euc[0] = 0x8E; euc[1] = b; *ne = 2;
      return 1;
    case JP_KANA:
      if (!JP_IN(b, 0x21, 0x5F) && !JP_IN(b, 0xA1, 0xDF)) break;
      euc[0] = 0x8E; euc[1] = b | 0x80; *ne = 2;
      return 1;
    default:
      if (JP_IN(b, 0x21, 0x28) || JP_IN(b, 0x30, 0x74) || (st->s == JP_83 && (b == 0x2D || JP_IN(b, 0x79, 0x7C))))
        return jp_two(p, n, euc, ne, elen, again);
      break;
  }
  return jp_bad(elen, again, 1, 0);
}
static int jp_read_stateless(sp_tc_state *st, const uint8_t *p, size_t n, uint8_t *euc, int *ne, int *elen, int *again) {
  (void)st;
  uint8_t b = p[0];
  if (b < 0x80 && b != 0x0E && b != 0x0F && b != 0x1B) { euc[0] = b; *ne = 1; return 1; }
  if (b != 0x90 && b != 0x92) return jp_bad(elen, again, 1, 0);
  for (size_t i = 1; i < 3; i++) {
    if (i >= n) return SP_TC_MORE;
    if (!JP_IN(p[i], 0xA1, 0xFE)) return jp_bad(elen, again, (int)i, 1);
    euc[i - 1] = p[i];
  }
  *ne = 2;
  return 3;
}

/* the step from the hub's bytes: 0 when the encoding does not have the
   character */
static int jp_has(const uint8_t *euc, int ne, int kana) {
  if (ne == 1) return euc[0] != 0x0E && euc[0] != 0x0F && euc[0] != 0x1B;
  return ne == 2 && (euc[0] != 0x8E || kana);
}
static int jp_choose(sp_tc_state *st, uint32_t set, uint8_t *out) {
  if ((st->s & 0xFF) == set) return 0;
  st->s = (st->s & ~0xFFu) | set;
  out[0] = 0x1B; out[1] = set >= JP_78 ? '$' : '('; out[2] = set == JP_KANA ? 'I' : set == JP_78 ? '@' : 'B';
  return 3;
}
static int jp_put(sp_tc_state *st, const uint8_t *euc, int ne, uint8_t *out) {
  int kana = ne == 2 && euc[0] == 0x8E;
  int o = jp_choose(st, ne == 1 ? JP_ASCII : kana ? JP_KANA : st->b[3] ? JP_78 : JP_83, out);
  if (ne == 2 && !kana) out[o++] = euc[0] & 0x7F;
  out[o++] = euc[ne - 1] & 0x7F;
  return o;
}
static int jp_write_2022(sp_tc_state *st, const uint8_t *euc, int ne, uint8_t *out) {
  return jp_has(euc, ne, 0) ? jp_put(st, euc, ne, out) : 0;
}
static int jp_write_50221(sp_tc_state *st, const uint8_t *euc, int ne, uint8_t *out) {
  return jp_has(euc, ne, 1) ? jp_put(st, euc, ne, out) : 0;
}
static int jp_write_stateless(sp_tc_state *st, const uint8_t *euc, int ne, uint8_t *out) {
  if (!jp_has(euc, ne, 0)) return 0;
  if (ne == 1) { out[0] = euc[0]; return 1; }
  out[0] = st->b[3] ? 0x90 : 0x92; out[1] = euc[0]; out[2] = euc[1];
  return 3;
}
/* CP50220 has no half-width katakana: each becomes the full-width one, and
   a voiced or half-voiced mark behind joins it, so a letter that takes one
   waits for the next character (the byte above the set in the state). */
static const uint16_t jp_full[63] = {   /* 0xA1..0xDF */
  0x2123, 0x2156, 0x2157, 0x2122, 0x2126, 0x2572, 0x2521, 0x2523, 0x2525, 0x2527, 0x2529, 0x2563,
  0x2565, 0x2567, 0x2543, 0x213C, 0x2522, 0x2524, 0x2526, 0x2528, 0x252A, 0x252B, 0x252D, 0x252F,
  0x2531, 0x2533, 0x2535, 0x2537, 0x2539, 0x253B, 0x253D, 0x253F, 0x2541, 0x2544, 0x2546, 0x2548,
  0x254A, 0x254B, 0x254C, 0x254D, 0x254E, 0x254F, 0x2552, 0x2555, 0x2558, 0x255B, 0x255E, 0x255F,
  0x2560, 0x2561, 0x2562, 0x2564, 0x2566, 0x2568, 0x2569, 0x256A, 0x256B, 0x256C, 0x256D, 0x256F,
  0x2573, 0x212B, 0x212C
};
static int jp_takes(uint8_t k, uint8_t mark) {
  int ha = JP_IN(k, 0xCA, 0xCE);
  return mark == 0xDE ? ha || JP_IN(k, 0xB6, 0xC4) : mark == 0xDF && ha;
}
static int jp_put_full(sp_tc_state *st, uint8_t k, int mark, uint8_t *out) {
  uint16_t j = (uint16_t)(jp_full[k - 0xA1] + mark);
  uint8_t e[2] = { (uint8_t)(j >> 8 | 0x80), (uint8_t)(j | 0x80) };
  return jp_put(st, e, 2, out);
}
static int jp_write_50220(sp_tc_state *st, const uint8_t *euc, int ne, uint8_t *out) {
  if (!jp_has(euc, ne, 1)) return 0;
  uint8_t held = (uint8_t)(st->s >> 8), k = ne == 2 && euc[0] == 0x8E && euc[1] <= 0xDF ? euc[1] : 0;
  int o = 0;
  st->s &= 0xFF;
  if (held) {
    if (k && jp_takes(held, k)) return jp_put_full(st, held, k == 0xDE ? 1 : 2, out);
    o = jp_put_full(st, held, 0, out);
  }
  if (k && jp_takes(k, 0xDE)) {
    st->s |= (uint32_t)k << 8;
    if (!o) { out[0] = 0; return SP_TC_HELD; }
    return o;
  }
  return o + (k ? jp_put_full(st, k, 0, out + o) : jp_put(st, euc, ne, out + o));
}
static int jp_fin(const sp_tc_enc *e, sp_tc_state *st, uint8_t *out) {
  (void)e;
  uint8_t held = (uint8_t)(st->s >> 8);
  st->s &= 0xFF;
  int o = held ? jp_put_full(st, held, 0, out) : 0;
  return o + jp_choose(st, JP_ASCII, out + o);
}

static const jp_enc jp_encs[] = {
  { "ISO-2022-JP", "EUC-JP", jp_read_2022, jp_write_2022, jp_fin, { "stateless-ISO-2022-JP", "EUC-JP" }, { NULL, NULL }, 0, 2 },
  { "stateless-ISO-2022-JP", "EUC-JP", jp_read_stateless, jp_write_stateless, NULL, { "EUC-JP", NULL }, { NULL, NULL }, 0, 1 },
  { "CP50221", "CP51932", jp_read_5022x, jp_write_50221, jp_fin, { "cp51932", NULL }, { "CP51932", NULL }, 0, 1 },
  { "CP50220", "CP51932", jp_read_5022x, jp_write_50220, jp_fin, { "cp51932", NULL }, { "CP51932", NULL }, 0, 1 },
};
static const sp_tc_mb *jp_hub(const char *name) {
  for (int i = 0; i < SP_TC_MB_JA_COUNT; i++) if (!strcmp(sp_tc_mb_ja_tabs[i].name, name)) return &sp_tc_mb_ja_tabs[i];
  return NULL;
}
static int jp_dec(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n, uint32_t *cp, int *elen, int *again) {
  const jp_enc *j = (const jp_enc *)e->tab;
  uint8_t euc[3];
  int ne = 0, r = j->read(st, p, n, euc, &ne, elen, again), hl, ha;
  if (r <= 0) return r;
  if (!ne) { *cp = SP_TC_NONE; return r; }
  if (ne == 1) { *cp = euc[0]; return r; }
  sp_tc_enc hub = { .tab = jp_hub(j->hub) };
  if (sp_tc_dec_mb(&hub, NULL, euc, (size_t)ne, cp, &hl, &ha) > 0) return r;
  st->hop = j->hop; st->nb = (uint8_t)ne;
  memcpy(st->b, euc, (size_t)ne);
  *elen = r; *again = 0;
  return SP_TC_NOMAP;
}
static int jp_enc_fn(const sp_tc_enc *e, sp_tc_state *st, uint32_t cp, uint8_t *out) {
  const jp_enc *j = (const jp_enc *)e->tab;
  uint8_t euc[4];
  sp_tc_enc hub = { .tab = jp_hub(j->hub) };
  int ne = sp_tc_enc_mb(&hub, NULL, cp, euc);
  if (!ne) return 0;
  int n = j->write(st, euc, ne, out);
  if (n) return n;
  st->hop = 1; st->nb = (uint8_t)ne;
  memcpy(st->b, euc, (size_t)ne);
  return 0;
}

/* ---- between the encodings of the same JIS codes, with no table: CRuby
   goes from EUC-JP to Shift_JIS and to ISO-2022-JP directly, so a code
   Unicode has no character for passes. A character here is the EUC bytes
   as a number, and which of the two JIS sets of 1978 and 1983 it was in,
   which ISO-2022-JP and its stateless form tell apart (sp_tc_state.b[3]). ---- */
#define JP_CODE 0x01000000u
#define JP_OLD  0x02000000u
#define JP_RAW  0x04000000u   /* a byte that is no character, passed on */
static uint32_t jp_code(const uint8_t *euc, int ne) {
  return ne == 1 ? euc[0] : JP_CODE | (ne == 3 ? 0x8F0000u : 0) | (uint32_t)euc[ne - 2] << 8 | euc[ne - 1];
}
static int jp_code_euc(uint32_t c, uint8_t *euc) {
  int ne = 0;
  if (c < 0x80) { euc[0] = (uint8_t)c; return 1; }
  if (c & 0xFF0000) euc[ne++] = 0x8F;
  euc[ne++] = (uint8_t)(c >> 8); euc[ne++] = (uint8_t)c;
  return ne;
}
static int jp_read_euc(sp_tc_state *st, const uint8_t *p, size_t n, uint8_t *euc, int *ne, int *elen, int *again) {
  (void)st;
  if (p[0] < 0x80) { euc[0] = p[0]; *ne = 1; return 1; }
  if (p[0] != 0x8E && p[0] != 0x8F && !JP_IN(p[0], 0xA1, 0xFE)) return jp_bad(elen, again, 1, 0);
  int k = p[0] == 0x8F ? 3 : 2;
  euc[0] = p[0];
  for (int i = 1; i < k; i++) {
    if ((size_t)i >= n) return SP_TC_MORE;
    if (!JP_IN(p[i], 0xA1, 0xFE)) return jp_bad(elen, again, i, 1);
    euc[i] = p[i];
  }
  *ne = k;
  return k;
}
static int jp_read_51932(sp_tc_state *st, const uint8_t *p, size_t n, uint8_t *euc, int *ne, int *elen, int *again) {
  return p[0] == 0x8F ? jp_bad(elen, again, 1, 0) : jp_read_euc(st, p, n, euc, ne, elen, again);
}
static int jp_read_sjis(sp_tc_state *st, const uint8_t *p, size_t n, uint8_t *euc, int *ne, int *elen, int *again) {
  (void)st;
  uint8_t a = p[0];
  if (a < 0x80) { euc[0] = a; *ne = 1; return 1; }
  if (JP_IN(a, 0xA1, 0xDF)) { euc[0] = 0x8E; euc[1] = a; *ne = 2; return 1; }
  if (a == 0x80 || a == 0xA0 || a > 0xFC) return jp_bad(elen, again, 1, 0);
  if (n < 2) return SP_TC_MORE;
  uint8_t b = p[1];
  if (b < 0x40 || b == 0x7F || b > 0xFC) return jp_bad(elen, again, 1, 1);
  if (a >= 0xF0) { *elen = 2; *again = 0; return SP_TC_NOMAP; }
  int row = (a - (a < 0xA0 ? 0x70 : 0xB0)) * 2 - (b < 0x9F), col = b - (b >= 0x9F ? 0x7E : b < 0x7F ? 0x1F : 0x20);
  euc[0] = (uint8_t)(row | 0x80); euc[1] = (uint8_t)(col | 0x80); *ne = 2;
  return 2;
}
static int jp_write_euc(sp_tc_state *st, const uint8_t *euc, int ne, uint8_t *out) {
  (void)st;
  memcpy(out, euc, (size_t)ne);
  return ne;
}
static int jp_write_sjis(sp_tc_state *st, const uint8_t *euc, int ne, uint8_t *out) {
  (void)st;
  if (ne == 1) { out[0] = euc[0]; return 1; }
  if (ne == 3 || (euc[0] == 0x8E && euc[1] > 0xDF)) return 0;
  if (euc[0] == 0x8E) { out[0] = euc[1]; return 1; }
  int row = euc[0] & 0x7F, col = euc[1] & 0x7F;
  out[0] = (uint8_t)((row + 1) / 2 + (row < 0x5F ? 0x70 : 0xB0));
  out[1] = (uint8_t)(row & 1 ? col + (col < 0x60 ? 0x1F : 0x20) : col + 0x7E);
  return 2;
}
static const jp_enc jp_direct[] = {
  { "EUC-JP", "EUC-JP", jp_read_euc, jp_write_euc, NULL, { NULL, NULL }, { NULL, NULL }, 1, 0 },
  { "Shift_JIS", "EUC-JP", jp_read_sjis, jp_write_sjis, NULL, { "EUC-JP", NULL }, { NULL, NULL }, 1, 1 },
  { "CP51932", "CP51932", jp_read_51932, jp_write_euc, NULL, { NULL, NULL }, { NULL, NULL }, 1, 0 },
};
static const jp_enc *jp_find(const char *name) {
  for (size_t i = 0; i < sizeof jp_direct / sizeof jp_direct[0]; i++) if (!strcmp(jp_direct[i].name, name)) return &jp_direct[i];
  for (size_t i = 0; i < sizeof jp_encs / sizeof jp_encs[0]; i++) if (!strcmp(jp_encs[i].name, name)) return &jp_encs[i];
  return NULL;
}
static int jp_dec_direct(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n, uint32_t *cp, int *elen, int *again) {
  uint8_t euc[3];
  int ne = 0, r = ((const jp_enc *)e->tab)->read(st, p, n, euc, &ne, elen, again);
  if (r <= 0) return r;
  *cp = ne ? jp_code(euc, ne) : SP_TC_NONE;
  jp_read_fn read = ((const jp_enc *)e->tab)->read;
  if (ne == 2 && ((read == jp_read_2022 && st->s == JP_78) || (read == jp_read_stateless && p[0] == 0x90))) *cp |= JP_OLD;
  return r;
}
/* (to CP51932 a byte that is none of it passes: CRuby leaves the refusal
   to the step behind, and there is none) */
static int jp_dec_raw(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n, uint32_t *cp, int *elen, int *again) {
  int r = jp_dec_direct(e, st, p, n, cp, elen, again);
  if (r > 0 || !st->hop) return r;
  st->hop = 0;
  *cp = JP_RAW | p[0];
  return 1;
}
static int jp_enc_direct(const sp_tc_enc *e, sp_tc_state *st, uint32_t cp, uint8_t *out) {
  uint8_t euc[4];
  if (cp & JP_RAW) { out[0] = (uint8_t)cp; return 1; }
  /* (a character of its own, such as a replacement's, comes as Unicode) */
  int ne = cp < 0x80 ? 1 : 0;
  if (ne) euc[0] = (uint8_t)cp;
  else if (cp >= JP_CODE) ne = jp_code_euc(cp & 0xFFFFFF, euc);
  else {
    sp_tc_enc hub = { .tab = jp_hub(((const jp_enc *)e->tab)->hub) };
    ne = sp_tc_enc_mb(&hub, NULL, cp, euc);
    if (!ne) return 0;
  }
  st->b[3] = cp >= JP_CODE && (cp & JP_OLD) != 0;
  int n = ((const jp_enc *)e->tab)->write(st, euc, ne, out);
  if (n) return n;
  st->hop = 1; st->nb = (uint8_t)ne;
  memcpy(st->b, euc, (size_t)ne);
  return 0;
}
/* The step from `src` to `dst` both in the group, as CRuby finds it: up to
   what the two share, then down. */
static int jp_link(sp_tc *t) {
  const jp_enc *a = jp_find(t->src.name), *b = jp_find(t->dst.name);
  if (!a || !b || strcmp(a->hub, b->hub)) return 0;
  const char *up[3] = { a->name, a->via[0], a->via[1] }, *down[3] = { b->name, b->via[0], b->via[1] };
  int na = a->hop + 1, nb = b->hop + 1;
  while (na > 1 && nb > 1 && !strcmp(up[na - 2], down[nb - 2])) { na--; nb--; }
  int n = 0;
  t->hub = 0;
  for (int i = 0; i < na; i++) { if (!strcmp(up[i], "EUC-JP")) t->hub = n; t->path[n++] = up[i]; }
  for (int i = nb - 2; i >= 0; i--) t->path[n++] = down[i];
  t->npath = n;
  t->src.dec = n == 2 && !strcmp(b->name, "CP51932") ? jp_dec_raw : jp_dec_direct; t->src.tab = a;
  t->dst.enc = jp_enc_direct; t->dst.tab = b;
  return 1;
}
/* EUC-JP bytes as a character of Unicode, 0 for none */
static uint32_t jp_unicode(const uint8_t *euc, int ne) {
  sp_tc_enc hub = { .tab = jp_hub("EUC-JP") };
  uint32_t cp = 0;
  int elen, again;
  return sp_tc_dec_mb(&hub, NULL, euc, (size_t)ne, &cp, &elen, &again) > 0 ? cp : 0;
}

static int sp_tc_family_ja(const char *name, sp_tc_enc *e) {
  if (sp_tc_mb_lookup(sp_tc_mb_ja_tabs, SP_TC_MB_JA_COUNT, name, e)) {
    if (jp_find(name)) { e->link = jp_link; e->to_unicode = jp_unicode; }
    return 1;
  }
  for (size_t i = 0; i < sizeof jp_encs / sizeof jp_encs[0]; i++) {
    const jp_enc *j = &jp_encs[i];
    if (strcmp(j->name, name)) continue;
    memset(e, 0, sizeof *e);
    e->name = e->tname = j->name;
    e->dec = jp_dec; e->enc = jp_enc_fn; e->fin = j->fin;
    e->tab = j;
    e->via[0] = j->via[0]; e->via[1] = j->via[1];
    e->evia[0] = j->evia[0]; e->evia[1] = j->evia[1];
    e->ascii = j->ascii; e->unit = 1;
    if (jp_find(name)) { e->link = jp_link; e->to_unicode = jp_unicode; }
    return 1;
  }
  return 0;
}
void sp_tc_use_ja(void) { sp_tc_family_add(sp_tc_family_ja); }
