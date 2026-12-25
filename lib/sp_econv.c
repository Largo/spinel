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
   `pend`, converted and not handed out yet.

   A path of steps the program lists (new([[a, b], "crlf_newline", [b, c]]))
   is a chain: each character goes through all of them before the next one is
   read, and one an encoding between does not have is an error of its step.
   A decorator is a step of the chain too, over the bytes of the one before
   it, in whichever encoding they are. */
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

/* a conversion before the last one of a chain */
typedef struct {
  sp_tc t;
  int bytes;            /* a decorator, over bytes */
  int stuck;            /* what it made is the start of a character of the next one */
  int n;
  uint8_t b[64];        /* converted, and not read by the next one yet */
} ec_link;
typedef struct {
  sp_tc t;              /* the conversion, of a chain the last one */
  sp_tc_err err;        /* the error the last step stopped at */
  int nlink;            /* the conversions before `t`, which follow this struct */
  int closed;           /* ...how many of them are at their end */
  int leg;              /* the conversion of the chain `err` is of */
  int result;
  int ended;            /* what ends the output is written */
  int bytes;            /* `t` converts nothing, the bytes pass and at most a decorator is on them */
  int plain;            /* ...and none is: it never ends */
  int again;            /* of the held bytes, the last ones, which an error reads again */
  size_t nheld, npend;  /* their bytes follow the chain, the held ones first */
} sp_econv;

/* Reads the state into *ec and its chain into *link (malloc'd, NULL for
   none), and answers where the held bytes are */
