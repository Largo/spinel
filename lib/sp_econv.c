/* sp_econv.c -- what Encoding::Converter (builtins/encoding_converter.rb)
   asks of the transcoder (sp_transcode.c): a conversion that stops and goes
   on, where String#encode runs one to its end.

   The conversion is a String of the bytes below: Ruby holds it, and each
   call answers the next one. So a Converter is an object like any other to
   the collector, with nothing to free.

   CRuby converts character by character through its steps, and what does
   not fit the destination waits inside the converter. Here the same bytes
   wait in two places: `held`, read from the source and not converted yet
   (the start of a character, or the bytes an error reads again), and
   `pend`, converted and not handed out yet. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sp_compat.h"
#include "sp_types.h"
#include "sp_alloc.h"
#include "sp_gc.h"
#include "sp_array.h"
#include "sp_str.h"
#include "sp_enc.h"

SP_NORETURN void sp_raise_cls(const char *cls, const char *msg);
const char *sp_sprintf(const char *fmt, ...);

/* what a step answers: the results of primitive_convert, by their place in
   Encoding::Converter's table */
enum { EC_FINISHED, EC_INVALID, EC_INCOMPLETE, EC_UNDEF, EC_FULL, EC_EMPTY, EC_AFTER };
enum { EC_PARTIAL = 1, EC_AFTER_OUTPUT = 2 };                                    /* a step's flags */
enum { EC_INVALID_REPLACE = 1, EC_UNDEF_REPLACE = 2, EC_UNDEF_HEX = 4 };         /* what stands for an error */

typedef struct {
  sp_tc t;
  sp_tc_err err;        /* the error the last step stopped at */
  int result;
  int ended;            /* what ends the output is written */
  int none;             /* no conversion, the bytes pass */
  int plain;            /* ...and no decorator: it never ends */
  int again;            /* of the held bytes, the last ones, which an error reads again */
  size_t nheld, npend;  /* their bytes follow, the held ones first */
} sp_econv;

static void ec_load(const char *state, sp_econv *ec) { memcpy(ec, state, sizeof *ec); }
/* the String of a state, binary as every String of bytes */
static const char *ec_store(const sp_econv *ec, const uint8_t *held, const uint8_t *pend) {
  size_t n = sizeof *ec + ec->nheld + ec->npend;
  char *s = sp_str_alloc_raw(n + 1);
  memcpy(s, ec, sizeof *ec);
  if (ec->nheld) memcpy(s + sizeof *ec, held, ec->nheld);
  if (ec->npend) memcpy(s + sizeof *ec + ec->nheld, pend, ec->npend);
  s[n] = 0;
  sp_str_set_len(s, n);
  return sp_str_as_binary(s);
}
static const char *ec_bytes(const void *p, size_t n) {
  return sp_str_as_binary(sp_str_from_bytes(n ? (const char *)p : "", n));
}
static const char *ec_canon(const char *n) {
  const char *c = sp_encoding_canon_name(n);
  return c ? c : n;
}

/* An encoding argument, an Encoding or a String (or what #to_str makes one):
   the encoding's own name, or the String where no encoding has it */
const char *sp_econv_name(sp_RbVal v) {
  if (v.tag == SP_TAG_ENCODING && v.v.s) return v.v.s;
  return ec_canon(sp_enc_str_arg(v));
}
/* The steps from `src` to `dst` by their names, nil where CRuby has no
   converter for the two */
static int ec_open(sp_tc *t, const char *src, const char *dst) {
  if (!sp_encoding_canon_name(src) || !sp_encoding_canon_name(dst) || !strcmp(src, dst) ||
      sp_enc_no_converter(src) || sp_enc_no_converter(dst)) return 0;
  if (!sp_tc_open(t, src, dst))
    sp_raise_cls("NotImplementedError",
                 sp_sprintf("Encoding::Converter from %s to %s: no converter for the pair is linked into this program", src, dst));
  return 1;
}
sp_RbVal sp_econv_path(const char *src, const char *dst) {
  sp_tc t;
  SP_GC_ROOT_STR(src); SP_GC_ROOT_STR(dst);
  if (!ec_open(&t, src, dst)) return sp_box_nil();
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; i < t.npath; i++) sp_PolyArray_push(a, sp_box_str_new(sp_str_dup(ec_canon(t.path[i]))));
  return sp_box_poly_array(a);
}
/* A conversion at its start: `nl` and `xml` are the transcoder's decorators
   (SP_TC_NL_*, SP_TC_XML_*). No names at all is the converter that converts
   nothing and only decorates: the bytes, each a character. */
