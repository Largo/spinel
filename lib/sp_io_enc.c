/* sp_io_enc.c: a File in an encoding past UTF-8, bytes and US-ASCII, and one
 * whose reads or writes convert: File.open(path, "r:ISO-8859-1:UTF-8"),
 * encoding:, external_encoding:, internal_encoding:, "BOM|UTF-8",
 * IO#set_encoding, newline:.
 *
 * The handle carries its encodings in an object of its own (sp_File.conv,
 * ext_enc SP_IO_ENC_OWN). The reading and writing kernels of sp_cold.c and
 * sp_io.c test that one byte and come here through a table, sp_io_enc_p,
 * which is NULL until a program names such an encoding: the conversion is
 * linked into the programs that use it and costs the others the test.
 *
 * As in CRuby, a read takes from the file what the answer needs and no more
 * (a line, a character), so IO#pos and the byte reads after it stand where
 * CRuby's do. What was converted and not yet handed out (after #ungetc, or
 * a character that became two) waits in `held`, and a read of bytes raises
 * IOError while something does.
 *
 * Threads: the object belongs to the collector, the bytes that wait are
 * taken out of it by an exchange for the time of a read, so two threads on
 * one handle can lose each other's place, as they can in any reader, and
 * never read freed memory.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "sp_compat.h"
#include "sp_types.h"
#include "sp_alloc.h"
#include "sp_gc.h"
#include "sp_array.h"
#include "sp_str.h"
#include "sp_string.h"
#include "sp_io.h"
#include "sp_enc.h"

sp_RbVal sp_poly_hash_probe(sp_RbVal h, sp_RbVal k, sp_bool *found);   /* lib/sp_poly_cold.c */
static sp_bool truthy(sp_RbVal v) { return !(v.tag == SP_TAG_NIL || (v.tag == SP_TAG_BOOL && !v.v.b)); }
sp_int sp_poly_arg_int(sp_RbVal v);
sp_sym sp_poly_cold_sym_intern(const char *s);
SP_NORETURN void sp_raise_cls(const char *cls, const char *msg);
const char *sp_sprintf(const char *fmt, ...);
extern sp_int sp_last_lineno;
const char *sp_slurp_file_err(sp_File *f, int stale, int *err);
const char *sp_poly_arg_str_chk_slow(sp_RbVal v);
sp_File *sp_File_open_flags_perm(const char *path, sp_int fl, sp_oint perm);
sp_File *sp_File_open_plain(const char *path, const char *m, sp_oint perm, int enc);
const char *sp_File_read(sp_File *f);
const char *sp_File_read_n(sp_File *f, sp_int n);
const char *sp_File_gets_sep(sp_File *f, const char *sep, sp_int limit, sp_bool chomp);

typedef struct {
  char *p;
  size_t at, len;
} held_buf;

struct sp_io_conv {
  /* as CRuby's convconfig: what a read answers (NULL is the default external
     encoding), and the encoding of the file where that is another one */
  const char *enc, *enc2;
  uint8_t nl_read, nl_write;       /* SP_TC_NL_* */
  uint8_t inv, undef, xml;
  uint8_t r_open, w_open, rd_set, rd_ok;
  const char *repl;                /* replace:, a String of the collector */
  uint32_t dflt;                   /* what stands for a character with no conversion, */
  uint32_t *rcp;                   /* ...or the characters of replace: */
  size_t rn;
  sp_tc rt, wt;
  const char *w_via;               /* the encoding `wt` converts from */
  held_buf *held;
  sp_enc_rd rd;                    /* reads the characters of the encoding a read answers */
};
typedef struct sp_io_conv conv_t;

static void conv_fin(void *p) {
  conv_t *c = (conv_t *)p;
  if (c->held) { free(c->held->p); free(c->held); }
  free(c->rcp);
}
static void conv_scan(void *p) {
  conv_t *c = (conv_t *)p;
  if (c->repl) sp_mark_string(c->repl);
}

/* ---- what the program asked for ---- */
typedef struct {
  const char *enc, *enc2;
  int given;            /* an encoding was named */
  int bom;
  int bin, text;
  int nl, inv, undef, xml;
  const char *repl;
} spec_t;

static void warn_unsupported(const char *n) { fprintf(stderr, "warning: Unsupported encoding %s ignored\n", n); }

/* CRuby's rb_io_ext_int_to_encs. `none`: an internal encoding of nil or "-",
   which asks for no conversion whatever Encoding.default_internal is */
static void spec_pair(spec_t *s, const char *ext, const char *in, int none) {
  int dflt = !ext;
  if (dflt) ext = sp_enc_default_ext;
  if (!strcmp(ext, "ASCII-8BIT")) { in = NULL; none = 0; }
  else if (!in && !none) in = sp_enc_default_int;
  if (none) in = NULL;
  int same = in && !strcmp(in, ext);
  if (!in || (!s->bom && same)) { s->enc = dflt && !same ? NULL : ext; s->enc2 = NULL; }
  else { s->enc = in; s->enc2 = ext; }
  s->given = 1;
}
/* "ext", "ext:int", "BOM|utf-8" (CRuby's parse_mode_enc). `e` can point
   into a mode: whoever calls holds the String. */
static void spec_names(spec_t *s, const char *e) {
  const char *colon = strrchr(e, ':');
  size_t n = colon ? (size_t)(colon - e) : strlen(e);
  if (n >= 4 && !strncasecmp(e, "BOM|", 4)) {
    e += 4; n -= 4;
    if (!strncasecmp(e, "utf-", 4)) s->bom = 1;
    else fprintf(stderr, "warning: BOM with non-UTF encoding %s is nonsense\n", e);
  }
  char eb[64];
  const char *ext = NULL, *in = NULL;
  int none = 0;
  if (n && n < sizeof eb) {
    memcpy(eb, e, n); eb[n] = 0;
    ext = sp_encoding_canon_name(eb);
  }
  if (!ext) {
    char full[128];
    snprintf(full, sizeof full, "%.*s", (int)n, e);
    warn_unsupported(full);
  }
  if (colon) {
    if (!strcmp(colon + 1, "-")) none = 1;
    else {
      in = sp_encoding_canon_name(colon + 1);
      if (!in) warn_unsupported(colon + 1);
      else if (!s->bom && ext && !strcmp(in, ext)) { in = NULL; none = 1; }
    }
  }
  spec_pair(s, ext, in, none);
}
static sp_RbVal opt_get(sp_RbVal h, const char *key, sp_bool *found) {
  *found = 0;
  if (h.tag == SP_TAG_NIL) return sp_box_nil();
  sp_RbVal v = sp_poly_hash_probe(h, sp_box_sym(sp_poly_cold_sym_intern(key)), found);
  return *found ? v : sp_box_nil();
}
static const char *enc_of(sp_RbVal v) { return sp_encoding_find(v).v.s; }
/* encoding:, external_encoding:, internal_encoding: (CRuby's
   rb_io_extract_encoding_option). Answers 1 when one was there. */
