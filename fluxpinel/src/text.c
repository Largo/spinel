/* text.c -- the texts of the parsed sources: where they lie, which source a place is in, and the line of a place.

   A node names its place by the address of its bytes, so a text keeps its addresses to the end of the process. Its
   bytes are read again only by a few: the second parse of a def that was dropped (fx_def_body_parse), the mark
   under the source of a NameError (fx_mark_text), and the source of a method for IRB (fx_script_lines). So the
   texts lie in areas of address space of their own, each on whole pages. When the code of a text has run, the text
   goes from its pages into a short form (fx_text_pack), and the pages go back to the system. fx_text_need puts it
   back in its place: each reader of the bytes of a source calls it first, and reads before the next call of it. The
   texts that were used last stay in place, so a program with a few small files packs nothing.

   Nothing else may point into a text: the names of the constant pool and the strings of the nodes get bytes of
   their own after each parse (fx_names_keep, fx_strings_keep). A build with -DFX_TEXT_GUARD packs each text after
   its parse and takes the access to its pages away, so a read with no fx_text_need before it crashes. */

#include "fluxpinel.h"

#ifndef MAP_NORESERVE
#define MAP_NORESERVE 0
#endif

/* ---- the short form of a text ----
   A text is a row of runs: the count of the zero bytes before the run, the length of the run, and its bytes as LZ77
   codes. A run ends at FX_LZ_GAP zero bytes or at the end of the text, so the bytes of a source that nobody can
   read again, which fx_text_keep sets to zero, take nothing. A code is a byte with the count of the literals and
   the length of the copy (4 bits each, and 15 has more bytes after it), the literals, and the distance back of the
   copy, in one byte below 128 and else in two. */
#define FX_LZ_MIN 4
#define FX_LZ_GAP 16
#define FX_LZ_FAR 0x7fff
#define FX_LZ_BITS 12

static uint32_t fx_lz_at(const uint8_t *p) {
  uint32_t v;
  memcpy(&v, p, sizeof v);
  return v;
}

/* The last two places of each hash of four bytes. The places of the texts are counted on from text to text, so those of
   the texts before are below base, and the table needs no clearing. */
static struct {
  uint32_t at[1 << FX_LZ_BITS][2];
  uint32_t end;
} fx_lz;

static void fx_lz_note(uint32_t v, uint32_t at) {
  uint32_t *t = fx_lz.at[(v * 2654435761u) >> (32 - FX_LZ_BITS)];
  t[1] = t[0];
  t[0] = at;
}

static uint8_t *fx_lz_put_count(uint8_t *o, size_t n) {
  for (; n >= 255; n -= 255) *o++ = 255;
  *o++ = (uint8_t)n;
  return o;
}
static const uint8_t *fx_lz_count(const uint8_t *in, size_t *n) {
  uint8_t b;
  do *n += b = *in++;
  while (b == 255);
  return in;
}
static uint8_t *fx_lz_put_size(uint8_t *o, size_t n) {
  for (; n >= 128; n >>= 7) *o++ = (uint8_t)(n | 128);
  *o++ = (uint8_t)n;
  return o;
}
static const uint8_t *fx_lz_size(const uint8_t *in, size_t *n) {
  *n = 0;
  for (int s = 0;; s += 7) {
    *n |= (size_t)(*in & 127) << s;
    if (*in++ < 128) return in;
  }
}

/* The count of the bytes that are the same at p and at q, at most max: the first FX_LZ_MIN are */
static size_t fx_lz_same(const uint8_t *p, const uint8_t *q, size_t max) {
  size_t n = FX_LZ_MIN;
  for (; n + 8 <= max; n += 8) {
    uint64_t a, b;
    memcpy(&a, p + n, 8);
    memcpy(&b, q + n, 8);
    if (a == b) continue;
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    return n + (size_t)(__builtin_ctzll(a ^ b) >> 3);
#else
    break;
#endif
  }
  while (n < max && p[n] == q[n]) n++;
  return n;
}

