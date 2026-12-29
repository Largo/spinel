/* census.c -- what holds the memory of a run, for a build with -DFX_CENSUS.

   FX_CENSUS=file writes the counts at the exit (docs/development.md): the
   objects of the collector by kind, the objects of the program by class, the
   Arrays and the Hashes by length, the Strings that are there more than once,
   and the slots of the slab. */

#ifdef FX_CENSUS

typedef struct { uint64_t k1, k2; const char *name; size_t n, bytes, x; } FxCensusRow;
typedef struct { FxCensusRow *t; size_t cap, n; } FxCensusTab;

static FxCensusRow *fx_census_at(FxCensusTab *t, uint64_t k1, uint64_t k2) {
  if (2 * (t->n + 1) > t->cap) {
    FxCensusTab b = { calloc(t->cap ? t->cap * 2 : 1024, sizeof *b.t), t->cap ? t->cap * 2 : 1024, 0 };
    for (size_t i = 0; i < t->cap; i++)
      if (t->t[i].n) *fx_census_at(&b, t->t[i].k1, t->t[i].k2) = t->t[i], b.n++;
    free(t->t);
    *t = b;
  }
  size_t i = ((k1 * 0x9E3779B97F4A7C15ull) ^ (k2 * 0xC2B2AE3D27D4EB4Full)) >> 20;
  for (i &= t->cap - 1; t->t[i].n && (t->t[i].k1 != k1 || t->t[i].k2 != k2); i = (i + 1) & (t->cap - 1));
  t->t[i].k1 = k1;
  t->t[i].k2 = k2;
  return &t->t[i];
}
static void fx_census_add(FxCensusTab *t, uint64_t k1, uint64_t k2, const char *name, size_t bytes, size_t x) {
  FxCensusRow *r = fx_census_at(t, k1, k2);
  if (!r->n) t->n++;
  r->n++;
  r->bytes += bytes;
  r->x += x;
  r->name = name;
}
static int fx_census_cmp(const void *a, const void *b) {
  const FxCensusRow *x = a, *y = b;
  return x->bytes < y->bytes ? 1 : x->bytes > y->bytes ? -1 : 0;
}

typedef struct { FxCensusTab kinds, classes, strs, iv, lens, hashes, big, procs;  size_t slots, sbytes; } FxCensus;

static const char *fx_census_kind(const sp_gc_hdr *h) {
  static const struct { void (*scan)(void *); const char *name; } t[] = {
    { fx_obj_scan, "object" }, { sp_PolyArray_scan, "Array or ivars" }, { sp_PolyPolyHash_scan, "Hash" }, { fx_proc_scan, "Proc" },
    { fx_env_scan, "frame of a Proc" }, { fx_hashsub_scan, "Hash subclass" }, { NULL, "String or numbers" },
  };
  for (size_t i = 0; i < sizeof t / sizeof *t; i++)
    if (h->scan == t[i].scan) return t[i].name;
  return "other";
}

static void fx_census_obj(void *hp, void *arg) {
  FxCensus *c = arg;
  sp_gc_hdr *h = hp;
  void *p = h + 1;
  size_t slot = h->size;
  fx_census_add(&c->kinds, (uint64_t)(uintptr_t)h->scan, h->pooled || !h->finalize ? 0 : 1, fx_census_kind(h), slot, 0);
  c->slots++;
  if (h->scan == fx_obj_scan) {
    FxObject *o = p;
    FxClass *k = fx_class_by_id(o->cls_id);
    size_t iv = o->iv ? ((sp_gc_hdr *)o->iv - 1)->size : 0;
    fx_census_add(&c->classes, (uint64_t)(uintptr_t)k, 0, k ? k->name : "?", slot + iv, o->iv ? (size_t)o->iv->len : 0);
    if (o->iv) fx_census_add(&c->iv, (uint64_t)o->iv->len, 0, "ivars", iv, (size_t)o->iv->cap);
  } else if (h->scan == sp_PolyArray_scan) {
    sp_PolyArray *a = p;
    fx_census_add(&c->lens, (uint64_t)(a->len > 32 ? 1000 : a->len), 0, "len", slot, (size_t)a->cap);
    if (a->len > 32) {
      size_t ints = 0;
      for (sp_int i = 0; i < a->len; i++) ints += a->data[i].tag == SP_TAG_INT;
      fx_census_add(&c->big, (uint64_t)a->len, (uint64_t)ints, a->len && a->data[0].tag == SP_TAG_OBJ ? "objects" : "", slot, (size_t)a->cap);
    }
  } else if (h->scan == sp_PolyPolyHash_scan || h->scan == fx_hashsub_scan) {
    sp_PolyPolyHash *a = p;
    fx_census_add(&c->hashes, (uint64_t)(a->len > 64 ? 1000 : a->len), (uint64_t)(a->dproc ? 1 : 0), "len (1: a default proc)", slot, (size_t)a->cap);
  } else if (!h->scan && slot >= sizeof *h + sizeof(sp_String) &&
             (h->finalize == sp_String_fin || (((sp_String *)p)->data >= (char *)p && ((sp_String *)p)->data < (char *)h + slot + 16))) {
    struct sp_String_s *s = p;
    uint64_t hs = 14695981039346656037ULL;
    for (int64_t i = 0; i < s->len; i++) hs = (hs ^ (unsigned char)s->data[i]) * 1099511628211ULL;
    fx_census_add(&c->strs, hs, (uint64_t)s->len, NULL, slot, (size_t)s->len);
  }
}