static int spec_enc_opts(spec_t *s, sp_RbVal h) {
  SP_GC_ROOT_RBVAL(h);
  sp_bool f, fe, fi;
  sp_RbVal encoding = opt_get(h, "encoding", &f), extv = opt_get(h, "external_encoding", &fe), intv = opt_get(h, "internal_encoding", &fi);
  SP_GC_ROOT_RBVAL(encoding); SP_GC_ROOT_RBVAL(extv); SP_GC_ROOT_RBVAL(intv);
  if ((fe || fi) && encoding.tag != SP_TAG_NIL) {
    const char *en = encoding.tag == SP_TAG_ENCODING ? encoding.v.s : sp_rbval_string_bytes(encoding);
    fprintf(stderr, "warning: Ignoring encoding parameter '%s': %s_encoding is used\n", en ? en : "", fe ? "external" : "internal");
    encoding = sp_box_nil();
  }
  const char *ext = fe && extv.tag != SP_TAG_NIL ? enc_of(extv) : NULL, *in = NULL;
  int none = 0;
  if (fi) {
    const char *is = sp_rbval_string_bytes(intv);
    if (intv.tag == SP_TAG_NIL || (is && !strcmp(is, "-"))) none = 1;
    else in = enc_of(intv);
    if (ext && in && !strcmp(ext, in)) { in = NULL; none = 1; }
  }
  if (encoding.tag != SP_TAG_NIL) {
    const char *es = encoding.tag == SP_TAG_ENCODING ? NULL : sp_rbval_string_bytes(encoding);
    if (es) spec_names(s, es);
    else spec_pair(s, enc_of(encoding), NULL, 0);
    return 1;
  }
  if (ext || fi) { spec_pair(s, ext, in, none); return 1; }
  return 0;
}
/* the options of the conversion: invalid:, undef:, replace:, xml:, newline: */
static void spec_conv_opts(spec_t *s, sp_RbVal h) {
  SP_GC_ROOT_RBVAL(h);
  sp_bool f;
  sp_RbVal v = opt_get(h, "invalid", &f);
  sp_enc_opt_check(v, "invalid byte sequence"); s->inv = sp_enc_kw_replace(v);
  v = opt_get(h, "undef", &f);
  sp_enc_opt_check(v, "undefined character"); s->undef = sp_enc_kw_replace(v);
  v = opt_get(h, "replace", &f);
  if (v.tag != SP_TAG_NIL) {
    s->repl = sp_str_dup(sp_enc_str_arg(v));
    if (!s->inv) s->undef = 1;
  }
  const char *repl = s->repl;
  SP_GC_ROOT_STR(repl);
  s->xml = sp_enc_xml_mode(opt_get(h, "xml", &f));
  sp_RbVal nl[5];
  static const char *const NL[] = { "newline", "universal_newline", "crlf_newline", "cr_newline", "lf_newline" };
  for (int i = 0; i < 5; i++) nl[i] = opt_get(h, NL[i], &f);
  int m = sp_enc_newline_mode(nl[0], nl[1], nl[2], nl[3], nl[4]);
  if (m) s->nl = m;
}
/* CRuby's validate_enc_binmode */
static void spec_check(const spec_t *s, int readable, int bin) {
  if (readable && !s->enc2 && !bin && !sp_enc_ascii_compat(s->enc ? s->enc : sp_enc_default_ext))
    sp_raise_cls("ArgumentError", "ASCII incompatible encoding needs binmode");
  if (bin && s->nl) sp_raise_cls("ArgumentError", "newline decorator with binary mode");
}
static int plain_enc(const char *n) {
  return !n ? 0 : !strcmp(n, "UTF-8") ? 1 : !strcmp(n, "ASCII-8BIT") ? 2 : !strcmp(n, "US-ASCII") ? 3 : -1;
}
static int f_readable(sp_File *f) { return !f->mode || !f->mode[0] || f->mode[0] == 'r' || strchr(f->mode, '+'); }
/* The handle takes the encodings. One of the three with nothing to convert
   is the handle's plain byte (ext_enc); every other choice is an object. */
static void spec_apply(sp_File *f, const spec_t *s) {
  SP_GC_ROOT(f);
  const char *repl = s->repl;
  SP_GC_ROOT_STR(repl);
  int plain = plain_enc(s->enc), own = s->enc2 || plain < 0 || s->nl;
  if (!s->enc && plain_enc(sp_enc_default_ext) < 0) own = 1;
  /* (no encoding on a binary handle is the default one, not BINARY) */
  if (!s->enc && !own && f_readable(f) && sp_File_binmode_p(f)) plain = plain_enc(sp_enc_default_ext);
  if (s->enc && (s->inv || s->undef || s->xml)) own = 1;
  if (!own) {
    f->ext_enc = (unsigned char)plain;
    return;
  }
  conv_t *c = (conv_t *)sp_gc_alloc(sizeof *c, conv_fin, conv_scan);
  memset(c, 0, sizeof *c);
  SP_GC_ROOT(c);
  c->enc = s->enc; c->enc2 = s->enc2;
  c->nl_read = s->nl == SP_TC_NL_UNIVERSAL ? 1 : 0;
  c->nl_write = s->nl == SP_TC_NL_UNIVERSAL ? 0 : (uint8_t)s->nl;
  c->inv = (uint8_t)s->inv; c->undef = (uint8_t)s->undef; c->xml = (uint8_t)s->xml;
  c->repl = repl;
  if (s->xml == SP_TC_XML_ATTR)
    sp_raise_cls("NotImplementedError", "xml: :attr on an IO is not supported (it quotes the whole stream); encode the String");
  sp_io_conv_set(f, c);   /* (the write barrier, and a standard stream's mark hook) */
}