/* The codes of the run [p, end) of the text at s, whose place in the count is base */
static uint8_t *fx_lz_run(uint8_t *o, const uint8_t *s, uint32_t base, const uint8_t *p, const uint8_t *end) {
  const uint8_t *lit = p;
  while (end - p >= FX_LZ_MIN) {
    const uint32_t v = fx_lz_at(p), at = base + (uint32_t)(p - s);
    const uint32_t *t = fx_lz.at[(v * 2654435761u) >> (32 - FX_LZ_BITS)];
    size_t best = 0, far = 0;
    for (int i = 0; i < 2 && t[i] >= base && at - t[i] <= FX_LZ_FAR; i++) {
      const uint8_t *q = s + (t[i] - base);
      if (fx_lz_at(q) != v) continue;
      const size_t n = fx_lz_same(p, q, (size_t)(end - p));
      if (n > best) { best = n; far = at - t[i]; }
    }
    fx_lz_note(v, at);
    if (!best) { p++; continue; }
    const size_t nlit = (size_t)(p - lit), more = best - FX_LZ_MIN;
    *o++ = (uint8_t)((nlit < 15 ? nlit : 15) << 4 | (more < 15 ? more : 15));
    if (nlit >= 15) o = fx_lz_put_count(o, nlit - 15);
    if (nlit <= 8 && end - lit >= 8) memcpy(o, lit, 8);   /* (most are short, and o has room) */
    else memcpy(o, lit, nlit);
    o += nlit;
    if (far >= 128) *o++ = (uint8_t)(128 | far >> 8);
    *o++ = (uint8_t)far;
    if (more >= 15) o = fx_lz_put_count(o, more - 15);
    /* (two of the places inside the copy, as all of them find little more and take a third of the time) */
    if (end - p > FX_LZ_MIN) fx_lz_note(fx_lz_at(p + 1), at + 1);
    p += best;
    if (end - p >= 2) fx_lz_note(fx_lz_at(p - 2), base + (uint32_t)(p - 2 - s));
    lit = p;
  }
  const size_t nlit = (size_t)(end - lit);
  *o++ = (uint8_t)((nlit < 15 ? nlit : 15) << 4);
  if (nlit >= 15) o = fx_lz_put_count(o, nlit - 15);
  memcpy(o, lit, nlit);
  return o + nlit;
}

/* The end of the run at p: FX_LZ_GAP zero bytes, or the end of the text */
static const uint8_t *fx_lz_run_end(const uint8_t *p, const uint8_t *end) {
  static const uint8_t gap[FX_LZ_GAP];
  while ((p = memchr(p, 0, (size_t)(end - p)))) {
    if (end - p < FX_LZ_GAP) return end;
    if (!memcmp(p, gap, FX_LZ_GAP)) return p;
    p++;
  }
  return end;
}

/* The short form of the len bytes at s, in memory of its own; NULL with no memory for it */
static uint8_t *fx_lz_pack(const uint8_t *s, size_t len) {
  /* (a run has at most a byte for each 255 literals, and the three counts and a gap before it) */
  uint8_t *buf = malloc(len + len / 255 + (len / FX_LZ_GAP + 1) * 4 + 32), *o = buf;
  if (!buf) return NULL;
  if (len >= UINT32_MAX - fx_lz.end) memset(&fx_lz, 0, sizeof fx_lz);
  const uint32_t base = fx_lz.end + 1;
  fx_lz.end += (uint32_t)len + 1;
  for (const uint8_t *p = s, *end = s + len; p < end;) {
    const uint8_t *from = p;
    while (end - p >= 8 && !memcmp(p, "\0\0\0\0\0\0\0", 8)) p += 8;
    while (p < end && !*p) p++;
    const uint8_t *to = p < end ? fx_lz_run_end(p, end) : end;
    o = fx_lz_put_size(o, (size_t)(p - from));
    o = fx_lz_put_size(o, (size_t)(to - p));
    if (to > p) o = fx_lz_run(o, s, base, p, to);
    p = to;
  }
  uint8_t *fit = realloc(buf, (size_t)(o - buf) + 1);
  return fit ? fit : buf;
}

/* Puts the text of a short form back into its len bytes at o. They are zero now, and the zero bytes between the
   runs stay untouched, so the pages with nothing else take no memory. */
