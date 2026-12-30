/* sp_str_mb.c: String methods on a String in a multibyte or wide encoding.
 *
 * Bytes in an encoding past the three carry its name (sp_String.enc) and are
 * BINARY to whatever does not ask. In a single-byte encoding that is right,
 * each byte is a character. In Shift_JIS, EUC, GBK, Big5, UTF-16 and UTF-32 it
 * is not: `s[1]` is two bytes, and the second byte of a Shift_JIS character
 * can read as a letter or a backslash.
 *
 * Each method that reads characters asks sp_str_mb first, one load of a
 * pointer that is NULL in a program with no such String, and comes here with
 * one. The answer is the same method's over the String's image: a UTF-8 String
 * with one character for each of its own (sp_enc_ops.image), and the answer's
 * characters written back in the encoding (sp_enc_ops.unimage). ASCII is
 * itself in an image, so an ASCII argument is taken as it is.
 */
#include <string.h>
#include <stdlib.h>
#include "sp_compat.h"
#include "sp_types.h"
#include "sp_alloc.h"
#include "sp_gc.h"
#include "sp_array.h"
#include "sp_str.h"
#include "sp_string.h"
const char *sp_str_splice_at(const char *s, sp_int from, sp_int n, const char *val, int range_form);  /* lib/sp_cold.c */

/* Whether the characters of s are not its bytes: a multibyte encoding, and
   not only ASCII in one that has it. */
int sp_str_mb_p(const char *s) {
  if (!s || !sp_str_is_binary(s)) return 0;
  unsigned tag = sp_str_enc_tag(s);
  return tag && sp_enc_ops_p->multibyte(tag) && !sp_str_ascii_only(s);
}
/* (ASCII with a name reads as text, so that it meets an image as one) */
static const char *sp_mb_in(const char *s) {
  if (sp_str_mb_p(s)) return sp_enc_ops_p->image(s);
  return s && sp_str_enc_tag(s) && sp_str_ascii_only(s) ? sp_str_as_text(sp_str_dup(s)) : s;
}
/* an argument of a method on s, which must be compatible with it */
static const char *sp_mb_arg(const char *s, const char *a) {
  if (!a) return NULL;
  sp_str_search_check(s, a);
  return sp_mb_in(a);
}
/* the String that names the answer's encoding: the one that is not all ASCII */
static const char *sp_mb_of(const char *s, const char *a) { return sp_str_mb_p(s) || !a || !sp_str_mb_p(a) ? s : a; }
static const char *sp_mb_out(const char *of, const char *r) { return r ? sp_enc_ops_p->unimage(r, of) : NULL; }
static sp_StrArray *sp_mb_out_arr(const char *of, sp_StrArray *a) {
  SP_GC_ROOT_STR(of); SP_GC_ROOT(a);
  for (sp_int i = 0; i < a->len; i++) {
    const char *e = SP_SEB(a->data[i]);
    if (e) sp_StrArray_set_e(a, i, sp_String_new_shared(sp_mb_out(of, e)));
  }
  return a;
}
#define MB(s) SP_GC_ROOT_STR(s); const char *m = sp_mb_in(s); SP_GC_ROOT_STR(m)
#define MB_ARG(v, a) SP_GC_ROOT_STR(a); const char *v = sp_mb_arg(s, a); SP_GC_ROOT_STR(v)

/* ---- one character ---- */
static size_t sp_mb_char_width(const char *s, size_t blen, size_t at) {
  return sp_enc_ops_p->char_width(sp_str_enc_tag(s), s + at, blen - at);
}
static sp_int sp_mb_length(const char *s, size_t blen) {
  sp_int n = 0;
  for (size_t at = 0; at < blen; n++) at += sp_mb_char_width(s, blen, at);
  return n;
}
static size_t sp_mb_char_offset(const char *s, sp_int n) {
  size_t bl = sp_str_byte_len(s), at = 0;
  for (; n > 0 && at < bl; n--) at += sp_mb_char_width(s, bl, at);
  return at;
}
/* the codes of the characters: a code point in a Unicode encoding, the
   character's bytes as one number in any other */