/* a byte of the file, waited for in the scheduler where it can block */
static int raw_getc(sp_File *f) {
  if (f->park != 1 && !sp_io_wait_readable(f)) return EOF;
  return sp_io_getc(f);
}
/* ---- a byte order mark ---- */
/* CRuby's io_strip_bom: the encoding the mark names, with the mark read, or
   NULL with every byte left */
static const char *strip_bom(sp_File *f) {
  SP_GC_ROOT(f);
  int b[4], n = 0;
  const char *r = NULL;
#define NEXT() (b[n] = raw_getc(f), b[n] == EOF ? 0 : (n++, 1))
  if (!NEXT()) return NULL;
  if (b[0] == 0xEF) { if (NEXT() && b[1] == 0xBB && NEXT() && b[2] == 0xBF) return "UTF-8"; }
  else if (b[0] == 0xFE) { if (NEXT() && b[1] == 0xFF) return "UTF-16BE"; }
  else if (b[0] == 0xFF) {
    if (NEXT() && b[1] == 0xFE) {
      if (!NEXT() || b[2] != 0) r = "UTF-16LE";
      else if (NEXT() && b[3] == 0) return "UTF-32LE";
      else r = "UTF-16LE";
      while (n > 2) sp_io_ungetc(f, b[--n]);
      return r;
    }
  }
  else if (b[0] == 0) { if (NEXT() && b[1] == 0 && NEXT() && b[2] == 0xFE && NEXT() && b[3] == 0xFF) return "UTF-32BE"; }
#undef NEXT
  while (n > 0) sp_io_ungetc(f, b[--n]);
  return NULL;
}
static void apply_bom(sp_File *f, spec_t *s) {
  SP_GC_ROOT(f);
  if (!s->bom || !f_readable(f)) { s->bom = 0; return; }
  const char *b = strip_bom(f);
  const char *in = s->enc2 ? s->enc : NULL;
  s->bom = 0;
  if (!b) { if (s->enc2 && !strcmp(s->enc, s->enc2)) s->enc2 = NULL; return; }
  if (in && strcmp(in, b)) { s->enc = in; s->enc2 = b; }
  else { s->enc = b; s->enc2 = NULL; }
  spec_check(s, 1, sp_File_binmode_p(f));
}

/* ---- opening ---- */
/* The File, its encodings and its mode from what File.open was given.
   Everything is read before the open, which can create or empty a file. */
static sp_File *open_with(const char *path, sp_RbVal mode, sp_oint perm, sp_RbVal opts) {
  SP_GC_ROOT_STR(path); SP_GC_ROOT_RBVAL(mode); SP_GC_ROOT_RBVAL(opts);
  sp_bool found;
  spec_t s = { 0 };
  sp_RbVal v = opt_get(opts, "mode", &found);
  if (v.tag != SP_TAG_NIL) {
    if (mode.tag != SP_TAG_NIL) sp_raise_cls("ArgumentError", "mode specified twice");
    mode = v;
  }
  v = opt_get(opts, "perm", &found);
  if (v.tag != SP_TAG_NIL) {
    if (!perm.nil) sp_raise_cls("ArgumentError", "perm specified twice");
    perm = sp_oint_of(sp_poly_arg_int(v));
  }
  sp_int extra = 0;
  v = opt_get(opts, "flags", &found);
  if (v.tag != SP_TAG_NIL) extra = sp_poly_arg_int(v);
  int by_flags = mode.tag == SP_TAG_INT, fl;
  const char *ms = "r", *m = NULL;
  SP_GC_ROOT_STR(ms); SP_GC_ROOT_STR(m);
  if (by_flags) fl = (int)mode.v.i;
  else {
    if (mode.tag != SP_TAG_NIL) ms = sp_rbval_is_string(mode) ? sp_rbval_string_bytes(mode) : sp_poly_arg_str_chk_slow(mode);
    fl = sp_io_mode_open_flags(ms);
    size_t n = strcspn(ms, ":");
    s.bin = memchr(ms, 'b', n) != NULL;
    s.text = memchr(ms, 't', n) != NULL;
    if (fl < 0 || (s.bin && s.text)) sp_raise_cls("ArgumentError", sp_sprintf("invalid access mode %s", ms));
    if (ms[n]) spec_names(&s, ms + n + 1);
  }
  fl |= (int)extra;
  int readable = (fl & O_ACCMODE) != O_WRONLY, named = s.given;
  if (opts.tag != SP_TAG_NIL) {
    v = opt_get(opts, "textmode", &found);
    if (v.tag != SP_TAG_NIL) {
      if (s.text) sp_raise_cls("ArgumentError", "textmode specified twice");
      if (s.bin) sp_raise_cls("ArgumentError", "both textmode and binmode specified");
      if (truthy(v)) s.text = 1;
    }
    v = opt_get(opts, "binmode", &found);
    if (v.tag != SP_TAG_NIL) {
      if (s.bin) sp_raise_cls("ArgumentError", "binmode specified twice");
      if (s.text) sp_raise_cls("ArgumentError", "both textmode and binmode specified");
      if (truthy(v)) s.bin = 1;
    }
    if (spec_enc_opts(&s, opts) && named) sp_raise_cls("ArgumentError", "encoding specified twice");
  }
  if (s.text && readable) s.nl = SP_TC_NL_UNIVERSAL;
  if (opts.tag != SP_TAG_NIL) spec_conv_opts(&s, opts);
  const char *repl = s.repl;
  SP_GC_ROOT_STR(repl);
  if (!s.given) { if (s.bin) s.enc = "ASCII-8BIT"; else spec_pair(&s, NULL, NULL, 0); }
  spec_check(&s, readable, s.bin);
  /* the mode the handle keeps has no encoding in it */
  if (by_flags) m = NULL;
  else m = sp_str_from_bytes(ms, strcspn(ms, ":"));
  sp_File *f = by_flags || extra ? sp_File_open_flags_perm(path, fl, perm) : (sp_file_path_nil(path), sp_File_open_plain(path, m, perm, 0));
  SP_GC_ROOT(f);
  if (s.bin) f->bin_flag = 1;
  apply_bom(f, &s);
  spec_apply(f, &s);
  return f;
}
sp_File *sp_File_open_opts(const char *path, sp_RbVal mode, sp_oint perm, sp_RbVal opts) {
  sp_io_use_enc();
  return open_with(path, mode, perm, opts);
}
/* File.read(path[, length[, offset]], **opts) */
const char *sp_file_read_opts(const char *path, sp_oint len, sp_oint off, sp_RbVal opts) {
  SP_GC_ROOT_STR(path); SP_GC_ROOT_RBVAL(opts);
  sp_io_use_enc();
  if (!len.nil && len.v < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative length %lld given", (long long)len.v));
  sp_File *f = open_with(path, sp_box_nil(), sp_oint_nil(), opts);
  SP_GC_ROOT(f);
  if (!off.nil) sp_File_seek(f, off.v, 0);
  const char *r = len.nil ? sp_File_read(f) : sp_File_read_n(f, len.v);
  SP_GC_ROOT_STR(r);
  sp_File_close(f);
  return r;
}
/* File.readlines(path[, sep][, limit], **opts): `np` operands, a lone one
   the separator when it is nil or a String and else the limit */
sp_StrArray *sp_file_readlines_opts(const char *path, int np, sp_RbVal a, sp_RbVal b, sp_RbVal opts) {
  SP_GC_ROOT_STR(path); SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b); SP_GC_ROOT_RBVAL(opts);
  sp_io_use_enc();
  const char *sep = sp_rs_set ? sp_rs : SPL("\n");
  SP_GC_ROOT_STR(sep);
  sp_int limit = 0;
  sp_RbVal lim = np == 2 ? b : sp_box_nil();
  if (np == 1 && a.tag != SP_TAG_NIL && !sp_rbval_is_string(a)) lim = a;
  else if (np) sep = a.tag == SP_TAG_NIL ? NULL : sp_rbval_is_string(a) ? sp_rbval_string_bytes(a) : sp_poly_arg_str_chk_slow(a);
  sp_bool found;
  sp_bool chomp = truthy(opt_get(opts, "chomp", &found));
  if (lim.tag != SP_TAG_NIL) limit = sp_poly_arg_int(lim);
  sp_File *f = open_with(path, sp_box_nil(), sp_oint_nil(), opts);
  SP_GC_ROOT(f);
  if (lim.tag != SP_TAG_NIL && limit == 0) sp_raise_cls("ArgumentError", "invalid limit: 0 for readlines");
  sp_StrArray *r = sp_StrArray_new();
  SP_GC_ROOT(r);
  const char *l;
  while ((l = sp_File_gets_sep(f, sep, limit < 0 ? 0 : limit, chomp)) != NULL) sp_StrArray_push_e(r, sp_String_new_shared(l));
  sp_File_close(f);
  return r;
}
/* File.write(path, string[, offset], **opts) */
sp_int sp_file_write_opts(const char *path, const char *str, sp_oint off, sp_RbVal opts) {
  SP_GC_ROOT_STR(path); SP_GC_ROOT_STR(str); SP_GC_ROOT_RBVAL(opts);
  sp_io_use_enc();
  sp_bool found;
  sp_RbVal mode = sp_box_nil(), mv = opt_get(opts, "mode", &found);
  /* with no mode the file is made and emptied, or with an offset kept */
  if (mv.tag == SP_TAG_NIL) mode = sp_box_int(O_WRONLY | O_CREAT | (off.nil ? O_TRUNC : 0));
  sp_File *f = open_with(path, mode, sp_oint_nil(), opts);
  SP_GC_ROOT(f);
  if (!off.nil) sp_File_seek(f, off.v, 0);
  sp_int n = sp_File_write_bin(f, str);
  sp_File_close(f);
  return n;
}
/* a mode's encodings for a handle opened with the rest of it (#reopen,
   IO.popen, IO.new); NULL, the default encodings */
