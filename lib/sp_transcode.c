/* sp_transcode.c -- character set conversion: the Unicode forms, the
   single-byte tables and the conversion loop (sp_transcode.h). */
#include <stdlib.h>
#include <string.h>
#include "sp_transcode.h"
#include "sp_transcode_sb.h"

#ifdef SP_TC_STANDALONE
static void sp_tc_oom(void) { abort(); }
#else
void sp_oom_die(void);
static void sp_tc_oom(void) { sp_oom_die(); }
#endif

/* ---- the output buffer ---- */
static void sp_tc_buf_room(sp_tc_buf *b, size_t n) {
  if (b->len + n <= b->cap) return;
  size_t cap = b->cap ? b->cap : 64;
  while (cap < b->len + n) {
    if (cap > (SIZE_MAX >> 1)) sp_tc_oom();
    cap <<= 1;
  }
  uint8_t *p = (uint8_t *)realloc(b->p, cap);
  if (!p) sp_tc_oom();
  b->p = p;
  b->cap = cap;
}
void sp_tc_buf_put(sp_tc_buf *b, const uint8_t *p, size_t n) {
  sp_tc_buf_room(b, n);
  memcpy(b->p + b->len, p, n);
  b->len += n;
}
void sp_tc_buf_free(sp_tc_buf *b) {
  free(b->p);
  b->p = NULL;
  b->len = b->cap = 0;
}

/* ---- UTF-8 ---- */
int sp_tc_utf8_put(uint32_t cp, uint8_t *out) {
  if (cp < 0x80) { out[0] = (uint8_t)cp; return 1; }
  if (cp < 0x800) { out[0] = (uint8_t)(0xC0 | (cp >> 6)); out[1] = (uint8_t)(0x80 | (cp & 0x3F)); return 2; }
  if (cp < 0x10000) {
    out[0] = (uint8_t)(0xE0 | (cp >> 12)); out[1] = (uint8_t)(0x80 | ((cp >> 6) & 0x3F));
    out[2] = (uint8_t)(0x80 | (cp & 0x3F));
    return 3;
  }
  out[0] = (uint8_t)(0xF0 | (cp >> 18)); out[1] = (uint8_t)(0x80 | ((cp >> 12) & 0x3F));
  out[2] = (uint8_t)(0x80 | ((cp >> 6) & 0x3F)); out[3] = (uint8_t)(0x80 | (cp & 0x3F));
  return 4;
}
/* CRuby's reader of UTF-8: a lead byte, then each following byte in the
   range the lead allows. A byte out of range ends the error at the bytes
   before it and is read again. */
int sp_tc_dec_utf8(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n,
                          uint32_t *cp, int *elen, int *again) {
  (void)e; (void)st;
  uint8_t b = p[0];
  if (b < 0x80) { *cp = b; return 1; }
  int need;
  uint8_t lo = 0x80, hi = 0xBF;
  uint32_t c;
  if (b >= 0xC2 && b <= 0xDF) { need = 1; c = b & 0x1Fu; }
  else if (b >= 0xE0 && b <= 0xEF) { need = 2; c = b & 0x0Fu; if (b == 0xE0) lo = 0xA0; else if (b == 0xED) hi = 0x9F; }
  else if (b >= 0xF0 && b <= 0xF4) { need = 3; c = b & 0x07u; if (b == 0xF0) lo = 0x90; else if (b == 0xF4) hi = 0x8F; }
  else { *elen = 1; *again = 0; return SP_TC_BAD; }
  for (int i = 1; i <= need; i++) {
    if ((size_t)i >= n) return SP_TC_MORE;
    uint8_t x = p[i];
    if (x < lo || x > hi) { *elen = i; *again = 1; return SP_TC_BAD; }
    c = (c << 6) | (x & 0x3Fu);
    lo = 0x80; hi = 0xBF;
  }
  *cp = c;
  return need + 1;
}
static int sp_tc_enc_utf8(const sp_tc_enc *e, sp_tc_state *st, uint32_t cp, uint8_t *out) {
  (void)e; (void)st;
  return sp_tc_utf8_put(cp, out);
}

/* ---- US-ASCII and ASCII-8BIT: a high byte is invalid in the first and a
   character with no conversion in the second ---- */