static sp_IntArray *sp_mb_codepoints(const char *s) {
  SP_GC_ROOT_STR(s);
  sp_IntArray *a = sp_IntArray_new();
  SP_GC_ROOT(a);
  size_t bl = sp_str_byte_len(s);
  for (size_t at = 0; at < bl;) {
    size_t w;
    sp_int c = sp_enc_ops_p->char_code(s, at, bl, &w);
    sp_IntArray_push(a, c);
    at += w;
  }
  return a;
}
static sp_int sp_mb_ord(const char *s) { size_t w; return sp_enc_ops_p->char_code(s, 0, sp_str_byte_len(s), &w); }

/* ---- slices ---- */
static const char *sp_mb_sub_range(const char *s, sp_int start, sp_int len) { MB(s); return sp_mb_out(s, sp_str_sub_range(m, start, len)); }
static const char *sp_mb_splice_at(const char *s, sp_int from, sp_int n, const char *val, int range_form) {
  MB(s); MB_ARG(v, val);
  return sp_mb_out(sp_mb_of(s, val), sp_str_splice_at(m, from, n, v, range_form));
}
static sp_StrArray *sp_mb_chars(const char *s) {
  SP_GC_ROOT_STR(s);
  sp_StrArray *r = sp_StrArray_new();
  SP_GC_ROOT(r);
  size_t bl = sp_str_byte_len(s);
  for (size_t at = 0; at < bl;) {
    size_t w = sp_mb_char_width(s, bl, at);
    sp_StrArray_push_e(r, sp_String_new_shared(sp_str_byteslice(s, (sp_int)at, (sp_int)w)));
    at += w;
  }
  return r;
}
static const char *sp_mb_reverse(const char *s) { MB(s); return sp_mb_out(s, sp_str_reverse(m)); }
static const char *sp_mb_chop(const char *s) { MB(s); return sp_mb_out(s, sp_str_chop(m)); }

/* ---- searches ---- */
static sp_bool sp_mb_include(const char *s, const char *a) { MB(s); MB_ARG(v, a); return !sp_str_sub_broken(a) && sp_str_include(m, v); }
static sp_bool sp_mb_start_with(const char *s, const char *a) { MB(s); MB_ARG(v, a); return sp_str_start_with(m, v); }
static sp_bool sp_mb_end_with(const char *s, const char *a) { MB(s); MB_ARG(v, a); return sp_str_end_with(m, v); }
static sp_int sp_mb_index_from(const char *s, const char *a, sp_int start) { MB(s); MB_ARG(v, a); return sp_str_sub_broken(a) ? -1 : sp_str_index_from(m, v, start); }
static sp_int sp_mb_rindex(const char *s, const char *a) { MB(s); MB_ARG(v, a); return sp_str_sub_broken(a) ? -1 : sp_str_rindex(m, v); }
static sp_oint sp_mb_rindex_from(const char *s, const char *a, sp_int pos) { MB(s); MB_ARG(v, a); return sp_str_sub_broken(a) ? sp_oint_nil() : sp_str_rindex_from(m, v, pos); }
static sp_StrArray *sp_mb_partition(const char *s, const char *a, int last) {
  MB(s); MB_ARG(v, a);
  sp_StrArray *r = sp_mb_out_arr(s, last ? sp_str_rpartition(m, v) : sp_str_partition(m, v));
  SP_GC_ROOT(r);
  /* the separator found is the argument itself, in its encoding */
  if (!sp_str_byte_len(a) || sp_str_byte_len(SP_SEB(r->data[1]))) sp_StrArray_set_e(r, 1, sp_String_new_shared(a));
  return r;
}
static sp_StrArray *sp_mb_split_limit(const char *s, const char *a, sp_int n) {
  sp_str_check_valid(a);
  sp_str_check_valid(s);
  MB(s); MB_ARG(v, a);
  return sp_mb_out_arr(s, sp_str_split_limit(m, v, n));
}