static void enc_mode(sp_File *f, const char *names) {
  SP_GC_ROOT(f);
  spec_t s = { 0 };
  int bin = sp_File_binmode_p(f);
  if (names) spec_names(&s, names);
  else if (bin) return;
  else spec_pair(&s, NULL, NULL, 0);
  spec_check(&s, f_readable(f), bin);
  apply_bom(f, &s);
  spec_apply(f, &s);
}

/* the options of a handle that is open already: IO.new(fd, mode, **opts),
   IO.popen(cmd, mode, **opts) */
sp_File *sp_File_apply_opts(sp_File *f, sp_RbVal opts) {
  SP_GC_ROOT(f); SP_GC_ROOT_RBVAL(opts);
  sp_io_use_enc();
  sp_bool found;
  if (truthy(opt_get(opts, "binmode", &found))) f->bin_flag = 1;
  spec_t s = { 0 };
  int bin = sp_File_binmode_p(f), text = truthy(opt_get(opts, "textmode", &found));
  if (!spec_enc_opts(&s, opts)) {   /* the mode's stay */
    if (SP_IO_ENC(f)) { s.enc = f->conv->enc; s.enc2 = f->conv->enc2; s.nl = f->conv->nl_read ? SP_TC_NL_UNIVERSAL : f->conv->nl_write; }
    else if (f->ext_enc || bin) s.enc = f->ext_enc == 1 ? "UTF-8" : f->ext_enc == 3 ? "US-ASCII" : "ASCII-8BIT";
  }
  if (text && f_readable(f)) s.nl = SP_TC_NL_UNIVERSAL;
  spec_conv_opts(&s, opts);
  const char *repl = s.repl;
  SP_GC_ROOT_STR(repl);
  spec_check(&s, f_readable(f), bin);
  apply_bom(f, &s);
  spec_apply(f, &s);
  return f;
}