static void fx_lz_unpack(const uint8_t *in, uint8_t *o, size_t len) {
  for (const uint8_t *end = o + len; o < end;) {
    size_t gap, run;
    in = fx_lz_size(fx_lz_size(in, &gap), &run);
    o += gap;
    for (const uint8_t *to = o + run; run;) {
      const uint8_t code = *in++;
      size_t n = code >> 4;
      if (n == 15) in = fx_lz_count(in, &n);
      memcpy(o, in, n);
      o += n;
      in += n;
      if (o == to) break;
      size_t far = *in++;
      if (far >= 128) far = (far & 127) << 8 | *in++;
      n = code & 15;
      if (n == 15) in = fx_lz_count(in, &n);
      n += FX_LZ_MIN;
      const uint8_t *q = o - far;
      if (far >= 8 && (size_t)(to - o) >= n + 8) {
        for (size_t i = 0; i < n; i += 8) memcpy(o + i, q + i, 8);
        o += n;
      } else {
        while (n--) *o++ = *q++;
      }
    }
  }
}

/* ---- the areas of the texts ---- */

/* An area is address space whose pages take memory when they are written first. At its start it has the source of
   each of its pages: the last one with bytes in the page (FxSource.before leads to those ahead of it). */
#define FX_TEXT_AREA ((size_t)(sizeof(void *) >= 8 ? 16 : 1) << 20)
#define FX_TEXT_SHARED ((size_t)64 << 10)   /* the room of a text that the sources with no file share */
#define FX_TEXT_HERE ((size_t)512 << 10)    /* the texts that ran and are in place take no more than this */

typedef struct {
  uint8_t *base;
  size_t size, used;
  int fixed;   /* memory of malloc, where there are no pages to ask for: its texts stay in place */
} FxTextArea;

/* A text: the bytes of a file, or those of many small sources (each eval is one) */
typedef struct FxText {
  uint8_t *start;
  size_t len, room;   /* its bytes, and those of its pages */
  uint8_t *packed;    /* the short form, or NULL while there is none */
  uint8_t here;       /* the bytes are in place */
  uint8_t fixed;      /* they stay there */
  uint8_t ran;        /* its code ran: it can go */
} FxText;

static struct {
  FxTextArea *area;
  int nareas;
  size_t page;          /* the size of a page */
  FxText *shared;       /* the text that takes the next source with no file */
  FxText *here[128];    /* the texts that ran and are in place, the last used first */
  int nhere;
  size_t here_bytes;
} fx_texts;

static size_t fx_text_pages(size_t n) { return (n + fx_texts.page - 1) / fx_texts.page * fx_texts.page; }

static FxTextArea *fx_text_area(size_t room) {
  FxTextArea *a = fx_texts.nareas ? &fx_texts.area[fx_texts.nareas - 1] : NULL;
  if (a && a->size - a->used >= room) return a;
  size_t size = FX_TEXT_AREA;
  /* (a pointer for each page is less than an eighth of the room) */
  if (size < room + room / 8 + 2 * fx_texts.page) size = fx_text_pages(room + room / 8 + 2 * fx_texts.page);
  fx_texts.area = realloc(fx_texts.area, sizeof *a * (size_t)(fx_texts.nareas + 1));
  if (!fx_texts.area) sp_oom_die();
  a = &fx_texts.area[fx_texts.nareas++];
  memset(a, 0, sizeof *a);
  void *m = MAP_FAILED;
#if !defined(__wasi__) && !defined(__EMSCRIPTEN__)
  m = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
#endif
  if (m == MAP_FAILED) {
    /* no address space to spare: room for this text alone */
    size = fx_text_pages(room + room / 8 + 2 * fx_texts.page);
    uint8_t *p = calloc(1, size + fx_texts.page);
    if (!p) sp_oom_die();
    m = p + (fx_texts.page - (uintptr_t)p % fx_texts.page) % fx_texts.page;
    a->fixed = 1;
  }
#ifdef MADV_NOHUGEPAGE
  /* the pages of a text go back one by one, and a huge page would keep them all */
  if (!a->fixed) (void)madvise(m, size, MADV_NOHUGEPAGE);
#endif
  a->base = m;
  a->size = size;
  a->used = fx_text_pages(size / fx_texts.page * sizeof(FxSource *));
  return a;
}

