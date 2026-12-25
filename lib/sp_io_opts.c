/* sp_io_opts.c -- the options of File.open, File.read, File.readlines,
   File.write, IO.new and IO.popen, read at run time.

   Where the program converts what it reads and writes, lib/sp_io_enc.c is
   linked (sp_io_enc_p) and reads them all. Otherwise this file does what
   needs no conversion: the mode, the permissions, binmode:, and an encoding
   of UTF-8, BINARY or US-ASCII. A library's call with `**opts` or with an
   encoding it is given (Pathname, Tempfile) so links no converter into a
   program that names no encoding. */
#include <string.h>
#include <strings.h>
#include <fcntl.h>
#include "sp_types.h"
#include "sp_gc.h"
#include "sp_io.h"
#include "sp_str.h"

sp_RbVal sp_poly_hash_probe(sp_RbVal h, sp_RbVal k, sp_bool *found);   /* lib/sp_poly_cold.c */
sp_sym sp_poly_cold_sym_intern(const char *s);
sp_int sp_poly_arg_int(sp_RbVal v);
const char *sp_poly_arg_str_chk_slow(sp_RbVal v);
SP_NORETURN void sp_raise_cls(const char *cls, const char *msg);
const char *sp_sprintf(const char *fmt, ...);
sp_RbVal sp_encoding_find(sp_RbVal v);
const char *sp_encoding_canon_name(const char *n);
sp_File *sp_File_open_perm(const char *path, const char *mode, sp_oint perm);
sp_File *sp_File_open_flags_perm(const char *path, sp_int fl, sp_oint perm);
sp_File *sp_io_for_fd_as(sp_int fd, const char *mode, sp_bool autoclose, int dflt);
sp_File *sp_File_set_encoding(sp_File *f, sp_RbVal ext, sp_RbVal in);
const char *sp_File_read(sp_File *f);
const char *sp_File_read_n(sp_File *f, sp_int n);
const char *sp_File_gets_sep(sp_File *f, const char *sep, sp_int limit, sp_bool chomp);
int sp_enc_plain(const char *n);

static sp_bool truthy(sp_RbVal v) { return !(v.tag == SP_TAG_NIL || (v.tag == SP_TAG_BOOL && !v.v.b)); }
static sp_RbVal opt_get(sp_RbVal h, const char *key) {
  sp_bool found;
  if (h.tag != SP_TAG_OBJ) return sp_box_nil();
  sp_RbVal v = sp_poly_hash_probe(h, sp_box_sym(sp_poly_cold_sym_intern(key)), &found);
  return found ? v : sp_box_nil();
}
/* the handle's byte for an encoding that converts nothing, or its refusal */
static int plain_or_refuse(sp_RbVal v) {
  const char *n, *s = sp_rbval_string_bytes(v), *in = s ? strchr(s, ':') : NULL;
  int bom = s && !strncasecmp(s, "BOM|", 4);
  if (s && !in && !bom && !sp_encoding_canon_name(s)) return 0;
  n = in || bom ? "" : sp_encoding_find(v).v.s;
  int r = sp_enc_plain(n);
  if (r < 0)
    sp_io_enc_unlinked("a File", in || bom ? s : n);
  return r;
}
/* the options that convert without an encoding of their own */
static void conv_refuse(sp_RbVal opts, int reads) {
  static const char *const CONV[] = { "newline", "universal_newline", "crlf_newline", "cr_newline", "lf_newline", "xml", "textmode", NULL };
  for (int i = 0; CONV[i]; i++)
    if (truthy(opt_get(opts, CONV[i])) && (CONV[i][0] != 't' || reads))   /* (textmode: is a read's) */
      sp_raise_cls("NotImplementedError", sp_sprintf("%s: of an IO, given where the compiler does not see it; name an encoding as a literal (Encoding.find(\"ISO-8859-1\")) and it is compiled in", CONV[i]));
}
/* the encoding the options name, as the byte of a handle that converts
   nothing (0 for none), or the refusal of one that would */
static int opts_plain(sp_RbVal opts, int reads) {
  SP_GC_ROOT_RBVAL(opts);
  conv_refuse(opts, reads);
  sp_RbVal enc = opt_get(opts, "encoding"), ext = opt_get(opts, "external_encoding"), in = opt_get(opts, "internal_encoding");
  if (ext.tag == SP_TAG_NIL) ext = in.tag == SP_TAG_NIL ? enc : sp_box_nil();
  int e = ext.tag == SP_TAG_NIL ? 0 : plain_or_refuse(ext), i = 0;
  if (in.tag != SP_TAG_NIL && !(sp_rbval_is_string(in) && !strcmp(sp_rbval_string_bytes(in), "-"))) i = plain_or_refuse(in);
  if (i && e != 2 && i != (e ? e : 1))
    sp_raise_cls("NotImplementedError", "converting an IO, in a program that names no encoding as a literal: name one (Encoding.find(\"ISO-8859-1\")) and the conversion is compiled in");
  return e;
}
/* binmode: and that encoding, on the handle */
static void apply_plain(sp_File *f, sp_RbVal opts, int e) {
  SP_GC_ROOT(f);
  if (truthy(opt_get(opts, "binmode"))) sp_File_set_binmode(f);
  if (e) f->ext_enc = (unsigned char)e;
}
static int f_reads(sp_File *f) { return !f->mode || !f->mode[0] || f->mode[0] == 'r' || strchr(f->mode, '+'); }