/* ---- IO#set_encoding ---- */
static const char *find_or_warn(sp_RbVal v) {
  const char *s = sp_rbval_string_bytes(v);
  if (!s) return enc_of(v);
  const char *n = sp_encoding_canon_name(s);
  if (!n) warn_unsupported(s);
  return n;
}
static void enc_set(sp_File *f, sp_RbVal ext, sp_RbVal in, sp_RbVal opts) {
  SP_GC_ROOT(f); SP_GC_ROOT_RBVAL(ext); SP_GC_ROOT_RBVAL(in); SP_GC_ROOT_RBVAL(opts);
  spec_t s = { 0 };
  if (in.tag != SP_TAG_NIL) {
    const char *e2 = find_or_warn(ext), *is = sp_rbval_string_bytes(in), *e;
    if (is && !strcmp(is, "-")) { e = e2; e2 = NULL; }
    else e = find_or_warn(in);
    if (e && e2 && !strcmp(e, e2)) e2 = NULL;
    s.enc = e; s.enc2 = e2;
  }
  else if (ext.tag == SP_TAG_NIL) spec_pair(&s, NULL, NULL, 0);
  else {
    const char *es = sp_rbval_string_bytes(ext);
    if (es) spec_names(&s, es);
    else spec_pair(&s, enc_of(ext), NULL, 0);
  }
  if (opts.tag != SP_TAG_NIL && ext.tag != SP_TAG_NIL) spec_conv_opts(&s, opts);
  const char *repl = s.repl;
  SP_GC_ROOT_STR(repl);
  s.bom = 0;
  spec_check(&s, f_readable(f), sp_File_binmode_p(f));
  spec_apply(f, &s);
}
/* IO#set_encoding(ext, int = nil, **opts) */
sp_File *sp_File_set_encoding_opts(sp_File *f, sp_RbVal ext, sp_RbVal in, sp_RbVal opts) {
  SP_GC_ROOT(f);
  sp_io_use_enc();
  SP_IO_OPEN(f);
  if (in.tag == SP_TAG_OBJ && opts.tag == SP_TAG_NIL) { opts = in; in = sp_box_nil(); }   /* set_encoding(ext, **opts) */
  enc_set(f, ext, in, opts);
  return f;
}
/* IO#set_encoding_by_bom */
sp_RbVal sp_File_set_encoding_by_bom(sp_File *f) {
  SP_GC_ROOT(f);
  sp_io_use_enc();
  SP_IO_OPEN(f);
  if (!sp_File_binmode_p(f)) sp_raise_cls("ArgumentError", "ASCII incompatible encoding needs binmode");
  if (SP_IO_ENC(f) && f->conv->enc2) sp_raise_cls("ArgumentError", "encoding conversion is set");
  if (f->ext_enc && f->ext_enc != 2)
    sp_raise_cls("ArgumentError", sp_sprintf("encoding is set to %s already", sp_File_external_encoding(f).v.s));
  if (!f_readable(f)) return sp_box_nil();
  const char *b = strip_bom(f);
  if (!b) return sp_box_nil();
  spec_t s = { 0 };
  s.enc = b;
  spec_apply(f, &s);
  return sp_box_encoding((sp_Encoding){ b });
}

/* ---- the bytes that wait ---- */
static held_buf *held_take(conv_t *c) { return (held_buf *)(uintptr_t)SP_ATOMIC_EXCHANGE(&c->held, (held_buf *)NULL, __ATOMIC_ACQ_REL); }
static void held_free(held_buf *h) { if (h) { free(h->p); free(h); } }
/* n bytes at p wait, in front of nothing (the caller has taken the rest) */
static void held_put(conv_t *c, const uint8_t *p, size_t n) {
  if (!n) return;
  held_buf *h = (held_buf *)malloc(sizeof *h);
  if (!h || !(h->p = (char *)malloc(n))) sp_oom_die();
  memcpy(h->p, p, n);
  h->at = 0; h->len = n;
  held_free((held_buf *)(uintptr_t)SP_ATOMIC_EXCHANGE(&c->held, h, __ATOMIC_ACQ_REL));
}
static int enc_pending(sp_File *f) {
  return SP_ATOMIC_LOAD(&f->conv->held, __ATOMIC_ACQUIRE) != NULL;
}
/* bytes of the file given back to it, the last read first */
static void raw_unget(sp_File *f, const uint8_t *p, size_t n) {
  if (n > 64 && !f->own_buf && fseeko(f->fp, -(off_t)n, SEEK_CUR) == 0) return;
  while (n > 0) sp_io_ungetc(f, p[--n]);
}

/* ---- the conversion of a read ---- */
static const char *read_name(const conv_t *c) { return c->enc ? c->enc : sp_enc_default_ext; }
static int converts(const conv_t *c) { return c->enc2 || c->nl_read; }
static SP_NORETURN void no_converter(const char *from, const char *to) {
  if (sp_enc_no_converter(from) || sp_enc_no_converter(to))
    sp_raise_cls("Encoding::ConverterNotFoundError", sp_sprintf("code converter not found (%s to %s)", from, to));
  sp_raise_cls("NotImplementedError", sp_sprintf("converting an IO from %s to %s: no converter for the pair is linked into this program", from, to));
}
static void repl_open(conv_t *c, const char *to) {
  c->dflt = sp_enc_repl_fffd(to) ? 0xFFFD : '?';
  if (c->repl && !c->rcp) {
    size_t n;
    uint32_t *r = sp_enc_cps(c->repl, &n);
    if (!r) sp_raise_cls("ArgumentError", "replacement string is broken");
    c->rcp = r; c->rn = n;
  }
}
static void read_open(conv_t *c) {
  if (c->r_open || !c->enc2) return;
  if (!sp_tc_open(&c->rt, c->enc2, c->enc)) no_converter(c->enc2, c->enc);
  c->rt.nl = c->nl_read ? SP_TC_NL_UNIVERSAL : 0;
  c->rt.xml = c->xml;
  repl_open(c, c->enc);
  c->r_open = 1;
}
static const sp_enc_rd *reader(conv_t *c) {
  if (!c->rd_set) {
    const char *n = read_name(c);
    c->rd_ok = !sp_enc_dummy_wide(n) && strcmp(n, "ASCII-8BIT") && strcmp(n, "US-ASCII") && sp_enc_reader(n, &c->rd);
    c->rd_set = c->enc != NULL;   /* (the default can change) */
  }
  return c->rd_ok ? &c->rd : NULL;
}
/* the length of the character at p: 0 when it is cut short, below 0 for no
   character */
static int char_at(conv_t *c, const uint8_t *p, size_t n) {
  const sp_enc_rd *r = reader(c);
  if (!r) return n ? 1 : 0;
  if (*p < 0x80 && r->e.ascii) return 1;
  sp_tc_state st = { 0 };
  return sp_enc_char_len(r, &st, p, n);
}
/* [*pp, end) converted onto out, with what the options put in for a
   character that fails; 0, or the kind of the failure with *err */