static int sp_tc_dec_ascii(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n,
                           uint32_t *cp, int *elen, int *again) {
  (void)st; (void)n;
  if (p[0] < 0x80) { *cp = p[0]; return 1; }
  *elen = 1; *again = 0;
  return e->tab ? SP_TC_NOMAP : SP_TC_BAD;
}
static int sp_tc_enc_ascii(const sp_tc_enc *e, sp_tc_state *st, uint32_t cp, uint8_t *out) {
  (void)e; (void)st;
  if (cp >= 0x80) return 0;
  out[0] = (uint8_t)cp;
  return 1;
}

/* ---- UTF-16 and UTF-32. st->s: 0 no byte order yet (the forms with a
   mark), 1 big-endian, 2 little-endian ---- */
/* An error inside the first unit of a character is the whole unit, or what
   is left of the input when that is less (CRuby's transcoder reads on to
   the unit's end before it answers); one further in ends at the units
   before it, and the rest is read again. */
static int sp_tc_dec_utf16x(int le, const uint8_t *p, size_t n, uint32_t *cp, int *elen, int *again) {
  *again = 0;
  if (!le && p[0] >= 0xDC && p[0] <= 0xDF) { *elen = n < 2 ? 1 : 2; return SP_TC_BAD; }   /* a low half first */
  if (n < 2) return SP_TC_MORE;
  uint32_t u = le ? (uint32_t)p[0] | ((uint32_t)p[1] << 8) : ((uint32_t)p[0] << 8) | p[1];
  if (u < 0xD800 || u > 0xDFFF) { *cp = u; return 2; }
  if (u >= 0xDC00) { *elen = 2; return SP_TC_BAD; }
  uint32_t v;
  if (le) {
    /* the low half is known at its second byte */
    if (n < 4) return SP_TC_MORE;
    v = (uint32_t)p[2] | ((uint32_t)p[3] << 8);
    if (v < 0xDC00 || v > 0xDFFF) { *elen = 2; *again = 2; return SP_TC_BAD; }
  } else {
    if (n < 3) return SP_TC_MORE;
    if (p[2] < 0xDC || p[2] > 0xDF) { *elen = 2; *again = 1; return SP_TC_BAD; }
    if (n < 4) return SP_TC_MORE;
    v = ((uint32_t)p[2] << 8) | p[3];
  }
  *cp = 0x10000 + ((u - 0xD800) << 10) + (v - 0xDC00);
  return 4;
}
static int sp_tc_dec_utf16(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n,
                           uint32_t *cp, int *elen, int *again) {
  int mode = (int)(intptr_t)e->tab;   /* 1 BE, 2 LE, 0 by the mark */
  if (!mode) {
    /* the form with a mark looks at whole units only */
    if (n < 2) return SP_TC_MORE;
    if (!st->s) {
      *again = 0;
      if (p[0] == 0xFE && p[1] == 0xFF) st->s = 1;
      else if (p[0] == 0xFF && p[1] == 0xFE) st->s = 2;
      else { *elen = 2; return SP_TC_BAD; }
      *cp = SP_TC_NONE;
      return 2;
    }
    mode = (int)st->s;
  }
  return sp_tc_dec_utf16x(mode == 2, p, n, cp, elen, again);
}
static int sp_tc_enc_utf16(const sp_tc_enc *e, sp_tc_state *st, uint32_t cp, uint8_t *out) {
  int mode = (int)(intptr_t)e->tab, o = 0;
  if (!mode) {
    if (!st->s) { st->s = 1; out[o++] = 0xFE; out[o++] = 0xFF; }
    mode = 1;
  }
  uint32_t u[2];
  int nu = 1;
  if (cp >= 0x10000) { cp -= 0x10000; u[0] = 0xD800 + (cp >> 10); u[1] = 0xDC00 + (cp & 0x3FF); nu = 2; }
  else u[0] = cp;
  for (int i = 0; i < nu; i++) {
    if (mode == 2) { out[o++] = (uint8_t)u[i]; out[o++] = (uint8_t)(u[i] >> 8); }
    else { out[o++] = (uint8_t)(u[i] >> 8); out[o++] = (uint8_t)u[i]; }
  }
  return o;
}
/* how many of the n bytes at p (n <= 4) can start a UTF-32 character:
   n when all of them can */