static const uint8_t *ec_load(const char *state, sp_econv *ec, ec_link **link) {
  memcpy(ec, state, sizeof *ec);
  size_t n = (size_t)ec->nlink * sizeof(ec_link);
  *link = NULL;
  if (n) {
    if (!(*link = malloc(n))) sp_raise_cls("NoMemoryError", "failed to allocate memory");
    memcpy(*link, state + sizeof *ec, n);
  }
  return (const uint8_t *)state + sizeof *ec + n;
}
/* the String of a state, binary as every String of bytes */
static const char *ec_store(const sp_econv *ec, const ec_link *link, const uint8_t *held, const uint8_t *pend) {
  size_t nl = (size_t)ec->nlink * sizeof *link, n = sizeof *ec + nl + ec->nheld + ec->npend;
  char *s = sp_str_alloc_raw(n + 1), *p = s + sizeof *ec;
  memcpy(s, ec, sizeof *ec);
  if (nl) memcpy(p, link, nl);
  if (ec->nheld) memcpy(p + nl, held, ec->nheld);
  if (ec->npend) memcpy(p + nl + ec->nheld, pend, ec->npend);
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
/* `nl` and `xml` are the transcoder's decorators (SP_TC_NL_*, SP_TC_XML_*).
   No names at all is the step that converts nothing and only decorates: the
   bytes, each a character. */
static int ec_open_step(sp_tc *t, const char *src, const char *dst, sp_int nl, sp_int xml) {
  if (!*src && !*dst) sp_tc_open(t, "ISO-8859-1", "ISO-8859-1");
  else if (!ec_open(t, src, dst)) return 0;
  t->nl = (int)nl;
  t->xml = (int)xml;
  t->hold_cr = 1;
  return 1;
}
/* A conversion at its start, nil where CRuby has no converter for the two */
sp_RbVal sp_econv_open(const char *src, const char *dst, sp_int nl, sp_int xml) {
  sp_econv ec;
  SP_GC_ROOT_STR(src); SP_GC_ROOT_STR(dst);
  memset(&ec, 0, sizeof ec);
  if (!ec_open_step(&ec.t, src, dst, nl, xml)) return sp_box_nil();
  ec.bytes = !*src && !*dst;
  ec.plain = ec.bytes && !nl && !xml;
  ec.result = EC_EMPTY;
  return sp_box_str_new(ec_store(&ec, NULL, NULL, NULL));
}
/* ...and one more step after it */
sp_RbVal sp_econv_then(const char *state, const char *src, const char *dst, sp_int nl, sp_int xml) {
  SP_GC_ROOT_STR(state); SP_GC_ROOT_STR(src); SP_GC_ROOT_STR(dst);
  sp_tc next;
  if (!ec_open_step(&next, src, dst, nl, xml)) return sp_box_nil();
  sp_econv ec;
  ec_link *link;
  ec_load(state, &ec, &link);
  ec_link *more = realloc(link, (size_t)(ec.nlink + 1) * sizeof *link);
  if (!more) { free(link); sp_raise_cls("NoMemoryError", "failed to allocate memory"); }
  ec_link *l = &more[ec.nlink++];
  memset(l, 0, sizeof *l);
  l->t = ec.t;
  l->t.lim = 1;   /* one character at a time */
  l->bytes = ec.bytes;
  ec.t = next;
  ec.bytes = !*src && !*dst;
  const char *r = ec_store(&ec, more, NULL, NULL);
  free(more);
  return sp_box_str_new(r);
}
/* what a conversion of the chain made, for the next one to read */
static void ec_pass(ec_link *l, sp_tc_buf *b) {
  /* (room for the rest of a character and for what one makes of it) */
  size_t n = b->len < sizeof l->b - (size_t)l->n ? b->len : sizeof l->b - (size_t)l->n;
  if (n) { memcpy(l->b + l->n, b->p, n); l->n += (int)n; l->stuck = 0; }
  sp_tc_buf_free(b);
}
/* sp_tc_run of the whole chain; `once`: only until what the first step makes
   next has gone through the others */
static int ec_run(sp_econv *ec, ec_link *link, const uint8_t **pp, const uint8_t *end, sp_tc_buf *out, int partial, int once) {
  int k = ec->nlink, made = 0;
  ec->leg = 0;
  if (!k) return sp_tc_run(&ec->t, pp, end, out, partial, &ec->err);
  for (;;) {
    if (ec->t.lim && out->len >= ec->t.lim) return SP_TC_FULL;
    int i = k;   /* the last conversion that has something to read */
    while (i && (!link[i - 1].n || link[i - 1].stuck)) i--;
    sp_tc_buf b = { 0 };
    if (!i && ec->closed) {
      if (ec->closed == k) return SP_TC_DONE;
      sp_tc_finish(&link[ec->closed].t, &b);
      ec_pass(&link[ec->closed], &b);
      link[ec->closed++].stuck = 0;
      continue;
    }
    if (!i) {
      if (made && once) return SP_TC_FULL;
      int r = sp_tc_run(&link[0].t, pp, end, &b, partial, &ec->err);
      made = b.len != 0;
      if (r == SP_TC_DONE && !partial) {
        sp_tc_finish(&link[0].t, &b);
        ec->closed = 1;
        link[0].stuck = 0;
      }
      ec_pass(&link[0], &b);
      if (r == SP_TC_FULL || ec->closed) continue;
      return r;
    }
    ec_link *from = &link[i - 1];
    const uint8_t *p = from->b;
    int r = sp_tc_run(i < k ? &link[i].t : &ec->t, &p, p + from->n, i < k ? &b : out, ec->closed < i, &ec->err);
    int bad = r != SP_TC_FULL && r != SP_TC_DONE;
    size_t took = (size_t)(p - from->b) + (bad ? ec->err.skip : 0);
    from->n -= (int)took;
    memmove(from->b, from->b + took, (size_t)from->n);
    from->stuck = r == SP_TC_DONE;
    if (i < k) ec_pass(&link[i], &b);
    if (!bad) continue;
    ec->leg = i;
    ec->err.skip = 0;   /* (of the source it is read already) */
    return r;
  }
}
/* the conversion of the chain the error is of */
static const sp_tc *ec_failed(const sp_econv *ec, const ec_link *link) {
  return ec->leg < ec->nlink ? &link[ec->leg].t : &ec->t;
}
/* the i-th encoding a character passes, by its transcoder's name: the
   source, then the end of each step; NULL past the last */
static const char *ec_name(const sp_econv *ec, const ec_link *link, int i) {
  for (int l = 0; l <= ec->nlink; l++) {
    const sp_tc *t = l < ec->nlink ? &link[l].t : &ec->t;
    if (l < ec->nlink ? link[l].bytes : ec->bytes) continue;
    if (i < t->npath) return t->path[i];
    i -= t->npath - 1;   /* (a step begins where the one before it ends) */
  }
  return NULL;
}
/* whether the bytes of a String that is in the destination's encoding can
   stand in the output as they are: not where the last step writes an encoding
   with a state or wide units */
static int ec_raw(const sp_econv *ec) {
  return ec->bytes || ec->t.dst.ascii || !strcmp(ec->t.dst.name, "UTF8-MAC");
}
/* `s` onto `out`, past the decorators; 0 where the destination does not have
   a character of it */
static int ec_put(sp_econv *ec, sp_tc_buf *out, const char *s) {
  size_t n = 0;
  sp_tc_mark before = sp_tc_marked(&ec->t, out);
  uint32_t *cp = ec->bytes ? NULL : sp_enc_cps(s, &n);
  int ok = cp != NULL;
  for (size_t i = 0; ok && i < n; i++) ok = sp_tc_put(&ec->t, out, cp[i]);
  free(cp);
  if (ok) return 1;
  sp_tc_back_to(&ec->t, out, &before);
  if (!ec_raw(ec)) return 0;
  /* (a String that is broken, but the destination's) */
  sp_tc_put_bytes(&ec->t, out, (const uint8_t *)s, sp_str_byte_len(s));
  return 1;
}
/* What stands for the error `r` a step stopped at: 0 where nothing does,
   and a CR held back stays so, as what follows can be its LF */
static int ec_replace(sp_econv *ec, sp_tc_buf *out, int r, int on_error, const char *repl) {
  int undef = r == SP_TC_UNDEF, hex = undef && !(on_error & EC_UNDEF_REPLACE) && (on_error & EC_UNDEF_HEX) && ec->err.cp;
  if (!hex && !(on_error & (undef ? EC_UNDEF_REPLACE : EC_INVALID_REPLACE))) return 0;
  sp_tc_mark before = sp_tc_marked(&ec->t, out);
  sp_tc_flush_cr(&ec->t, out);
  if (hex) {
    char ref[16];
    snprintf(ref, sizeof ref, "&#x%X;", (unsigned)ec->err.cp);
    for (const char *q = ref; *q; q++) sp_tc_put(&ec->t, out, (uint8_t)*q);
    return 1;
  }
  if (ec_put(ec, out, repl)) return 1;
  sp_tc_back_to(&ec->t, out, &before);
  return 0;
}
/* One call of primitive_convert: converts `src` until the output has `size`
   bytes (-1 for no limit), with `on_error` (EC_*_REPLACE, EC_UNDEF_HEX) and
   the replacement `repl`. Answers [result, state, output, bytes read of
   src]. */
sp_RbVal sp_econv_step(const char *state, const char *src, sp_int size, sp_int flags, sp_int on_error, const char *repl) {
  SP_GC_ROOT_STR(state); SP_GC_ROOT_STR(src); SP_GC_ROOT_STR(repl);
  sp_econv ec;
  ec_link *link;
  const uint8_t *held = ec_load(state, &ec, &link), *rest = held;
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
    ec.t.lim = after && !ec.nlink && (!lim || made + 1 < lim) ? made + 1 : lim;
    for (;;) {
      int r = ec_run(&ec, link, &p, end, &out, partial, after);
      if (r == SP_TC_FULL) { ec.result = EC_AFTER; break; }
      if (r == SP_TC_DONE) {
        ec.result = partial ? EC_EMPTY : EC_FINISHED;
        if (partial) break;
        sp_tc_finish(&ec.t, &out);
        ec.ended = 1;
        break;
      }
      p += ec.err.skip;
      if (ec_replace(&ec, &out, r, (int)on_error, repl)) continue;
      ec.result = r == SP_TC_INVALID ? EC_INVALID : r == SP_TC_INCOMPLETE ? EC_INCOMPLETE : EC_UNDEF;
      break;
    }
    /* what was read: up to p; the start of a character the input ends in;
       the bytes the error reads again. What waited already stays read. */
    size_t at = (size_t)(p - start), keep = at < nh ? nh - at : 0;
    if (ec.result == EC_EMPTY) { keep = (size_t)(end - p); ec.again = 0; }
    else if (ec.result == EC_INVALID || ec.result == EC_INCOMPLETE || ec.result == EC_UNDEF) {
      if (!ec.leg && keep < (size_t)ec.err.nagain) keep = (size_t)ec.err.nagain;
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
  sp_PolyArray_push(a, sp_box_str_new(ec_store(&ec, link, rest, out.p + give)));
  sp_PolyArray_push(a, sp_box_str_new(ec_bytes(out.p, give)));
  sp_PolyArray_push(a, sp_box_int((sp_int)used));
  free(link);
  sp_tc_buf_free(&out);
  sp_tc_buf_free(&in);
  return sp_box_poly_array(a);
}
/* What the last step stopped at, as primitive_errinfo lists it: the names of
   the failing step's two encodings, the error's bytes, the bytes read again */
sp_RbVal sp_econv_errinfo(const char *state) {
  SP_GC_ROOT_STR(state);
  sp_econv ec;
  ec_link *link;
  ec_load(state, &ec, &link);
  const sp_tc *t = ec_failed(&ec, link);
  const char *hs = sp_tc_step_from(t->path[ec.err.hop]), *hd = t->path[ec.err.hop + 1];
  free(link);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray_push(a, sp_box_str_new(ec_bytes(hs, strlen(hs))));
  sp_PolyArray_push(a, sp_box_str_new(ec_bytes(hd, strlen(hd))));
  sp_PolyArray_push(a, sp_box_str_new(ec_bytes(ec.err.bytes, (size_t)ec.err.nbytes)));
  sp_PolyArray_push(a, sp_box_str_new(ec_bytes(ec.err.again, (size_t)ec.err.nagain)));
  return sp_box_poly_array(a);
}
/* ...and as the exception String#encode raises for it */
void sp_econv_raise(const char *state) {
  sp_econv ec;
  ec_link *link;
  ec_load(state, &ec, &link);
  const sp_tc *t = ec_failed(&ec, link);
  const char *from = sp_tc_step_from(t->path[ec.err.hop]), *to = t->path[ec.err.hop + 1], *first = ec_name(&ec, link, 0);
  const char *all = NULL, *n, *last = first;
  SP_GC_ROOT_STR(all);
  for (int i = 1; (n = ec_name(&ec, link, i)); i++) {
    all = sp_sprintf("%s to %s", all ? all : first, n);
    last = n;
  }
  free(link);
  /* (a step from the source to the destination names no others) */
  sp_tc_raise_step(from, to, strcmp(from, first) || strcmp(to, last) ? all : NULL, &ec.err);
}
/* `s` into the output, after what waits there: the state, or nil where the
   destination does not have a character of it */
sp_RbVal sp_econv_insert(const char *state, const char *s) {
  SP_GC_ROOT_STR(state); SP_GC_ROOT_STR(s);
  sp_econv ec;
  ec_link *link;
  const uint8_t *held = ec_load(state, &ec, &link);
  sp_tc_buf out = { 0 };
  if (ec.npend) sp_tc_buf_put(&out, held + ec.nheld, ec.npend);
  sp_tc_state before = ec.t.ds;
  /* (into the step to an encoding with a state or wide units, it comes
     before the quote xml: :attr has yet to write) */
  int raw = ec_raw(&ec), started = ec.t.started;
  if (!raw) ec.t.started = 1;
  int ok = ec_put(&ec, &out, s);
  if (!raw) ec.t.started = started;
  /* (after the end only what a last step without a state lets through) */
  if (ec.ended && (!raw || ec.t.xml & SP_TC_XML_ATTR_QUOTE)) { out.len = ec.npend; ec.t.ds = before; }
  ec.npend = out.len;
  const char *r = ok ? ec_store(&ec, link, held, out.p) : NULL;
  free(link);
  sp_tc_buf_free(&out);
  return r ? sp_box_str_new(r) : sp_box_nil();
}
/* Gives back the last `n` (-1 for all) of the bytes an error reads again:
   [state, bytes] */
sp_RbVal sp_econv_putback(const char *state, sp_int n) {
  SP_GC_ROOT_STR(state);
  sp_econv ec;
  ec_link *link;
  const uint8_t *held = ec_load(state, &ec, &link), *pend = held + ec.nheld;
  size_t k = n < 0 || n > ec.again ? (size_t)ec.again : (size_t)n;
  ec.nheld -= k;
  ec.again -= (int)k;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray_push(a, sp_box_str_new(ec_store(&ec, link, held, pend)));
  sp_PolyArray_push(a, sp_box_str_new(ec_bytes(held + ec.nheld, k)));
  free(link);
  return sp_box_poly_array(a);
}
/* the steps of a conversion as text: the encodings and the decorators */
static void ec_steps(const char *state, sp_tc_buf *b) {
  sp_econv ec;
  ec_link *link;
  ec_load(state, &ec, &link);
  const char *end = NULL;
  for (int l = 0; l <= ec.nlink; l++) {
    const sp_tc *t = l < ec.nlink ? &link[l].t : &ec.t;
    if (!(l < ec.nlink ? link[l].bytes : ec.bytes))
      for (int i = end && !strcmp(end, t->path[0]); i < t->npath; i++) {
        end = t->path[i];
        sp_tc_buf_put(b, (const uint8_t *)end, strlen(end));
        sp_tc_buf_put(b, (const uint8_t *)",", 1);
      }
    uint8_t mark[2] = { (uint8_t)t->nl, (uint8_t)t->xml };
    if (t->nl || t->xml) sp_tc_buf_put(b, mark, 2);
  }
  free(link);
}
/* Whether two conversions take the same steps the same way (Converter#==) */
sp_bool sp_econv_same(const char *a, const char *b) {
  sp_tc_buf x = { 0 }, y = { 0 };
  ec_steps(a, &x);
  ec_steps(b, &y);
  int same = x.len == y.len && (!x.len || !memcmp(x.p, y.p, x.len));
  sp_tc_buf_free(&x);
  sp_tc_buf_free(&y);
  return same;
}