static int run(conv_t *c, sp_tc *t, const uint8_t **pp, const uint8_t *end, sp_tc_buf *out, int partial, sp_tc_err *err) {
  for (;;) {
    int r = sp_tc_run(t, pp, end, out, partial, err);
    if (r == SP_TC_DONE) return 0;
    if (r == SP_TC_UNDEF && c->xml && err->cp) {
      char ref[16];
      snprintf(ref, sizeof ref, "&#x%X;", (unsigned)err->cp);
      for (const char *q = ref; *q; q++) sp_tc_put(t, out, (uint8_t)*q);
    }
    else if (r == SP_TC_UNDEF ? c->undef : c->inv) {
      if (c->rcp) for (size_t i = 0; i < c->rn; i++) sp_tc_put(t, out, c->rcp[i]);
      else sp_tc_put(t, out, c->dflt);
    }
    else return r;
    *pp += err->skip;
  }
}
/* raw bytes of the file as a read answers them, onto out. A failure gives
   the bytes after it back to the file and raises. */
static void convert(sp_File *f, conv_t *c, const uint8_t *raw, size_t n, sp_tc_buf *out) {
  if (c->enc2) {
    const uint8_t *p = raw, *end = raw + n;
    sp_tc_err err;
    if (run(c, &c->rt, &p, end, out, 0, &err)) {
      p += err.skip;
      raw_unget(f, p, (size_t)(end - p));
      sp_tc_buf_free(out);
      sp_tc_raise(&c->rt, &err);
    }
  }
  else if (c->nl_read) {
    for (size_t i = 0, from = 0; i <= n; i++) {
      if (i < n && raw[i] != '\r') continue;
      sp_tc_buf_put(out, raw + from, i - from);
      if (i < n) sp_tc_buf_put(out, (const uint8_t *)"\n", 1);
      if (i + 1 < n && raw[i + 1] == '\n') i++;
      from = i + 1;
    }
  }
  else sp_tc_buf_put(out, raw, n);
}
/* one more character of the file onto out, read byte by byte; 0 at the end */
static int fill_char(sp_File *f, conv_t *c, sp_tc_buf *out) {
  SP_GC_ROOT(f); SP_GC_ROOT(c);
  uint8_t in[64];
  size_t n = 0, mark = out->len;
  for (;;) {
    int ch = raw_getc(f);
    if (ch == EOF) {
      if (!n) return 0;
      if (c->enc2) convert(f, c, in, n, out);
      else sp_tc_buf_put(out, in, n);
      return out->len > mark;
    }
    in[n++] = (uint8_t)ch;
    if (c->enc2) {
      const uint8_t *p = in;
      sp_tc_err err;
      int r = run(c, &c->rt, &p, in + n, out, 1, &err);
      size_t used = (size_t)(p - in) + (r ? err.skip : 0);
      if (r) {
        raw_unget(f, in + used, n - used);
        sp_tc_buf_free(out);
        sp_tc_raise(&c->rt, &err);
      }
      n -= used;
      memmove(in, in + used, n);
      if (out->len > mark) { raw_unget(f, in, n); return 1; }
      if (n == sizeof in) sp_raise_cls("IOError", "character too long");
    }
    else if (c->nl_read && ch == '\r' && n == 1) {
      int nx = raw_getc(f);
      if (nx != EOF && nx != '\n') sp_io_ungetc(f, nx);
      sp_tc_buf_put(out, (const uint8_t *)"\n", 1);
      return 1;
    }
    else {
      int k = char_at(c, in, n);
      if (k == 0 && n < 8) continue;
      if (k < 0 || (k == 0 && n >= 8)) { raw_unget(f, in + 1, n - 1); n = 1; }
      sp_tc_buf_put(out, in, n);
      return 1;
    }
  }
}
/* The answer of a read of characters */
static const char *answer(conv_t *c, const uint8_t *p, size_t n) {
  const char *r = sp_str_from_bytes(n ? (const char *)p : "", n);
  return sp_str_apply_encoding(r, sp_encoding_mode_of_name(read_name(c)));
}