static int sp_tc_utf32_prefix(int le, const uint8_t *p, int n) {
  if (le) {
    if (n >= 3 && (p[2] > 0x10 || (p[2] == 0 && p[1] >= 0xD8 && p[1] <= 0xDF))) return 2;
    if (n >= 4 && p[3]) return 3;
  } else {
    if (p[0]) return 0;
    if (n >= 2 && p[1] > 0x10) return 1;
    if (n >= 3 && !p[1] && p[2] >= 0xD8 && p[2] <= 0xDF) return 2;
  }
  return n;
}
static int sp_tc_dec_utf32(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n,
                           uint32_t *cp, int *elen, int *again) {
  int mode = (int)(intptr_t)e->tab;
  int k = n < 4 ? (int)n : 4;
  *elen = k; *again = 0;
  if (!mode) {
    /* the form with a mark looks at whole units only */
    if (k < 4) return SP_TC_MORE;
    if (!st->s) {
      static const uint8_t be[4] = { 0, 0, 0xFE, 0xFF }, le[4] = { 0xFF, 0xFE, 0, 0 };
      if (memcmp(p, be, 4) && memcmp(p, le, 4)) return SP_TC_BAD;
      st->s = p[0] ? 2 : 1;
      *cp = SP_TC_NONE;
      return 4;
    }
    mode = (int)st->s;
  }
  if (sp_tc_utf32_prefix(mode == 2, p, k) < k) return SP_TC_BAD;
  if (k < 4) return SP_TC_MORE;
  *cp = mode == 2 ? (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16)
                  : ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
  return 4;
}
static int sp_tc_enc_utf32(const sp_tc_enc *e, sp_tc_state *st, uint32_t cp, uint8_t *out) {
  int mode = (int)(intptr_t)e->tab, o = 0;
  if (!mode) {
    if (!st->s) { st->s = 1; out[o++] = 0; out[o++] = 0; out[o++] = 0xFE; out[o++] = 0xFF; }
    mode = 1;
  }
  if (mode == 2) { out[o++] = (uint8_t)cp; out[o++] = (uint8_t)(cp >> 8); out[o++] = (uint8_t)(cp >> 16); out[o++] = 0; }
  else { out[o++] = 0; out[o++] = (uint8_t)(cp >> 16); out[o++] = (uint8_t)(cp >> 8); out[o++] = (uint8_t)cp; }
  return o;
}

/* ---- CESU-8: UTF-8 whose characters above U+FFFF are the two halves of
   a UTF-16 pair, three bytes each ---- */