static FxText *fx_text_new(size_t len) {
  if (!fx_texts.page) fx_texts.page = (size_t)getpagesize();
  FxText *t = calloc(1, sizeof *t);
  if (!t) sp_oom_die();
  t->room = fx_text_pages(len);
  FxTextArea *a = fx_text_area(t->room);
  t->start = a->base + a->used;
  a->used += t->room;
  t->here = 1;
  t->fixed = (uint8_t)a->fixed;
  return t;
}

/* Gives pages back. They read as zero after it. */
static void fx_text_release(uint8_t *at, size_t n) {
#if defined(__linux__) || defined(_WIN32)
  (void)madvise(at, n, MADV_DONTNEED);
#elif !defined(__wasi__) && !defined(__EMSCRIPTEN__)
  /* elsewhere such an advice may leave the pages in place: new ones over them do not */
  (void)mmap(at, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0);
#endif
#ifdef FX_TEXT_GUARD
  (void)mprotect(at, n, PROT_NONE);
#endif
}

static int fx_text_cmp(const void *a, const void *b) {
  const FxText *p = *(FxText *const *)a, *q = *(FxText *const *)b;
  return p->start < q->start ? -1 : p->start > q->start;
}

/* The bytes of the n texts at v leave their place. Those of the files that ran one after the other are neighbors, which
   one call of the system gives back. With no memory for its short form, a text stays. */
static void fx_text_pack(FxText **v, int n) {
  qsort(v, (size_t)n, sizeof *v, fx_text_cmp);
  uint8_t *at = NULL;
  size_t room = 0;
  for (int i = 0; i < n; i++) {
    FxText *t = v[i];
    if (!t->packed) t->packed = fx_lz_pack(t->start, t->len);
    if (!t->packed) continue;
    t->here = 0;
    if (room && t->start != at + room) {
      fx_text_release(at, room);
      room = 0;
    }
    if (!room) at = t->start;
    room += t->room;
  }
  if (room) fx_text_release(at, room);
}

/* Makes room for a text of room bytes in place. When there is none, the texts that were used longest ago go, half of
   the room at once. */
static void fx_text_trim(size_t room) {
  size_t max = FX_TEXT_HERE, bytes = 0;
  int cap = (int)(sizeof fx_texts.here / sizeof *fx_texts.here), n = 0;
#ifdef FX_TEXT_GUARD
  max = 0;
#endif
  if (fx_texts.nhere < cap && fx_texts.here_bytes + room <= max) return;
  while (n < fx_texts.nhere && n < cap / 2 && bytes + fx_texts.here[n]->room + room <= max / 2)
    bytes += fx_texts.here[n++]->room;
  fx_text_pack(fx_texts.here + n, fx_texts.nhere - n);
  fx_texts.nhere = n;
  fx_texts.here_bytes = bytes;
}

/* The text t, which is in place and can go, is the last one used */
static void fx_text_used(FxText *t) {
  int i = 0;
  while (i < fx_texts.nhere && fx_texts.here[i] != t) i++;
  if (i == fx_texts.nhere) {
    fx_text_trim(t->room);
    i = fx_texts.nhere++;
    fx_texts.here_bytes += t->room;
  }
  memmove(fx_texts.here + 1, fx_texts.here, sizeof *fx_texts.here * (size_t)i);
  fx_texts.here[0] = t;
}

/* The code of the text ran, or it has none that a second parse could ask for: it can go from its place. */
static void fx_text_ran(FxText *t) {
  if (t->fixed || t->ran || t->len >= UINT32_MAX / 2) return;
  t->ran = 1;
  fx_text_used(t);
}

/* Puts the bytes of the source in place, until the next call. */
static void fx_text_need(const FxSource *s) {
  FxText *t = s->text;
  if (!t->ran || (t->here && fx_texts.here[0] == t)) return;
  if (!t->here) {
#ifdef FX_TEXT_GUARD
    (void)mprotect(t->start, t->room, PROT_READ | PROT_WRITE);
#endif
    fx_lz_unpack(t->packed, t->start, t->len);
    t->here = 1;
  }
  fx_text_used(t);
}