/* ---- the readers ---- */
/* a character of the encoding a read answers, as bytes (a newline) */
static size_t char_bytes(const char *en, uint32_t cp, uint8_t *b) {
  sp_tc_enc e;
  sp_tc_state st = { 1 };
  if (sp_enc_ascii_compat(en) || !sp_tc_lookup(en, &e)) { b[0] = (uint8_t)cp; return 1; }
  int n = e.enc(&e, &st, cp, b);
  return n > 0 ? (size_t)n : (b[0] = (uint8_t)cp, 1);
}
/* one byte from what waits, or from a character more */
static int next_byte(sp_File *f, conv_t *c, sp_tc_buf *in, size_t *at) {
  if (*at == in->len) {
    in->len = 0; *at = 0;
    if (!fill_char(f, c, in)) return EOF;
  }
  return in->p[(*at)++];
}
static void leave_rest(sp_File *f, conv_t *c, sp_tc_buf *in, size_t at) {
  size_t n = in->len - at;
  if (n && !converts(c)) raw_unget(f, in->p + at, n);
  else if (n) held_put(c, in->p + at, n);
  sp_tc_buf_free(in);
}
/* what waits, taken into a buffer of the read's own */
static void take_held(conv_t *c, sp_tc_buf *in) {
  held_buf *h = held_take(c);
  if (h) { sp_tc_buf_put(in, (const uint8_t *)h->p + h->at, h->len - h->at); held_free(h); }
}
/* newlines in front of a paragraph and after it */
static void swallow(sp_File *f, conv_t *c, sp_tc_buf *in, size_t *at, const uint8_t *nl, size_t nn) {
  for (;;) {
    while (in->len - *at < nn) {
      /* (the rest moves to the front; the next character comes behind it) */
      if (*at) { memmove(in->p, in->p + *at, in->len - *at); in->len -= *at; *at = 0; }
      if (!fill_char(f, c, in)) return;
    }
    if (memcmp(in->p + *at, nl, nn)) return;
    *at += nn;
  }
}
static const char *enc_gets(sp_File *f, const char *sep, sp_int limit, sp_bool chomp) {
  SP_GC_ROOT(f); SP_GC_ROOT_STR(sep);
  conv_t *c = f->conv;
  SP_GC_ROOT(c);
  read_open(c);
  const char *en = read_name(c);
  int para = sep && !sep[0] && sp_str_byte_len(sep) == 0, wide = !sp_enc_ascii_compat(en);
  size_t sl = sep ? sp_str_byte_len(sep) : 0;
  uint8_t nl[SP_TC_MAXOUT * 2], one[SP_TC_MAXOUT];
  size_t nn = char_bytes(en, '\n', one);
  memcpy(nl, one, nn); memcpy(nl + nn, one, nn);
  int dflt = sep && !strcmp(sep, "\n");
  const uint8_t *sb = (const uint8_t *)sep;
  if (para) { sb = nl; sl = 2 * nn; }
  else if (dflt) { sb = nl; sl = nn; }
  else if (sep && strcmp(sp_str_encoding_name(sep), en) && (wide || !sp_str_ascii_only(sep)))
    sp_raise_cls("ArgumentError", sp_sprintf("encoding mismatch: %s IO with %s RS", en, sp_str_encoding_name(sep)));
  sp_tc_buf in = { 0 }, acc = { 0 };
  size_t at = 0;
  take_held(c, &in);
  int ended = 0;
  /* a line, in an encoding that has "\n" as ASCII has it: read whole */
  int bulk = dflt && limit <= 0 && !wide;
  if (bulk && c->enc2) bulk = c->rt.src.ascii && !c->rt.src.fin && c->rt.src.unit == 1;
  while (bulk) {
    uint8_t *q = in.len > at ? (uint8_t *)memchr(in.p + at, '\n', in.len - at) : NULL;
    if (q) {
      size_t n = (size_t)(q + 1 - (in.p + at));
      if (acc.len || in.len - at > n) { sp_tc_buf_put(&acc, in.p + at, n); at += n; }
      else { sp_tc_buf t = acc; acc = in; if (at) memmove(acc.p, acc.p + at, n); acc.len = n; in = t; in.len = 0; at = 0; }
      ended = 1;
      break;
    }
    if (in.len > at) sp_tc_buf_put(&acc, in.p + at, in.len - at);
    in.len = 0; at = 0;
    char *raw = NULL;
    size_t cap = 0;
    ssize_t got = f->park != 1 && !sp_io_wait_readable(f) ? -1 : sp_io_getline(f, &raw, &cap);
    if (got <= 0) { free(raw); break; }
    if (!converts(c)) { free(in.p); in.p = (uint8_t *)raw; in.len = (size_t)got; in.cap = cap; continue; }
    /* (convert raises over the buffers it was not given: the line waits in
       a String of the collector) */
    const char *rs = sp_str_from_bytes(raw, (size_t)got);
    SP_GC_ROOT_STR(rs);
    free(raw);
    if (acc.len) { held_put(c, acc.p, acc.len); }
    sp_tc_buf_free(&acc); memset(&acc, 0, sizeof acc);
    convert(f, c, (const uint8_t *)rs, (size_t)got, &in);
    held_buf *h = held_take(c);
    if (h) { sp_tc_buf_put(&acc, (const uint8_t *)h->p, h->len); held_free(h); }
  }
  if (!bulk) {
    size_t bound = 0;   /* a place in acc where a character begins */
    int extra = 16;
    if (para) swallow(f, c, &in, &at, nl, nn);
    for (int b; (b = next_byte(f, c, &in, &at)) != EOF;) {
      uint8_t u = (uint8_t)b;
      sp_tc_buf_put(&acc, &u, 1);
      if (sl && u == sb[sl - 1] && acc.len >= sl && !memcmp(acc.p + acc.len - sl, sb, sl)) {
        size_t to = acc.len - sl;
        while (bound < to) { int k = char_at(c, acc.p + bound, acc.len - bound); bound += k > 0 ? (size_t)k : 1; }
        if (bound == to) { ended = 1; break; }
      }
      if (limit > 0 && (sp_int)acc.len >= limit) {
        int cut = 0;
        while (bound < acc.len) {
          int k = char_at(c, acc.p + bound, acc.len - bound);
          if (k == 0) { cut = 1; break; }
          bound += k > 0 ? (size_t)k : 1;
        }
        if (cut && extra-- > 0) { limit = (sp_int)acc.len + 1; continue; }
        break;
      }
    }
    if (para && ended) swallow(f, c, &in, &at, nl, nn);
  }
  leave_rest(f, c, &in, at);
  if (!acc.len) { sp_tc_buf_free(&acc); return NULL; }
  if (chomp && ended) {
    acc.len -= sl;
    if (dflt && !wide && acc.len && acc.p[acc.len - 1] == '\r') acc.len--;
  }
  const char *r = answer(c, acc.p, acc.len);
  sp_tc_buf_free(&acc);
  sp_last_lineno = ++f->lineno;
  return r;
}
static const char *enc_getc(sp_File *f) {
  SP_GC_ROOT(f);
  conv_t *c = f->conv;
  SP_GC_ROOT(c);
  read_open(c);
  sp_tc_buf in = { 0 };
  take_held(c, &in);
  if (!in.len && !fill_char(f, c, &in)) { sp_tc_buf_free(&in); return NULL; }
  int k = char_at(c, in.p, in.len);
  while (k == 0 && in.len < 8 && fill_char(f, c, &in)) k = char_at(c, in.p, in.len);
  size_t n = k > 0 ? (size_t)k : k == 0 && !converts(c) ? in.len : 1;
  const char *r = answer(c, in.p, n);
  leave_rest(f, c, &in, n);
  return r;
}
static const char *enc_read(sp_File *f) {
  SP_GC_ROOT(f);
  conv_t *c = f->conv;
  SP_GC_ROOT(c);
  read_open(c);
  int e = 0;
  const char *raw = f->own_buf || f->park == 2 ? sp_slurp_stream_parked(f) : sp_slurp_file_err(f, 0, &e);
  if (e) { errno = e; sp_file_raise_errno("io_fread", f->path); }
  size_t n = raw ? sp_str_byte_len(raw) : 0;
  SP_GC_ROOT_STR(raw);
  if (!converts(c)) return answer(c, (const uint8_t *)raw, n);
  sp_tc_buf out = { 0 };
  take_held(c, &out);
  convert(f, c, (const uint8_t *)raw, n, &out);
  if (c->enc2) { sp_tc_finish(&c->rt, &out); c->r_open = 0; }
  const char *r = answer(c, out.p, out.len);
  sp_tc_buf_free(&out);
  return r;
}
/* bytes in front of what is read next. A converting handle keeps them on
   its side of the conversion. Answers 0 when they are the file's to keep. */