static int sp_tc_dec_cesu8(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n,
                           uint32_t *cp, int *elen, int *again) {
  uint8_t b = p[0];
  if (b != 0xED) {
    if (b >= 0xF0) { *elen = 1; *again = 0; return SP_TC_BAD; }
    return sp_tc_dec_utf8(e, st, p, n, cp, elen, again);
  }
  if (n < 2) return SP_TC_MORE;
  if (p[1] < 0x80 || p[1] > 0xBF) { *elen = 1; *again = 1; return SP_TC_BAD; }
  if (p[1] <= 0x9F) {   /* U+D000..U+D7FF */
    if (n < 3) return SP_TC_MORE;
    if (p[2] < 0x80 || p[2] > 0xBF) { *elen = 2; *again = 1; return SP_TC_BAD; }
    *cp = 0xD000u | ((uint32_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3Fu);
    return 3;
  }
  if (p[1] > 0xAF) { *elen = 1; *again = 1; return SP_TC_BAD; }   /* a low half first */
  static const uint8_t lo[6] = { 0xED, 0xA0, 0x80, 0xED, 0xB0, 0x80 }, hi[6] = { 0xED, 0xAF, 0xBF, 0xED, 0xBF, 0xBF };
  for (int i = 2; i < 6; i++) {
    if ((size_t)i >= n) return SP_TC_MORE;
    if (p[i] < lo[i] || p[i] > hi[i]) { *elen = i; *again = 1; return SP_TC_BAD; }
  }
  uint32_t h = ((uint32_t)(p[1] & 0x0F) << 6) | (p[2] & 0x3Fu), l = ((uint32_t)(p[4] & 0x0F) << 6) | (p[5] & 0x3Fu);
  *cp = 0x10000 + (h << 10) + l;
  return 6;
}
static int sp_tc_enc_cesu8(const sp_tc_enc *e, sp_tc_state *st, uint32_t cp, uint8_t *out) {
  (void)e; (void)st;
  if (cp < 0x10000) return sp_tc_utf8_put(cp, out);
  cp -= 0x10000;
  sp_tc_utf8_put(0xD800 + (cp >> 10), out);
  sp_tc_utf8_put(0xDC00 + (cp & 0x3FF), out + 3);
  return 6;
}

/* ---- the single-byte tables ---- */
static int sp_tc_dec_sb(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n,
                        uint32_t *cp, int *elen, int *again) {
  (void)st; (void)n;
  uint16_t u = ((const sp_tc_sb *)e->tab)->dec[p[0]];
  if (u == 0xFFFF) { *elen = 1; *again = 0; return SP_TC_NOMAP; }
  *cp = u;
  return 1;
}
static int sp_tc_enc_sb(const sp_tc_enc *e, sp_tc_state *st, uint32_t cp, uint8_t *out) {
  (void)st;
  const sp_tc_sb *t = (const sp_tc_sb *)e->tab;
  if (t->ascii && cp < 0x80) { out[0] = (uint8_t)cp; return 1; }
  if (cp > 0xFFFF) return 0;
  int lo = 0, hi = (int)t->n - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    if (t->ecp[mid] == cp) { out[0] = t->eb[mid]; return 1; }
    if (t->ecp[mid] < cp) lo = mid + 1; else hi = mid - 1;
  }
  for (int i = 0; i < t->nxtra; i++)
    if (t->xtra[i].cp == cp) { memcpy(out, t->xtra[i].b, t->xtra[i].n); return t->xtra[i].n; }
  return 0;
}