sp_File *sp_File_open_opts(const char *path, sp_RbVal mode, sp_oint perm, sp_RbVal opts) {
  if (sp_io_enc_p) return sp_io_enc_p->open_file(path, mode, perm, opts);
  SP_GC_ROOT_STR(path); SP_GC_ROOT_RBVAL(mode); SP_GC_ROOT_RBVAL(opts);
  if (truthy(opt_get(opts, "binmode")) && truthy(opt_get(opts, "textmode")))
    sp_raise_cls("ArgumentError", "both textmode and binmode specified");
  sp_RbVal v = opt_get(opts, "mode");
  if (v.tag != SP_TAG_NIL) {
    if (mode.tag != SP_TAG_NIL) sp_raise_cls("ArgumentError", "mode specified twice");
    mode = v;
  }
  v = opt_get(opts, "perm");
  if (v.tag != SP_TAG_NIL) {
    if (!perm.nil) sp_raise_cls("ArgumentError", "perm specified twice");
    perm = sp_oint_of(sp_poly_arg_int(v));
  }
  v = opt_get(opts, "flags");
  sp_int extra = v.tag == SP_TAG_NIL ? 0 : sp_poly_arg_int(v);
  sp_File *f;
  int e;   /* (read before the open, which can create or empty a file) */
  if (mode.tag == SP_TAG_INT) {
    e = opts_plain(opts, ((mode.v.i | extra) & O_ACCMODE) != O_WRONLY);
    f = sp_File_open_flags_perm(path, mode.v.i | extra, perm);
  }
  else {
    const char *m = mode.tag == SP_TAG_NIL ? SPL("r") : sp_rbval_is_string(mode) ? sp_rbval_string_bytes(mode) : sp_poly_arg_str_chk_slow(mode);
    SP_GC_ROOT_STR(m);
    size_t n = strcspn(m, ":");
    if (memchr(m, 'b', n) && opt_get(opts, "binmode").tag != SP_TAG_NIL) sp_raise_cls("ArgumentError", "binmode specified twice");
    if (memchr(m, 't', n) && truthy(opt_get(opts, "binmode"))) sp_raise_cls("ArgumentError", "both textmode and binmode specified");
    if (m[n] && (opt_get(opts, "encoding").tag != SP_TAG_NIL || opt_get(opts, "external_encoding").tag != SP_TAG_NIL))
      sp_raise_cls("ArgumentError", "encoding specified twice");
    e = opts_plain(opts, m[0] == 'r' || memchr(m, '+', n) != NULL);
    int fl = extra ? sp_io_mode_open_flags(m) : 0;
    if (extra && fl >= 0) {   /* (the mode's "b" and encodings with the flags) */
      if (m[n]) sp_io_mode_check(m, m + n + 1);
      f = sp_File_open_flags_perm(path, fl | extra, perm);
      SP_GC_ROOT(f);
      if (memchr(m, 'b', n)) sp_File_set_binmode(f);
      if (m[n]) sp_io_mode_names(f, m + n + 1, 0);
    }
    else f = sp_File_open_perm(path, m, perm);
  }
  apply_plain(f, opts, e);
  return f;
}
/* the options of a handle that is open already */
sp_File *sp_File_apply_opts(sp_File *f, sp_RbVal opts, int bom) {
  if (sp_io_enc_p) sp_io_enc_p->apply(f, opts, bom);
  else apply_plain(f, opts, opts_plain(opts, f_reads(f)));
  return f;
}
/* IO.popen's end: the encodings its mode names, then its options */
sp_File *sp_io_popen_mode(sp_File *f, sp_RbVal names, sp_RbVal opts) {
  SP_GC_ROOT(f); SP_GC_ROOT_RBVAL(names); SP_GC_ROOT_RBVAL(opts);
  if (names.tag != SP_TAG_NIL) sp_io_mode_names(f, sp_rbval_string_bytes(names), 0);
  if (opts.tag != SP_TAG_NIL) sp_File_apply_opts(f, opts, 0);
  else if (names.tag == SP_TAG_NIL && sp_enc_default_own && sp_io_enc_p) sp_io_enc_p->mode(f, NULL, 0);
  return f;
}
/* IO#set_encoding(ext, int = nil, **opts) */
sp_File *sp_File_set_encoding_opts(sp_File *f, sp_RbVal ext, sp_RbVal in, sp_RbVal opts) {
  SP_GC_ROOT(f);
  if (in.tag == SP_TAG_OBJ && opts.tag == SP_TAG_NIL && !sp_rbval_is_string(in)) { opts = in; in = sp_box_nil(); }   /* set_encoding(ext, **opts) */
  if (sp_io_enc_p) { SP_IO_OPEN(f); sp_io_enc_p->set(f, ext, in, opts); return f; }
  SP_GC_ROOT_RBVAL(ext); SP_GC_ROOT_RBVAL(in); SP_GC_ROOT_RBVAL(opts);
  conv_refuse(opts, f_reads(f));
  return sp_File_set_encoding(f, ext, in);
}
/* IO.new(fd, mode, **opts): `mode` nil for none given */
sp_File *sp_io_for_fd_opts(sp_int fd, sp_RbVal mode, sp_RbVal opts) {
  SP_GC_ROOT_RBVAL(mode); SP_GC_ROOT_RBVAL(opts);
  sp_RbVal v = opt_get(opts, "mode"), ac = opt_get(opts, "autoclose");
  if (v.tag != SP_TAG_NIL) {
    if (mode.tag != SP_TAG_NIL) sp_raise_cls("ArgumentError", "mode specified twice");
    mode = v;
  }
  return sp_File_apply_opts(sp_io_for_fd_as(fd, sp_io_fd_mode_arg(mode), !(ac.tag == SP_TAG_BOOL && !ac.v.b), 0), opts, 1);
}
/* File.new(fd, mode, **opts): the same, named by path: */
sp_File *sp_File_for_fd_opts(sp_int fd, sp_RbVal mode, sp_RbVal opts) {
  SP_GC_ROOT_RBVAL(mode); SP_GC_ROOT_RBVAL(opts);
  sp_RbVal pv = opt_get(opts, "path");
  const char *path = pv.tag == SP_TAG_NIL ? NULL : sp_str_keep(sp_rbval_is_string(pv) ? sp_rbval_string_bytes(pv) : sp_poly_arg_str_chk_slow(pv));
  SP_GC_ROOT_STR(path);
  sp_File *f = sp_io_for_fd_opts(fd, mode, opts);
  if (path) { sp_gc_wb(f); f->path = path; }
  f->is_file = path && !path[0] ? 2 : 1;
  return f;
}
/* File.read(path[, length[, offset]], **opts) */
const char *sp_file_read_opts(const char *path, sp_oint len, sp_oint off, sp_RbVal opts) {
  SP_GC_ROOT_STR(path); SP_GC_ROOT_RBVAL(opts);
  if (!off.nil && off.v < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative offset %lld given", (long long)off.v));
  if (!len.nil && len.v < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative length %lld given", (long long)len.v));
  sp_File *f = sp_File_open_opts(path, sp_box_nil(), sp_oint_nil(), opts);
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
  const char *sep = sp_rs_set ? sp_rs : SPL("\n");
  SP_GC_ROOT_STR(sep);
  sp_int limit = 0;
  sp_RbVal lim = np == 2 ? b : sp_box_nil();
  if (np == 1 && a.tag != SP_TAG_NIL && !sp_rbval_is_string(a)) lim = a;
  else if (np) sep = a.tag == SP_TAG_NIL ? NULL : sp_rbval_is_string(a) ? sp_rbval_string_bytes(a) : sp_poly_arg_str_chk_slow(a);
  sp_bool chomp = truthy(opt_get(opts, "chomp"));
  if (lim.tag != SP_TAG_NIL) limit = sp_poly_arg_int(lim);
  sp_File *f = sp_File_open_opts(path, sp_box_nil(), sp_oint_nil(), opts);
  SP_GC_ROOT(f);
  if (lim.tag != SP_TAG_NIL && limit == 0) sp_raise_cls("ArgumentError", "invalid limit: 0 for readlines");
  sp_StrArray *r = sp_StrArray_new();
  SP_GC_ROOT(r);
  const char *l;
  while ((l = sp_File_gets_sep(f, sep, limit < 0 ? 0 : limit, chomp)) != NULL) sp_StrArray_push_e(r, sp_String_new_shared(l));
  sp_File_close(f);
  return r;
}
/* File.write(path, string[, offset], **opts); `bin`: File.binwrite, whose
   bytes no encoding of the options converts */
static sp_int write_opts(const char *path, const char *str, sp_oint off, sp_RbVal opts, int bin) {
  SP_GC_ROOT_STR(path); SP_GC_ROOT_STR(str); SP_GC_ROOT_RBVAL(opts);
  sp_RbVal mode = sp_box_nil(), mv = opt_get(opts, "mode");
  /* with no mode the file is made and emptied, or with an offset kept */
  if (mv.tag == SP_TAG_NIL) mode = sp_box_int(O_WRONLY | O_CREAT | (off.nil ? O_TRUNC : 0));
  sp_File *f = sp_File_open_opts(path, mode, sp_oint_nil(), opts);
  SP_GC_ROOT(f);
  if (bin) sp_File_set_binmode(f);
  if (!off.nil) sp_File_seek(f, off.v, 0);
  return sp_File_close_written(f, sp_File_write_bin(f, str));
}
sp_int sp_file_write_opts(const char *path, const char *str, sp_oint off, sp_RbVal opts) { return write_opts(path, str, off, opts, 0); }
sp_int sp_file_binwrite_opts(const char *path, const char *str, sp_oint off, sp_RbVal opts) { return write_opts(path, str, off, opts, 1); }