static int enc_ungetc(sp_File *f, const char *s, size_t n) {
  SP_GC_ROOT(f);
  conv_t *c = f->conv;
  SP_GC_ROOT(c);
  if (!converts(c)) return 0;
  read_open(c);
  sp_tc_buf b = { 0 };
  sp_tc_buf_put(&b, (const uint8_t *)s, n);
  take_held(c, &b);
  held_put(c, b.p, b.len);
  sp_tc_buf_free(&b);
  return 1;
}
/* the String of the character a code stands for (IO#ungetc(Integer)), or
   NULL when the encoding is one of the three */
static const char *enc_chr(sp_File *f, sp_int code) {
  const char *en = read_name(f->conv);
  if (plain_enc(en) >= 0) return NULL;
  const char *r = sp_int_chr_foreign(code, en);
  if (!r) sp_raise_cls("RangeError", sp_sprintf("invalid codepoint 0x%llX in %s", (long long)code, en));
  return r;
}
static void enc_rewound(sp_File *f) {
  conv_t *c = f->conv;
  held_free(held_take(c));
  c->r_open = 0;
}

/* ---- writing ---- */
/* the encoding CRuby converts into before one that ASCII is not in */
static const char *ascii_side(const char *n) {
  if (!strcmp(n, "ISO-2022-JP")) return "stateless-ISO-2022-JP";
  if (!strncmp(n, "CP5022", 6)) return "CP51932";
  if (!strncmp(n, "UTF-16", 6) || !strncmp(n, "UTF-32", 6)) return "UTF-8";
  return NULL;
}
static sp_RbVal rep_sym(int on) { return on ? sp_box_sym(sp_poly_cold_sym_intern("replace")) : sp_box_nil(); }
static const char *encode_opts(conv_t *c, const char *s, const char *to) {
  SP_GC_ROOT(c); SP_GC_ROOT_STR(s);
  if (c->xml) sp_str_encode_more(sp_box_nil(), NULL, sp_box_sym(sp_poly_cold_sym_intern("text")));
  return sp_str_encode(s, 1, sp_box_encoding((sp_Encoding){ to }), sp_box_nil(), rep_sym(c->inv), rep_sym(c->undef),
                       c->repl ? sp_box_str_new(sp_str_dup(c->repl)) : sp_box_nil());
}
/* The bytes a write of s puts into the file */
static const char *enc_out(sp_File *f, const char *s) {
  SP_GC_ROOT(f); SP_GC_ROOT_STR(s);
  conv_t *c = f->conv;
  SP_GC_ROOT(c);
  if (f->ext_enc != SP_IO_ENC_OWN) {
    /* one of the three: a String of another encoding becomes text of the
       handle's, and one of that encoding is written as it is, broken or not */
    if (f->ext_enc == 2 || (!sp_str_enc_tag(s) && (sp_str_ascii_only(s) || (f->ext_enc == 1 && !sp_str_is_binary(s))))) return s;
    return sp_str_encode(s, 1, sp_box_encoding((sp_Encoding){ f->ext_enc == 1 ? "UTF-8" : "US-ASCII" }), sp_box_nil(),
                         sp_box_nil(), sp_box_nil(), sp_box_nil());
  }
  const char *to = c->enc2 ? c->enc2 : c->enc, *side = to ? ascii_side(to) : NULL;
  if (to && !strcmp(to, "ASCII-8BIT")) to = side = NULL;
  if (side) {
    /* one conversion for the life of the handle: a byte order mark comes
       once, and an escape sequence holds until another */
    s = encode_opts(c, s, side);
    if (!c->w_open) {
      if (!sp_tc_open(&c->wt, side, to)) no_converter(side, to);
      c->wt.nl = c->nl_write;
      repl_open(c, to);
      c->w_open = 1;
    }
    sp_tc_buf out = { 0 };
    const uint8_t *p = (const uint8_t *)s, *end = p + sp_str_byte_len(s);
    sp_tc_err err;
    if (run(c, &c->wt, &p, end, &out, 0, &err)) { sp_tc_buf_free(&out); sp_tc_raise(&c->wt, &err); }
    s = sp_str_from_bytes(out.len ? (const char *)out.p : "", out.len);
    sp_tc_buf_free(&out);
    return s;
  }
  if (to) s = encode_opts(c, s, to);
  return c->nl_write ? sp_str_newline_apply(s, c->nl_write) : s;
}
/* what a stateful encoding ends with, written before the close */
static void enc_finish(sp_File *f) {
  SP_GC_ROOT(f);
  conv_t *c = f->conv;
  if (!c->w_open) return;
  c->w_open = 0;
  sp_tc_buf out = { 0 };
  sp_tc_finish(&c->wt, &out);
  if (!out.len) { sp_tc_buf_free(&out); return; }
  const char *s = sp_str_from_bytes((const char *)out.p, out.len);
  sp_tc_buf_free(&out);
  sp_io_write_raw_bytes(f, s, sp_str_byte_len(s));
}

/* ---- the encodings' names ---- */
static const char *enc_external(sp_File *f) {
  conv_t *c = f->conv;
  if (c->enc2) return c->enc2;
  if (c->enc) return c->enc;
  return f->mode && (f->mode[0] != 'r' || strchr(f->mode, '+')) ? NULL : sp_enc_default_ext;
}
static const char *enc_internal(sp_File *f) { return f->conv->enc2 ? read_name(f->conv) : NULL; }
/* #dup and #reopen(io): the encodings, and none of the state */
static void enc_copy(sp_File *to, sp_File *from) {
  SP_GC_ROOT(to); SP_GC_ROOT(from);
  conv_t *c = (conv_t *)sp_gc_alloc(sizeof *c, conv_fin, conv_scan), *o = from->conv;
  memset(c, 0, sizeof *c);
  c->enc = o->enc; c->enc2 = o->enc2; c->nl_read = o->nl_read; c->nl_write = o->nl_write;
  c->inv = o->inv; c->undef = o->undef; c->xml = o->xml; c->repl = o->repl;
  sp_io_conv_set(to, c);
}

static const sp_io_enc_ops ops = {
  enc_gets, enc_getc, enc_read, enc_ungetc, enc_chr, enc_pending, enc_rewound,
  enc_out, enc_finish, enc_external, enc_internal, enc_copy, open_with, enc_mode, enc_set
};
void sp_io_use_enc(void) { sp_io_enc_p = &ops; }