/* ---- the multi-byte tables (the table files call sp_tc_mb_lookup) ---- */
int sp_tc_dec_mb(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n,
                        uint32_t *cp, int *elen, int *again) {
  (void)st;
  const sp_tc_mb *t = (const sp_tc_mb *)e->tab;
  uint32_t u = t->l1[p[0]];
  int i = 1;
  for (;;) {
    if (u < 0xD800 || u >= 0xE000) { *cp = u; return i; }
    if (u == SP_TC_U_INVALID) { *elen = i > 1 ? i - 1 : 1; *again = i > 1; return SP_TC_BAD; }
    if (u == SP_TC_U_UNDEF) { *elen = i; *again = 0; return SP_TC_NOMAP; }
    if (u >= SP_TC_U_ASTRAL) { *cp = t->astral[u - SP_TC_U_ASTRAL]; return i; }
    if ((size_t)i >= n) return SP_TC_MORE;
    uint8_t b = p[i++];
    if (t->gb && i == 2 && b >= 0x30 && b <= 0x39) {
      /* GB18030's four bytes: lead, digit, 0x81..0xFE, digit */
      if (n < 3) return SP_TC_MORE;
      if (p[2] < 0x81 || p[2] > 0xFE) { *elen = 2; *again = 1; return SP_TC_BAD; }
      if (n < 4) return SP_TC_MORE;
      if (p[3] < 0x30 || p[3] > 0x39) { *elen = 3; *again = 1; return SP_TC_BAD; }
      uint32_t lin = (((uint32_t)(p[0] - 0x81) * 10 + (uint32_t)(p[1] - 0x30)) * 126 + (uint32_t)(p[2] - 0x81)) * 10 +
                     (uint32_t)(p[3] - 0x30);
      int lo = 0, hi = (int)t->ndrun - 1;
      while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        const sp_tc_range *r = &t->drun[mid];
        if (lin < r->lin) hi = mid - 1;
        else if (lin >= r->lin + r->n) lo = mid + 1;
        else { *cp = r->cp + (lin - r->lin); return 4; }
      }
      *elen = 4; *again = 0;
      return SP_TC_NOMAP;
    }
    const sp_tc_row *r = &t->rows[u - SP_TC_U_ROW];
    u = (b < r->lo || b > r->hi) ? SP_TC_U_INVALID : t->units[r->off + (uint32_t)(b - r->lo)];
  }
}
int sp_tc_enc_mb(const sp_tc_enc *e, sp_tc_state *st, uint32_t cp, uint8_t *out) {
  (void)st;
  const sp_tc_mb *t = (const sp_tc_mb *)e->tab;
  if (cp < 0x80) { out[0] = (uint8_t)cp; return 1; }
  uint32_t code = 0;
  if (cp <= 0xFFFF) {
    uint16_t pi = t->pidx[cp >> 8];
    if (pi) code = t->pages[(size_t)(pi - 1) * 256 + (cp & 0xFF)];
  } else {
    int lo = 0, hi = (int)t->neast - 1;
    while (lo <= hi) {
      int mid = (lo + hi) >> 1;
      if (t->east[mid].cp == cp) { code = t->east[mid].code; break; }
      if (t->east[mid].cp < cp) lo = mid + 1; else hi = mid - 1;
    }
  }
  if (code) {
    if (code < 0x100) { out[0] = (uint8_t)code; return 1; }
    if (t->euc && !(code & 0x8000)) {
      out[0] = 0x8F; out[1] = (uint8_t)((code >> 8) | 0x80); out[2] = (uint8_t)code;
      return 3;
    }
    out[0] = (uint8_t)(code >> 8); out[1] = (uint8_t)code;
    return 2;
  }
  if (t->gb) {
    int lo = 0, hi = (int)t->nerun - 1;
    while (lo <= hi) {
      int mid = (lo + hi) >> 1;
      const sp_tc_range *r = &t->erun[mid];
      if (cp < r->cp) hi = mid - 1;
      else if (cp >= r->cp + r->n) lo = mid + 1;
      else {
        uint32_t lin = r->lin + (cp - r->cp);
        out[3] = (uint8_t)(0x30 + lin % 10); lin /= 10;
        out[2] = (uint8_t)(0x81 + lin % 126); lin /= 126;
        out[1] = (uint8_t)(0x30 + lin % 10); lin /= 10;
        out[0] = (uint8_t)(0x81 + lin);
        return 4;
      }
    }
  }
  return 0;
}
int sp_tc_mb_lookup(const sp_tc_mb *tabs, int n, const char *name, sp_tc_enc *e) {
  for (int i = 0; i < n; i++) {
    if (strcmp(tabs[i].name, name)) continue;
    memset(e, 0, sizeof *e);
    e->name = tabs[i].name; e->tname = tabs[i].tname;
    e->dec = sp_tc_dec_mb; e->enc = sp_tc_enc_mb;
    e->tab = &tabs[i];
    e->ascii = 1; e->unit = 1;
    return 1;
  }
  return 0;
}