sp_RbVal sp_econv_open(const char *src, const char *dst, sp_int nl, sp_int xml) {
  sp_econv ec;
  SP_GC_ROOT_STR(src); SP_GC_ROOT_STR(dst);
  memset(&ec, 0, sizeof ec);
  if (!*src && !*dst) {
    sp_tc_open(&ec.t, "ISO-8859-1", "ISO-8859-1");
    ec.none = 1;
    ec.plain = !nl && !xml;
  }
  else if (!ec_open(&ec.t, src, dst)) return sp_box_nil();
  ec.t.nl = (int)nl;
  ec.t.xml = (int)xml;
  ec.t.hold_cr = 1;
  ec.result = EC_EMPTY;
  return sp_box_str_new(ec_store(&ec, NULL, NULL));
}
/* the characters of `s` onto `out`, past the decorators; 0 where one is not
   in the destination */
static int ec_put(sp_econv *ec, sp_tc_buf *out, const char *s) {
  if (ec->none) { sp_tc_buf_put(out, (const uint8_t *)s, sp_str_byte_len(s)); return 1; }
  size_t n = 0;
  uint32_t *cp = sp_enc_cps(s, &n);
  int ok = cp != NULL;
  for (size_t i = 0; ok && i < n; i++) ok = sp_tc_put(&ec->t, out, cp[i]);
  free(cp);
  return ok;
}
/* One call of primitive_convert: converts `src` until the output has `size`
   bytes (-1 for no limit), with `on_error` (EC_*_REPLACE, EC_UNDEF_HEX) and
   the replacement `repl`. Answers [result, state, output, bytes read of
   src]. */
sp_RbVal sp_econv_step(const char *state, const char *src, sp_int size, sp_int flags, sp_int on_error, const char *repl) {
  SP_GC_ROOT_STR(state); SP_GC_ROOT_STR(src); SP_GC_ROOT_STR(repl);
  sp_econv ec;
  ec_load(state, &ec);
  const uint8_t *held = (const uint8_t *)state + sizeof ec, *rest = held;
  size_t lim = size < 0 ? 0 : (size_t)size + 1, used = 0;
  int partial = (flags & EC_PARTIAL) != 0, after = (flags & EC_AFTER_OUTPUT) != 0;
  sp_tc_buf out = { 0 }, in = { 0 };
  if (ec.npend) sp_tc_buf_put(&out, held + ec.nheld, ec.npend);
  if (ec.ended) ec.result = EC_FINISHED;
  else if (after && ec.result == EC_FULL) ec.result = EC_AFTER;
  else {
    size_t nh = ec.nheld, n = sp_str_byte_len(src), made = out.len;
    const uint8_t *p = (const uint8_t *)src, *start, *end;
    if (nh) {
      sp_tc_buf_put(&in, held, nh);
      sp_tc_buf_put(&in, p, n);
      p = in.p;
    }
    start = p;
    end = p + nh + n;
    ec.t.lim = after && (!lim || made + 1 < lim) ? made + 1 : lim;
    for (;;) {
      int r = sp_tc_run(&ec.t, &p, end, &out, partial, &ec.err);
      if (r == SP_TC_FULL) { ec.result = EC_AFTER; break; }
      if (r == SP_TC_DONE) {
        ec.result = partial ? EC_EMPTY : EC_FINISHED;
        if (partial) break;
        sp_tc_finish(&ec.t, &out);
        ec.ended = 1;
        break;
      }
      p += ec.err.skip;
      int ok = 0;
      if (r != SP_TC_UNDEF) ok = (on_error & EC_INVALID_REPLACE) && ec_put(&ec, &out, repl);
      else if (on_error & EC_UNDEF_REPLACE) ok = ec_put(&ec, &out, repl);
      else if ((on_error & EC_UNDEF_HEX) && ec.err.cp) {
        char ref[16];
        snprintf(ref, sizeof ref, "&#x%X;", (unsigned)ec.err.cp);
        for (const char *q = ref; *q; q++) sp_tc_put(&ec.t, &out, (uint8_t)*q);
        ok = 1;
      }
      if (ok) continue;
      ec.result = r == SP_TC_INVALID ? EC_INVALID : r == SP_TC_INCOMPLETE ? EC_INCOMPLETE : EC_UNDEF;
      break;
    }
    /* what was read: up to p; the start of a character the input ends in;
       the bytes the error reads again. What waited already stays read. */
    size_t at = (size_t)(p - start), keep = at < nh ? nh - at : 0;
    if (ec.result == EC_EMPTY) { keep = (size_t)(end - p); ec.again = 0; }
    else if (ec.result == EC_INVALID || ec.result == EC_INCOMPLETE || ec.result == EC_UNDEF) {
      if (keep < (size_t)ec.err.nagain) keep = (size_t)ec.err.nagain;
      ec.again = (int)keep;
    }
    else if ((size_t)ec.again > keep) ec.again = (int)keep;
    used = at + keep - nh;
    ec.nheld = keep;
    rest = p;
  }
  size_t give = lim && out.len >= lim ? lim - 1 : out.len;
  if (give < out.len && ec.result != EC_INVALID && ec.result != EC_INCOMPLETE && ec.result != EC_UNDEF) ec.result = EC_FULL;
  else if (ec.plain) ec.ended = 0;
  ec.npend = out.len - give;
  ec.t.lim = 0;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray_push(a, sp_box_int(ec.result));
  sp_PolyArray_push(a, sp_box_str_new(ec_store(&ec, rest, out.p + give)));
  sp_PolyArray_push(a, sp_box_str_new(ec_bytes(out.p, give)));
  sp_PolyArray_push(a, sp_box_int((sp_int)used));
  sp_tc_buf_free(&out);
  sp_tc_buf_free(&in);
  return sp_box_poly_array(a);
}
/* What the last step stopped at, as primitive_errinfo lists it: the names of
   the failing step's two encodings, the error's bytes, the bytes read again */