static void fx_census_table(FILE *f, const char *title, FxCensusTab *t, int top) {
  size_t n = 0, b = 0, k = 0;
  for (size_t i = 0; i < t->cap; i++)
    if (t->t[i].n) n += t->t[i].n, b += t->t[i].bytes, t->t[k++] = t->t[i];
  qsort(t->t, k, sizeof *t->t, fx_census_cmp);
  fprintf(f, "== %s: %zu rows %zu objects %.2f MB\n", title, k, n, (double)b / 1e6);
  for (size_t i = 0; i < k && (int)i < top; i++)
    fprintf(f, "%9.3f MB %8zu avg %5zu x %6.1f  %#llx %#llx %s\n", (double)t->t[i].bytes / 1e6, t->t[i].n, t->t[i].bytes / t->t[i].n,
            (double)t->t[i].x / (double)t->t[i].n, (unsigned long long)t->t[i].k1, (unsigned long long)t->t[i].k2, t->t[i].name ? t->t[i].name : "");
}

static void fx_census_write(void) {
  const char *path = getenv("FX_CENSUS");
  if (!path) return;
  sp_gc_collect();
  sp_gc_collect();
  FILE *f = fopen(path, "w");
  if (!f) return;
  FxCensus c;
  memset(&c, 0, sizeof c);
  sp_slab_each_object(1, 1, fx_census_obj, &c);
  fx_census_table(f, "kinds (scan function, 1: a finalizer)", &c.kinds, 60);
  fx_census_table(f, "classes (x: ivars)", &c.classes, 70);
  fx_census_table(f, "ivar arrays by length (x: cap)", &c.iv, 40);
  fx_census_table(f, "all PolyArrays by length (x: cap)", &c.lens, 40);
  fx_census_table(f, "Hashes by length (x: cap)", &c.hashes, 40);
  fx_census_table(f, "long Arrays by length and Integers in them (x: cap)", &c.big, 30);
  size_t dup = 0, dupn = 0;
  for (size_t i = 0; i < c.strs.cap; i++)
    if (c.strs.t[i].n > 1) dup += c.strs.t[i].bytes - c.strs.t[i].bytes / c.strs.t[i].n, dupn += c.strs.t[i].n - 1;
  fx_census_table(f, "Strings by content (x: length)", &c.strs, 15);
  fprintf(f, "repeated Strings: %zu, %.2f MB\n", dupn, (double)dup / 1e6);
  /* the slab: chunks in use by class, and their slots (lib/sp_slab.c) */
  static const uint16_t cs[27] = { 32, 48, 64, 80, 96, 112, 128, 144, 160, 176, 192, 208, 224, 240, 256,
                                   320, 384, 448, 512, 640, 768, 896, 1024, 1280, 1536, 1792, 2048 };
  size_t ch[27] = { 0 }, obj[27] = { 0 }, pin[27] = { 0 }, cap[27] = { 0 }, empty = 0, arenas = 0;
  for (uintptr_t a = sp_slab_base;; a += (uintptr_t)4 << 20) {
    const uint8_t *base = (const uint8_t *)a;
    int any = 0;
    for (int i = 7; i < 256; i++) {
      const uint8_t *h = base + 64 * i;
      if (!h[35]) { empty++; any += h[36]; continue; }
      any = 1;
      uint16_t cls;
      uint32_t ns;
      memcpy(&ns, h + 24, 4);
      memcpy(&cls, h + 30, 2);
      const uint64_t *bm = (const uint64_t *)(base + 16384 + 384 * (size_t)i);
      ch[cls]++;
      cap[cls] += ns;
      for (int w = 0; w < 8; w++) {
        uint64_t live = bm[w] | bm[8 + w] | bm[16 + w];
        obj[cls] += (size_t)__builtin_popcountll(live);
        pin[cls] += (size_t)__builtin_popcountll(bm[40 + w] & ~live);
      }
    }
    if (!any) { empty -= 249; break; }
    arenas++;
  }
  fprintf(f, "== slab: %zu arenas, %zu empty chunks\n", arenas, empty);
  size_t tb = 0, tl = 0;
  for (int i = 0; i < 27; i++) {
    if (!ch[i]) continue;
    const size_t b = ch[i] * 16384, l = (obj[i] + pin[i]) * cs[i];
    tb += b;
    tl += l;
    fprintf(f, "%5d: %6.2f MB of chunks, objects %7zu %6.2f MB, payloads %7zu %6.2f MB, free %6.2f MB\n", cs[i], (double)b / 1e6,
            obj[i], (double)(obj[i] * cs[i]) / 1e6, pin[i], (double)(pin[i] * cs[i]) / 1e6, (double)(b - l) / 1e6);
  }
  fprintf(f, "slab total %.2f MB in chunks, %.2f MB used\n", (double)tb / 1e6, (double)tl / 1e6);
  fclose(f);
}

#endif