/* ---- finding an encoding ---- */
#define SP_TC_MAX_FAMILIES 8
static sp_tc_family_fn sp_tc_families[SP_TC_MAX_FAMILIES];
void sp_tc_family_add(sp_tc_family_fn fn) {
  for (int i = 0; i < SP_TC_MAX_FAMILIES; i++) {
    if (sp_tc_families[i] == fn) return;
    if (!sp_tc_families[i]) { sp_tc_families[i] = fn; return; }
  }
}
int sp_tc_group_of(const char *name) {
  static const char *const g[][10] = {
    { "EUC-JP", "Shift_JIS", "Windows-31J", "eucJP-ms", "CP51932", "EUC-JIS-2004", "ISO-2022-JP", "CP50220", "CP50221",
      "stateless-ISO-2022-JP" },
    { "EUC-KR", "CP949" },
    { "GB2312", "GB12345", "GBK", "GB18030" },
    { "Big5", "Big5-HKSCS", "Big5-UAO", "CP950", "CP951" },
    { "UTF8-MAC" },
  };
  for (int k = 0; k < 5; k++)
    for (int i = 0; i < 10 && g[k][i]; i++)
      if (!strcmp(g[k][i], name)) return k + 1;
  return 0;
}
static const struct { const char *name; sp_tc_dec_fn dec; sp_tc_enc_fn enc; intptr_t tab; uint8_t ascii, unit; } sp_tc_builtin[] = {
  { "UTF-8", sp_tc_dec_utf8, sp_tc_enc_utf8, 0, 1, 1 },
  { "US-ASCII", sp_tc_dec_ascii, sp_tc_enc_ascii, 0, 1, 1 },
  { "ASCII-8BIT", sp_tc_dec_ascii, sp_tc_enc_ascii, 1, 1, 1 },
  { "UTF-16BE", sp_tc_dec_utf16, sp_tc_enc_utf16, 1, 0, 2 },
  { "UTF-16LE", sp_tc_dec_utf16, sp_tc_enc_utf16, 2, 0, 2 },
  { "UTF-16", sp_tc_dec_utf16, sp_tc_enc_utf16, 0, 0, 2 },
  { "UTF-32BE", sp_tc_dec_utf32, sp_tc_enc_utf32, 1, 0, 4 },
  { "UTF-32LE", sp_tc_dec_utf32, sp_tc_enc_utf32, 2, 0, 4 },
  { "UTF-32", sp_tc_dec_utf32, sp_tc_enc_utf32, 0, 0, 4 },
  { "CESU-8", sp_tc_dec_cesu8, sp_tc_enc_cesu8, 0, 1, 1 },
};
int sp_tc_lookup(const char *name, sp_tc_enc *e) {
  for (size_t i = 0; i < sizeof sp_tc_builtin / sizeof sp_tc_builtin[0]; i++) {
    if (strcmp(sp_tc_builtin[i].name, name)) continue;
    memset(e, 0, sizeof *e);
    e->name = e->tname = sp_tc_builtin[i].name;
    e->dec = sp_tc_builtin[i].dec; e->enc = sp_tc_builtin[i].enc;
    e->tab = (const void *)sp_tc_builtin[i].tab;
    e->ascii = sp_tc_builtin[i].ascii; e->unit = sp_tc_builtin[i].unit;
    return 1;
  }
  for (int i = 0; i < SP_TC_SB_COUNT; i++) {
    if (strcmp(sp_tc_sb_tabs[i].name, name)) continue;
    memset(e, 0, sizeof *e);
    e->name = sp_tc_sb_tabs[i].name; e->tname = sp_tc_sb_tabs[i].tname;
    e->dec = sp_tc_dec_sb; e->enc = sp_tc_enc_sb;
    e->tab = &sp_tc_sb_tabs[i];
    e->ascii = sp_tc_sb_tabs[i].ascii; e->unit = 1;
    /* CRuby reaches EBCDIC through ISO-8859-1 */
    if (!strcmp(name, "IBM037")) { e->tname = "IBM037"; e->via[0] = "ISO-8859-1"; }
    return 1;
  }
  for (int i = 0; i < SP_TC_MAX_FAMILIES && sp_tc_families[i]; i++)
    if (sp_tc_families[i](name, e)) return 1;
  return 0;
}

/* ---- a conversion ---- */
int sp_tc_open(sp_tc *t, const char *src, const char *dst) {
  memset(t, 0, sizeof *t);
  if (!sp_tc_lookup(src, &t->src) || !sp_tc_lookup(dst, &t->dst)) return 0;
  /* the transcoders' names, as CRuby's path search lists them: to UTF-8
     and from it, each side through what it goes through */
  if (t->src.link && t->dst.link && t->src.link(t)) return 1;
  int n = 0;
  int su = !strcmp(t->src.name, "UTF-8"), du = !strcmp(t->dst.name, "UTF-8");
  if (!su) {
    t->path[n++] = t->src.tname;
    for (int i = 0; i < 2 && t->src.via[i]; i++) t->path[n++] = t->src.via[i];
  }
  t->src_hops = n;
  t->path[n++] = "UTF-8";
  if (!du) {
    for (int i = 1; i >= 0; i--)
      if (t->dst.via[i]) t->path[n++] = t->dst.evia[i] ? t->dst.evia[i] : t->dst.via[i];
    t->path[n++] = t->dst.tname;
  }
  t->npath = n;
  t->hub = t->src_hops + 1;
  return 1;
}
static inline int sp_tc_emit1(sp_tc *t, sp_tc_buf *out, uint32_t cp) {
  uint8_t b[SP_TC_MAXOUT];
  int n = t->dst.enc(&t->dst, &t->ds, cp, b);
  if (n && n != SP_TC_HELD) sp_tc_buf_put(out, b, (size_t)n);
  return n != 0;
}
static void sp_tc_emit(sp_tc *t, sp_tc_buf *out, uint32_t cp, int *ok) { if (!sp_tc_emit1(t, out, cp)) *ok = 0; }
static void sp_tc_puts(sp_tc *t, sp_tc_buf *out, const char *s) {
  int ok = 1;
  for (; *s; s++) sp_tc_emit(t, out, (uint8_t)*s, &ok);
}
static void sp_tc_open_quote(sp_tc *t, sp_tc_buf *out) {
  if (t->started) return;
  t->started = 1;
  if (t->xml & SP_TC_XML_ATTR_QUOTE) sp_tc_puts(t, out, "\"");
}
int sp_tc_put(sp_tc *t, sp_tc_buf *out, uint32_t cp) {
  int ok = 1;
  sp_tc_open_quote(t, out);
  sp_tc_emit(t, out, cp, &ok);
  return ok;
}
void sp_tc_put_bytes(sp_tc *t, sp_tc_buf *out, const uint8_t *p, size_t n) {
  sp_tc_open_quote(t, out);
  sp_tc_buf_put(out, p, n);
}
/* the name of the encoding a step that failed reads, from its place in the
   path (CRuby spells CP51932 both ways: as a step's end, and as its start) */