sp_RbVal sp_econv_errinfo(const char *state) {
  sp_econv ec;
  ec_load(state, &ec);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  const char *hs = sp_tc_step_from(&ec.t, &ec.err), *hd = ec.t.path[ec.err.hop + 1];
  sp_PolyArray_push(a, sp_box_str_new(ec_bytes(hs, strlen(hs))));
  sp_PolyArray_push(a, sp_box_str_new(ec_bytes(hd, strlen(hd))));
  sp_PolyArray_push(a, sp_box_str_new(ec_bytes(ec.err.bytes, (size_t)ec.err.nbytes)));
  sp_PolyArray_push(a, sp_box_str_new(ec_bytes(ec.err.again, (size_t)ec.err.nagain)));
  return sp_box_poly_array(a);
}
/* ...and as the exception String#encode raises for it */
void sp_econv_raise(const char *state) {
  sp_econv ec;
  ec_load(state, &ec);
  sp_tc_raise(&ec.t, &ec.err);
}
/* `s` into the output, after what waits there: the state, or nil where the
   destination does not have a character of it */
sp_RbVal sp_econv_insert(const char *state, const char *s) {
  SP_GC_ROOT_STR(state); SP_GC_ROOT_STR(s);
  sp_econv ec;
  ec_load(state, &ec);
  const uint8_t *held = (const uint8_t *)state + sizeof ec;
  sp_tc_buf out = { 0 };
  if (ec.npend) sp_tc_buf_put(&out, held + ec.nheld, ec.npend);
  sp_tc_state before = ec.t.ds;
  /* (into the step to an encoding with a state or wide units, it comes
     before the quote xml: :attr has yet to write) */
  int raw = ec.none || ec.t.dst.ascii || !strcmp(ec.t.dst.name, "UTF8-MAC"), started = ec.t.started;
  if (!raw) ec.t.started = 1;
  int ok = ec_put(&ec, &out, s);
  if (!raw) ec.t.started = started;
  /* (after the end only what a last step without a state lets through) */
  if (ec.ended && (!raw || ec.t.xml & SP_TC_XML_ATTR_QUOTE)) { out.len = ec.npend; ec.t.ds = before; }
  ec.npend = out.len;
  const char *r = ok ? ec_store(&ec, held, out.p) : NULL;
  sp_tc_buf_free(&out);
  return r ? sp_box_str_new(r) : sp_box_nil();
}
/* Gives back the last `n` (-1 for all) of the bytes an error reads again:
   [state, bytes] */
sp_RbVal sp_econv_putback(const char *state, sp_int n) {
  SP_GC_ROOT_STR(state);
  sp_econv ec;
  ec_load(state, &ec);
  const uint8_t *held = (const uint8_t *)state + sizeof ec, *pend = held + ec.nheld;
  size_t k = n < 0 || n > ec.again ? (size_t)ec.again : (size_t)n;
  ec.nheld -= k;
  ec.again -= (int)k;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray_push(a, sp_box_str_new(ec_store(&ec, held, pend)));
  sp_PolyArray_push(a, sp_box_str_new(ec_bytes(held + ec.nheld, k)));
  return sp_box_poly_array(a);
}
/* Whether two conversions take the same steps the same way (Converter#==) */
sp_bool sp_econv_same(const char *a, const char *b) {
  sp_econv x, y;
  ec_load(a, &x);
  ec_load(b, &y);
  if (x.t.npath != y.t.npath || x.t.nl != y.t.nl || x.t.xml != y.t.xml) return 0;
  for (int i = 0; i < x.t.npath; i++) if (strcmp(x.t.path[i], y.t.path[i])) return 0;
  return 1;
}