/* ---- a search for a Regexp ---- */
#define SP_IMAGE_STEP 16
#define SP_IMAGE_KEPT 4
/* A loop over the matches of one String searches once a match: the images of
   the last few Strings are kept, each by its String's hash, which the String
   keeps too. */
static const sp_str_image *sp_mb_image(const char *s, size_t bl) {
  static SP_TLS sp_str_image kept[SP_IMAGE_KEPT];
  static SP_TLS unsigned turn;
  unsigned tag = sp_str_enc_tag(s);
  uint64_t h = sp_str_hash(s);
  for (int i = 0; i < SP_IMAGE_KEPT; i++)
    if (kept[i].bytes && kept[i].hash == h && kept[i].src_len == bl && kept[i].tag == tag) return &kept[i];
  SP_GC_ROOT_STR(s);
  const char *img = sp_enc_ops_p->image(s);
  size_t n = sp_str_byte_len(img), at = 0, to = 0, k = 0;
  sp_str_image *im = &kept[turn++ % SP_IMAGE_KEPT];
  free(im->bytes);
  free(im->marks);
  im->bytes = (char *)malloc(n + 1);
  im->marks = (uint32_t (*)[2])malloc((bl / SP_IMAGE_STEP + 1) * sizeof *im->marks);
  if (!im->bytes || !im->marks) sp_oom_die();
  memcpy(im->bytes, img, n + 1);
  im->len = n; im->nmarks = 0; im->hash = h; im->src_len = bl; im->tag = tag;
  for (; at < bl; k++) {
    if (k % SP_IMAGE_STEP == 0) { im->marks[im->nmarks][0] = (uint32_t)at; im->marks[im->nmarks++][1] = (uint32_t)to; }
    at += sp_mb_char_width(s, bl, at);
    to += sp_utf8_advance(im->bytes + to);
  }
  return im;
}
/* The character at or ahead of byte `at` of one side (0 the String, 1 its
   image): its place on that side in *a, and on the other in *b */
static void sp_mb_image_seek(const sp_str_image *im, const char *s, int side, size_t at, size_t *a, size_t *b) {
  size_t lo = 0, hi = im->nmarks;
  while (hi - lo > 1) {
    size_t mid = (lo + hi) / 2;
    if (im->marks[mid][side] <= at) lo = mid; else hi = mid;
  }
  size_t p = im->marks[lo][0], q = im->marks[lo][1];
  while (p < im->src_len) {
    size_t pw = sp_mb_char_width(s, im->src_len, p), qw = sp_utf8_advance(im->bytes + q);
    if ((side ? q + qw : p + pw) > at) break;
    p += pw; q += qw;
  }
  *a = side ? q : p; *b = side ? p : q;
}
static int64_t sp_mb_image_at(const sp_str_image *im, const char *s, int64_t at, int up) {
  size_t a, b;
  if (at <= 0) return 0;
  if ((size_t)at >= im->src_len) return (int64_t)im->len;
  sp_mb_image_seek(im, s, 0, (size_t)at, &a, &b);
  return (int64_t)(up && a < (size_t)at ? b + sp_utf8_advance(im->bytes + b) : b);
}
static int64_t sp_mb_image_of(const sp_str_image *im, const char *s, int64_t at) {
  size_t a, b;
  if (at <= 0) return 0;
  if ((size_t)at >= im->len) return (int64_t)im->src_len;
  sp_mb_image_seek(im, s, 1, (size_t)at, &a, &b);
  return (int64_t)b;
}