const char *sp_tc_step_from(const char *n) { return strcmp(n, "cp51932") ? n : "CP51932"; }
/* one code point through the decorators and the encoder; 0 when the
   destination has no such character */
static int sp_tc_out(sp_tc *t, sp_tc_buf *out, uint32_t cp) {
  sp_tc_open_quote(t, out);
  if (t->xml & (SP_TC_XML_TEXT | SP_TC_XML_ATTR_CONTENT)) {
    const char *esc = cp == '&' ? "&amp;" : cp == '<' ? "&lt;" : cp == '>' ? "&gt;"
                    : !(t->xml & SP_TC_XML_ATTR_CONTENT) ? NULL : cp == '"' ? "&quot;" : cp == '\'' ? "&apos;" : NULL;
    if (esc) { sp_tc_puts(t, out, esc); return 1; }
  }
  if (cp == '\n' && (t->nl == SP_TC_NL_CRLF || t->nl == SP_TC_NL_CR)) {
    int ok = 1;
    sp_tc_emit(t, out, '\r', &ok);
    if (t->nl == SP_TC_NL_CRLF) sp_tc_emit(t, out, '\n', &ok);
    return ok;
  }
  return sp_tc_emit1(t, out, cp);
}
sp_tc_mark sp_tc_marked(const sp_tc *t, const sp_tc_buf *out) {
  sp_tc_mark m = { t->ds, out->len, t->started, t->cr };
  return m;
}
void sp_tc_back_to(sp_tc *t, sp_tc_buf *out, const sp_tc_mark *m) {
  t->ds = m->ds;
  out->len = m->len;
  t->started = m->started;
  t->cr = m->cr;
}
int sp_tc_run(sp_tc *t, const uint8_t **pp, const uint8_t *end, sp_tc_buf *out, int partial, sp_tc_err *err) {
  const uint8_t *p = *pp;
  int universal = t->nl == SP_TC_NL_UNIVERSAL || t->nl == SP_TC_NL_LF;
  t->ss.partial = (uint8_t)partial;
  size_t lim = t->lim ? t->lim : (size_t)-1;
  int bare = !t->xml && !t->nl, plain = bare && t->src.ascii && t->dst.ascii && !t->lim;
  for (;;) {
    if (out->len >= lim) { *pp = p; return SP_TC_FULL; }
    if (p >= end) break;
    if (plain && *p < 0x80) {
      const uint8_t *q = p + 1;
      while (q < end && *q < 0x80) q++;
      sp_tc_buf_put(out, p, (size_t)(q - p));
      p = q;
      continue;
    }
    uint32_t cp = 0;
    int elen = 0, again = 0;
    int n = t->src.dec(&t->src, &t->ss, p, (size_t)(end - p), &cp, &elen, &again);
    if (n > 0) {
      if (cp == SP_TC_NONE) { p += n; continue; }
      sp_tc_mark held;
      int was_held = 0;
      if (universal) {
        /* CR LF and a lone CR read as LF */
        if (t->cr && (cp == '\n' || t->hold_cr)) {
          if (t->hold_cr) { held = sp_tc_marked(t, out); was_held = 1; }
          t->cr = 0;
          if (t->hold_cr) sp_tc_out(t, out, '\n');
          if (cp == '\n') { p += n; continue; }
        }
        t->cr = cp == '\r';
        if (t->cr && t->hold_cr) { p += n; continue; }
        if (t->cr) cp = '\n';
      }
      if (!(bare ? sp_tc_emit1(t, out, cp) : sp_tc_out(t, out, cp))) {
        memset(err, 0, sizeof *err);
        err->kind = SP_TC_UNDEF;
        err->skip = (size_t)n;
        if (t->ds.hop) {   /* a later step has no such character */
          err->hop = t->hub;
          err->nbytes = t->ds.nb;
          memcpy(err->bytes, t->ds.b, t->ds.nb);
          err->cp = t->src.link && cp >= 0x110000 ? t->src.to_unicode(t->ds.b, t->ds.nb) : cp;
          t->ds.hop = 0;
        } else {
          err->hop = t->src_hops;
          err->cp = cp;
          err->nbytes = sp_tc_utf8_put(cp, err->bytes);
        }
        if (was_held) sp_tc_back_to(t, out, &held);   /* (what comes behind the error can be the LF of the CR) */
        *pp = p;
        return SP_TC_UNDEF;
      }
      p += n;
      continue;
    }
    if (partial && (n == SP_TC_MORE || (n == SP_TC_BAD && (size_t)(end - p) < t->src.unit))) {
      t->ss.hop = 0;
      break;
    }
    memset(err, 0, sizeof *err);
    err->hop = 0;
    if (n == SP_TC_MORE) {
      err->kind = SP_TC_INCOMPLETE;
      elen = (int)(end - p);
    } else {
      err->kind = n == SP_TC_BAD ? SP_TC_INVALID : SP_TC_UNDEF;
    }
    if (elen > (int)sizeof err->bytes) elen = (int)sizeof err->bytes;
    memcpy(err->bytes, p, (size_t)elen);
    err->nbytes = elen;
    if (again > 0 && n == SP_TC_BAD) {
      memcpy(err->again, p + elen, (size_t)again);
      err->nagain = again;
    }
    err->skip = (size_t)elen;
    if (t->ss.hop) {   /* read, and undefined in a later step */
      err->hop = t->ss.hop;
      err->nbytes = t->ss.nb;
      memcpy(err->bytes, t->ss.b, t->ss.nb);
      t->ss.hop = 0;
    }
    *pp = p;
    return err->kind;
  }
  *pp = p;
  return SP_TC_DONE;
}
void sp_tc_flush_cr(sp_tc *t, sp_tc_buf *out) {
  if (t->cr && t->hold_cr) sp_tc_out(t, out, '\n');
  t->cr = 0;
}
void sp_tc_finish(sp_tc *t, sp_tc_buf *out) {
  sp_tc_flush_cr(t, out);
  sp_tc_open_quote(t, out);
  if (t->dst.fin) {
    uint8_t b[SP_TC_MAXOUT];
    int n = t->dst.fin(&t->dst, &t->ds, b);
    if (n) sp_tc_buf_put(out, b, (size_t)n);
  }
  if (t->xml & SP_TC_XML_ATTR_QUOTE) sp_tc_puts(t, out, "\"");
}

/* ---- one character at a time ---- */
int sp_tc_char_len(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n) {
  uint32_t cp;
  int elen = 0, again = 0;
  int r = e->dec(e, st, p, n, &cp, &elen, &again);
  if (r > 0) return r;
  if (r == SP_TC_NOMAP) return elen;   /* a character CRuby has no conversion for is still one */
  if (r == SP_TC_MORE) return 0;
  return -elen;
}
int sp_tc_valid(const sp_tc_enc *e, const uint8_t *p, size_t n) {
  sp_tc_state st = { 0 };
  const uint8_t *end = p + n;
  while (p < end) {
    int r = sp_tc_char_len(e, &st, p, (size_t)(end - p));
    if (r <= 0) return 0;
    p += r;
  }
  return 1;
}