/* Sets the bytes of a source outside of the n places at v to zero, as nobody can read them again. A place takes in its
   whole lines, which the mark of an error shows, and the end of the line before them. Orders v. */
static int fx_place_cmp(const void *a, const void *b) {
  const FxPlace *p = a, *q = b;
  return p->from < q->from ? -1 : p->from > q->from;
}
static void fx_text_keep(FxSource *s, FxPlace *v, size_t n) {
  if (s->text->fixed) return;
  fx_text_need(s);
  if (n) qsort(v, n, sizeof *v, fx_place_cmp);
  uint8_t *at = s->text->start, *end = at + s->text->len;
  for (size_t i = 0; i < n; i++) {
    if (v[i].to <= at) continue;
    uint8_t *from = at + (v[i].from > at ? v[i].from - at : 0);
    while (from > at && *from != '\n') from--;
    memset(at, 0, (size_t)(from - at));
    at += v[i].to - at;
    uint8_t *nl = memchr(at - 1, '\n', (size_t)(end - at) + 1);
    at = nl ? nl + 1 : end;
  }
  memset(at, 0, (size_t)(end - at));
  s->cut = 1;
  free(s->text->packed);
  s->text->packed = NULL;
}

/* Copies the len bytes of a new source to the place that they keep, with a zero byte after them. A file has a text
   of its own, and so has a long source; the others share one. */
static FxText *fx_text_put(const char *buf, size_t len, int file, uint8_t **at) {
  FxText *t;
#ifdef FX_TEXT_GUARD
  file = 1;
#endif
  if (file || len >= FX_TEXT_SHARED / 2) {
    t = fx_text_new(len + 1);
  } else {
    t = fx_texts.shared;
    if (!t || t->room - t->len <= len) {
      /* nobody but IRB reads the text of an eval again */
      if (t && !t->fixed) { t->ran = 1; fx_text_pack(&t, 1); }
      t = fx_texts.shared = fx_text_new(FX_TEXT_SHARED);
    }
  }
  *at = t->start + t->len;
  memcpy(*at, buf, len);
  (*at)[len] = 0;
  t->len += len + 1;
  return t;
}

/* ---- what must not point into a text ---- */

/* Memory for small bytes that stay to the end */
static const uint8_t *fx_bytes_keep(const uint8_t *p, size_t n) {
  static struct { uint8_t *at; size_t left, size; } room;
  if (!n) return (const uint8_t *)"";
  uint8_t *to;
  if (n > room.left && n >= 1024) {
    to = malloc(n);
    if (!to) sp_oom_die();
  } else {
    if (n > room.left) {
      room.size = room.size ? (size_t)64 << 10 : (size_t)8 << 10;
      room.left = room.size;
      room.at = malloc(room.size);
      if (!room.at) sp_oom_die();
    }
    to = room.at;
    room.at += n;
    room.left -= n;
  }
  memcpy(to, p, n);
  return to;
}

/* The slot of the constant id in the table of the pool. pm_constant_pool_hash is static in prism: a prism with another
   hash makes the walk over the whole table find it. */
static pm_constant_pool_bucket_t *fx_name_slot(uint32_t id, const pm_constant_t *c) {
  uint32_t h = 5381;
  for (size_t i = 0; i < c->length; i++) h = h * 33 + c->start[i];
  for (uint32_t i = 0; i < 64 && i < L.pool.capacity; i++) {
    pm_constant_pool_bucket_t *b = &L.pool.buckets[(h + i) & (L.pool.capacity - 1)];
    if (b->id == id) return b;
    if (!b->id) break;
  }
  for (uint32_t i = 0; i < L.pool.capacity; i++)
    if (L.pool.buckets[i].id == id) return &L.pool.buckets[i];
  return NULL;
}

/* The names that a parse of the bytes [from, to) added to the pool, those after the first before ones, get bytes of
   their own. prism frees a name that it had to build when a later text has the same name, and points into that text
   instead: so such a name gets them too, as one that is not to be freed. */