/* ---- character sets ---- */
/* n arguments, read as MB_ARG reads one; `keep` holds their images */
static void sp_mb_args(const char *s, const char **a, sp_int n, const char **v, sp_StrArray *keep) {
  SP_GC_ROOT_STR(s); SP_GC_ROOT(keep);
  for (sp_int i = 0; i < n; i++) {
    v[i] = sp_mb_arg(s, a[i]);
    if (v[i] && v[i] != a[i]) {
      sp_String *h = sp_String_new_shared(v[i]);
      sp_StrArray_push_e(keep, h);
      v[i] = h->data;
    }
  }
}
#define MB_ARGS(a, n) \
  MB(s); \
  sp_StrArray *keep = sp_StrArray_new(); SP_GC_ROOT(keep); \
  const char *v[(n) > 0 ? (n) : 1]; \
  sp_mb_args(s, a, n, v, keep)
static sp_int sp_mb_count_n(const char *s, const char **a, sp_int n) { MB_ARGS(a, n); return sp_str_count_n(m, v, n); }
static const char *sp_mb_delete_n(const char *s, const char **a, sp_int n) { MB_ARGS(a, n); return sp_mb_out(s, sp_str_delete_n(m, v, n)); }
static const char *sp_mb_squeeze_n(const char *s, const char **a, sp_int n) {
  MB_ARGS(a, n);
  return sp_mb_out(s, n > 0 ? sp_str_squeeze_n(m, v, n) : sp_str_squeeze(m));
}
static const char *sp_mb_tr(const char *s, const char *from, const char *to, int squeeze) {
  MB(s); MB_ARG(f, from); MB_ARG(t, to);
  return sp_mb_out(sp_mb_of(s, to), squeeze ? sp_str_tr_s(m, f, t) : sp_str_tr(m, f, t));
}

/* ---- the rest ---- */
static const char *sp_mb_justify(const char *s, sp_int width, const char *pad, int placement) {
  MB(s); MB_ARG(v, pad);
  return sp_mb_out(sp_mb_of(s, pad), placement == 0 ? sp_str_ljust2(m, width, v) : placement == 1 ? sp_str_rjust2(m, width, v) : sp_str_center2(m, width, v));
}
static const char *sp_mb_strip(const char *s, int ends) {   /* ends: 1 the front, 2 the back, 3 both */
  MB(s);
  return sp_mb_out(s, ends == 1 ? sp_str_lstrip(m) : ends == 2 ? sp_str_rstrip(m) : sp_str_strip(m));
}
static const char *sp_mb_chomp(const char *s) { MB(s); return sp_mb_out(s, sp_str_chomp(m)); }
static const char *sp_mb_sub(const char *s, const char *pat, const char *rep, int all) {
  MB(s); MB_ARG(p, pat);
  if (!sp_str_include(m, p)) return sp_str_dup(s);   /* (rep has no part in the answer) */
  MB_ARG(r, rep);
  return sp_mb_out(sp_mb_of(s, rep), all ? sp_str_gsub(m, p, r) : sp_str_sub(m, p, r));
}

const struct sp_mb_ops_s sp_mb_ops = {
  .char_width = sp_mb_char_width,
  .char_offset = sp_mb_char_offset,
  .image = sp_mb_image,
  .image_at = sp_mb_image_at,
  .image_of = sp_mb_image_of,
  .length = sp_mb_length,
  .codepoints = sp_mb_codepoints,
  .ord = sp_mb_ord,
  .sub_range = sp_mb_sub_range,
  .splice_at = sp_mb_splice_at,
  .chars = sp_mb_chars,
  .reverse = sp_mb_reverse,
  .chop = sp_mb_chop,
  .include = sp_mb_include,
  .start_with = sp_mb_start_with,
  .end_with = sp_mb_end_with,
  .index_from = sp_mb_index_from,
  .rindex = sp_mb_rindex,
  .rindex_from = sp_mb_rindex_from,
  .partition = sp_mb_partition,
  .split_limit = sp_mb_split_limit,
  .count_n = sp_mb_count_n,
  .delete_n = sp_mb_delete_n,
  .squeeze_n = sp_mb_squeeze_n,
  .tr = sp_mb_tr,
  .justify = sp_mb_justify,
  .strip = sp_mb_strip,
  .chomp = sp_mb_chomp,
  .sub = sp_mb_sub,
};