static void fx_names_keep(uint32_t before, const uint8_t *from, const uint8_t *to) {
  for (uint32_t i = before; i < L.pool.size; i++) {
    pm_constant_t *c = &L.pool.constants[i];
    const uint8_t *was = c->start;
    if (was >= from && was <= to) {
      c->start = fx_bytes_keep(was, c->length);
      continue;
    }
    pm_constant_pool_bucket_t *b = fx_name_slot(i + 1, c);
    if (!b || b->type != PM_CONSTANT_POOL_BUCKET_OWNED) continue;
    c->start = fx_bytes_keep(was, c->length);
    b->type = PM_CONSTANT_POOL_BUCKET_CONSTANT;
    free((void *)(uintptr_t)was);
  }
}

/* The text of a String, a Symbol or a Regexp node. With stays, the node is never freed. */
static void fx_string_keep(const pm_node_t *n, int stays) {
  pm_string_t *s;
  switch (PM_NODE_TYPE(n)) {
    case PM_STRING_NODE: s = &((pm_string_node_t *)n)->unescaped; break;
    case PM_SYMBOL_NODE: s = &((pm_symbol_node_t *)n)->unescaped; break;
    case PM_X_STRING_NODE: s = &((pm_x_string_node_t *)n)->unescaped; break;
    case PM_REGULAR_EXPRESSION_NODE: s = &((pm_regular_expression_node_t *)n)->unescaped; break;
    case PM_MATCH_LAST_LINE_NODE: s = &((pm_match_last_line_node_t *)n)->unescaped; break;
    default: return;
  }
  if (s->type != PM_STRING_SHARED) return;
  if (!stays && s->length) {
    uint8_t *own = malloc(s->length);
    if (!own) sp_oom_die();
    memcpy(own, s->source, s->length);
    s->source = own;
    s->type = PM_STRING_OWNED;
    return;
  }
  /* most of these texts are names too */
  const pm_constant_id_t id = s->length && s->length <= 40 ? pm_constant_pool_find(&L.pool, s->source, s->length) : 0;
  s->source = id ? pm_constant_pool_id_to_constant(&L.pool, id)->start : fx_bytes_keep(s->source, s->length);
  s->type = PM_STRING_CONSTANT;
}
static bool fx_strings_keep_visit(const pm_node_t *n, void *data) {
  fx_string_keep(n, 1);
  return data == NULL;
}
static void fx_strings_keep(const pm_node_t *n) { pm_visit_node(n, fx_strings_keep_visit, NULL); }

/* ---- the lines of a source ----
   prism has the start of each line in a word. Here a line is its length, in a byte, or in more for a longer line:
   255 says that the length goes on in the next byte. A mark says where each FX_LINE_STEP bytes begin, so that a
   search reads no more than those. */
#define FX_LINE_STEP 64

typedef struct {
  uint32_t at;     /* the place in the source */
  uint32_t line;
} FxLineMark;

static const FxLineMark *fx_line_marks(const FxSource *s) { return (const FxLineMark *)(s + 1); }
static const uint8_t *fx_line_bytes(const FxSource *s) { return (const uint8_t *)(fx_line_marks(s) + s->nmarks); }

/* The memory of a new source with the lines of l */
static FxSource *fx_source_new(const pm_newline_list_t *l) {
  size_t n = 0;
  for (size_t i = 1; i < l->size; i++) n += (l->offsets[i] - l->offsets[i - 1]) / 255 + 1;
  /* (a text whose places need more than 32 bits has no marks) */
  const size_t marks = n && l->offsets[l->size - 1] < UINT32_MAX ? (n - 1) / FX_LINE_STEP : 0;
  FxSource *s = calloc(1, sizeof *s + marks * sizeof(FxLineMark) + n);
  if (!s) sp_oom_die();
  s->nlines = n;
  s->nmarks = (uint32_t)marks;
  FxLineMark *m = (FxLineMark *)(s + 1);
  uint8_t *b = (uint8_t *)(m + marks);
  size_t at = 0, k = 0;
  for (size_t i = 1; i < l->size; i++)
    for (size_t left = l->offsets[i] - l->offsets[i - 1];; left -= 255) {
      if (marks && k && k % FX_LINE_STEP == 0)
        m[k / FX_LINE_STEP - 1] = (FxLineMark){ (uint32_t)at, (uint32_t)(i - 1) };
      b[k++] = left < 255 ? (uint8_t)left : 255;
      if (left < 255) { at += left; break; }
      at += 255;
    }
  return s;
}

/* The count of the lines before the byte off of the source */
static int fx_line_count(const FxSource *s, size_t off) {
  const FxLineMark *m = fx_line_marks(s);
  const uint8_t *b = fx_line_bytes(s), *end = b + s->nlines;
  size_t at = 0, lo = 0, hi = s->nmarks;
  int line = 0;
  while (lo < hi) {
    const size_t mid = lo + (hi - lo) / 2;
    if (m[mid].at <= off) lo = mid + 1;
    else hi = mid;
  }
  if (lo) {
    at = m[lo - 1].at;
    line = (int)m[lo - 1].line;
    b += lo * FX_LINE_STEP;
  }
  for (; b < end && at + *b <= off; b++) {
    at += *b;
    line += *b != 255;
  }
  return line;
}

/* The end of the line of s that begins at from, whose length is at *i in the bytes; from for no more line. The parse
   ended at an __END__, so the lines behind it are read from the text. */
static size_t fx_line_end(const FxSource *s, size_t *i, size_t from) {
  const uint8_t *b = fx_line_bytes(s);
  size_t at = from;
  while (*i < s->nlines) {
    const uint8_t n = b[(*i)++];
    at += n;
    if (n < 255) return at;
  }
  const uint8_t *nl = memchr(s->start + at, '\n', (size_t)(s->end - s->start) - at);
  return nl ? (size_t)(nl + 1 - s->start) : (size_t)(s->end - s->start);
}

/* ---- the source of a place ---- */

/* A parsed source is the one of the pages that it has bytes in. */
static void fx_source_index(FxSource *s) {
  for (int i = fx_texts.nareas - 1; i >= 0; i--) {
    const FxTextArea *a = &fx_texts.area[i];
    if ((uintptr_t)s->start - (uintptr_t)a->base >= a->size) continue;
    FxSource **pages = (FxSource **)(void *)a->base;
    const size_t first = (size_t)(s->start - a->base) / fx_texts.page;
    const size_t last = (size_t)(s->end - a->base) / fx_texts.page;
    s->before = pages[first];
    for (size_t p = first; p <= last; p++) pages[p] = s;
    return;
  }
}

/* The source file that holds the byte at, or the node n by its start: the last answer first (a source lives to the
   end of the process, so it never dangles), then the sources of the page. A node in no source, which should not
   happen, is the main one's. */
static FxSource *fx_source_at(const uint8_t *at) {
  static FxSource *last;
  FxSource *l = last;
  if (l && at >= l->start && at <= l->end) return l;
  for (int i = fx_texts.nareas - 1; i >= 0; i--) {
    const FxTextArea *a = &fx_texts.area[i];
    const uintptr_t off = (uintptr_t)at - (uintptr_t)a->base;
    if (off >= a->size) continue;
    FxSource *s = ((FxSource **)(void *)a->base)[off / fx_texts.page];
    while (s && at < s->start) s = s->before;
    if (!s || at > s->end) break;
    last = s;
    return s;
  }
  return L.sources[0];
}
static FxSource *fx_source_of(const pm_node_t *n) {
  return fx_source_at(n->location.start);
}

static int fx_line_at(const uint8_t *at) {
  const FxSource *s = fx_source_at(at);
  return s->start_line + fx_line_count(s, (size_t)(at - s->start));
}
/* Where the line of n is: a call over several lines is at its name */
static const uint8_t *fx_line_place(const pm_node_t *n) {
  const uint8_t *at = n->location.start;
  if (PM_NODE_TYPE_P(n, PM_CALL_NODE)) {
    const pm_call_node_t *c = (const pm_call_node_t *)n;
    if (c->message_loc.start) at = c->message_loc.start;
  }
  return at;
}
static int fx_line(const pm_node_t *n) { return fx_line_at(fx_line_place(n)); }
