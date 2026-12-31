/* walk.c -- the AST evaluator of Fluxpinel.

   The walker evaluates the prism AST directly. Every value is an sp_RbVal.
   A C local that holds a value across a call that can allocate is rooted
   with SP_GC_ROOT_RBVAL, as the code that spinel generates does. */

#include "fluxpinel.h"

static void fx_unsupported(const pm_node_t *n, const char *what) {
  sp_raise_cls("NotImplementedError",
               sp_sprintf("fluxpinel: unsupported %s (%s)", what, pm_node_type_to_str(PM_NODE_TYPE(n))));
}

/* A semantics that Fluxpinel does not model yet, met at run time with no node
   at hand. It raises NotImplementedError as fx_unsupported does, which the
   program can rescue. The oracle reads the message of one that ends the
   program, and counts the test as a gap of Fluxpinel. */
static void fx_gap(const char *what) {
  sp_raise_cls("NotImplementedError", sp_sprintf("fluxpinel: unsupported %s", what));
}

/* The Symbol of each constant id of L.pool, plus 1 (0: not interned yet).
   Every file shares the pool, so one table serves them all. It grows when
   a file adds constants. */
static struct {
  sp_sym *syms;
  size_t cap;
} fx_sym_cache;

static SP_NOINLINE sp_sym fx_sym_slow(pm_constant_id_t id) {
  if (id >= fx_sym_cache.cap) {
    size_t cap = fx_sym_cache.cap ? fx_sym_cache.cap : 1024;
    while (cap <= id) cap *= 2;
    fx_sym_cache.syms = realloc(fx_sym_cache.syms, sizeof *fx_sym_cache.syms * cap);
    memset(fx_sym_cache.syms + fx_sym_cache.cap, 0, sizeof *fx_sym_cache.syms * (cap - fx_sym_cache.cap));
    fx_sym_cache.cap = cap;
  }
  const pm_constant_t *c = pm_constant_pool_id_to_constant(&L.pool, id);
  sp_sym s = fx_sym_intern_n((const char *)c->start, c->length);
  fx_sym_cache.syms[id] = s + 1;
  return s;
}

static inline sp_sym fx_sym(pm_constant_id_t id) {
  if (id < fx_sym_cache.cap && fx_sym_cache.syms[id]) return fx_sym_cache.syms[id] - 1;
  return fx_sym_slow(id);
}

/* The Symbol of a name. Most names are the text of a Symbol itself
   (sp_sym_to_s), which never moves or goes: a cache keyed by that pointer
   answers them with no intern. Another text (a literal of the walker, or a
   formatted one) goes through a second cache, by its bytes. */
static struct {
  const char *p;
  sp_sym s;
} fx_name_cache[1024];
/* (names stand one after the other, at any address: fx_sym_text) */
static inline size_t fx_name_addr(const char *name) { return (uintptr_t)name ^ (uintptr_t)name >> 10; }

static SP_NOINLINE sp_sym fx_name_sym_slow(const char *name) {
  static struct { const char *text; sp_sym s; } by_text[1024];
  unsigned k = 0;
  for (const char *p = name; *p; p++) k = k * 31 + (unsigned char)*p;
  k = (k ^ k >> 10) & 1023;
  sp_sym s;
  if (by_text[k].text && !strcmp(by_text[k].text, name)) {
    s = by_text[k].s;
  } else {
    s = sp_sym_intern(name);
    by_text[k].text = sp_sym_to_s(s);
    by_text[k].s = s;
  }
  const size_t h = fx_name_addr(name) & 1023;
  if (by_text[k].text == name) {
    fx_name_cache[h].p = name;
    fx_name_cache[h].s = s;
  }
  return s;
}

static inline sp_sym fx_name_sym(const char *name) {
  size_t h = fx_name_addr(name) & 1023;
  if (fx_name_cache[h].p == name) return fx_name_cache[h].s;
  return fx_name_sym_slow(name);
}

/* The write barrier of a frame whose slots are on the heap (FxEnv): the
   collector is generational, and an env that is old already must join the
   remembered set before a slot of it takes a young value. */
static void fx_frame_wb(const FxFrame *f) {
  if (f->heap) sp_gc_wb((void *)f);
  else if (f->env) sp_gc_wb(f->env);
}

/* The slot of a local variable. depth counts the block scopes between the
   reference and the scope that owns the variable. The caller can store
   into the slot, so the frame takes the write barrier. */
static sp_RbVal *fx_local(FxFrame *f, const pm_node_t *n, pm_constant_id_t name, uint32_t depth) {
  for (uint32_t d = 0; d < depth; d++)
    if (!(f = f->parent)) fx_unsupported(n, "local variable of an outer scope");
  fx_frame_wb(f);
  for (size_t i = 0; i < f->names->size; i++)
    if (f->names->ids[i] == name) return &f->locals[i];
  fx_unsupported(n, "local variable with no slot");
}

/* fx_local for a node that keeps the index of its slot in its record
   (FxSide.local). The record is right while the scope of the node has the
   name at that index, which the frame tells: a node that runs under
   another list of names (an eval with the locals of a binding) looks the
   name up again. A read takes no write barrier. */
static inline sp_RbVal *fx_local_c(FxFrame *f, const pm_node_t *n, pm_constant_id_t name, uint32_t depth, int write) {
  FxFrame *g = f;
  for (uint32_t d = 0; d < depth; d++)
    if (SP_UNLIKELY(!(g = g->parent))) return fx_local(f, n, name, depth);
  uint32_t *rec = &fx_side(n)->local;
  size_t i = (size_t)*rec - 1;
  if (SP_UNLIKELY(i >= g->names->size || g->names->ids[i] != name)) {
    for (i = 0; i < g->names->size; i++)
      if (g->names->ids[i] == name) break;
    if (i == g->names->size) return fx_local(f, n, name, depth);
    *rec = (uint32_t)i + 1;
  }
  if (write && SP_UNLIKELY(g->heap || g->env)) fx_frame_wb(g);
  return &g->locals[i];
}

/* The slot of a read of a local variable when its record is right, or NULL. */
static inline const sp_RbVal *fx_local_hit(FxFrame *f, const pm_node_t *n) {
  const pm_local_variable_read_node_t *r = (const pm_local_variable_read_node_t *)n;
  FxFrame *g = f;
  for (uint32_t d = r->depth; d; d--)
    if (SP_UNLIKELY(!(g = g->parent))) return NULL;
  const size_t i = (size_t)fx_side(n)->local - 1;
  return SP_LIKELY(i < g->names->size && g->names->ids[i] == r->name) ? &g->locals[i] : NULL;
}

/* fx_eval, with a local variable and a small Integer read in place. */
static inline sp_RbVal fx_eval_leaf(FxFrame *f, const pm_node_t *n) {
  if (PM_NODE_TYPE_P(n, PM_LOCAL_VARIABLE_READ_NODE)) {
    const sp_RbVal *p = fx_local_hit(f, n);
    if (SP_LIKELY(p != NULL)) return *p;
  } else if (PM_NODE_TYPE_P(n, PM_INTEGER_NODE)) {
    const pm_integer_t *iv = &((const pm_integer_node_t *)n)->value;
    if (!iv->values) return sp_box_int(iv->negative ? -(sp_int)iv->value : (sp_int)iv->value);
  }
  return fx_eval(f, n);
}

/* Declares the slots of a frame on the C stack, and sets the self and the
   lexical class of the scope. Three slots follow the locals: `it`, the
   anonymous *rest and the anonymous **kwrest. The slots are one root
   frame of the runtime (SP_GC_ROOT_FRAME): its header sits at the end of
   element 0, and the slots follow from element 1, so that one push roots
   them all. The heap copy of the frame (env) is a root too. The roots stay
   until the enclosing SP_GC_SAVE scope ends. FX_FRAME_T has room for the
   temporaries of the bytecode of the body as well, after the slots. */
_Static_assert(sizeof(sp_gc_frame_hdr) <= sizeof(sp_RbVal), "a frame header fits in one slot");
#define FX_FRAME(f, namelist, self_, cref_) FX_FRAME_T(f, namelist, self_, cref_, 0)
#define FX_FRAME_T(f, namelist, self_, cref_, ntemps_)                          \
  size_t f##_n = (namelist)->size + (size_t)(ntemps_);                            \
  sp_RbVal f##_buf[f##_n + 4];                                                    \
  sp_RbVal *f##_slots = &f##_buf[1];                                              \
  sp_gc_frame_hdr *f##_hdr = (sp_gc_frame_hdr *)((char *)f##_slots - sizeof(sp_gc_frame_hdr)); \
  f##_hdr->nv = (int)(f##_n + 3);                                                 \
  f##_hdr->np = 0;                                                                \
  fx_fill_nil(f##_slots, f##_slots + f##_n + 3);                                  \
  SP_GC_ROOT_FRAME(*f##_hdr);                                                     \
  FxFrame f __attribute__((cleanup(fx_frame_exit)));                              \
  fx_frame_init(&f, f##_slots, (namelist), (self_), (cref_), sp_gc_nroots - 1);   \
  _sp_gc_root_push((void **)&f.env)

static SP_INLINE void fx_frame_enter(FxFrame *f);

/* Each field by itself: an initializer clears the whole struct first, which
   costs more than the rest of a short block. roots is the count of the roots
   ahead of those of the frame. */
static SP_INLINE void fx_frame_init(FxFrame *f, sp_RbVal *slots, const pm_constant_id_list_t *names, sp_RbVal self,
                                    FxClass *cref, int roots) {
  f->env_is = 0;
  f->env = NULL;
  f->at = NULL;
  f->call = 0;
  f->self = self;
  f->cref = cref;
  f->nest = NULL;
  f->names = names;
  f->parent = NULL;
  f->method = NULL;
  f->entry = NULL;
  f->bt_method = NULL;   /* (a top frame, until fx_frame_tag) */
  f->bt_node = NULL;
  f->singleton_defs = 0;
  f->vis = 0;
  f->lambda = 0;
  f->anon_params = 0;
  f->heap = 0;
  f->eval_top = 0;
  f->vis_scope = 0;
  f->bt_scope = f->bt_single = f->bt_levels = 0;
  f->flips = 0;
  f->locals = slots;
  f->it = &slots[names->size];
  f->block = NULL;
  f->definee = NULL;
  f->gen = 0;
  f->roots = roots;
  fx_frame_enter(f);
}

/* The frame stacks tell whether the home frame of a block is live. They
   are on the heap, so a check never reads the stack memory of a frame
   that has ended. */

static FxFrameStack *fx_fs_free;   /* the stacks of freed fibers */

static FxFrameStack *fx_fs_new(const void *fiber) {
  FxFrameStack *s = fx_fs_free;
  if (s) fx_fs_free = s->next_free;
  else if (!(s = calloc(1, sizeof *s))) sp_oom_die();
  s->fiber = fiber;
  s->next_free = NULL;
  return s;
}

/* The table slot of a fiber, in a table with open addressing. */
static int fx_fs_slot(const void *fiber) {
  int mask = L.fstacks_cap - 1, i = (int)(((uintptr_t)fiber >> 4) & (uintptr_t)mask);
  while (L.fstacks[i].fiber && L.fstacks[i].fiber != fiber) i = (i + 1) & mask;
  return i;
}

static void fx_fs_put(const void *fiber, FxFrameStack *s) {
  if (2 * (L.nfstacks + 1) > L.fstacks_cap) {
    int ocap = L.fstacks_cap;
    __typeof__(L.fstacks) old = L.fstacks;
    L.fstacks_cap = ocap ? ocap * 2 : 64;
    L.fstacks = calloc((size_t)L.fstacks_cap, sizeof *L.fstacks);
    for (int i = 0; i < ocap; i++)
      if (old[i].fiber) L.fstacks[fx_fs_slot(old[i].fiber)] = old[i];
    free(old);
  }
  int i = fx_fs_slot(fiber);
  if (!L.fstacks[i].fiber) L.nfstacks++;
  L.fstacks[i].fiber = fiber;
  L.fstacks[i].fs = s;
  ((sp_Fiber *)(uintptr_t)fiber)->frames = s;
}

/* The collector frees fibers (fx_hook_weak): their stacks wait for new ones. */
static void fx_fs_drop(int full) {
  int dropped = 0;
  for (int i = 0; i < L.fstacks_cap; i++) {
    FxFrameStack *s = L.fstacks[i].fs;
    if (!L.fstacks[i].fiber || !s->own || sp_gc_key_live(L.fstacks[i].fiber, full)) continue;
    dropped++;
    L.fstacks[i].fs = NULL;
    FxFrameAt *fr = s->fr;
    FxTrace *tr = s->tr;
    int cap = s->cap;
    if (cap > 256) {   /* a deep one */
      free(fr);
      free(tr);
      fr = NULL;
      tr = NULL;
      cap = 0;
    }
    *s = (FxFrameStack){ .fiber = s, .fr = fr, .tr = tr, .cap = cap, .next_free = fx_fs_free };
    fx_fs_free = s;
  }
  if (!dropped) return;
  __typeof__(L.fstacks) old = L.fstacks;
  L.fstacks = calloc((size_t)L.fstacks_cap, sizeof *L.fstacks);
  if (!L.fstacks) sp_oom_die();
  for (int i = 0; i < L.fstacks_cap; i++)
    if (old[i].fs) L.fstacks[fx_fs_slot(old[i].fiber)] = old[i];
  L.nfstacks -= dropped;
  free(old);
}

/* The frame stack of the running fiber. A fiber that Fluxpinel started got one
   in fx_fiber_body; any other is a root fiber (the main program, or a
   root that the scheduler adopted), whose frames are the main ones. */
static SP_NOINLINE FxFrameStack *fx_fs_first(const void *cur) {
  int i = L.fstacks_cap ? fx_fs_slot(cur) : 0;
  if (L.fstacks_cap && L.fstacks[i].fiber) return ((sp_Fiber *)(uintptr_t)cur)->frames = L.fstacks[i].fs;
  /* a fiber that Fluxpinel did not start: a thread of the kernel that
     calls into the walker. Its frames are its own, since two such
     threads interleave in the walker as the threads of the walker do. */
  FxFrameStack *s = fx_fs_new(cur);
  fx_fs_put(cur, s);
  return s;
}

static SP_INLINE FxFrameStack *fx_fs(void) {
  FxFrameStack *s = sp_fiber_current->frames;
  return SP_LIKELY(s != NULL) ? s : fx_fs_first(sp_fiber_current);
}

static void fx_fs_init(void) {
  sp_frames_drop_hook = fx_frames_drop;
  L.main_fs = fx_fs();
}

static SP_NOINLINE void fx_fs_grow(FxFrameStack *s) {
  const int cap = s->cap ? s->cap * 2 : s->own ? 32 : 256;
  FxFrameAt *fr = realloc(s->fr, sizeof *s->fr * (size_t)cap);
  if (!fr) sp_oom_die();
  s->fr = fr;
  FxTrace *tr = realloc(s->tr, sizeof *s->tr * (size_t)cap);
  if (!tr) sp_oom_die();
  s->tr = tr;
  s->cap = cap;
}

/* The frame f is the innermost one from here on. It counts once all of it is there: a stack overflow can stop the code
   between any two stores. */
static SP_INLINE void fx_frame_enter(FxFrame *f) {
  FxFrameStack *s = fx_fs();
  const int d = s->depth;
  if (SP_UNLIKELY(d == s->cap)) fx_fs_grow(s);
  f->fs = s;
  f->serial = ++L.serial;
  f->depth = d;
  s->fr[d] = (FxFrameAt){ f, f->serial };
  __asm__ volatile("" : : : "memory");
  s->depth = d + 1;
}

/* What the backtrace says of the frame f (FxTrace): m is the method of FX_TR_METHOD, and cls the name for another kind. */
static void fx_frame_tag(FxFrame *f, int kind, const FxMethod *m, const char *cls, const pm_node_t *body,
                         int singleton, int levels) {
  if (kind == FX_TR_METHOD) f->bt_method = m;
  else f->bt_cls = kind == FX_TR_TOP && levels ? "<top (required)>" : cls;
  f->bt_node = body;
  f->bt_scope = (uint8_t)kind;
  f->bt_single = (uint8_t)singleton;
  f->bt_levels = 0;
}

/* The frame of a block that was written in the frame h. */
static void fx_frame_tag_block(FxFrame *f, const FxFrame *h, const pm_node_t *body) {
  f->bt_method = h->bt_method;   /* (or bt_cls) */
  f->bt_node = body;
  f->bt_scope = h->bt_scope;
  f->bt_single = h->bt_single;
  f->bt_levels = h->bt_levels < 255 ? h->bt_levels + 1 : 255;
}

static const FxMethod *fx_frame_bt_method(const FxFrame *f) { return f->bt_scope == FX_TR_METHOD ? f->bt_method : NULL; }

static void fx_tr_of(FxTrace *t, const FxFrame *f) {
  t->at = f->at;
  t->body = f->bt_node;
  t->method = fx_frame_bt_method(f);
  t->kind = f->bt_levels ? FX_TR_BLOCK : f->bt_scope;
  t->cls = t->kind == FX_TR_TOP || t->method ? NULL : f->bt_cls;
  t->bname = NULL;
  t->singleton = f->bt_single;
  t->levels = t->kind == FX_TR_TOP ? f->bt_cls != NULL : f->bt_levels;
  t->scope = f->bt_scope;
}

/* The statement or call under evaluation at the depth d; NULL for none, and for a depth below 0. */
static const pm_node_t *fx_at(const FxFrameStack *s, int d) {
  for (; d >= 0; d--) {
    const FxFrame *f = SP_ATOMIC_LOAD(&s->fr[d].f, __ATOMIC_ACQUIRE);
    if (f) {
      const pm_node_t *at = f->at;
      if (SP_ATOMIC_LOAD(&s->fr[d].f, __ATOMIC_ACQUIRE) == f) return at;   /* (as in fx_tr) */
    }
    if (s->tr[d].kind != FX_TR_BUILTIN) return s->tr[d].at;   /* (a frame that is gone) */
  }
  return NULL;
}

/* What a backtrace says of the depth d of s, which can be the stack of another thread: the frame was there while it was
   read when it still is after that. Else fx_frames_drop has left the same in the record. */
static const FxTrace *fx_tr(const FxFrameStack *s, int d) {
  FxTrace *t = &s->tr[d];
  const FxFrame *f = SP_ATOMIC_LOAD(&s->fr[d].f, __ATOMIC_ACQUIRE);
  if (f) {
    FxTrace x;
    fx_tr_of(&x, f);
    if (SP_ATOMIC_LOAD(&s->fr[d].f, __ATOMIC_ACQUIRE) == f) *t = x;
  } else if (t->kind == FX_TR_BUILTIN) {
    t->at = fx_at(s, d - 1);
  }
  return t;
}

/* Ahead of a jump over C frames (sp_frames_drop): the frames that go with them, which are the last ones, leave what a
   backtrace says of them in their records, for the landing (fx_bt_land), and are no frames from here on. A thread can jump
   without the lock of the walker, so this has only the frame stack of its own fiber, and it can run in the handler of
   a stack overflow. */
static void fx_frames_drop(int nroots, const void *sp) {
  FxFrameStack *s = sp_fiber_current ? sp_fiber_current->frames : NULL;
  if (!s) return;
  int d = s->depth;
  while (d > 0) {
    const FxFrame *f = s->fr[d - 1].f;
    if (f && f->roots < nroots && (uintptr_t)f >= (uintptr_t)sp) break;
    d--;
  }
  const pm_node_t *at = fx_at(s, d - 1);
  for (; d < s->depth; d++) {
    FxTrace *t = &s->tr[d];
    if (s->fr[d].f) {
      fx_tr_of(t, s->fr[d].f);
      SP_ATOMIC_STORE(&s->fr[d].f, NULL, __ATOMIC_RELEASE);
    } else if (t->kind == FX_TR_BUILTIN) {
      t->at = at;
    }
    s->fr[d].serial = 0;
    at = t->at;
  }
}

/* The method of the frame at the depth d of s, which can be the stack of another thread (fx_defs_rest): the frame was
   there while it was read when it still is after that. */
static const FxMethod *fx_fs_method(const FxFrameStack *s, int d) {
  const FxFrame *f = SP_ATOMIC_LOAD(&s->fr[d].f, __ATOMIC_ACQUIRE);
  if (f) {
    const FxMethod *m = fx_frame_bt_method(f);
    if (SP_ATOMIC_LOAD(&s->fr[d].f, __ATOMIC_ACQUIRE) == f) return m;
  }
  return s->tr[d].kind == FX_TR_BUILTIN ? NULL : s->tr[d].method;
}

/* The scope of a class body, or of a block in no method. A heap String. */
static const char *fx_bt_scope(const FxBtFrame *t) {
  /* (the name that the class statement has, which for C = A::B is C) */
  switch (t->scope) {
    case FX_TR_CLASS: return sp_sprintf("<class:%s>", t->cls);
    case FX_TR_MODULE: return sp_sprintf("<module:%s>", t->cls);
    case FX_TR_SCLASS: return sp_sprintf("singleton class");
    default: return sp_sprintf("%s", t->kind == FX_TR_BLOCK && t->cls ? t->cls : "<main>");
  }
}

/* The label of a frame in a backtrace, as CRuby writes it: "A#m", "A.m",
   "block in A#m", "block (2 levels) in A#m", "<class:A>", "<module:A>",
   "singleton class" and "<main>". A heap String. */
static const char *fx_bt_label(const FxBtFrame *t) {
  SP_GC_SAVE();
  const char *in;
  switch (t->kind) {
    case FX_TR_METHOD:
    case FX_TR_BLOCK:
      in = t->method ? sp_sprintf("%s%s%s", t->method->owner->name ? t->method->owner->name : "#<Class>",
                                  t->singleton ? "." : "#", sp_sym_to_s(t->method->name))
                     : fx_bt_scope(t);
      break;
    case FX_TR_CLASS:
    case FX_TR_MODULE:
    case FX_TR_SCLASS: in = fx_bt_scope(t); break;
    /* a builtin method: the class or module that owns it in CRuby */
    case FX_TR_BUILTIN:
      in = t->singleton ? sp_sprintf("%s.%s", fx_rs_sing_owner(t->cls, t->bname), t->bname)
                        : sp_sprintf("%s#%s", fx_rs_owner(t->cls, t->bname), t->bname);
      break;
    /* the top level of the main program, or of a file that a require or a
       load runs (levels, load.c) */
    default: in = sp_sprintf(t->kind == FX_TR_TOP && t->levels ? "<top (required)>" : "<main>");
  }
  if (t->kind != FX_TR_BLOCK) return in;
  SP_GC_ROOT_STR(in);
  return t->levels > 1 ? sp_sprintf("block (%d levels) in %s", t->levels, in) : sp_sprintf("block in %s", in);
}

/* A builtin method that the walker calls gets an entry of the frame stack,
   with no frame: the backtrace then has `Array#each` or `Kernel#Integer`
   where CRuby has it. cls is the builtin class of the receiver and name
   the method, two Strings that live on. The line is that of the call,
   which the entry below has. Answers the depth to give back at the return
   (fx_bt_builtin_exit); a raise leaves the entry to the landing.

   The fast path of the operators (fx_fast_call) makes no entry; a division
   by 0 leaves that path, so `Integer#/` is in the backtrace of its error.
   The frames that CRuby shows for the inside of a builtin method
   (`Array#each` under `Enumerable#sort_by`) are not there. */
static int fx_bt_builtin_enter(const char *cls, const char *name, int singleton) {
  FxFrameStack *s = fx_fs();
  const int d = s->depth;
  if (SP_UNLIKELY(d == s->cap)) fx_fs_grow(s);
  FxTrace *t = &s->tr[d];
  t->body = NULL;
  t->method = NULL;
  t->cls = cls;
  t->bname = name;
  t->kind = FX_TR_BUILTIN;
  t->singleton = (uint8_t)singleton;
  t->levels = t->scope = 0;
  s->fr[d] = (FxFrameAt){ NULL, ++L.serial };
  s->depth = d + 1;
  return d;
}

/* The builtin class whose methods an object of the program has. */
static const char *fx_bt_object_cls(sp_RbVal r) {
  const FxClass *rec = fx_record_class(r);
  return !rec ? "Object" : fx_record_kind(rec) == FX_REC_DATA ? "Data" : "Struct";
}

/* Whether CRuby runs the call in place, with no frame for a backtrace: h[k] and h[k] = v of a Hash, a[i] of an Array, and
   a[i] = v with an Integer. r is no instance of a subclass, and has no singleton class. */
static int fx_bt_in_place(sp_RbVal r, const char *name, int argc, const sp_RbVal *argv) {
  if (name[0] != '[' || r.tag != SP_TAG_OBJ || (r.cls_id != SP_BUILTIN_POLY_ARRAY && r.cls_id != SP_BUILTIN_POLY_POLY_HASH)) return 0;
  const int set = argc == 2 && !strcmp(name, "[]=");
  if (!set && (argc != 1 || strcmp(name, "[]"))) return 0;
  if (set && r.cls_id == SP_BUILTIN_POLY_ARRAY && argv[0].tag != SP_TAG_INT) return 0;
  return !fx_bsub_tail(r) && !fx_singleton_of(r, 0);
}

static void fx_bt_builtin_exit(int *d) {
  if (*d >= 0) fx_fs()->depth = *d;
}

/* The entry of a function of Kernel in a call with no receiver, or -1 for
   a name that is no private method of Kernel and for the names that read
   the frame of the call or that CRuby shows no frame for. */
static int fx_bt_kernel_enter(const char *name) {
  static const char *const skip[] = { "raise", "fail", "binding", "caller", "caller_locations", "block_given?",
                                      "iterator?", "__method__", "__callee__", "__dir__", "local_variables",
                                      "eval", "require", "require_relative", "load", "autoload", "autoload?",
                                      "global_variables", "exit!", NULL };
  if (!fx_kernel_private(name)) return -1;
  for (int i = 0; skip[i]; i++)
    if (!strcmp(name, skip[i])) return -1;
  return fx_bt_builtin_enter("Kernel", name, 0);
}

/* A top frame that has run no statement: it has no line, and a backtrace
   does not name it. The libraries of -r load in the frame of the main
   program before its first statement (fx_before_main of load.c), where
   CRuby has no frame of the main program. */
static int fx_bt_unstarted(const FxTrace *t) {
  return t->kind == FX_TR_TOP && !t->levels && !t->at && !t->body;
}

static FxBtFrame fx_bt_frame(const FxTrace *t) {
  const pm_node_t *n = t->at ? t->at : t->body;
  return (FxBtFrame){ n ? fx_line_place(n) : NULL, t->method, t->cls, t->bname, t->kind, t->singleton, t->levels, t->scope };
}

/* Whether a backtrace has the same text for two frames. */
static int fx_bt_same(const FxBtFrame *a, const FxBtFrame *b) {
  return a->at == b->at && a->kind == b->kind && a->scope == b->scope && a->singleton == b->singleton &&
         a->levels == b->levels && a->method == b->method && a->cls == b->cls && a->bname == b->bname;
}

/* The lines of the frames f, the innermost first: "file:line:in 'label'" for each, as CRuby writes a frame; at most
   len of them (-1 for all). */
static sp_StrArray *fx_bt_lines(const FxBtFrames *f, sp_int len) {
  SP_GC_SAVE();
  SP_GC_ROOT(f);
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  struct { const FxBtFrame *t; const char *text; } made[4] = { { NULL, NULL } };
  int next = 0;
  for (int d = f->depth - 1; d >= 0 && a->len != len; d--) {
    const FxBtFrame *t = &f->tr[d];
    /* (a recursion has the same frames thousands of times: their text is copied) */
    int k = 0;
    while (k < 4 && !(made[k].t && fx_bt_same(t, made[k].t))) k++;
    if (k < 4) { fx_strs_push(a, sp_str_dup(made[k].text)); continue; }
    SP_GC_SAVE();
    const char *label = fx_bt_label(t);
    SP_GC_ROOT_STR(label);
    const char *text = t->at ? sp_sprintf("%s:%d:in '%s'", fx_source_at(t->at)->path, fx_line_at(t->at), label)
                             : sp_sprintf("%s:in '%s'", L.path, label);
    fx_strs_push(a, text);
    made[next].t = t;
    made[next].text = text;
    next = (next + 1) % 4;
  }
  return a;
}

/* The backtrace of the frames of s below top after the skip innermost ones, at most len lines. */
static sp_StrArray *fx_bt_build(const FxFrameStack *s, int top, int skip, sp_int len) {
  return fx_bt_lines((const FxBtFrames *)fx_bt_frames(s, top - skip).v.p, len);
}

/* The backtrace of e, or NULL: the lines of the frames that a landing kept are made at the first read. */
static sp_StrArray *fx_exc_backtrace(sp_Exception *e) {
  if (!e->backtrace && e->raise_site == &sp_raise_site_frames && e->has_bt_locs && e->bt_locs.tag == SP_TAG_OBJ &&
      e->bt_locs.cls_id != SP_BUILTIN_POLY_ARRAY) {
    SP_GC_ROOT(e);
    sp_StrArray *bt = fx_bt_lines((const FxBtFrames *)e->bt_locs.v.p, -1);
    sp_gc_wb(e);
    e->backtrace = bt;
  }
  return e->backtrace;
}

/* The runtime reads the backtrace (sp_exc_backtrace), from any thread */
static void fx_hook_exc_frames(sp_Exception *e) { FX_HOOKED(fx_exc_backtrace(e)); }

/* The path and line of the innermost frame of s below top after the skip
   innermost ones, as fx_bt_build lists it: NULL when there is none. The
   line is -1 for a frame with no source node. */
static const char *fx_bt_site(const FxFrameStack *s, int top, int skip, int *line) {
  for (int d = top - 1 - skip; d >= 0; d--) {
    const FxTrace *t = fx_tr(s, d);
    if (fx_bt_unstarted(t)) continue;
    const pm_node_t *n = t->at ? t->at : t->body;
    *line = n ? fx_line(n) : -1;
    return n ? fx_source_of(n)->path : L.path;
  }
  return NULL;
}

/* Whether the innermost frame of s below top is the builtin method name,
   in either form (Kernel#warn, Kernel.warn) */
static int fx_bt_top_builtin(const FxFrameStack *s, int top, const char *name) {
  for (int d = top - 1; d >= 0; d--) {
    const FxTrace *t = fx_tr(s, d);
    if (fx_bt_unstarted(t)) continue;
    return t->kind == FX_TR_BUILTIN && t->bname && !strcmp(t->bname, name);
  }
  return 0;
}

static void fx_exc_set_locs(sp_Exception *e, sp_RbVal locs) {
  sp_gc_wb(e);
  e->bt_locs = locs;
  e->has_bt_locs = 1;
}

/* At a landing (FX_TRY_LANDED): the backtrace of the frames that the
   raise unwound, read before the landing cuts them. It goes on the
   exception, when it has none yet (a raise of a caught exception keeps
   its own). The runtime raises by name with no object: fx_caught_obj
   makes the object later and takes the trace from L.bt_locs. e is the object
   of the landed exception, or NULL for a raise by name. */
static void fx_bt_land(sp_Exception *e, const char *cls) {
  /* a raise by name that an inner landing raised again (fx_reraise): the
     trace of that landing has the frames that are cut by now */
  int keep = L.bt_keep && L.bt_keep == cls && !e && L.bt_locs.tag != SP_TAG_NIL;
  L.bt_keep = NULL;
  if (keep) return;
  L.bt_locs = sp_box_nil();
  L.bt_node = NULL;
  /* a frozen exception takes no trace, as in the code of spinel: the
     runtime raises a frozen exception that has one as a copy */
  if (e && (e->backtrace || e->raise_site == &sp_raise_site_frames || sp_gc_is_frozen(e))) return;
  SP_GC_SAVE();
  if (e) { SP_GC_ROOT(e); }
  FxFrameStack *s = fx_fs();
  sp_RbVal locs = fx_bt_frames(s, s->depth);
  /* the node of the innermost frame, the first line of the trace, for the
     mark of a NameError (fx_mark_note) */
  const FxTrace *t = s->depth ? fx_tr(s, s->depth - 1) : NULL;
  const pm_node_t *n = t ? (t->at ? t->at : t->body) : NULL;
  if (e) {
    fx_exc_set_locs(e, locs);
    e->raise_site = &sp_raise_site_frames;
    fx_mark_note(e, n);
  } else {
    L.bt_locs = locs;
    L.bt_node = n;
  }
}

/* The runtime holds signals for the whole process. One is held only while
   the main thread runs the methods of fx_bt_raise, and not while another
   fiber runs: fx_sig_release before a switch, fx_sig_hold after it. */
static void fx_sig_hold(FxFrameStack *s) {
  extern void sp_sig_hold_begin(void);   /* lib/sp_cold.c */
  s->sig_held = 1;
  sp_sig_hold_begin();
}

static int fx_sig_release(FxFrameStack *s) {
  extern void sp_sig_hold_end(void);
  extern volatile int sp_sig_hold;
  if (!s->sig_held) return 0;
  s->sig_held = 0;
  if (sp_sig_hold > 0) sp_sig_hold_end();   /* a fork inside the method clears the holds */
  return 1;
}

static void fx_sig_release_run(FxFrameStack *s) {
  extern void sp_sig_hold_end_run(void);
  extern volatile int sp_sig_hold;
  if (!s->sig_held) return;
  s->sig_held = 0;
  if (sp_sig_hold > 0) FX_UNLOCKED(sp_sig_hold_end_run());
}

/* A Fiber#raise into a method that yields is raised at the yield. The
   count of the fiber is given back once, also when the yield raises. */
static int fx_defer_release(FxFrameStack *s) {
  if (!s->deferred) return 0;
  s->deferred = 0;
  sp_fiber_undefer_inject();
  return 1;
}

static void fx_defer_hold(FxFrameStack *s) {
  s->deferred = 1;
  sp_fiber_defer_inject();
}

static void fx_bt_raise_end(FxFrameStack *s) {
  s->in_bt_raise = 0;
  fx_defer_release(s);
}

/* A raise of the exception v, which has no backtrace, calls the
   set_backtrace of the program where the class has one, as CRuby does. The
   backtrace of the program, where the class has one, says whether v has
   none, and backtrace_locations are those of the raise, whatever the
   method does with the trace. The landing sets the trace of any other
   exception. */
static void fx_bt_raise(sp_RbVal v) {
  sp_Exception *e = (sp_Exception *)v.v.p;
  if (!fx_set_backtrace_seen || sp_gc_is_frozen(e) || fx_fs()->in_bt_raise) return;
  const FxClass *k = fx_lookup_class(v);
  FxMethod *m = fx_find_method(k, fx_name_sym("set_backtrace"));
  if (!m || m->kind == FX_M_BUILTIN) return;
  const sp_sym read = fx_name_sym("backtrace");
  FxMethod *g = fx_find_method(k, read);
  if (g && g->kind == FX_M_BUILTIN) g = NULL;
  if (!g && (fx_exc_backtrace(e) || fx_undef_in(k, read, 0))) return;
  SP_GC_ROOT_RBVAL(v);
  FxFrameStack *s = fx_fs();
  const FxTrace *t = s->depth ? fx_tr(s, s->depth - 1) : NULL;
  fx_mark_note(e, t ? (t->at ? t->at : t->body) : NULL);
  sp_RbVal bt = sp_box_obj(fx_bt_build(s, s->depth, 0, -1), SP_BUILTIN_STR_ARRAY);
  SP_GC_ROOT_RBVAL(bt);
  sp_RbVal locs = fx_bt_frames(s, s->depth);
  SP_GC_ROOT_RBVAL(locs);
  const int depth = s->depth;
  volatile int told = 0;
  /* As CRuby does: a raise inside the methods calls none of them again, a
     Thread#raise or a kill from outside waits for their end, and so does a
     signal of the main thread */
  s->in_bt_raise = 1;
  fx_defer_hold(s);
  if (sp_Thread_current() == sp_Thread_main()) fx_sig_hold(s);
  /* an error in one of the methods is dropped, as in CRuby */
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    if (!g || fx_invoke(g, v, 0, NULL).tag == SP_TAG_NIL) {
      told = 1;
      fx_exc_set_locs(e, locs);
      fx_invoke(m, v, 1, &bt);
    }
    sp_exc_top--;
    fx_bt_raise_end(s);
  } else {
    FX_TRY_LANDED(depth);
    fx_bt_raise_end(s);
    if (sp_unwind_kind != SP_UNWIND_NONE) { fx_sig_release(s); sp_unwind_resume(); }
    /* a fiber or thread that kills itself is no error to drop */
    if (!strcmp(fx_caught().cls, "FiberKillSignal")) { fx_sig_release(s); fx_reraise(fx_caught()); }
  }
  /* (a set_backtrace of Strings, which super reaches, drops them) */
  if (told) fx_exc_set_locs(e, locs);
  if (L.ctl != FX_CTL_NONE) { fx_sig_release(s); return; }
  /* what waited is raised in the place of v */
  if (sp_fiber_inject_pending(sp_fiber_current) || sp_fiber_pending_interrupt(NULL)) {
    const int held = fx_sig_release(s);
    sp_fiber_fire_inject_at_check();
    if (held) FX_UNLOCKED(sp_sig_run_pending());
  } else {
    fx_sig_release_run(s);
    sp_fiber_fire_inject_at_check();
  }
}

/* A frame that ends pops its entry. A raise skips this cleanup; the
   rescue that lands cuts the stack back to its own depth. */
static void fx_frame_exit(FxFrame *f) {
  f->fs->depth = f->depth;
}

static int fx_frame_live(const FxBlock *b) {
  return b->depth < b->fs->depth && b->fs->fr[b->depth].serial == b->serial;
}

/* Whether the frame on the C stack of a heap frame f is live. */
static int fx_env_live(const FxFrame *f) {
  return f->depth < f->fs->depth && f->fs->fr[f->depth].serial == f->serial;
}

static void fx_env_scan(void *p) {
  FxEnv *e = (FxEnv *)p;
  for (uint32_t i = 0; i < e->frame.nslots; i++) sp_mark_rbval(e->slots[i]);
  sp_mark_rbval(e->frame.self);
  if (e->frame.parent) sp_gc_mark(e->frame.parent);
  if (e->frame.block && e->frame.block->proc) sp_gc_mark(e->frame.block->proc);
}

static sp_RbVal fx_block_proc(const FxBlock *b);

/* The heap copy of the frame f, which a Proc keeps (FxEnv). The first
   call for a frame on the C stack copies its slots to the heap, and the
   frame runs on with the heap slots. The parent frames move too, since a
   block reads their locals, and so does the block of the frame, which
   yield calls: a block literal of the caller becomes a Proc. The slots of
   `it` and of the anonymous parameters are bound when the first Proc is
   made, but for a Proc in a default (anon_params), and nearly always hold
   nothing. The copy then goes without them. */
static FxFrame *fx_frame_heap(FxFrame *f) {
  static const sp_RbVal none[3] = { { .tag = SP_TAG_NIL }, { .tag = SP_TAG_NIL }, { .tag = SP_TAG_NIL } };
  if (f->heap) return f;
  if (f->env) return &f->env->frame;
  fx_names_hold(f->names);
  size_t n = f->names->size;
  const sp_RbVal *x = &f->locals[n];
  const int extra = f->anon_params || x[0].tag != SP_TAG_NIL || x[1].tag != SP_TAG_NIL || x[2].tag != SP_TAG_NIL;
  if (extra) n += 3;
  FxEnv *e = (FxEnv *)sp_gc_alloc(sizeof *e + sizeof(sp_RbVal) * n, NULL, fx_env_scan);
  memcpy(e->slots, f->locals, sizeof(sp_RbVal) * n);
  e->frame = *f;
  e->frame.nslots = (uint32_t)n;
  e->frame.locals = e->slots;
  e->frame.it = extra ? &e->slots[n - 3] : (sp_RbVal *)none;
  e->frame.heap = 1;
  e->frame.env = NULL;
  e->frame.parent = NULL;
  e->frame.block = NULL;
  e->frame.stack = f;
  f->env_is = FX_ENV_IS;
  f->env = e;   /* the root of e */
  f->locals = e->slots;
  if (extra) f->it = e->frame.it;
  /* each can collect, and e can be old by the store */
  if (f->parent) {
    FxFrame *parent = fx_frame_heap(f->parent);
    sp_gc_wb(e);
    e->frame.parent = parent;
  }
  if (f->block) {
    const FxBlock *blk = f->block->proc ? f->block : &((FxProc *)fx_block_proc(f->block).v.p)->b;
    sp_gc_wb(e);
    e->frame.block = blk;
    for (size_t i = 0; i < f->names->size; i++)   /* (a block parameter with no Proc) */
      if (e->slots[i].tag == SP_TAG_OBJ && fx_own_block && e->slots[i].v.p == (void *)fx_own_block)
        e->slots[i] = sp_box_obj(blk->proc, SP_BUILTIN_PROC);
  }
  return &e->frame;
}

/* ---- methods ---- */

/* The class or singleton class that alias and undef modify in frame f: in
   instance_eval / instance_exec of an object (singleton_defs == 3), its
   singleton class (or class for nil/true/false), matching fx_define;
   otherwise f->definee or f->cref. */
static FxClass *fx_eval_method_target(const FxFrame *f, int *singleton) {
  if (f->singleton_defs == 3) {
    int own_class = f->self.tag == SP_TAG_NIL || f->self.tag == SP_TAG_BOOL;
    if (!own_class) {
      if (f->self.tag != SP_TAG_OBJ || !f->self.v.p || fx_str_interned(f->self))
        sp_raise_cls("TypeError", "can't define singleton");
      if (sp_poly_frozen(f->self)) fx_raise_frozen(f->self);
    }
    FxClass *sk = own_class ? fx_class_of(f->self) : fx_singleton_of(f->self, 1);
    if (!sk) sp_raise_cls("TypeError", "can't define singleton");
    if (sk->frozen) fx_raise_frozen(fx_class_box(sk));
    *singleton = 0;
    return sk;
  }
  *singleton = f->singleton_defs == 1 || f->singleton_defs == 4;
  FxClass *k = f->definee ? f->definee : f->cref;
  if (k->frozen) fx_raise_frozen(fx_class_box(k));
  return k;
}

/* Whether v takes no singleton method because it is frozen: for a def on it,
   class << v, define_singleton_method, and define_method in its singleton
   class. A Regexp and a String do take one: the runtime also calls each
   Regexp and the String of Symbol#to_s frozen, which CRuby does not. */
static int fx_singleton_frozen(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && !fx_is_regexp(v) && !fx_is_string(v) && sp_poly_frozen(v) &&
         sp_poly_truthy(fx_send(v, "frozen?", 0, NULL));
}

static void fx_define(FxFrame *f, const pm_def_node_t *def) {
  sp_sym name = fx_sym(def->name);
  if (def->receiver) {
    /* def self.m in a class body, and def Const.m (def IRB.conf) or
       def expr.m where the receiver is a class or a module: a method of
       its singleton. def obj.m: a method of the singleton class of the
       object (fx_singleton_of). */
    sp_RbVal rv = f->self;
    if (!PM_NODE_TYPE_P(def->receiver, PM_SELF_NODE)) {
      rv = fx_eval(f, def->receiver);
      if (L.ctl != FX_CTL_NONE) return;
    }
    FxClass *k = fx_class_value(rv);
    int single = k != NULL;
    if (rv.tag == SP_TAG_NIL || rv.tag == SP_TAG_BOOL) k = fx_class_of(rv);
    if (!single && fx_singleton_frozen(rv)) fx_raise_frozen(rv);
    if (!k) k = fx_singleton_of(rv, 1);
    if (!k) sp_raise_cls("TypeError", "can't define singleton");
    fx_redefines_compiled(k, single, name, def->base.location.start, FX_OVER_ALL);
    FxMethod *sm = fx_method_new(FX_M_DEF, name, fx_def_of(def), 0, k);
    sm->lexical = f->cref;
    sm->nest = fx_frame_nest(f);
    fx_method_scope_keep(k, sm);
    fx_define_method(k, sm, single);
    return;
  }
  /* in instance_eval of an object: a method of its singleton class. The
     singleton class of nil, true and false is their class, as in CRuby. */
  if (f->singleton_defs == 3) {
    int own_class = f->self.tag == SP_TAG_NIL || f->self.tag == SP_TAG_BOOL;
    FxClass *sk = own_class ? fx_class_of(f->self) : fx_singleton_of(f->self, 1);
    if (!sk) sp_raise_cls("TypeError", "can't define singleton");
    fx_redefines_compiled(sk, 0, name, def->base.location.start, FX_OVER_ALL);
    FxMethod *sm = fx_method_new(FX_M_DEF, name, fx_def_of(def), 0, sk);
    sm->lexical = f->cref;
    sm->nest = fx_frame_nest(f);
    fx_method_scope_keep(sk, sm);
    fx_define_method(sk, sm, 0);
    return;
  }
  FxClass *k = f->definee ? f->definee : f->cref;
  /* in class << obj of a frozen object */
  sp_RbVal of;
  if (k->singleton && !k->attached && fx_singleton_owner(k, &of) && fx_singleton_frozen(of)) fx_raise_frozen(of);
  fx_redefines_compiled(k, f->singleton_defs == 1 || f->singleton_defs == 4, name, def->base.location.start, FX_OVER_ALL);
  FxMethod *m = fx_method_new(FX_M_DEF, name, fx_def_of(def), 0, k);
  m->lexical = f->cref;
  m->nest = fx_frame_nest(f);
  fx_method_scope_keep(k, m);
  /* after module_function: a private instance method and a public copy
     for the module */
  if (f->singleton_defs == 2) {
    fx_define_vis(k, m, 0, FX_VIS_PRIVATE);
    fx_define_method(k, fx_method_copy(m, FX_VIS_PUBLIC), 1);
    return;
  }
  /* 1: inside class << self; 4: instance_eval of a class */
  fx_define_vis(k, m, f->singleton_defs == 1 || f->singleton_defs == 4, fx_scope_vis(f));
}

/* kws is "; required keyword: k" or "" (fx_required_keywords) */
static __attribute__((noreturn)) void fx_arity_error_kw(int argc, int nreq, int nopt, int rest, const char *kws) {
  if (rest)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected %d+%s)", argc, nreq, kws));
  if (nopt)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected %d..%d%s)", argc, nreq,
                                             nreq + nopt, kws));
  sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected %d%s)", argc, nreq, kws));
}

static __attribute__((noreturn)) void fx_arity_error(int argc, int nreq, int nopt, int rest) {
  fx_arity_error_kw(argc, nreq, nopt, rest, "");
}

/* The tail that CRuby adds to an arity error when the method has required
   keywords: all of them, given or not. */
static const char *fx_required_keywords(const pm_parameters_node_t *ps) {
  sp_String *s = sp_String_new("");
  SP_GC_ROOT(s);
  int n = 0;
  for (size_t i = 0; i < ps->keywords.size; i++) {
    const pm_node_t *p = ps->keywords.nodes[i];
    if (!PM_NODE_TYPE_P(p, PM_REQUIRED_KEYWORD_PARAMETER_NODE)) continue;
    sp_String_append(s, n++ ? ", " : "");
    sp_String_append(s, sp_sym_to_s(fx_sym(((const pm_required_keyword_parameter_node_t *)p)->name)));
  }
  if (!n) return "";
  return sp_sprintf("; required keyword%s: %s", n > 1 ? "s" : "", s->data);
}

static int fx_is_array_value(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id);
}

static sp_RbVal fx_to_ary_of(sp_RbVal v);

/* Binds one value to a required parameter or to a pattern `(a, *b, c)`.
   A pattern takes the elements of an Array; any other value is one element. */
static void fx_bind_target(FxFrame *f, const pm_node_t *p, sp_RbVal v) {
  if (PM_NODE_TYPE_P(p, PM_REQUIRED_PARAMETER_NODE)) {
    /* a repeated `_x` takes its argument, but the name reads the first one */
    if (PM_NODE_FLAG_P(p, PM_PARAMETER_FLAGS_REPEATED_PARAMETER)) return;
    *fx_local_c(f, p, ((const pm_required_parameter_node_t *)p)->name, 0, 1) = v;
    return;
  }
  if (!PM_NODE_TYPE_P(p, PM_MULTI_TARGET_NODE)) fx_unsupported(p, "parameter pattern");
  SP_GC_ROOT_RBVAL(v);
  v = fx_to_ary_of(v);
  const pm_multi_target_node_t *mt = (const pm_multi_target_node_t *)p;
  sp_int len = fx_is_array_value(v) ? sp_poly_length(v) : 1;
  sp_int nl = (sp_int)mt->lefts.size, nr = (sp_int)mt->rights.size;
#define FX_ELT(i) (fx_is_array_value(v) ? sp_poly_arr_get(v, (i)) : (i) == 0 ? v : sp_box_nil())
  for (sp_int i = 0; i < nl; i++) fx_bind_target(f, mt->lefts.nodes[i], i < len ? FX_ELT(i) : sp_box_nil());
  sp_int rstart = len - nr > nl ? len - nr : nl;
  if (mt->rest && PM_NODE_TYPE_P(mt->rest, PM_SPLAT_NODE)) {
    const pm_node_t *e = ((const pm_splat_node_t *)mt->rest)->expression;
    if (e) {
      sp_PolyArray *a = sp_PolyArray_new();
      SP_GC_ROOT(a);
      for (sp_int i = nl; i < rstart; i++) sp_PolyArray_push(a, FX_ELT(i));
      fx_bind_target(f, e, sp_box_poly_array(a));
    }
  }
  for (sp_int i = 0; i < nr; i++)
    fx_bind_target(f, mt->rights.nodes[i], rstart + i < len ? FX_ELT(rstart + i) : sp_box_nil());
#undef FX_ELT
}

static sp_RbVal fx_block_proc(const FxBlock *b);

/* ": a, :b" for an ArgumentError message. */
static const char *fx_key_list(sp_PolyArray *keys) {
  sp_String *s = sp_String_new("");
  SP_GC_ROOT(s);
  for (sp_int i = 0; i < keys->len; i++) {
    if (i) sp_String_append(s, ", ");
    sp_String_append(s, sp_poly_inspect(keys->data[i]));
  }
  return s->data;
}

/* ---- parameter lists ---- */

/* The parameter list of a def, a block or a lambda with the slot of each name in the frame, so that a call binds
   by index. The first call that needs it makes it, and the record of the parameters node keeps it (FxSide.shape).
   The slots after the locals are `it`, the anonymous *rest and the anonymous **kwrest (FX_FRAME). */
#define FX_NO_SLOT ((uint32_t)-1)
typedef struct {
  sp_sym name;                /* a keyword; for a pattern of plain names, `(a, b)`, the slot of the first + 1 (fx_shape_row) */
  uint32_t slot;              /* FX_NO_SLOT: a pattern (node), or a repeated `_` that keeps its first value */
  const pm_node_t *node;      /* the default of an optional one or a keyword, or a pattern; NULL for none */
} FxParam;

typedef struct FxShape {
  uint32_t id;                /* its own number (L.node_ids) */
  uint32_t npre, nopt, npost, nkw;
  uint32_t rest, kwrest, block;   /* the slots, or FX_NO_SLOT */
  uint8_t any;                /* no upper limit of the arguments: *rest, `|a,|` or `...` */
  uint8_t haskw;              /* the keywords of the call are for this list */
  uint8_t nokw;               /* **nil */
  uint8_t anon;               /* an anonymous * or **, or `...`: its slots are after the locals */
  uint8_t inner;              /* the body of the def uses &b only in ways that need no Proc: 1 it does, 2 not, 0 unknown */
  FxParam p[];                /* the required ones, the optional ones, those after *rest, the keywords */
} FxShape;

static uint32_t fx_shape_slot(const pm_constant_id_list_t *names, pm_constant_id_t name) {
  for (size_t i = 0; i < names->size; i++)
    if (names->ids[i] == name) return (uint32_t)i;
  return FX_NO_SLOT;
}

/* `(a, b)` whose names have slots in a row: the first of them + 1, or 0 for any other pattern. */
static sp_sym fx_shape_row(const pm_node_t *n, const pm_constant_id_list_t *names) {
  if (!PM_NODE_TYPE_P(n, PM_MULTI_TARGET_NODE)) return 0;
  const pm_multi_target_node_t *t = (const pm_multi_target_node_t *)n;
  if (t->rest || t->rights.size || !t->lefts.size) return 0;
  uint32_t first = 0;
  for (size_t i = 0; i < t->lefts.size; i++) {
    const pm_node_t *p = t->lefts.nodes[i];
    if (!PM_NODE_TYPE_P(p, PM_REQUIRED_PARAMETER_NODE) || PM_NODE_FLAG_P(p, PM_PARAMETER_FLAGS_REPEATED_PARAMETER)) return 0;
    const uint32_t at = fx_shape_slot(names, ((const pm_required_parameter_node_t *)p)->name);
    if (!i) first = at;
    if (at != first + i) return 0;
  }
  return (sp_sym)first + 1;
}

static void fx_shape_target(FxParam *p, const pm_node_t *n, const pm_constant_id_list_t *names) {
  *p = (FxParam){ .slot = FX_NO_SLOT };
  if (!PM_NODE_TYPE_P(n, PM_REQUIRED_PARAMETER_NODE)) {
    p->node = n;
    p->name = fx_shape_row(n, names);
  } else if (!PM_NODE_FLAG_P(n, PM_PARAMETER_FLAGS_REPEATED_PARAMETER)) {
    p->slot = fx_shape_slot(names, ((const pm_required_parameter_node_t *)n)->name);
  }
}

static SP_NOINLINE const FxShape *fx_shape_make(const pm_parameters_node_t *ps, const pm_constant_id_list_t *names) {
  const size_t n = ps->requireds.size + ps->optionals.size + ps->posts.size + ps->keywords.size;
  FxShape *sh = calloc(1, sizeof *sh + n * sizeof *sh->p);
  if (!sh) sp_oom_die();
  const uint32_t anon = (uint32_t)names->size + 1;
  const pm_node_t *kr = ps->keyword_rest;
  const int fwd = kr && PM_NODE_TYPE_P(kr, PM_FORWARDING_PARAMETER_NODE);
  sh->id = ++L.node_ids;
  sh->npre = (uint32_t)ps->requireds.size;
  sh->nopt = (uint32_t)ps->optionals.size;
  sh->npost = (uint32_t)ps->posts.size;
  sh->nkw = (uint32_t)ps->keywords.size;
  sh->rest = sh->kwrest = sh->block = FX_NO_SLOT;
  sh->any = ps->rest || fwd;
  sh->nokw = kr && PM_NODE_TYPE_P(kr, PM_NO_KEYWORDS_PARAMETER_NODE);
  if (fwd) {
    sh->rest = anon;
    sh->kwrest = anon + 1;
  }
  if (ps->rest && PM_NODE_TYPE_P(ps->rest, PM_REST_PARAMETER_NODE)) {
    const pm_constant_id_t name = ((const pm_rest_parameter_node_t *)ps->rest)->name;
    sh->rest = name ? fx_shape_slot(names, name) : anon;
  } else if (ps->rest && !PM_NODE_TYPE_P(ps->rest, PM_IMPLICIT_REST_NODE)) {
    fx_unsupported(ps->rest, "rest parameter");
  }
  if (kr && PM_NODE_TYPE_P(kr, PM_KEYWORD_REST_PARAMETER_NODE)) {
    const pm_constant_id_t name = ((const pm_keyword_rest_parameter_node_t *)kr)->name;
    sh->kwrest = name ? fx_shape_slot(names, name) : anon + 1;
  }
  sh->haskw = sh->nkw || sh->kwrest != FX_NO_SLOT;
  sh->anon = sh->rest == anon || sh->kwrest == anon + 1;
  if (ps->block && ((const pm_block_parameter_node_t *)ps->block)->name)
    sh->block = fx_shape_slot(names, ((const pm_block_parameter_node_t *)ps->block)->name);
  FxParam *p = sh->p;
  for (size_t i = 0; i < ps->requireds.size; i++) fx_shape_target(p++, ps->requireds.nodes[i], names);
  for (size_t i = 0; i < ps->optionals.size; i++) {
    const pm_optional_parameter_node_t *o = (const pm_optional_parameter_node_t *)ps->optionals.nodes[i];
    *p++ = (FxParam){ .slot = fx_shape_slot(names, o->name), .node = o->value };
  }
  for (size_t i = 0; i < ps->posts.size; i++) fx_shape_target(p++, ps->posts.nodes[i], names);
  for (size_t i = 0; i < ps->keywords.size; i++) {
    const pm_node_t *k = ps->keywords.nodes[i];
    const int req = PM_NODE_TYPE_P(k, PM_REQUIRED_KEYWORD_PARAMETER_NODE);
    const pm_constant_id_t name = req ? ((const pm_required_keyword_parameter_node_t *)k)->name
                                      : ((const pm_optional_keyword_parameter_node_t *)k)->name;
    *p++ = (FxParam){ .name = fx_sym(name), .slot = fx_shape_slot(names, name),
                      .node = req ? NULL : ((const pm_optional_keyword_parameter_node_t *)k)->value };
  }
  fx_side((const pm_node_t *)ps)->shape = sh;
  return sh;
}

/* names: the locals of the def or the block that has the list ps */
static inline const FxShape *fx_shape_of(const pm_parameters_node_t *ps, const pm_constant_id_list_t *names) {
  const FxShape *sh = fx_side((const pm_node_t *)ps)->shape;
  return SP_LIKELY(sh != NULL) ? sh : fx_shape_make(ps, names);
}

static inline const FxParam *fx_shape_kw(const FxShape *sh) { return sh->p + sh->npre + sh->nopt + sh->npost; }

/* The keywords of a call that no Hash holds yet: n values, whose names are those of the elements of lit (a call
   `m(a: 1, b: x)`, fx_kw_flat), of the keywords of a parameter list (a bare super), or syms (FxGather). map has the
   place of each among the keywords of the called parameter list, or FX_KW_REST for one that **rest takes (fx_kw_map). */
typedef struct {
  int n;
  const sp_RbVal *v;          /* rooted by the caller */
  const pm_keyword_hash_node_t *lit;
  const FxParam *params;      /* NULL with lit */
  const sp_sym *syms;         /* NULL with lit and params */
  FxKwMap *rec;               /* the record for fx_kw_map */
  const uint8_t *map;
} FxKwArgs;
#define FX_KW_REST 255

static sp_RbVal fx_eval_symbol(const pm_node_t *n);

static inline sp_sym fx_kw_name(const FxKwArgs *ka, int i) {
  if (ka->params) return ka->params[i].name;
  if (ka->syms) return ka->syms[i];
  return (sp_sym)fx_eval_symbol(((const pm_assoc_node_t *)ka->lit->elements.nodes[i])->key).v.i;
}

/* Whether the keywords of a call can go to the parameters with no Hash: each is a Symbol with a value, and no name
   comes twice. */
static int fx_kw_flat(const pm_keyword_hash_node_t *k) {
  if (!k->elements.size || k->elements.size > FX_KW_MAX) return 0;
  const FxKwArgs ka = { .lit = k };
  for (size_t i = 0; i < k->elements.size; i++) {
    const pm_node_t *e = k->elements.nodes[i];
    if (!PM_NODE_TYPE_P(e, PM_ASSOC_NODE) || !PM_NODE_TYPE_P(((const pm_assoc_node_t *)e)->key, PM_SYMBOL_NODE)) return 0;
    for (size_t j = 0; j < i; j++)
      if (fx_kw_name(&ka, (int)j) == fx_kw_name(&ka, (int)i)) return 0;
  }
  return 1;
}

/* The node of the value of the keyword i: `m(x:)` reads x. */
static const pm_node_t *fx_kw_value(const pm_keyword_hash_node_t *k, int i) {
  const pm_node_t *v = ((const pm_assoc_node_t *)k->elements.nodes[i])->value;
  return PM_NODE_TYPE_P(v, PM_IMPLICIT_NODE) ? ((const pm_implicit_node_t *)v)->value : v;
}

/* The Hash of the keywords, for a callee that has no parameters for them. */
static SP_NOINLINE sp_RbVal fx_kw_box(const FxKwArgs *ka) {
  sp_PolyPolyHash *h = sp_PolyPolyHash_new_cap(ka->n);
  SP_GC_ROOT(h);
  for (int i = 0; i < ka->n; i++) sp_PolyPolyHash_set(h, sp_box_sym(fx_kw_name(ka, i)), ka->v[i]);
  return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
}

/* The places of the keywords ka in the list sh. NULL when the list does not take exactly these: a missing or an
   unknown one (the general path raises), or no keywords at all. The record of the call's keywords keeps the
   answer for the last list. */
static SP_NOINLINE const uint8_t *fx_kw_map_make(FxKwMap *rec, const FxKwArgs *ka, const FxShape *sh) {
  rec->of = sh->id;
  rec->ok = 0;
  if (!sh->haskw || sh->nkw > 64) return NULL;
  const FxParam *kp = fx_shape_kw(sh);
  uint64_t given = 0;
  for (int i = 0; i < ka->n; i++) {
    const sp_sym name = fx_kw_name(ka, i);
    uint32_t j = 0;
    while (j < sh->nkw && kp[j].name != name) j++;
    if (j < sh->nkw) given |= (uint64_t)1 << j;
    else if (sh->kwrest == FX_NO_SLOT) return NULL;
    rec->map[i] = j < sh->nkw ? (uint8_t)j : FX_KW_REST;
  }
  for (uint32_t j = 0; j < sh->nkw; j++)
    if (!kp[j].node && !(given >> j & 1)) return NULL;
  rec->ok = 1;
  return rec->map;
}

static inline const uint8_t *fx_kw_map(const FxKwArgs *ka, const FxShape *sh) {
  FxKwMap *rec = ka->rec;
  if (SP_LIKELY(rec->of == sh->id)) return rec->ok ? rec->map : NULL;
  return fx_kw_map_make(rec, ka, sh);
}

/* A default can make a Proc, which moves the slots: the frame tells where they are at each store. */
#define FX_BIND(f, at, val) do {                                      \
    const sp_RbVal bound_ = (val);                                    \
    if (SP_UNLIKELY((f)->env || (f)->heap)) fx_frame_wb(f);           \
    (f)->locals[at] = bound_;                                         \
  } while (0)

/* Whether the slot at is one of an anonymous * or **: only a call, a super and a literal of the def read it, and they
   take nil for an empty one. */
static inline int fx_shape_anon(const FxFrame *f, uint32_t at) { return at >= f->names->size; }
/* What a slot of the parameters holds: the heap copy of a frame can be without the slots after the locals
   (fx_frame_heap) */
static inline sp_RbVal fx_shape_val(const FxFrame *f, uint32_t at) {
  return fx_shape_anon(f, at) ? f->it[at - f->names->size] : f->locals[at];
}

/* Binds the keywords that fx_kw_map found places for. The record of the call can have the places in another list by
   now: another thread, or the default of a parameter ahead of them, ran the same call. */
static void fx_bind_flat(FxFrame *f, const FxShape *sh, const FxKwArgs *ka) {
  if (SP_UNLIKELY(ka->rec->of != sh->id)) fx_kw_map_make(ka->rec, ka, sh);
  const FxParam *kp = fx_shape_kw(sh);
  uint64_t given = 0;
  int extra = 0;
  for (int i = 0; i < ka->n; i++) {
    const uint8_t j = ka->map[i];
    if (j == FX_KW_REST) { extra++; continue; }
    FX_BIND(f, kp[j].slot, ka->v[i]);
    given |= (uint64_t)1 << j;
  }
  if (sh->kwrest != FX_NO_SLOT && (extra || !fx_shape_anon(f, sh->kwrest))) {
    sp_PolyPolyHash *rest = sp_PolyPolyHash_new();
    SP_GC_ROOT(rest);
    for (int i = 0; extra && i < ka->n; i++)
      if (ka->map[i] == FX_KW_REST) sp_PolyPolyHash_set(rest, sp_box_sym(fx_kw_name(ka, i)), ka->v[i]);
    FX_BIND(f, sh->kwrest, sp_box_obj(rest, SP_BUILTIN_POLY_POLY_HASH));
  }
  if ((uint32_t)(ka->n - extra) == sh->nkw) return;
  for (uint32_t j = 0; j < sh->nkw; j++)
    if (!(given >> j & 1)) FX_BIND(f, kp[j].slot, fx_eval(f, kp[j].node));
}

/* The value of the Symbol key s in h, or NULL. */
static const sp_RbVal *fx_hash_sym_at(sp_PolyPolyHash *h, sp_sym s) {
  for (sp_int i = 0; i < SP_HLEN(h); i++) {
    if (h->keys[i].tag == SP_TAG_SYM && (sp_sym)h->keys[i].v.i == s) return &h->vals[i];
  }
  return NULL;
}

static SP_NOINLINE __attribute__((noreturn)) void fx_missing_keywords(const FxShape *sh, sp_PolyPolyHash *h) {
  const FxParam *kp = fx_shape_kw(sh);
  sp_PolyArray *missing = sp_PolyArray_new();
  SP_GC_ROOT(missing);
  for (uint32_t j = 0; j < sh->nkw; j++)
    if (!kp[j].node && !(h && fx_hash_sym_at(h, kp[j].name))) sp_PolyArray_push(missing, sp_box_sym(kp[j].name));
  sp_raise_cls("ArgumentError", sp_sprintf("missing keyword%s: %s", missing->len > 1 ? "s" : "", fx_key_list(missing)));
}

static SP_NOINLINE __attribute__((noreturn)) void fx_unknown_keywords(const sp_PolyPolyHash *rest) {
  sp_PolyArray *unknown = sp_PolyArray_new();
  SP_GC_ROOT(unknown);
  for (sp_int i = 0; i < rest->len; i++) sp_PolyArray_push(unknown, rest->keys[i]);
  sp_raise_cls("ArgumentError", sp_sprintf("unknown keyword%s: %s", unknown->len > 1 ? "s" : "", fx_key_list(unknown)));
}

/* Binds the keyword parameters from the Hash kw (nil for none): the given
   ones, **rest, then the defaults. A missing required keyword and an unknown
   key raise ArgumentError before a default runs, as CRuby does. */
static void fx_bind_keywords(FxFrame *f, const FxShape *sh, sp_RbVal kw) {
  sp_PolyPolyHash *h = kw.tag == SP_TAG_NIL ? NULL : sp_poly_as_poly_poly_hash(kw);
  SP_GC_ROOT(h);
  const FxParam *kp = fx_shape_kw(sh);
  int missing = 0;
  sp_int used = 0;
  for (uint32_t j = 0; j < sh->nkw; j++) {
    const sp_RbVal *v = h ? fx_hash_sym_at(h, kp[j].name) : NULL;
    if (v) {
      FX_BIND(f, kp[j].slot, *v);
      used++;
    } else if (!kp[j].node) {
      missing = 1;
    }
  }
  if (missing) fx_missing_keywords(sh, h);
  const int more = h && h->len > used;
  if (more || (sh->kwrest != FX_NO_SLOT && !fx_shape_anon(f, sh->kwrest))) {
    sp_PolyPolyHash *rest = sp_PolyPolyHash_new();
    SP_GC_ROOT(rest);
    for (sp_int i = 0; more && i < SP_HLEN(h); i++) {
      const sp_RbVal k = h->keys[i];
      uint32_t j = k.tag == SP_TAG_SYM ? 0 : sh->nkw;
      while (j < sh->nkw && kp[j].name != (sp_sym)k.v.i) j++;
      if (j == sh->nkw) sp_PolyPolyHash_set(rest, k, h->vals[i]);
    }
    if (sh->kwrest == FX_NO_SLOT) fx_unknown_keywords(rest);
    FX_BIND(f, sh->kwrest, sp_box_obj(rest, SP_BUILTIN_POLY_POLY_HASH));
  }
  if ((uint32_t)used == sh->nkw) return;
  for (uint32_t j = 0; j < sh->nkw; j++)
    if (!(h && fx_hash_sym_at(h, kp[j].name))) FX_BIND(f, kp[j].slot, fx_eval(f, kp[j].node));
}

/* The keywords of the call in L.kwhash when a flagged Hash of a splat gave
   them, else NULL. A call sets the two together, after its block argument. */
static const void *fx_flagged_kw;

static SP_NOINLINE void fx_bind_pattern(FxFrame *f, const FxParam *p, sp_RbVal v) {
  /* (another object can have a to_ary) */
  if (p->name && (v.tag != SP_TAG_OBJ || (v.cls_id == SP_BUILTIN_POLY_ARRAY && v.v.p && !fx_of_subclass(v)))) {
    const sp_PolyArray *a = v.tag == SP_TAG_OBJ ? (const sp_PolyArray *)v.v.p : NULL;
    const sp_int n = (sp_int)((const pm_multi_target_node_t *)p->node)->lefts.size, len = a ? a->len : 1;
    if (SP_UNLIKELY(f->env || f->heap)) fx_frame_wb(f);
    sp_RbVal *to = &f->locals[p->name - 1];
    for (sp_int i = 0; i < n; i++) to[i] = i >= len ? sp_box_nil() : a ? a->data[i] : v;
    return;
  }
  fx_bind_target(f, p->node, v);
}

static inline void fx_bind_one(FxFrame *f, const FxParam *p, sp_RbVal v) {
  if (SP_LIKELY(p->slot != FX_NO_SLOT)) FX_BIND(f, p->slot, v);
  else if (p->node) fx_bind_pattern(f, p, v);
}

/* ---- a block parameter with no Proc ----
   A def that only calls its &b, passes it on as &b or asks whether there is one needs no Proc for a block literal: the
   slot holds fx_own_block, which stands for the block of the frame. fx_frame_heap and fx_block_param_real put a true
   Proc in its place for whatever else can read it: a binding, an eval, a method of the program in Proc. */
typedef struct {
  pm_constant_id_t name;
  uint32_t level;             /* the blocks around the node */
  int escapes;
} FxBlockUse;

static int fx_is_block_read(const pm_node_t *n, const FxBlockUse *u) {
  if (!n || !PM_NODE_TYPE_P(n, PM_LOCAL_VARIABLE_READ_NODE)) return 0;
  const pm_local_variable_read_node_t *r = (const pm_local_variable_read_node_t *)n;
  return r->name == u->name && r->depth == u->level;
}

static bool fx_block_use_visit(const pm_node_t *n, void *data) {
  FxBlockUse *u = data;
#define FX_USE_WRITE(type, field) { const type *w = (const type *)n; \
    if (w->field == u->name && w->depth == u->level) u->escapes = 1; return true; }
#define FX_USE_VISIT(x) do { if (x) pm_visit_node((const pm_node_t *)(x), fx_block_use_visit, u); } while (0)
  switch (PM_NODE_TYPE(n)) {
  case PM_LOCAL_VARIABLE_READ_NODE:
    if (fx_is_block_read(n, u)) u->escapes = 1;
    return false;
  case PM_LOCAL_VARIABLE_WRITE_NODE: FX_USE_WRITE(pm_local_variable_write_node_t, name)
  case PM_LOCAL_VARIABLE_AND_WRITE_NODE: FX_USE_WRITE(pm_local_variable_and_write_node_t, name)
  case PM_LOCAL_VARIABLE_OR_WRITE_NODE: FX_USE_WRITE(pm_local_variable_or_write_node_t, name)
  case PM_LOCAL_VARIABLE_OPERATOR_WRITE_NODE: FX_USE_WRITE(pm_local_variable_operator_write_node_t, name)
  case PM_LOCAL_VARIABLE_TARGET_NODE: FX_USE_WRITE(pm_local_variable_target_node_t, name)
  case PM_BLOCK_NODE: case PM_LAMBDA_NODE:
    u->level++;
    pm_visit_child_nodes(n, fx_block_use_visit, u);
    u->level--;
    return false;
  case PM_DEF_NODE:
    FX_USE_VISIT(((const pm_def_node_t *)n)->receiver);
    return false;
  case PM_CLASS_NODE: case PM_MODULE_NODE: case PM_SINGLETON_CLASS_NODE:
    u->escapes = 1;
    return false;
  case PM_CALL_NODE: {
    const pm_call_node_t *c = (const pm_call_node_t *)n;
    const char *s = sp_sym_to_s(fx_sym(c->name));
    static const char *const evals[] = { "binding", "eval", "instance_eval", "class_eval", "module_eval", NULL };
    for (int i = 0; evals[i]; i++) if (!strcmp(s, evals[i])) u->escapes = 1;
    if (!fx_is_block_read(c->receiver, u) || (strcmp(s, "call") && strcmp(s, "yield"))) return true;
    FX_USE_VISIT(c->arguments);
    FX_USE_VISIT(c->block);
    return false;
  }
  case PM_BLOCK_ARGUMENT_NODE:
    return !fx_is_block_read(((const pm_block_argument_node_t *)n)->expression, u);
  case PM_IF_NODE: {
    const pm_if_node_t *w = (const pm_if_node_t *)n;
    if (!fx_is_block_read(w->predicate, u)) return true;
    FX_USE_VISIT(w->statements);
    FX_USE_VISIT(w->subsequent);
    return false;
  }
  case PM_UNLESS_NODE: {
    const pm_unless_node_t *w = (const pm_unless_node_t *)n;
    if (!fx_is_block_read(w->predicate, u)) return true;
    FX_USE_VISIT(w->statements);
    FX_USE_VISIT(w->else_clause);
    return false;
  }
  case PM_AND_NODE: {   /* `b && x` answers b only when it is nil */
    const pm_and_node_t *w = (const pm_and_node_t *)n;
    if (!fx_is_block_read(w->left, u)) return true;
    FX_USE_VISIT(w->right);
    return false;
  }
  default:
    return true;
  }
#undef FX_USE_WRITE
#undef FX_USE_VISIT
}

static sp_RbVal fx_native_block_step(void *ctx, int argc, sp_RbVal *argv);

static SP_NOINLINE void fx_block_use(FxShape *sh, const pm_def_node_t *def) {
  FxBlockUse u = { .name = ((const pm_block_parameter_node_t *)def->parameters->block)->name };
  if (def->body) pm_visit_node(def->body, fx_block_use_visit, &u);
  if (!fx_own_block) fx_own_block = (FxProc *)fx_block_proc(&(FxBlock){ .cfn = fx_native_block_step }).v.p;
  sh->inner = u.escapes ? 2 : 1;
}

/* Whether the block blk of a call of the def that runs in f can stay with the frame. A frame that is on the heap has a
   reader already. */
static SP_INLINE int fx_block_stays(const FxFrame *f, const pm_parameters_node_t *ps, FxShape *sh, const FxBlock *blk) {
  if (blk->proc || !blk->node || sh->inner == 2 || f->env || f->heap || fx_tp_on) return 0;
  if (!f->method || f->method->kind != FX_M_DEF || fx_def_node(f->method->def)->parameters != ps || f->block != blk) return 0;
  if (SP_UNLIKELY(!sh->inner)) fx_block_use(sh, fx_def_node(f->method->def));
  return sh->inner == 1;
}

static SP_INLINE int fx_is_own_block(sp_RbVal v) {
  return SP_UNLIKELY(v.tag == SP_TAG_OBJ && v.v.p == (void *)fx_own_block) && fx_own_block;
}

/* The frame of the def whose block parameter the node n reads in f. */
static FxFrame *fx_block_param_frame(FxFrame *f, const pm_node_t *n) {
  for (uint32_t d = ((const pm_local_variable_read_node_t *)n)->depth; d; d--) f = f->parent;
  return f;
}

/* Puts the Proc of the block of f in the slot that holds fx_own_block, and answers it. */
static SP_NOINLINE sp_RbVal fx_block_param_real(FxFrame *f) {
  sp_RbVal v = fx_block_proc(f->block);
  for (size_t i = 0; i < f->names->size; i++)
    if (fx_is_own_block(f->locals[i])) FX_BIND(f, i, v);
  return v;
}

/* Binds the arguments to the parameters: the required ones, the optional
   ones (a default is evaluated in the callee frame), *rest, the required
   ones after it and &block. With loose set (a block that is not a lambda),
   a missing argument is nil and an extra one is dropped. ka has the
   keywords of a call that made no Hash, after fx_kw_map found their places. */
static void fx_bind_list(FxFrame *f, const pm_parameters_node_t *ps, int argc, sp_RbVal *argv, const FxKwArgs *ka,
                         int loose, int r2k, const FxBlock *call_blk) {
  const void *kwp = L.kwhash;
  const int kept = kwp && fx_flagged_kw == kwp;
  L.kwhash = NULL;
  fx_flagged_kw = NULL;   /* (a later Hash can have the address) */
  if (!ps) {
    if (argc != 0 && !loose) fx_arity_error(argc, 0, 0, 0);
    return;
  }
  SP_GC_SAVE();
  const FxShape *sh = fx_shape_of(ps, f->names);
  /* keyword parameters (and `...`) take the keyword Hash of the call, the
     last argument; a Hash literal in that place stays positional */
  if (sh->anon) f->anon_params = 1;
  sp_RbVal kw = sp_box_nil();
  if (kwp && argc > 0 && argv[argc - 1].tag == SP_TAG_OBJ && argv[argc - 1].v.p == kwp) {
    if (sh->nokw && !kept)   /* a flagged Hash of a splat stays positional */
      sp_raise_cls("ArgumentError", "no keywords accepted");
    if (sh->haskw) {
      kw = argv[--argc];
      _sp_gc_root_push((void **)((uintptr_t)&kw | (uintptr_t)1));
    }
  }
  const int npre = (int)sh->npre, npost = (int)sh->npost, nopt = (int)sh->nopt;
  if (!loose && (argc < npre + npost || (!sh->any && argc > npre + npost + nopt)))
    fx_arity_error_kw(argc, npre + npost, nopt, sh->any, fx_required_keywords(ps));
  /* a block drops the extra arguments from the end */
  if (loose && !sh->any && argc > npre + nopt + npost) argc = npre + nopt + npost;
  const FxParam *p = sh->p;
  int ai = 0;
  for (int i = 0; i < npre; i++, ai++, p++) fx_bind_one(f, p, ai < argc ? argv[ai] : sp_box_nil());
  const int nfill = argc - npre - npost;
  for (int i = 0; i < nopt; i++, p++) FX_BIND(f, p->slot, i < nfill ? argv[ai++] : fx_eval(f, p->node));
  if (sh->rest != FX_NO_SLOT && !(ai >= argc - npost && fx_shape_anon(f, sh->rest))) {
    sp_PolyArray *a = sp_PolyArray_new_fit(argc - npost - ai);
    SP_GC_ROOT(a);
    /* a ruby2_keywords method takes the keywords of the call as a flagged Hash at the end */
    int flagkw = r2k && kwp && !npost && argc > 0 && argv[argc - 1].tag == SP_TAG_OBJ &&
                 argv[argc - 1].v.p == kwp && fx_is_hash(argv[argc - 1]);
    while (ai < argc - npost) {
      if (flagkw && ai == argc - 1) {
        sp_RbVal fl = fx_r2k_flag_copy(sp_poly_as_poly_poly_hash(argv[ai++]));
        sp_PolyArray_push(a, fl);
      } else {
        sp_PolyArray_push(a, argv[ai++]);
      }
    }
    FX_BIND(f, sh->rest, sp_box_poly_array(a));
  }
  if (ai < argc - npost) ai = argc - npost;
  for (int i = 0; i < npost; i++, ai++, p++) fx_bind_one(f, p, ai < argc ? argv[ai] : sp_box_nil());
  if (ka) fx_bind_flat(f, sh, ka);
  else if (sh->haskw) fx_bind_keywords(f, sh, kw);
  if (sh->block == FX_NO_SLOT) return;
  if (call_blk && fx_block_stays(f, ps, (FxShape *)sh, call_blk)) f->locals[sh->block] = sp_box_obj(fx_own_block, SP_BUILTIN_PROC);
  else FX_BIND(f, sh->block, call_blk ? fx_block_proc(call_blk) : sp_box_nil());
}

/* Whether the parameters ps are required ones with plain names and
   nothing more (none at all too), each with the slot of its position among names. */
static int fx_plain_params(const pm_parameters_node_t *ps, const pm_constant_id_list_t *names) {
  if (!ps) return 1;
  if (ps->optionals.size || ps->rest || ps->posts.size || ps->keywords.size || ps->keyword_rest || ps->block) return 0;
  for (size_t i = 0; i < ps->requireds.size; i++)
    if (!PM_NODE_TYPE_P(ps->requireds.nodes[i], PM_REQUIRED_PARAMETER_NODE) ||
        PM_NODE_FLAG_P(ps->requireds.nodes[i], PM_PARAMETER_FLAGS_REPEATED_PARAMETER) || i >= names->size ||
        names->ids[i] != ((const pm_required_parameter_node_t *)ps->requireds.nodes[i])->name)
      return 0;
  return 1;
}

/* The slot of the numbered parameter _i (1..9) of a block frame. */
static sp_RbVal *fx_numbered(FxFrame *f, const pm_node_t *n, int i) {
  char name[3] = { '_', (char)('0' + i), 0 };
  pm_constant_id_t id = pm_constant_pool_find(&L.pool, (const uint8_t *)name, 2);
  if (!id) fx_unsupported(n, "numbered parameter");
  return fx_local(f, n, id, 0);
}

/* Binds the arguments of a block call. A block spreads one Array argument
   over two or more parameters. A lambda does so only when a method yields
   to it (`h.map(&l)`), not when Proc#call calls it (strict). */
static void fx_bind_block(FxFrame *f, const pm_node_t *params, int argc, sp_RbVal *argv, int lambda,
                            int strict, int r2k, const FxBlock *call_blk) {
  SP_GC_SAVE();
  if (!params) {
    if (lambda && argc != 0) fx_arity_error(argc, 0, 0, 0);
    return;
  }
  if (PM_NODE_TYPE_P(params, PM_IT_PARAMETERS_NODE)) {
    if (lambda && argc != 1) fx_arity_error(argc, 1, 0, 0);
    *f->it = argc ? argv[0] : sp_box_nil();
    return;
  }
  int many;
  const pm_parameters_node_t *ps = NULL;
  if (PM_NODE_TYPE_P(params, PM_NUMBERED_PARAMETERS_NODE)) {
    many = ((const pm_numbered_parameters_node_t *)params)->maximum;
  } else {
    ps = ((const pm_block_parameters_node_t *)params)->parameters;
    if (!ps) {
      if (lambda && argc != 0) fx_arity_error(argc, 0, 0, 0);
      return;
    }
    int n = (int)(ps->requireds.size + ps->optionals.size + ps->posts.size);
    many = n >= 2 || (n >= 1 && ps->rest) ? 2 : n;
  }
  sp_RbVal one = argc == 1 ? argv[0] : sp_box_nil();
  SP_GC_ROOT_RBVAL(one);
  if (!lambda && argc == 1 && many >= 2 && fx_is_fx_object(one)) {
    one = fx_to_ary_of(one);
    if (L.ctl != FX_CTL_NONE) return;
    if (fx_is_array_value(one)) argv = &one;
  }
  int spread = !(lambda && strict) && argc == 1 && many >= 2 && fx_is_array_value(argv[0]);
  sp_int len = spread ? sp_poly_length(argv[0]) : 0;
  /* (a block drops the elements past its parameters) */
  const sp_int most = ps && !lambda && !ps->rest ? (sp_int)(ps->requireds.size + ps->optionals.size + ps->posts.size) : ps ? len : many;
  if (len > most && !lambda) len = most;
  sp_RbVal buf[len + 2], *elts = &buf[1];   /* (FX_FRAME has the layout) */
  if (spread) {
    sp_gc_frame_hdr *hdr = (sp_gc_frame_hdr *)((char *)elts - sizeof(sp_gc_frame_hdr));
    hdr->nv = (int)len;
    hdr->np = 0;
    if (argv[0].cls_id == SP_BUILTIN_POLY_ARRAY && !fx_of_subclass(argv[0])) {
      memcpy(elts, ((const sp_PolyArray *)argv[0].v.p)->data, sizeof *elts * (size_t)len);
    } else {
      const sp_RbVal a = argv[0];
      for (sp_int i = 0; i < len; i++) elts[i] = sp_poly_arr_get(a, i);
    }
    SP_GC_ROOT_FRAME(*hdr);
    argc = (int)len;
    argv = elts;
  }
  if (ps) {
    fx_bind_list(f, ps, argc, argv, NULL, !lambda, r2k, call_blk);
    return;
  }
  if (lambda && argc != many) fx_arity_error(argc, many, 0, 0);
  for (int i = 0; i < many; i++) *fx_numbered(f, params, i + 1) = i < argc ? argv[i] : sp_box_nil();
}

/* What a call of a block replaces of the home frame. self is that of the block when it is set; the caller roots
   *self. definee, when it is set, is the def target, with sdefs for its singleton_defs (the body of Class.new,
   class_eval and instance_eval); constants stay those of the home. m is set for the body of a method that
   define_method made: the block is the body, super starts from m at the entry at with the generation gen (as
   fx_invoke_at), and blk is the block of the call. With no m, blk is the block that Proc#call got: the block
   parameter of the block takes it (nil when there is none), and a yield in the body still goes to the block of
   the home. ka has the keywords of a call that made no Hash (fx_bind_list). */
typedef struct {
  const sp_RbVal *self;
  FxClass *definee;
  const FxMethod *m;
  const FxBlock *blk;
  const FxEntry *at;
  const FxKwArgs *ka;
  int sdefs;
  unsigned gen;
} FxAs;
static sp_RbVal fx_yield_as(const FxBlock *b, int argc, sp_RbVal *argv, int strict, const FxAs *as);
static sp_RbVal fx_run_body(FxFrame *f, const pm_node_t *n, int kind);   /* bc.c */
static sp_RbVal fx_run_part(FxFrame *f, const pm_statements_node_t *s);
struct FxCode;
static SP_INLINE const struct FxCode *fx_bc_ready(const pm_node_t *body, const pm_constant_id_list_t *names, int *ntemps);
static inline sp_RbVal fx_bc_go(FxFrame *f, const struct FxCode *k, sp_RbVal *temps);
static SP_INLINE const struct FxCode *fx_bc_hot(const pm_node_t *body);
static int fx_jit_invoke(const struct FxCode *k, const FxMethod *m, const FxEntry *at, sp_RbVal self, int argc, sp_RbVal *argv,
                         const FxBlock *blk, sp_RbVal *out);   /* jit.c */
static int fx_jit_yield(const struct FxCode *k, const FxBlock *b, int argc, sp_RbVal *argv, sp_RbVal *out);
static sp_RbVal fx_invoke_at(const FxMethod *m, const FxEntry *at, sp_RbVal self, int argc, sp_RbVal *argv,
                               const FxBlock *blk);

/* Whether the builtin entry m answers to_h of a Data as Enumerable's: the choice
   that its alias made, or else the one the class has now. */
static int fx_alias_data_enum_to_h(const FxMethod *m, sp_RbVal self, const char *name) {
  if (m->data_to_h) return m->data_to_h == FX_DATA_TO_H_ENUM;
  return fx_data_enum_to_h(self, name);
}

static sp_RbVal fx_invoke(const FxMethod *m, sp_RbVal self, int argc, sp_RbVal *argv) {
  return fx_invoke_at(m, NULL, self, argc, argv, NULL);
}

static sp_RbVal fx_invoke_b(const FxMethod *m, sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk) {
  return fx_invoke_at(m, NULL, self, argc, argv, blk);
}

/* fx_invoke_at for a method that is no def, no accessor and no
   define_method: one of the kernel, of FFI or of a C extension, or a builtin one under a
   name of the program (an alias). */
static int fx_kernel_by_name(sp_RbVal self, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, int mv, sp_RbVal *out);
static SP_NOINLINE sp_RbVal fx_invoke_other(const FxMethod *m, const FxEntry *at, sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk) {
  if (m->kind == FX_M_FFI) return fx_ffi_invoke(m->ffi, self, argc, argv, blk);
  if (m->kind == FX_M_ENTRY) return fx_entry_invoke(m->entry, argc, argv);
  if (m->kind == FX_M_EXTM) return fx_extm_invoke(m, self, argc, argv, blk);
  if (m->kind == FX_M_CEXT) return fx_cext_invoke(m, at, self, argc, argv, blk);
  if (m->kind == FX_M_BUILTIN) {
    /* as super does: an object of the program takes the defaults of
       Object, which do not call the hooks. An alias calls the builtin
       method of its original name. */
    const char *name = sp_sym_to_s(m->builtin != FX_NO_SYM ? m->builtin : m->name);
    sp_RbVal out;
    if (!fx_is_fx_object(self) && self.tag != SP_TAG_CLASS && !m->bound_mod && !L.kwhash &&
        fx_kept_call(self, m->builtin != FX_NO_SYM ? m->builtin : m->name, argc, argv, blk, 1, &out)) return out;
    /* an alias of the builtin const_added runs no hook, and one of
       inherited and its kin does nothing, as the hook does */
    if (self.tag == SP_TAG_CLASS && (!strcmp(name, "const_added") || !strcmp(name, "singleton_method_added") ||
                                      fx_class_hook_name(fx_class_value(self), name))) {
      if (argc != 1) fx_arity_error(argc, 1, 0, 0);
      return sp_box_nil();
    }
    if (self.tag == SP_TAG_CLASS && fx_class_core(NULL, self, name, argc, argv, blk, &out)) return out;
    if ((!strcmp(name, "extend") || !strcmp(name, "define_singleton_method")) &&
        fx_singleton_core(self, name, argc, argv, blk, &out))
      return out;
    if (m->bound_mod == FX_BOUND_ENUM && fx_enum_core_of(self, name, argc, argv, blk, &out, 1)) return out;
    if (m->bound_mod == FX_BOUND_CMP && argc == 1 && !strcmp(name, "==")) {
      fx_comparable_eq(self, argv[0], &out);
      return out;
    }
    /* an alias of an operator of Comparable, from the <=> of the program */
    if (!m->bound_mod && argc == 1 && fx_is_fx_object(self) &&
        (!strcmp(name, "<") || !strcmp(name, "<=") || !strcmp(name, ">") || !strcmp(name, ">=") || !strcmp(name, "==")) &&
        fx_find_method(fx_lookup_class(self), sp_sym_intern("<=>")) && fx_comparable(name, self, argv[0], &out))
      return out;
    /* (a call by name would find this entry again) */
    if (!argc && fx_is_fx_object(self) && !strcmp(name, "hash") && !fx_record_of(fx_class_of(self)))
      return sp_box_int(fx_identity_hash(self));
    /* after the methods of a Struct, a method of Enumerable under an
       alias, over the each of the object */
    if (fx_is_fx_object(self) ? (!fx_alias_data_enum_to_h(m, self, name) && fx_record_core(self, name, argc, argv, blk, &out)) ||
                                    fx_enum_core(self, name, argc, argv, blk, &out) ||
                                    fx_object_core(self, name, argc, argv, &out)
                              : fx_builtin_call(self, name, argc, argv, blk, &out))
      return out;
    /* a function of Kernel (puts, format, ...) under an alias */
    const int no_blk = !blk || fx_kernel_drops_block(name);
    if (no_blk && fx_kernel(name, argc, argv, &out)) return out;
    /* require and load of a path, which need no call node */
    if (no_blk && (!strcmp(name, "require") || !strcmp(name, "load") || !strcmp(name, "require_relative"))) {
      /* require_relative reads from the file of the call that runs now */
      const FxFrameStack *fs = fx_fs();
      const pm_node_t *at = fx_at(fs, fs->depth - 1);
      if ((at || strcmp(name, "require_relative")) && fx_load_call(at, self, 1, name, argc, argv, &out)) return out;
    }
    /* the methods of Object that take a block, and those of singleton classes */
    if (fx_eval_block(self, name, argc, argv, blk, &out) || fx_direct_past(self, fx_name_sym(name), argc, argv, blk, &out))
      return out;
    /* respond_to_missing? of Kernel, which a class under BasicObject has by
       define_method */
    if (!strcmp(name, "respond_to_missing?")) {
      if (argc != 2) fx_arity_error(argc, 2, 0, 0);
      return sp_box_bool(0);
    }
    if (fx_kernel_by_name(self, name, argc, argv, blk, 0, &out)) return out;
    fx_no_method_args(self, name, argc, argv, FX_MISS_METHOD);
  }
}

/* fx_invoke_at for a def. ka has the keywords of a call that made no Hash, or is NULL. gen is the generation of the
   lookup that found m: fx_poll can run another thread, whose include or prepend is after that lookup. */
static SP_INLINE sp_RbVal fx_invoke_def_of(const FxMethod *m, const FxEntry *at, sp_RbVal self, int argc, sp_RbVal *argv,
                                           const FxKwArgs *ka, const FxBlock *blk, const unsigned gen) {
  SP_GC_SAVE();
  sp_RbVal me = self, made;
  SP_GC_ROOT_RBVAL(me);
  const pm_def_node_t *def = fx_def_node(m->def);
  const struct FxCode *hot = ka ? NULL : fx_bc_hot(def->body);
  if (hot && fx_jit_invoke(hot, m, at, me, argc, argv, blk, &made)) return made;
  if (SP_UNLIKELY(fx_poll())) def = fx_def_node(m->def);   /* (while another thread runs the def can go) */
  /* $~ is local to the method: the caller's registers come back on exit */
  sp_re_frame rf;
  int rx = fx_re_frame_enter(m, &rf);
  const pm_node_t *body = def->body;
  int nt;
  const struct FxCode *k = fx_bc_ready(body, &def->locals, &nt);
  FX_FRAME_T(f, &def->locals, me, m->lexical ? m->lexical : m->owner, nt);
  f.nest = m->nest;
  f.method = m;
  f.entry = at;
  f.gen = gen;
  f.block = blk;
  fx_frame_tag(&f, FX_TR_METHOD, m, NULL, (const pm_node_t *)def, me.tag == SP_TAG_CLASS, 0);
  /* required parameters with plain names and nothing more, and a call
     with that count: each argument goes to its slot, as fx_bind_list
     binds it */
  const pm_parameters_node_t *ps = def->parameters;
  if (SP_UNLIKELY(!m->plain_params)) ((FxMethod *)m)->plain_params = fx_plain_params(ps, &def->locals) ? 1 : 2;
  if (m->plain_params == 1 && (size_t)argc == (ps ? ps->requireds.size : 0)) {
    L.kwhash = NULL;
    fx_flagged_kw = NULL;
    for (int i = 0; i < argc; i++) f_slots[i] = argv[i];
  } else {
    fx_bind_list(&f, ps, argc, argv, ka, 0, m->def->r2k, blk);
  }
  sp_RbVal v = SP_UNLIKELY(L.ctl != FX_CTL_NONE) ? sp_box_nil()   /* (a default left the method) */
               : SP_UNLIKELY(fx_tp_on) ? fx_tp_eval(&f, (const pm_node_t *)def, body, FX_TP_CALL, FX_TP_RETURN)
               : k && !L.nusing      ? fx_bc_go(&f, k, f_slots + def->locals.size + 3)
               : body                ? fx_run_body(&f, body, 0)
                                     : sp_box_nil();
  if (SP_UNLIKELY(L.ctl != FX_CTL_NONE) && L.ctl == FX_CTL_RETURN && L.ctl_target == &f) { v = L.ctl_val; L.ctl = FX_CTL_NONE; }
  if (rx) sp_re_frame_pop(&rf);
  return v;
}
static sp_RbVal fx_invoke_def(const FxMethod *m, const FxEntry *at, sp_RbVal self, int argc, sp_RbVal *argv,
                              const FxKwArgs *ka, const FxBlock *blk) {
  return fx_invoke_def_of(m, at, self, argc, argv, ka, blk, fx_methods_gen);
}
/* A call of fx_bc_invoke whose poll let other code run */
static SP_NOINLINE SP_COLD sp_RbVal fx_invoke_def_late(const FxMethod *m, sp_RbVal self, int argc, sp_RbVal *argv, unsigned gen) {
  return fx_invoke_def_of(m, NULL, self, argc, argv, NULL, NULL, gen);
}

static sp_RbVal fx_invoke_proc(const FxMethod *m, const FxEntry *at, sp_RbVal self, int argc, sp_RbVal *argv,
                               const FxKwArgs *ka, const FxBlock *blk);

/* Calls the method m. at is the entry of the ancestors where a super found
   m, and NULL for a call: a super in m goes on after that entry
   (fx_find_super). */
static sp_RbVal fx_invoke_at(const FxMethod *m, const FxEntry *at, sp_RbVal self, int argc, sp_RbVal *argv,
                               const FxBlock *blk) {
  self = fx_bsub_unview(self);
  /* an accessor keeps the slot of its ivar in the method, which is heap
     memory that the callers see as const */
  if (m->kind == FX_M_READER) {
    if (argc != 0) fx_arity_error(argc, 0, 0, 0);
    return fx_ivar_get_c(self, m->ivar, (FxIvarCache *)&m->ic);
  }
  if (m->kind == FX_M_WRITER) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    fx_ivar_set_c(self, m->ivar, argv[0], (FxIvarCache *)&m->ic);
    return argv[0];
  }
  if (SP_UNLIKELY(m->kind != FX_M_DEF && m->kind != FX_M_PROC)) return fx_invoke_other(m, at, self, argc, argv, blk);
  return m->kind == FX_M_DEF ? fx_invoke_def(m, at, self, argc, argv, NULL, blk) : fx_invoke_proc(m, at, self, argc, argv, NULL, blk);
}

/* The body of a block or a lambda, NULL for none that machine code runs. */
static inline const pm_node_t *fx_block_body(const pm_node_t *n) {
  return PM_NODE_TYPE_P(n, PM_BLOCK_NODE)    ? ((const pm_block_node_t *)n)->body
         : PM_NODE_TYPE_P(n, PM_LAMBDA_NODE) ? ((const pm_lambda_node_t *)n)->body : NULL;
}

/* fx_invoke_at for a method of define_method, with ka as in fx_invoke_def. */
static sp_RbVal fx_invoke_proc(const FxMethod *m, const FxEntry *at, sp_RbVal self, int argc, sp_RbVal *argv,
                               const FxKwArgs *ka, const FxBlock *blk) {
  const unsigned gen = fx_methods_gen;   /* ahead of the poll, as in fx_invoke_def_of */
  SP_GC_SAVE();
  sp_RbVal me = self, made;
  SP_GC_ROOT_RBVAL(me);
  /* the body is a lambda: a strict arity, and a return ends the method */
  FxBlock b = ((FxProc *)m->proc)->b;
  const struct FxCode *hot = ka || b.cfn || !b.node ? NULL : fx_bc_hot(fx_block_body(b.node));
  if (hot && fx_jit_invoke(hot, m, at, me, argc, argv, blk, &made)) return made;
  fx_poll();
  b.lambda = 1;
  return fx_yield_as(&b, argc, argv, 1, &(FxAs){ .self = &me, .m = m, .blk = blk, .at = at, .ka = ka, .gen = gen });
}

/* ---- blocks ---- */

static void fx_block_parts(const pm_node_t *n, const pm_constant_id_list_t **locals, const pm_node_t **params,
                             const pm_node_t **body) {
  if (PM_NODE_TYPE_P(n, PM_LAMBDA_NODE)) {
    const pm_lambda_node_t *l = (const pm_lambda_node_t *)n;
    *locals = &l->locals, *params = l->parameters, *body = l->body;
  } else if (PM_NODE_TYPE_P(n, PM_POST_EXECUTION_NODE)) {
    /* END { }: a block with no parameter and no local of its own */
    static pm_constant_id_list_t none;   /* (fx_names_hold writes to it) */
    *locals = &none, *params = NULL, *body = (const pm_node_t *)((const pm_post_execution_node_t *)n)->statements;
  } else {
    const pm_block_node_t *b = (const pm_block_node_t *)n;
    *locals = &b->locals, *params = b->parameters, *body = b->body;
  }
}


/* The parameter list of the block b, or NULL for one with no list of its own. */
static const FxShape *fx_block_shape(const FxBlock *b) {
  if (b->cfn || !b->node) return NULL;
  const pm_constant_id_list_t *locals;
  const pm_node_t *params, *body;
  fx_block_parts(b->node, &locals, &params, &body);
  if (!params || !PM_NODE_TYPE_P(params, PM_BLOCK_PARAMETERS_NODE)) return NULL;
  const pm_parameters_node_t *ps = ((const pm_block_parameters_node_t *)params)->parameters;
  return ps ? fx_shape_of(ps, locals) : NULL;
}

/* The self of the next call of the Proc p of compiled code: instance_exec,
   instance_eval and a body of define_method (lambda is 1) run a Proc with
   another self. The compiler marks a Proc that can take one (ie_cls), and
   the runtime binds it (sp_ie_bind). A Proc with no mark reads its self
   as compiled, and nothing tells whether it reads one, so the call
   raises: the answer on the old self is not that of CRuby. Compiled code
   reads the ivars of an object of the kernel only: no other self has
   them where it looks (an object or a class of the walker, a value of a
   builtin class). Such a self raises too, but for a Proc that reads no
   self (ie_cls -3). */
static void fx_native_block_bind(sp_Proc *p, sp_RbVal self, int lambda) {
  if (!p->ie_cls || (p->ie_cls != -3 && !fx_is_kernel_object(self)))
    sp_raise_cls("NotImplementedError", "a Proc of compiled code does not run with another self "
                                        "(instance_exec, instance_eval, define_method)");
  if (lambda) sp_ie_bind_lambda(p, self);
  else sp_ie_bind(p, self);
}

static sp_RbVal fx_yield_left(const FxBlock *b, const FxFrame *bf, sp_RbVal v);

/* The frame bf of a call of the block b, whose home is h. */
static SP_INLINE void fx_block_frame(FxFrame *bf, const FxBlock *b, FxFrame *h, const FxAs *as) {
  const FxMethod *m = as ? as->m : NULL;
  FxClass *definee = as ? as->definee : NULL;
  bf->nest = h->nest;
  bf->definee = definee ? definee : h->definee;
  bf->singleton_defs = definee ? as->sdefs : h->singleton_defs;
  bf->method = m ? m : h->method;
  bf->entry = m ? as->at : h->entry;
  bf->gen = m ? as->gen : h->gen;
  bf->vis_scope = definee || m;
  bf->parent = h;
  bf->block = h->block;
  bf->lambda = b->lambda;
  fx_frame_tag_block(bf, h, b->node);
}

static int fx_call_special(const char *name);

/* END { }: its statements are in the scope h of the statement itself, whose variables are on the heap. They have a frame
   all the same, since the one of the scope can be over, or can wait in another fiber. */
static sp_RbVal fx_end_run(FxFrame *h, const pm_node_t *n, const pm_node_t *body) {
  SP_GC_SAVE();
  FxFrame f __attribute__((cleanup(fx_frame_exit))) = *h;
  f.env_is = FX_ENV_IS;
  f.env = (FxEnv *)h;
  f.heap = 0;
  f.at = NULL;
  f.call = 0;
  f.bt_node = n;
  f.bt_levels = h->bt_levels < 254 ? h->bt_levels + 2 : 255;   /* (as at_exit { }) */
  f.roots = sp_gc_nroots;
  fx_frame_enter(&f);
  _sp_gc_root_push((void **)&f.env);
  return fx_eval(&f, body);
}

/* Calls a block with the arguments. A next ends the block call; a break
   ends the call that passed the block; a return ends the method that
   holds the block, or the lambda. strict is set for Proc#call. */
static sp_RbVal fx_yield_run(const FxBlock *b, int argc, sp_RbVal *argv, int strict, const FxAs *as) {
  const sp_RbVal *self = as->self;
  const FxMethod *m = as->m;
  if (b->cfn) {
    if (self && b->cfn == fx_native_block_step) fx_native_block_bind((sp_Proc *)b->ctx, *self, m != NULL);
    return b->cfn(b->ctx, argc, argv);
  }
  if (!b->node) {
    if (argc < 1) sp_raise_cls("ArgumentError", "no receiver given");
    if (argc == 1) L.kwhash = NULL;
    sp_RbVal v;
    if (!L.kwhash && (as->blk ? fx_kept_call(argv[0], b->sym, argc - 1, argv + 1, as->blk, 1, &v)
                              : fx_fast_call(argv[0], b->sym, argc - 1, argv + 1, &v))) return v;
    return fx_send_v(argv[0], sp_sym_to_s(b->sym), argc - 1, argv + 1, as->blk, 2, NULL);
  }
  /* a home on the heap outlives its scope; one on the C stack does not */
  FxFrame *h = b->home;
  int live = fx_frame_live(b);
  if (!live && !h->heap) fx_gap("a call of a block whose scope has returned");
  SP_GC_SAVE();
  const pm_constant_id_list_t *locals;
  const pm_node_t *params, *body;
  fx_block_parts(b->node, &locals, &params, &body);
  fx_poll();
  if (PM_NODE_TYPE_P(b->node, PM_POST_EXECUTION_NODE)) return body ? fx_end_run(fx_frame_heap(h), b->node, body) : sp_box_nil();
  int nt;
  const struct FxCode *k = fx_bc_ready(body, locals, &nt);
  FX_FRAME_T(bf, locals, self ? *self : h->self, h->cref, nt);
  fx_block_frame(&bf, b, h, as);
  if (as->ka) fx_bind_list(&bf, ((const pm_block_parameters_node_t *)params)->parameters, argc, argv, as->ka, !b->lambda, 0, as->blk);
  else fx_bind_block(&bf, params, argc, argv, b->lambda, strict, (b->node->flags & FX_BLOCK_R2K) != 0, as->blk);
  sp_RbVal v = sp_box_nil();
  if (L.ctl == FX_CTL_NONE) {
    for (;;) {
      if (SP_UNLIKELY(fx_tp_on)) v = fx_tp_eval(&bf, b->node, body, m ? FX_TP_CALL : FX_TP_B_CALL, m ? FX_TP_RETURN : FX_TP_B_RETURN);
      else if (k && !L.nusing) v = fx_bc_go(&bf, k, bf_slots + locals->size + 3);
      else v = body ? fx_run_body(&bf, body, 1) : sp_box_nil();
      if (L.ctl != FX_CTL_REDO) break;
      L.ctl = FX_CTL_NONE;   /* the body again, with the same arguments */
    }
  }
  return L.ctl == FX_CTL_NONE ? v : fx_yield_left(b, &bf, v);
}

/* Whether a break of the block b can leave the call that b was given to: that call is in the home scope, and it runs. A
   block that a Proc keeps can run after its call has returned, and the scope can be over since the body of the block started,
   when that went on in another fiber or thread. */
static int fx_break_open(const FxBlock *b) { return b->site && fx_frame_live(b) && b->fs->fr[b->depth].f->call == b->call; }

/* The value of a call of the block b that ran in the frame bf, after a
   next, a break, a return or a jump further out (L.ctl). */
static SP_NOINLINE sp_RbVal fx_yield_left(const FxBlock *b, const FxFrame *bf, sp_RbVal v) {
  switch (L.ctl) {
  case FX_CTL_NEXT:
    L.ctl = FX_CTL_NONE;
    return L.ctl_val;
  case FX_CTL_BREAK:
    if (b->lambda) { L.ctl = FX_CTL_NONE; return L.ctl_val; }
    if (!fx_break_open(b)) {
      L.ctl = FX_CTL_NONE;
      sp_raise_cls("LocalJumpError", "break from proc-closure");
    }
    L.ctl = FX_CTL_BREAK_BLOCK;
    L.ctl_target = b->site;
    return sp_box_nil();
  case FX_CTL_RETURN:
    if (L.ctl_target == bf) { L.ctl = FX_CTL_NONE; return L.ctl_val; }
    return v;
  default:
    return v;
  }
}

/* The count of the names of |(a, b)|, the only parameter of a block, whose slots are the first ones, or 0. */
static size_t fx_block_pair(const pm_parameters_node_t *ps, const pm_constant_id_list_t *names) {
  if (!ps || ps->requireds.size != 1 || !PM_NODE_TYPE_P(ps->requireds.nodes[0], PM_MULTI_TARGET_NODE) || ps->optionals.size ||
      ps->rest || ps->posts.size || ps->keywords.size || ps->keyword_rest || ps->block) return 0;
  const pm_multi_target_node_t *t = (const pm_multi_target_node_t *)ps->requireds.nodes[0];
  if (t->rest || t->rights.size || t->lefts.size < 2) return 0;
  for (size_t i = 0; i < t->lefts.size; i++)
    if (!PM_NODE_TYPE_P(t->lefts.nodes[i], PM_REQUIRED_PARAMETER_NODE) ||
        PM_NODE_FLAG_P(t->lefts.nodes[i], PM_PARAMETER_FLAGS_REPEATED_PARAMETER) || i >= names->size ||
        names->ids[i] != ((const pm_required_parameter_node_t *)t->lefts.nodes[i])->name) return 0;
  return t->lefts.size;
}

/* Whether the arguments of a call of the block or the lambda n go one by one to slots in a row, FxSide.want of them
   from FxSide.first on: no parameters, plain required ones, numbered ones or `it`. Answers FxSide.block. */
static SP_NOINLINE int fx_block_plain(const pm_node_t *n) {
  FxSide *s = fx_side(n);
  s->block = 2;
  if (PM_NODE_TYPE_P(n, PM_POST_EXECUTION_NODE)) return 2;
  const pm_constant_id_list_t *locals;
  const pm_node_t *params, *body;
  fx_block_parts(n, &locals, &params, &body);
  size_t want = 0, pair = 0;
  if (params && PM_NODE_TYPE_P(params, PM_IT_PARAMETERS_NODE)) {
    want = 1;
    s->first = 1;
  } else if (params && PM_NODE_TYPE_P(params, PM_NUMBERED_PARAMETERS_NODE)) {
    want = ((const pm_numbered_parameters_node_t *)params)->maximum;
    for (size_t i = 0; i < want; i++) {
      const char name[2] = { '_', (char)('1' + i) };
      const pm_constant_t *c = i < locals->size ? pm_constant_pool_id_to_constant(&L.pool, locals->ids[i]) : NULL;
      if (!c || c->length != 2 || memcmp(c->start, name, 2)) return 2;
    }
  } else if (params) {
    const pm_parameters_node_t *ps = ((const pm_block_parameters_node_t *)params)->parameters;
    if (!fx_plain_params(ps, locals) && !(pair = fx_block_pair(ps, locals))) return 2;
    want = pair ? pair : ps ? ps->requireds.size : 0;
  }
  if (want > 255) return 2;
  s->want = (uint8_t)want;
  return s->block = pair ? 3 : 1;
}

/* Whether fx_yield_plain takes a call of the block b, whose record is s. The arguments past the parameters of a
   block are dropped, and a missing one is nil. *spread is set for one plain Array for two parameters or more: its
   elements go to them. A value that can convert to an Array takes the general path, and so does a lambda with
   another count, which raises or spreads. */
static SP_INLINE int fx_block_takes(const FxBlock *b, const FxSide *s, int argc, const sp_RbVal *argv, int *spread) {
  *spread = 0;
  if (SP_UNLIKELY(s->block == 3))
    return *spread = argc == 1 && !b->lambda && argv[0].tag == SP_TAG_OBJ && argv[0].cls_id == SP_BUILTIN_POLY_ARRAY && argv[0].v.p &&
                     !fx_bsub_tail(argv[0]);
  if (argc == s->want) return 1;
  if (b->lambda) return 0;
  if (argc != 1 || !s->want || argv[0].tag != SP_TAG_OBJ) return 1;
  if (argv[0].cls_id != SP_BUILTIN_POLY_ARRAY) return !fx_is_fx_object(argv[0]) && !fx_is_array_value(argv[0]);
  return *spread = argv[0].v.p && !fx_bsub_tail(argv[0]);
}

/* fx_yield_run for a call that fx_block_takes. as is NULL when the self and the scope are those of the home. */
static sp_RbVal fx_yield_plain(const FxBlock *b, const FxSide *s, int argc, const sp_RbVal *argv, int spread, const FxAs *as) {
  FxFrame *h = b->home;
  const int live = fx_frame_live(b), want = s->want;
  if (SP_UNLIKELY(!live && !h->heap)) fx_gap("a call of a block whose scope has returned");
  SP_GC_SAVE();
  fx_poll();
  const pm_constant_id_list_t *locals;
  const pm_node_t *params, *body;
  fx_block_parts(b->node, &locals, &params, &body);
  int nt;
  const struct FxCode *k = fx_bc_ready(body, locals, &nt);
  FX_FRAME_T(bf, locals, as && as->self ? *as->self : h->self, h->cref, nt);
  fx_block_frame(&bf, b, h, as);
  L.kwhash = NULL;
  fx_flagged_kw = NULL;
  if (spread) {
    sp_PolyArray *a = (sp_PolyArray *)argv[0].v.p;
    for (sp_int i = 0; i < a->len && i < want; i++) bf_slots[i] = sp_PolyArray_get(a, i);
  } else {
    sp_RbVal *to = bf_slots + (s->first ? locals->size : 0);
    for (int i = 0; i < argc && i < want; i++) to[i] = argv[i];
  }
  if (!body) return sp_box_nil();
  sp_RbVal v;
  for (;;) {
    v = k && !fx_tp_on && !L.nusing ? fx_bc_go(&bf, k, bf_slots + locals->size + 3) : fx_run_body(&bf, body, 1);
    if (SP_LIKELY(L.ctl != FX_CTL_REDO)) break;
    L.ctl = FX_CTL_NONE;   /* the body again, with the same arguments */
  }
  return SP_LIKELY(L.ctl == FX_CTL_NONE) ? v : fx_yield_left(b, &bf, v);
}

/* $~ in a block is the registers of the scope it was written in: a block
   that a method with a frame of its own yields to runs in the registers of
   the frame it was made in, and leaves its matches there. */
static int fx_re_block_touches(const pm_node_t *n);
static int fx_re_loud;   /* re.c */

/* Whether a call of the block b has to switch to the registers of its scope. */
static inline int fx_re_switches(const FxBlock *b) {
  if (!(sp_re_frame_top || b->re_home) || b->cfn || !b->node) return 0;
  const int touch = fx_side(b->node)->re_touch;
  return touch ? touch + fx_re_loud >= 3 : fx_re_block_touches(b->node);
}

/* A call of the block b in the registers of the scope it was written in. A Symbol block, &:sym or Symbol#to_proc,
   has no node and no home of its own: its call runs in the registers of the method that calls it. */
static SP_NOINLINE sp_RbVal fx_yield_lex(const FxBlock *b, const FxSide *s, int argc, sp_RbVal *argv, int spread, int strict,
                                         const FxAs *as) {
  sp_re_frame lf;
  sp_re_lex_enter(&lf, b->re_home);
  static const FxAs none;
  sp_RbVal v = s ? fx_yield_plain(b, s, argc, argv, spread, as) : fx_yield_run(b, argc, argv, strict, as ? as : &none);
  sp_re_frame_pop(&lf);   /* (kind 2 pushed nothing; kind 1 and 3 are on the chain) */
  return v;
}

/* A call of the block b in machine code, for a body with the hot bytecode k: answers whether it ran. spread: the count of
   the parameters that take the elements of the one argument, an Array, or 0. The caller roots argv. */
static sp_RbVal *fx_spread_to(sp_RbVal *to, sp_RbVal v, int want) {
  const sp_PolyArray *a = (const sp_PolyArray *)v.v.p;
  for (int i = 0; i < want; i++) to[i] = i < a->len ? a->data[i] : sp_box_nil();
  return to;
}
static int fx_yield_hot(const struct FxCode *k, const FxBlock *b, int argc, sp_RbVal *argv, int spread, sp_RbVal *out) {
  if (!fx_frame_live(b) && !b->home->heap) return 0;
  if (!spread) return fx_jit_yield(k, b, argc, argv, out);
  sp_RbVal to[4];
  if (spread > 4) return 0;
  fx_spread_to(to, argv[0], spread);
  SP_GC_SAVE();
  for (int i = 0; i < spread; i++) (void)_sp_gc_root_push(SP_GC_ENTRY_RBVAL(to[i]));
  return fx_jit_yield(k, b, spread, to, out);
}
/* The same in the registers of the scope that the block was written in. */
static SP_NOINLINE int fx_yield_hot_lex(const struct FxCode *k, const FxBlock *b, int argc, sp_RbVal *argv, int spread, sp_RbVal *out) {
  sp_re_frame lf;
  sp_re_lex_enter(&lf, b->re_home);
  const int ran = fx_yield_hot(k, b, argc, argv, spread, out);
  sp_re_frame_pop(&lf);
  return ran;
}

/* Calls the block b. as is NULL for one with nothing replaced. */
static sp_RbVal fx_yield_as(const FxBlock *b, int argc, sp_RbVal *argv, int strict, const FxAs *as) {
  static const FxAs none;
  if (b->cfn || !b->node) return fx_yield_run(b, argc, argv, strict, as ? as : &none);
  const FxSide *s = fx_side(b->node);
  int spread = 0;
  if ((SP_UNLIKELY(!s->block) ? fx_block_plain(b->node) : s->block) == 2 || SP_UNLIKELY(fx_tp_on) ||
      !fx_block_takes(b, s, argc, argv, &spread)) s = NULL;
  const int lex = fx_re_switches(b);
  sp_RbVal v;
  const struct FxCode *hot = s && !as ? fx_bc_hot(fx_block_body(b->node)) : NULL;
  if (hot && (lex ? fx_yield_hot_lex : fx_yield_hot)(hot, b, argc, argv, spread ? s->want : 0, &v)) return v;
  if (lex) return fx_yield_lex(b, s, argc, argv, spread, strict, as);
  return s ? fx_yield_plain(b, s, argc, argv, spread, as) : fx_yield_run(b, argc, argv, strict, as ? as : &none);
}

static sp_RbVal fx_yield_in(const FxBlock *b, int argc, sp_RbVal *argv, int strict, const sp_RbVal *self,
                              FxClass *definee, int sdefs, const FxMethod *m, const FxBlock *mblk) {
  return fx_yield_as(b, argc, argv, strict,
                     &(FxAs){ .self = self, .definee = definee, .sdefs = sdefs, .m = m, .blk = mblk, .gen = fx_methods_gen });
}

/* Proc#call with a block: blk goes to the block parameter of b. */
static sp_RbVal fx_yield_xb(const FxBlock *b, int argc, sp_RbVal *argv, const FxBlock *blk) {
  return fx_yield_as(b, argc, argv, 1, blk ? &(FxAs){ .blk = blk } : NULL);
}

static sp_RbVal fx_yield(const FxBlock *b, int argc, sp_RbVal *argv) {
  return fx_yield_as(b, argc, argv, 0, NULL);
}

/* The frame of a block that a builtin loop runs again and again. A run of a
   block that fx_block_plain takes can keep its frame only by a Proc, which
   sets env: with no env the next run takes the frame as it is, with a new
   serial and its slots set back to nil. FX_LOOP declares the loop and its
   roots; fx_loop_yield is fx_yield in it, always with the same block. Between two
   runs the frame has no entry in the frame stack, as after fx_yield. */
#define FX_LOOP_SLOTS 8
typedef struct {
  int state;                  /* 0: not looked at; 1: the frame stands; 2: every run goes to fx_yield; 3: no frame */
  const FxSide *rec;          /* of the block */
  const pm_constant_id_list_t *locals;
  const pm_node_t *body;
  FxFrame bf;
  sp_RbVal buf[FX_LOOP_SLOTS + 4];   /* the header of the roots, then the slots (FX_FRAME) */
} FxLoop;

#define FX_LOOP_HDR(u) ((sp_gc_frame_hdr *)((char *)&(u)->buf[1] - sizeof(sp_gc_frame_hdr)))
#define FX_LOOP(u)                                                                       \
  FxLoop u;                                                                              \
  u.state = 0;                                                                           \
  u.bf.env = NULL;                                                                       \
  FX_LOOP_HDR(&u)->nv = FX_LOOP_HDR(&u)->np = 0;                                         \
  int u##_r1 SP_CLEANUP(_sp_gc_root_pop) = _sp_gc_root_push((void **)((uintptr_t)FX_LOOP_HDR(&u) | (uintptr_t)3)); \
  int u##_r2 SP_CLEANUP(_sp_gc_root_pop) = _sp_gc_root_push((void **)&u.bf.env);         \
  u.bf.roots = sp_gc_nroots - 2;                                                         \
  (void)u##_r1; (void)u##_r2

static int fx_jit_loop(sp_RbVal r, const char *name, int argc, const sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);   /* jit.c */

/* The first run in a loop: whether the frame can stay. */
static SP_NOINLINE int fx_loop_open(FxLoop *u, const FxBlock *b) {
  u->state = 2;
  if (b->cfn || !b->node || b->lambda) return 0;
  u->rec = fx_side(b->node);
  if (!u->rec->block) fx_block_plain(b->node);
  const pm_node_t *params;
  fx_block_parts(b->node, &u->locals, &params, &u->body);
  if (u->rec->block == 2 || u->locals->size > FX_LOOP_SLOTS) return 0;
  for (int i = 1; i < FX_LOOP_SLOTS + 4; i++) u->buf[i] = sp_box_nil();
  FX_LOOP_HDR(u)->nv = (int)u->locals->size + 3;
  u->state = 3;   /* (a run of compiled code leaves it so, and the next one looks at nothing again) */
  return 1;
}

/* A run that the frame of the loop cannot take. */
static SP_NOINLINE sp_RbVal fx_loop_other(const FxBlock *b, int argc, sp_RbVal *argv) {
  SP_GC_SAVE();
  for (int i = 0; i < argc; i++) (void)_sp_gc_root_push(SP_GC_ENTRY_RBVAL(argv[i]));
  return fx_yield(b, argc, argv);
}

static sp_RbVal fx_loop_yield(FxLoop *u, const FxBlock *b, int argc, sp_RbVal *argv) {
  int spread;
  if (u->state == 2 || SP_UNLIKELY(fx_tp_on) || (!u->state && !fx_loop_open(u, b)) ||
      !fx_block_takes(b, u->rec, argc, argv, &spread)) return fx_loop_other(b, argc, argv);
  const struct FxCode *hot = u->body ? fx_bc_hot(u->body) : NULL;
  const int lex = fx_re_switches(b);
  if (hot) {
    SP_GC_SAVE();
    for (int i = 0; i < argc; i++) (void)_sp_gc_root_push(SP_GC_ENTRY_RBVAL(argv[i]));
    sp_RbVal v;
    if ((lex ? fx_yield_hot_lex : fx_yield_hot)(hot, b, argc, argv, spread ? u->rec->want : 0, &v)) return v;
  }
  const pm_constant_id_list_t *locals = u->locals;
  const int want = u->rec->want;
  FxFrame *h = b->home, *bf = &u->bf;
  const int live = fx_frame_live(b);
  if (SP_UNLIKELY(!live && !h->heap)) fx_gap("a call of a block whose scope has returned");
  /* the arguments go to the slots, which are roots, ahead of the poll */
  sp_RbVal *slots = &u->buf[1];
  const int ns = (int)locals->size + 3;
  int i = 0;
  if (spread) {
    sp_PolyArray *a = (sp_PolyArray *)argv[0].v.p;
    for (; i < a->len && i < want; i++) slots[i] = sp_PolyArray_get(a, i);
  } else if (u->rec->first) {
    for (; i < (int)locals->size; i++) slots[i] = sp_box_nil();
    if (argc) slots[i++] = argv[0];
  } else {
    for (; i < argc && i < want; i++) slots[i] = argv[i];
  }
  fx_fill_nil(slots + i, slots + ns);
  fx_poll();
  FxFrameStack *s = fx_fs();
  if (SP_LIKELY(u->state == 1 && bf->fs == s && bf->depth == s->depth && bf->parent == h)) {
    if (SP_UNLIKELY(s->depth == s->cap)) fx_fs_grow(s);
    bf->serial = ++L.serial;
    bf->at = NULL;
    bf->call = 0;
    s->fr[s->depth++] = (FxFrameAt){ bf, bf->serial };
    bf->singleton_defs = h->singleton_defs;
  } else {
    fx_frame_init(bf, slots, locals, h->self, h->cref, bf->roots);
    fx_block_frame(bf, b, h, NULL);
    u->state = 1;
  }
  L.kwhash = NULL;
  fx_flagged_kw = NULL;
  sp_RbVal v = sp_box_nil();
  sp_re_frame lf;
  if (SP_UNLIKELY(lex)) sp_re_lex_enter(&lf, b->re_home);
  if (u->body) {
    v = fx_run_body(bf, u->body, 1);
    while (SP_UNLIKELY(L.ctl == FX_CTL_REDO)) {
      L.ctl = FX_CTL_NONE;
      v = fx_run_body(bf, u->body, 1);
    }
    if (SP_UNLIKELY(L.ctl != FX_CTL_NONE)) v = fx_yield_left(b, bf, v);
  }
  if (SP_UNLIKELY(lex)) sp_re_frame_pop(&lf);
  fx_frame_exit(bf);
  if (SP_UNLIKELY(bf->env != NULL)) { bf->env = NULL; u->state = 3; }
  return v;
}

/* Calls a block with self and the definee replaced: a def in it defines a
   method of k. */
static sp_RbVal fx_yield_under(const FxBlock *b, sp_RbVal self, FxClass *k, int argc, sp_RbVal *argv) {
  SP_GC_ROOT_RBVAL(self);
  return fx_yield_in(b, argc, argv, 0, &self, k, 0, NULL, NULL);
}

/* instance_eval, class_eval and module_eval of a String: the code runs
   with r as self, under the frame of the call when it is known, where it
   reads and writes the locals of the caller as a block would (NULL for a
   call by send, which has no frame: then it sees none). A def in it goes
   where the block form puts one: an instance method of the class for
   class_eval, a singleton method of r for instance_eval, a class method
   when r is a class. Constants are those of the class for class_eval, and
   of the singleton class for instance_eval on a class, as CRuby reads them
   (fx_meta_scope). Answers 0 for another call. */
static int fx_eval_string_on(FxFrame *under, sp_RbVal r, const char *name, int argc, sp_RbVal *argv,
                             sp_RbVal *out) {
  int inst = !strcmp(name, "instance_eval");
  int mod = !strcmp(name, "class_eval") || !strcmp(name, "module_eval");
  FxClass *k = fx_class_value(r);
  if (!(inst || (mod && k)) || argc < 1 || argc > 3) return 0;
  const char *src = sp_poly_arg_str_chk(argv[0]);
  SP_GC_ROOT_STR(src);
  const char *path = argc >= 2 && argv[1].tag != SP_TAG_NIL ? sp_poly_arg_str_chk(argv[1]) : fx_eval_source_name(under);
  SP_GC_ROOT_STR(path);
  int line = argc == 3 && argv[2].tag != SP_TAG_NIL ? (int)sp_poly_arg_int_chk(argv[2]) : 1;
  FxFrame ctx;
  memset(&ctx, 0, sizeof ctx);
  ctx.self = r;
  ctx.vis = FX_VIS_PUBLIC;
  ctx.vis_scope = 1;   /* a def is public, whatever the caller's default */
  if (under) ctx.block = under->block;   /* the block of the method around the call: block_given? and yield */
  FxClass *around = under ? under->cref : L.object;
  if (mod) {
    ctx.cref = k;
    ctx.definee = k;
    /* class_eval of a singleton class: as the body of `class << A` */
    if (k->attached) {
      ctx.cref = fx_meta_scope(k->attached, around);
      ctx.definee = k->attached;
      ctx.singleton_defs = 1;
    }
  } else {
    ctx.cref = k ? k : fx_class_of(r);
    ctx.definee = ctx.cref;
    ctx.singleton_defs = k ? 4 : 3;
    if (k && k->attached) {
      ctx.definee = k->attached;
      ctx.singleton_defs = 1;
    } else if (k) {
      /* instance_eval of a class: the String runs in its singleton class,
         as the body of `class << A` does */
      ctx.cref = fx_meta_scope(k, around);
    }
  }
  /* the class of the String, then the scopes of the call, as in CRuby */
  ctx.nest = fx_nest(ctx.cref, under ? fx_frame_nest(under) : NULL);
  *out = fx_eval_in(under, &ctx, src, path, line, NULL);
  return 1;
}

/* Whether the program defines a method of the name sym on recv: on the
   class (from an extend) for a class, or on the object. */
static int fx_own_method(sp_RbVal recv, sp_sym sym) {
  FxClass *k = fx_class_value(recv);
  return k ? fx_find_smethod(k, sym) != NULL : fx_find_method(fx_lookup_class(recv), sym) != NULL;
}

/* The same at a call node, with the frame of the call for the locals of
   the caller, unless the program defines a method of the name on the
   receiver. A send, __send__ or public_send of one of the names at the
   node is the same call. */
static int fx_eval_string_call(FxFrame *f, sp_RbVal recv, sp_sym sym, int argc, sp_RbVal *argv, sp_RbVal *out) {
  static struct { int ready; sp_sym inst, cls, mod, send, usend, psend; } s;
  if (SP_UNLIKELY(!s.ready)) {
    s.inst = sp_sym_intern("instance_eval");
    s.cls = sp_sym_intern("class_eval");
    s.mod = sp_sym_intern("module_eval");
    s.send = sp_sym_intern("send");
    s.usend = sp_sym_intern("__send__");
    s.psend = sp_sym_intern("public_send");
    s.ready = 1;
  }
  if (argc < 1) return 0;
  sp_sym via = sym;
  if (sym == s.send || sym == s.usend || sym == s.psend) {
    if (argc < 2 || !(argv[0].tag == SP_TAG_SYM || fx_is_string(argv[0]))) return 0;
    sym = fx_name_sym(fx_name_arg(argv[0]));
    argc--;
    argv++;
  }
  if (sym != s.inst && sym != s.cls && sym != s.mod) return 0;
  /* the program's own method of the name, or its own send, takes the call */
  if (fx_own_method(recv, sym) || (via != sym && fx_own_method(recv, via))) return 0;
  return fx_eval_string_on(f, recv, sp_sym_to_s(sym), argc, argv, out);
}

/* instance_eval and instance_exec with a block: self is r. A def in the
   block defines a singleton method of r: a class method for a class.
   class_eval, module_eval and their _exec kin: self is the class, and a
   def defines an instance method. The _exec forms pass their arguments,
   the others pass r. Answers 0 for any other call. */
static int fx_eval_block(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out) {
  int inst = !strcmp(name, "instance_eval") || !strcmp(name, "instance_exec");
  int mod = !strcmp(name, "class_eval") || !strcmp(name, "module_eval") || !strcmp(name, "class_exec") ||
            !strcmp(name, "module_exec");
  FxClass *k = fx_class_value(r);
  if (!(inst || (mod && k))) return 0;
  int exec = name[strlen(name) - 1] == 'c';   /* an _exec, not an _eval */
  /* a String from a call that did not come through its node (send): with
     no locals of a caller */
  if (!exec && !blk && argc > 0 && fx_eval_string_on(NULL, r, name, argc, argv, out)) return 1;
  /* a String with a block, or more than a String, a file and a line */
  if (!exec && argc > 0) fx_arity_error(argc, blk ? 0 : 1, blk ? 0 : 2, 0);
  if (!blk && exec) sp_raise_cls("LocalJumpError", "no block given");
  if (!blk) sp_raise_cls("ArgumentError", "wrong number of arguments (given 0, expected 1..3)");
  SP_GC_SAVE();
  sp_RbVal self = r;
  SP_GC_ROOT_RBVAL(self);
  FxClass *definee = k ? k : fx_class_of(r);
  int sdefs = mod ? 0 : k ? 4 : 3;
  /* the singleton class of a class: a def in the block is a class method
     of that class, as in `class << self` */
  if (k && k->attached) {
    definee = k->attached;
    sdefs = 1;
  }
  *out = fx_yield_in(blk, exec ? argc : 1, exec ? argv : &self, 0, &self, definee, sdefs, NULL, NULL);
  return 1;
}

/* Calls a block as a compiled instance_eval or instance_exec of *r does:
   self is *r, and the definee is that of fx_eval_block (a def defines a
   singleton method of an object, and a class method of a class or a
   module). mod is set for a compiled class_eval, module_eval, class_exec
   or module_exec (sp_ie_bind_class): a def is then an instance method of
   the class. mblk goes to the block parameter of b. */
static sp_RbVal fx_yield_instance(const FxBlock *b, const sp_RbVal *r, int mod, int argc, sp_RbVal *argv,
                                  const FxBlock *mblk) {
  FxClass *k = fx_class_value(*r);
  FxClass *definee = k ? k : fx_class_of(*r);
  int sdefs = mod && k ? 0 : k ? 4 : 3;
  if (k && k->attached) {
    definee = k->attached;
    sdefs = 1;
  }
  return fx_yield_in(b, argc, argv, 0, r, definee, sdefs, NULL, mblk);
}

static sp_int fx_proc_fn(void *cap, sp_int argc, sp_int *args);

/* Any Proc: one of the walker, or one that compiled code made. */
static int fx_is_rt_proc(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_PROC && v.v.p;
}

/* A Proc of the walker (FxProc): its fn is fx_proc_fn and it is its own
   cap. A Proc that compiled code made has no FxBlock, and neither has a
   dup that the runtime made of a Proc of the walker (sp_proc_dup).
   fx_proc_in gives the Proc of the walker for those. */
static int fx_is_proc(sp_RbVal v) {
  return fx_is_rt_proc(v) && ((sp_Proc *)v.v.p)->fn == (void *)fx_proc_fn && ((sp_Proc *)v.v.p)->cap == v.v.p;
}

/* A block of native code as a block of the walker (ctx is its Proc of the
   runtime): native code calls a Proc of a script with a block, and the
   Proc yields to it or calls its block parameter. The arguments go to the
   Proc of the runtime as an Array, so their count has no limit, and the
   native code runs with the walker lock given up, as a method of the
   kernel does. */
static sp_RbVal fx_native_block_step(void *ctx, int argc, sp_RbVal *argv) {
  sp_Proc *blk = (sp_Proc *)ctx;
  SP_GC_ROOT(blk);
  /* what the last argument is, for the keyword parameters of the block
     (_sp_proc_kwpos): 2 keywords, 1 a positional argument */
  const int kw = !argc ? 0 : fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash ? 2 : 1;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
  sp_RbVal r = sp_box_nil();
  FX_UNLOCKED_ROOT({ sp_proc_call_spread(blk, sp_box_poly_array(a), kw); r = _sp_proc_poly_ret; },
                   SP_GC_ROOT_RBVAL(r));
  return r;
}

static void fx_proc_scan(void *p) {
  const FxBlock *b = &((FxProc *)p)->b;
  if (b->home && b->home->heap) sp_gc_mark(b->home);
  /* (and the $~ box of the frame it was written in, which outlives it) */
  if (b->re_home) sp_gc_mark(b->re_home);
  /* the Proc of a Method keeps the Method, the Proc of a block of native
     code keeps the Proc of the runtime, and the Proc of a with_index or
     slice callback keeps its context */
  if (b->cfn == fx_method_value_step || b->cfn == fx_curry_step || b->cfn == fx_compose_step ||
      b->cfn == fx_hash_proc_step || b->cfn == fx_native_block_step || b->cfn == fx_with_index_step ||
      b->cfn == fx_slice_step || b->cfn == fx_slice_collect_step || b->cfn == fx_cext_block_step)
    sp_gc_mark(b->ctx);
  /* a dup keeps its origin, by which the runtime compares two Procs */
  if (((FxProc *)p)->p.origin) sp_gc_mark(((FxProc *)p)->p.origin);
}

/* A dup of a Proc of Fluxpinel: a Proc of its own with the block of src.
   It has the origin of src, as a dup of the runtime has (sp_proc_dup), so
   Proc#== and the key of a Hash take the two for one, and equal? does
   not. */
static FxProc *fx_proc_dup(FxProc *src) {
  SP_GC_ROOT(src);
  FxProc *p = (FxProc *)sp_gc_alloc(sizeof *p, NULL, fx_proc_scan);
  *p = *src;
  p->p.cap = p;
  p->p.frozen = 0;
  p->p.origin = sp_proc_root(&src->p);
  p->b.proc = p;
  return p;
}

/* The call of a Proc from the runtime or from native code, under the walker
   lock: the call of Proc#call, with the keywords of the caller when its
   last argument is keywords (kw is 2, _sp_proc_kwpos) and with the block
   of the caller (blk, or NULL for none). A jump that the call leaves
   pending goes to *ctl. */
static sp_RbVal fx_proc_fn_call(FxProc *p, int argc, sp_RbVal *argv, int kw, const FxBlock *blk, const sp_RbVal *self,
                                int mod, FxCtl *ctl) {
  L.kwhash = kw == 2 && argc > 0 && fx_is_hash(argv[argc - 1]) ? argv[argc - 1].v.p : NULL;
  /* self: the receiver of a compiled instance_eval or instance_exec, or
     NULL */
  sp_RbVal r = self ? fx_yield_instance(&p->b, self, mod, argc, argv, blk) : fx_yield_xb(&p->b, argc, argv, blk);
  *ctl = L.ctl;
  L.ctl = FX_CTL_NONE;
  return r;
}

/* The fn of each Proc of Fluxpinel (cap is the Proc). The runtime and
   native code call a Proc through its fn (sp_proc_call): native code that
   gets a Proc of a script as a plain argument and calls it comes here. The
   arguments are in the boxed channel of the call (sp_proc_arg), and the
   answer goes back in it (sp_proc_ret_set), as the fn of a Proc that a
   host makes does. The caller holds the walker lock (a function of the
   runtime that walker code called) or does not (native code).

   The arguments past the slots of the channel are in the wide store of
   the call, and a call with more arguments than the slots copies them all
   to an Array. The block of the call (`pr.call(v) { }`, _sp_proc_blk) is
   the block of the Proc: a Proc of Fluxpinel gives its own block, and a
   block of native code becomes a block of C (fx_native_block_step).

   A break or a return of a Proc that is no lambda would leave the frames
   of the caller, and the call has no scope to land in: LocalJumpError.
   CRuby raises the same for the break, and for the return of a Proc whose
   method has ended. A block that a call passes has a scope (host.c). */
static sp_int fx_proc_fn(void *cap, sp_int argc, sp_int *args) {
  (void)args;
  SP_GC_SAVE();
  FxProc *p = (FxProc *)cap;
  SP_GC_ROOT(p);
  /* the self that a compiled instance_eval bound (sp_ie_bind): taken
     first, before anything enters another Proc */
  const int bound = sp_ie_rself_bound();
  /* (set when the binding is that of a compiled class_eval) */
  const int mod = sp_ie_class_take();
  sp_RbVal iself = sp_ie_rself(sp_box_nil());
  SP_GC_ROOT_RBVAL(iself);  const int kw = _sp_proc_kwpos;
  _sp_proc_kwpos = 0;
  /* the block of the call, which the next call of a Proc replaces */
  sp_Proc *nblk = _sp_proc_blk;
  _sp_proc_blk = NULL;
  SP_GC_ROOT(nblk);
  /* the channel of the arguments serves the next call of a Proc too. The
     collector marks the channel and the wide store, so the Array of a
     wide call fills from them. */
  sp_RbVal slots[SP_PROC_ARG_SLOTS], *argv = slots;
  sp_PolyArray *wide = NULL;
  SP_GC_ROOT(wide);
  const int n = (int)argc;
  if (n > SP_PROC_ARG_SLOTS) {
    wide = sp_PolyArray_new();
    for (int i = 0; i < n; i++) sp_PolyArray_push(wide, sp_proc_arg(i));
    argv = wide->data;
  } else {
    for (int i = 0; i < n; i++) {
      slots[i] = sp_proc_arg(i);
      _sp_gc_root_push((void **)((uintptr_t)&slots[i] | (uintptr_t)1));
    }
  }
  FxBlock cb = { .cfn = fx_native_block_step, .ctx = nblk, .lambda = nblk && nblk->lambda_p };
  /* the Proc of Fluxpinel is the cap: a dup that the runtime makes
     (sp_proc_dup) has the fn and the cap of its origin, and no block. The
     walker cannot hold that dup as a Proc, so the block is that of a dup
     of Fluxpinel: the block parameter of the Proc is then a Proc other
     than the origin, as in CRuby. */
  const FxBlock *blk = !nblk ? NULL : nblk->fn == (void *)fx_proc_fn ? &((FxProc *)nblk->cap)->b : &cb;
  FxProc *dup = NULL;
  SP_GC_ROOT(dup);
  if (nblk && nblk->fn == (void *)fx_proc_fn && nblk->cap != (void *)nblk) {
    dup = fx_proc_dup((FxProc *)nblk->cap);
    blk = &dup->b;
  }
  sp_RbVal r = sp_box_nil();
  SP_GC_ROOT_RBVAL(r);
  FxCtl ctl = FX_CTL_NONE;
  FX_HOOKED(r = fx_proc_fn_call(p, n, argv, kw, blk, bound ? &iself : NULL, mod, &ctl));
  if (ctl == FX_CTL_RETURN) sp_raise_cls("LocalJumpError", "unexpected return");
  if (ctl != FX_CTL_NONE) sp_raise_cls("LocalJumpError", "break from proc-closure");
  sp_proc_ret_set(r);
  return 0;
}

/* A Proc value for a block. A block that a Proc carries answers that Proc.
   The Proc can outlive the scope of the block, so its home frame moves to
   the heap. A block literal gives one Proc during its call: the methods that
   hand it on with &b each see the same one, as a callback that `&b` takes
   off again must be the one that it put on. */
static sp_RbVal fx_block_proc(const FxBlock *b) {
  if (b->proc) return sp_box_obj(b->proc, SP_BUILTIN_PROC);
  sp_RbVal *kept = b->node && b->site == b ? (sp_RbVal *)b->ctx : NULL;
  if (kept && kept->tag == SP_TAG_OBJ) return *kept;
  if (b->node) ((pm_node_t *)b->node)->flags |= FX_BLOCK_KEPT;
  /* the env of a home on the C stack stays a root of that frame here */
  FxFrame *home = b->node && fx_frame_live(b) ? fx_frame_heap(b->home) : b->home;
  FxProc *p = (FxProc *)sp_gc_alloc(sizeof *p, NULL, fx_proc_scan);
  p->p.fn = (void *)fx_proc_fn;
  p->p.cap = p;
  p->p.lambda_p = b->lambda ? TRUE : FALSE;
  /* a compiled instance_eval hands its receiver to fx_proc_fn (sp_ie_bind) */
  p->p.ie_cls = -1;
  p->b = *b;
  p->b.home = home;
  p->b.proc = p;
  if (b->node) p->b.ctx = NULL;
  const sp_RbVal v = sp_box_obj(p, SP_BUILTIN_PROC);
  if (kept) *kept = v;
  return v;
}

#ifdef FX_KERNEL
static sp_int fx_extm_block_fn(void *cap, sp_int argc, sp_int *args);
static FxProc *fx_extm_block_proc(void *cap);
#endif

/* The Proc of the walker for the Proc v, at the place that uses v as one
   (a method of Proc, `&v`, a body of define_method). A value that is no
   Proc comes back as it is. A Proc that compiled code made comes from a
   compiled method, also inside an Array or a Hash, so no boundary sees
   all of them.
   - A dup that the runtime made of a Proc of the walker: a dup of the
     walker with the same block.
   - The Proc that carried a block of the script into a compiled method
     (fx_extm_invoke_block): the Proc of that block.
   - Any other Proc: a Proc of the walker whose block calls it
     (fx_native_block_step). Each call here makes one of its own. */
static sp_RbVal fx_proc_in(sp_RbVal v) {
  if (!fx_is_rt_proc(v) || fx_is_proc(v)) return v;
  sp_Proc *p = (sp_Proc *)v.v.p;
  SP_GC_ROOT(p);
  if (p->fn == (void *)fx_proc_fn) return sp_box_obj(fx_proc_dup((FxProc *)p->cap), SP_BUILTIN_PROC);
#ifdef FX_KERNEL
  if (p->fn == (void *)fx_extm_block_fn) return sp_box_obj(fx_extm_block_proc(p->cap), SP_BUILTIN_PROC);
#endif
  FxBlock cb = { .cfn = fx_native_block_step, .ctx = p, .lambda = p->lambda_p ? 1 : 0 };
  sp_RbVal w = fx_block_proc(&cb);
  /* Proc#== of the runtime takes the two for one, as a dup and its origin */
  ((sp_Proc *)w.v.p)->origin = sp_proc_root(p);
  return w;
}

static const FxBlock *fx_block_of(FxFrame *f, const pm_node_t *bn, sp_RbVal v, FxBlock *lit, sp_RbVal *holder);

/* The block that a call passes: a block literal (into *lit), `&expr` or
   `&`. *holder roots the Proc of `&expr`, or the one that fx_block_proc
   makes of a literal. Answers NULL for no block, and
   also when a jump is pending. */
static const FxBlock *fx_make_block(FxFrame *f, const pm_node_t *bn, FxBlock *lit, sp_RbVal *holder) {
  if (!bn) return NULL;
  if (PM_NODE_TYPE_P(bn, PM_BLOCK_NODE)) {
    *lit = (FxBlock){ .node = bn, .home = f, .serial = f->serial, .fs = f->fs, .depth = f->depth, .re_home = sp_re_home(), .site = lit,
                      .call = ++L.serial, .ctx = holder };
    /* the call of f with this block runs from here to fx_catch_break */
    f->call = lit->call;
    return lit;
  }
  const pm_node_t *e = ((const pm_block_argument_node_t *)bn)->expression;
  if (!e) return f->block;   /* def m(&) ... n(&) */
  const sp_RbVal v = fx_eval(f, e);
  return L.ctl == FX_CTL_NONE ? fx_block_of(f, bn, v, lit, holder) : NULL;
}

/* The same for `&expr`, once its value v is there. */
static const FxBlock *fx_block_of(FxFrame *f, const pm_node_t *bn, sp_RbVal v, FxBlock *lit, sp_RbVal *holder) {
  if (fx_is_own_block(v)) return fx_block_param_frame(f, ((const pm_block_argument_node_t *)bn)->expression)->block;
  *holder = v;
  if (v.tag == SP_TAG_NIL) return NULL;
  if (v.tag == SP_TAG_SYM) {
    *lit = (FxBlock){ .sym = (sp_sym)v.v.i, .lambda = 1 };
    return lit;
  }
  if (fx_is_rt_proc(v)) {
    *holder = v = fx_proc_in(v);
    return &((FxProc *)v.v.p)->b;
  }
  if (fx_is_method_value(v)) return fx_method_value_block(v);
  /* any other value: the Proc that its to_proc answers, as CRuby asks
     for it. A to_proc of the program is called; a value with none is a
     TypeError, as is a to_proc that answers no Proc. A Hash's to_proc
     is the lambda of fx_hash_core. */
  if (fx_find_hook(v, "to_proc") || fx_is_hash(v)) {
    sp_RbVal pv = fx_send(v, "to_proc", 0, NULL);
    if (L.ctl != FX_CTL_NONE) return NULL;
    pv = fx_proc_in(pv);
    if (!fx_is_proc(pv))
      sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Proc (%s#to_proc gives %s)", fx_class_of(v)->name,
                                           fx_class_of(v)->name, fx_class_of(pv)->name));
    *holder = pv;
    return &((FxProc *)pv.v.p)->b;
  }
  if (fx_rs_responds(v, "to_proc")) fx_unsupported(bn, "block argument that is not a Proc or a Symbol");
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Proc", fx_class_of(v)->name));
}

/* ---- calls ---- */

/* A keyword Hash with a `**h` in it. */
static int fx_has_kwsplat(const pm_node_t *a) {
  if (!PM_NODE_TYPE_P(a, PM_KEYWORD_HASH_NODE)) return 0;
  const pm_node_list_t *e = &((const pm_keyword_hash_node_t *)a)->elements;
  for (size_t i = 0; i < e->size; i++)
    if (PM_NODE_TYPE_P(e->nodes[i], PM_ASSOC_SPLAT_NODE)) return 1;
  return 0;
}

/* Whether the count of the arguments is known at run time only: a splat,
   `...`, or keywords with a `**h`. */
static int fx_args_dynamic(const pm_arguments_node_t *args) {
  if (!args) return 0;
  for (size_t i = 0; i < args->arguments.size; i++) {
    const pm_node_t *a = args->arguments.nodes[i];
    if (PM_NODE_TYPE_P(a, PM_SPLAT_NODE) || PM_NODE_TYPE_P(a, PM_FORWARDING_ARGUMENTS_NODE) || fx_has_kwsplat(a))
      return 1;
  }
  return 0;
}

static int fx_has_forwarding(const pm_arguments_node_t *args) {
  for (size_t i = 0; args && i < args->arguments.size; i++)
    if (PM_NODE_TYPE_P(args->arguments.nodes[i], PM_FORWARDING_ARGUMENTS_NODE)) return 1;
  return 0;
}

/* The argument count of a call site that needs a fixed count. */
static int fx_argc(const pm_arguments_node_t *args) {
  if (!args) return 0;
  if (fx_args_dynamic(args)) fx_unsupported((const pm_node_t *)args, "argument kind");
  return (int)args->arguments.size;
}

/* The frame of the method (or the program) that holds frame f. */
static FxFrame *fx_method_frame(FxFrame *f) {
  while (f->parent) f = f->parent;
  return f;
}

/* The number of a flip-flop in its source, which is its bit in FxFrame.flips. */
typedef struct { const pm_node_t *want; int n, found; } FxFlipScan;
static bool fx_flip_scan(const pm_node_t *n, void *data) {
  FxFlipScan *s = (FxFlipScan *)data;
  if (PM_NODE_TYPE_P(n, PM_FLIP_FLOP_NODE)) {
    if (n == s->want) s->found = s->n;
    s->n++;
  }
  return s->found < 0;
}
static uint64_t fx_flip_bit(const pm_node_t *n) {
  static struct { const pm_node_t *n; int bit; } cache[64];
  const size_t h = ((uintptr_t)n >> 4) % 64;
  if (cache[h].n != n) {
    FxFlipScan s = { n, 0, -1 };
    pm_visit_node(fx_source_of(n)->root, fx_flip_scan, &s);
    if (s.found >= 64) sp_raise_cls("NotImplementedError", "more than 64 flip-flops in a file");
    cache[h].n = n;
    cache[h].bit = s.found;
  }
  return (uint64_t)1 << cache[h].bit;
}

/* Whether an end of a flip-flop is true. CRuby compares an Integer literal with $., the number of the last line read,
   which a read of an IO does not set here. */
static int fx_flip_end(FxFrame *f, const pm_node_t *n) {
  if (!n) return 0;
  if (PM_NODE_TYPE_P(n, PM_INTEGER_NODE)) fx_unsupported(n, "Integer literal as an end of a flip-flop");
  return sp_poly_truthy(fx_eval(f, n));
}

/* a..b as a condition: false until a is true, then true up to the time that b is. With .., b is asked at once when a
   turns it on; with ..., from the next time. The state is that of the call of the method, as in CRuby. */
static sp_RbVal fx_flip_flop(FxFrame *f, const pm_flip_flop_node_t *n) {
  const uint64_t bit = fx_flip_bit((const pm_node_t *)n);
  FxFrame *m = f;
  while (m->parent && !m->eval_top) m = m->parent;
#define FX_FLIPS() (m->env ? &m->env->frame.flips : &m->flips)
  if (!(*FX_FLIPS() & bit)) {
    const int on = fx_flip_end(f, n->left);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (!on) return sp_box_bool(0);
    *FX_FLIPS() |= bit;
    if (PM_NODE_FLAG_P((const pm_node_t *)n, PM_RANGE_FLAGS_EXCLUDE_END)) return sp_box_bool(1);
  }
  const int off = fx_flip_end(f, n->right);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (off) *FX_FLIPS() &= ~bit;
#undef FX_FLIPS
  return sp_box_bool(1);
}


/* Pushes the elements of a splat: an Array spreads, nil passes nothing
   and any other value passes itself. */
static void fx_spread(sp_PolyArray *out, sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return;
  SP_GC_ROOT_RBVAL(v);
  /* a value that is not an Array spreads its to_a, as CRuby's splat does;
     a value with no to_a is one element */
  if (!fx_is_array_value(v)) {
    /* the builtin kinds that have to_a, which respond_to? may not see */
    int seq = v.tag == SP_TAG_OBJ && v.v.p &&
              (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_FLOAT_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE ||
               v.cls_id == SP_BUILTIN_ENUMERATOR || sp_poly_is_hash_kind(v.cls_id));
    if (!seq && !sp_poly_truthy(fx_respond_to(v, sp_box_sym(sp_sym_intern("to_a")), sp_box_bool(1)))) {
      sp_PolyArray_push(out, v);
      return;
    }
    sp_RbVal a = fx_send(v, "to_a", 0, NULL);
    if (!fx_is_array_value(a)) {
      const char *c = sp_poly_class_name(v);
      sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Array (%s#to_a gives %s)", c, c,
                                           sp_poly_class_name(a)));
    }
    v = a;
  }
  for (sp_int i = 0; i < sp_poly_length(v); i++) sp_PolyArray_push(out, sp_poly_arr_get(v, i));
}

/* The arguments of a call whose count is known at run time only: on the C stack, one by one, and the keywords with
   no Hash. What the stack does not take goes to an Array (out) and a Hash (h): more values than there is room for, a
   splat of another value than an Array, a key that is no Symbol. */
#define FX_GATHER_MAX 24
typedef struct {
  int argc;                   /* the arguments in v */
  int nkw;                    /* the keywords after them on the stack, whose names are syms */
  int last_splat;             /* the last argument came from a splat */
  sp_RbVal *v;                /* &s[1], or the data of out */
  const void *kw, *flagged;   /* the Hash of the keywords when it is the last of v, and the same when a hook flagged it */
  sp_PolyArray *out;
  sp_PolyPolyHash *h;
  FxKwMap map;
  sp_sym syms[FX_KW_MAX];
  sp_RbVal buf[FX_GATHER_MAX + 2], *s;   /* s[0] is the receiver (FX_FRAME has the layout) */
} FxGather;

static inline sp_gc_frame_hdr *fx_gather_hdr(FxGather *g) { return (sp_gc_frame_hdr *)((char *)&g->buf[1] - sizeof(sp_gc_frame_hdr)); }

/* Declares g, with roots until the enclosing SP_GC_SAVE ends. */
#define FX_GATHER(g, recv)                                                                 \
  FxGather g;                                                                              \
  g.argc = g.nkw = g.last_splat = 0;                                                       \
  g.s = &g.buf[1];                                                                         \
  g.v = &g.buf[2];                                                                         \
  g.kw = g.flagged = NULL;                                                                 \
  g.out = NULL;                                                                            \
  g.h = NULL;                                                                              \
  g.map.of = 0;                                                                            \
  g.s[0] = (recv);                                                                         \
  fx_gather_hdr(&g)->nv = 1;                                                               \
  fx_gather_hdr(&g)->np = 0;                                                               \
  SP_GC_ROOT_FRAME(*fx_gather_hdr(&g));                                                    \
  _sp_gc_root_push((void **)&g.out);                                                       \
  _sp_gc_root_push((void **)&g.h)

static inline FxKwArgs fx_gather_kwargs(FxGather *g) {
  return (FxKwArgs){ .n = g->nkw, .v = g->s + 1 + g->argc, .syms = g->syms, .rec = &g->map };
}

/* Whether n more values have room on the stack. One stays free, for the Hash of the keywords. */
static inline int fx_gather_room(const FxGather *g, sp_int n) { return n <= FX_GATHER_MAX - 1 - g->argc - g->nkw; }

static SP_NOINLINE void fx_gather_spill(FxGather *g) {
  g->out = sp_PolyArray_new_cap(FX_GATHER_MAX * 2);
  for (int i = 0; i < g->argc; i++) sp_PolyArray_push(g->out, g->s[1 + i]);
  g->argc = 0;
}

static inline void fx_gather_value(FxGather *g, sp_RbVal v) {
  if (!g->out) {
    if (SP_LIKELY(fx_gather_room(g, 1))) {
      g->s[1 + g->argc++] = v;
      fx_gather_hdr(g)->nv = 1 + g->argc;
      return;
    }
    SP_GC_ROOT_RBVAL(v);
    fx_gather_spill(g);
  }
  sp_PolyArray_push(g->out, v);
}

static void fx_gather_splat(FxGather *g, sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return;
  if (!g->out && v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_ARRAY && v.v.p && !fx_of_subclass(v)) {
    const sp_PolyArray *a = (const sp_PolyArray *)v.v.p;
    if (SP_LIKELY(fx_gather_room(g, a->len))) {
      if (!a->len) return;
      for (sp_int i = 0; i < a->len; i++) g->s[1 + g->argc++] = a->data[i];
      fx_gather_hdr(g)->nv = 1 + g->argc;
      g->last_splat = 1;
      return;
    }
  }
  SP_GC_ROOT_RBVAL(v);
  if (!g->out) fx_gather_spill(g);
  const sp_int before = g->out->len;
  fx_spread(g->out, v);
  if (g->out->len > before) g->last_splat = 1;
}

/* A keyword: a later one of the same name replaces the value. */
static void fx_gather_pair(FxGather *g, sp_RbVal k, sp_RbVal v) {
  if (!g->h && k.tag == SP_TAG_SYM) {
    for (int i = 0; i < g->nkw; i++)
      if (g->syms[i] == (sp_sym)k.v.i) { g->s[1 + g->argc + i] = v; return; }
    if (g->nkw < FX_KW_MAX && fx_gather_room(g, 1)) {
      g->s[1 + g->argc + g->nkw] = v;
      g->syms[g->nkw++] = (sp_sym)k.v.i;
      fx_gather_hdr(g)->nv = 1 + g->argc + g->nkw;
      return;
    }
  }
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(k);
  SP_GC_ROOT_RBVAL(v);
  if (!g->h) {
    g->h = sp_PolyPolyHash_new();
    for (int i = 0; i < g->nkw; i++) sp_PolyPolyHash_set(g->h, sp_box_sym(g->syms[i]), g->s[1 + g->argc + i]);
    g->nkw = 0;
  }
  sp_PolyPolyHash_set(g->h, k, v);
}

/* The Hash of `**v`: v itself, or its to_hash. NULL when a jump leaves the to_hash (L.ctl). */
static sp_PolyPolyHash *fx_hash_arg(sp_RbVal v);   /* hash.c */
static sp_RbVal fx_env_hash(void);   /* global.c */
static sp_PolyPolyHash *fx_spread_hash(sp_RbVal v) {
  sp_PolyPolyHash *o = fx_is_env(v) && !fx_find_hook(v, "to_hash") ? sp_poly_as_poly_poly_hash(fx_env_hash()) : fx_hash_arg(v);
  if (!o && L.ctl == FX_CTL_NONE)
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Hash", sp_poly_class_name(v)));
  return o;
}

static void fx_gather_kwsplat(FxGather *g, sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return;
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(v);
  sp_PolyPolyHash *o = fx_spread_hash(v);
  if (!o) return;
  SP_GC_ROOT(o);
  for (sp_int j = 0; j < SP_HLEN(o); j++) fx_gather_pair(g, o->keys[j], o->vals[j]);
}

/* The keywords become the Hash that is the last argument, for a callee with no parameters for them. */
static void fx_gather_box(FxGather *g) {
  if (!g->nkw) return;
  const FxKwArgs ka = fx_gather_kwargs(g);
  const sp_RbVal h = fx_kw_box(&ka);
  g->nkw = 0;
  g->s[1 + g->argc++] = h;
  fx_gather_hdr(g)->nv = 1 + g->argc;
  g->kw = h.v.p;
}

/* What comes after the last argument. */
static void fx_gather_end(FxGather *g) {
  if (g->out && g->nkw) {   /* (the names stay with the arguments, which are not on the stack) */
    const FxKwArgs ka = fx_gather_kwargs(g);
    g->h = (sp_PolyPolyHash *)fx_kw_box(&ka).v.p;
    g->nkw = 0;
  }
  if (g->h) {
    if (g->h->len) {
      g->kw = g->h;
      fx_gather_value(g, sp_box_obj(g->h, SP_BUILTIN_POLY_POLY_HASH));
    }
  } else if (!g->nkw && g->last_splat && fx_r2k_used) {
    /* a flagged Hash at the end of the splats that end the arguments (a trailing empty splat adds nothing) is the
       keywords of the call */
    sp_RbVal *last = g->out ? &g->out->data[g->out->len - 1] : &g->s[g->argc];
    if (fx_r2k_flagged(*last)) {
      const sp_RbVal kv = fx_hash_box(fx_hash_dup(sp_poly_as_poly_poly_hash(*last)));
      if (sp_poly_length(kv) == 0) {
        if (g->out) g->out->len--;
        else fx_gather_hdr(g)->nv = g->argc--;
      } else {
        if (g->out) sp_gc_wb(g->out);
        *last = kv;
        g->kw = g->flagged = kv.v.p;
      }
    }
  }
  if (g->out) {
    g->argc = (int)g->out->len;
    g->v = g->out->data;
  }
}

/* The value of a keyword or an entry of a Hash literal: `x:` alone reads x. */
static inline const pm_node_t *fx_assoc_value(const pm_assoc_node_t *p) {
  return PM_NODE_TYPE_P(p->value, PM_IMPLICIT_NODE) ? ((const pm_implicit_node_t *)p->value)->value : p->value;
}

/* Evaluates the arguments args into g. Answers 0 when a jump is pending. vals: their values when the caller has them (bc_gather_args),
   else NULL. */
static int fx_gather(FxFrame *f, const pm_arguments_node_t *args, FxGather *g, const sp_RbVal *vals) {
#define FX_GATHER_GET(n) (vals ? *vals++ : fx_eval(f, n))
  for (size_t i = 0; i < args->arguments.size; i++) {
    const pm_node_t *a = args->arguments.nodes[i];
    if (PM_NODE_TYPE_P(a, PM_SPLAT_NODE)) {
      const pm_node_t *e = ((const pm_splat_node_t *)a)->expression;
      const sp_RbVal v = e ? FX_GATHER_GET(e) : fx_anon(fx_method_frame(f))[0];
      if (L.ctl != FX_CTL_NONE) return 0;
      fx_gather_splat(g, v);
    } else if (PM_NODE_TYPE_P(a, PM_FORWARDING_ARGUMENTS_NODE)) {
      const FxFrame *mf = fx_method_frame(f);
      g->last_splat = 0;
      fx_gather_splat(g, fx_anon(mf)[0]);
      fx_gather_kwsplat(g, fx_anon(mf)[1]);
      g->last_splat = 0;
    } else if (PM_NODE_TYPE_P(a, PM_KEYWORD_HASH_NODE)) {
      const pm_node_list_t *e = &((const pm_keyword_hash_node_t *)a)->elements;
      g->last_splat = 0;
      for (size_t j = 0; j < e->size; j++) {
        if (PM_NODE_TYPE_P(e->nodes[j], PM_ASSOC_SPLAT_NODE)) {
          const pm_node_t *x = ((const pm_assoc_splat_node_t *)e->nodes[j])->value;
          const sp_RbVal v = x ? FX_GATHER_GET(x) : fx_anon(fx_method_frame(f))[1];   /* `**` passes the method's **kwrest */
          if (L.ctl != FX_CTL_NONE) return 0;
          fx_gather_kwsplat(g, v);
          continue;
        }
        const pm_assoc_node_t *p = (const pm_assoc_node_t *)e->nodes[j];
        SP_GC_SAVE();
        sp_RbVal k = PM_NODE_TYPE_P(p->key, PM_SYMBOL_NODE) ? fx_eval(f, p->key) : FX_GATHER_GET(p->key);
        SP_GC_ROOT_RBVAL(k);
        if (L.ctl != FX_CTL_NONE) return 0;
        const sp_RbVal v = FX_GATHER_GET(fx_assoc_value(p));
        if (L.ctl != FX_CTL_NONE) return 0;
        fx_gather_pair(g, k, v);
      }
    } else {
      const sp_RbVal v = FX_GATHER_GET(a);
      if (L.ctl != FX_CTL_NONE) return 0;
      g->last_splat = 0;
      fx_gather_value(g, v);
    }
  }
#undef FX_GATHER_GET
  fx_flagged_kw = NULL;
  fx_gather_end(g);
  return 1;
}

/* Declares argc and argv for a call site whose count of arguments is fixed, and evaluates them into a C array. kw is
   the keyword Hash of the call, or NULL. */
#define FX_ARGS(f, args, argc, argv, kw, ok)                                               \
  const int argc = (args) ? (int)(args)->arguments.size : 0;                               \
  sp_RbVal argv[argc > 0 ? argc : 1];                                                      \
  const int ok = fx_args(f, args, argc, argv);                                             \
  const void *kw = ok && argc > 0 && PM_NODE_TYPE_P((args)->arguments.nodes[argc - 1], PM_KEYWORD_HASH_NODE) ? argv[argc - 1].v.p : NULL;

/* Roots argv[0..argc) and evaluates the arguments into it. Answers 0 when
   a jump is pending. The roots stay until the caller's SP_GC_SAVE ends. */
static int fx_args(FxFrame *f, const pm_arguments_node_t *args, int argc, sp_RbVal *argv) {
  for (int i = 0; i < argc; i++) {
    argv[i] = sp_box_nil();
    _sp_gc_root_push((void **)((uintptr_t)&argv[i] | (uintptr_t)1));
  }
  for (int i = 0; i < argc; i++) {
    argv[i] = fx_eval(f, args->arguments.nodes[i]);
    if (L.ctl != FX_CTL_NONE) return 0;
  }
  return 1;
}

/* A call that passed the block lit ends here when the block breaks. The
   frame f is back in the call that ran before (outer, read before the
   block was made): a break of a copy of the block (a Proc) is
   LocalJumpError from here. */
static sp_RbVal fx_catch_break(FxFrame *f, uint64_t outer, const FxBlock *lit, sp_RbVal v) {
  f->call = outer;
  if (L.ctl == FX_CTL_BREAK_BLOCK && L.ctl_target == lit) {
    L.ctl = FX_CTL_NONE;
    return L.ctl_val;
  }
  return v;
}

static int fx_vis_denied(const FxMethod *m, int check, const sp_RbVal *caller);   /* builtin.c */

/* Whether m is block_given? of Kernel, given to a class by define_method. */
static int fx_is_block_given(const FxMethod *m, int argc) {
  static sp_sym name = -1;
  if (name < 0) name = sp_sym_intern("block_given?");
  return m->kind == FX_M_BUILTIN && argc == 0 && m->builtin == name;
}

/* `new` of the class k that fx_class_core found to be the plain one
   (FxClass.new_gen): the end of its arm. */
static sp_RbVal fx_new_plain(FxClass *k, int argc, sp_RbVal *argv, const FxBlock *blk) {
  FxMethod *init = k->new_init;
  sp_RbVal obj = fx_new_alloc(k);
  SP_GC_ROOT_RBVAL(obj);
  if (init) fx_invoke_b(init, obj, argc, argv, blk);
  else if (argc > 0)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0)", argc));
  return obj;
}

/* The class of a call on it, once the cache cc has its singleton method or the row of direct.c, or NULL. */
static FxClass *fx_cache_on_class(FxCallCache *cc, sp_sym sym, sp_RbVal r, int bare) {
  FxClass *k = fx_class_value(r);
  /* (the id of the singleton class of an object serves another one later, and the kernel has its own classes) */
  if (!k || (k->singleton && !k->attached) || (k->cls_id >= 0 && k->cls_id < FX_CLS_BASE)) return NULL;
  if (bare && k->cls_id < 0) return NULL;
  if (!cc->on_class || cc->cls_id != k->cls_id || cc->gen != fx_lookup_gen) {
    cc->m = fx_find_smethod(k, sym);
    if (!cc->m) cc->m = fx_direct_on_class(k, r, sym, bare);
    cc->on_class = 1;
    cc->cls_id = (int)k->cls_id;
    cc->gen = fx_lookup_gen;
    cc->miss = FX_CM_NEW;
  }
  return k;
}

/* A call with a class or a module of the program as its receiver: the
   singleton method that the cache cc keeps for it, or its plain `new`.
   fx_send_v also looks up the singleton method first. */
static int fx_call_on_class(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_sym sym, sp_RbVal r,
                            int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  FxClass *k = fx_cache_on_class(cc, sym, r, !c->receiver);
  if (!k) return 0;
  const FxMethod *m = cc->m;
  if (m && m->kind == FX_M_DIRECT) return fx_direct_run(m, f, r, argc, argv, blk, c->receiver != NULL, out);
  /* (a method that the program gives to Module can come after one of Class: fx_call_self) */
  static const FxClass *module;
  if (!module) module = fx_builtin("Module");
  if (m && !c->receiver && m->owner == module) return 0;
  if (!m) {
    if (sym == fx_ops.newm) {
      if (!fx_new_ready(k, argc) || (blk && !k->new_init)) return 0;
      *out = fx_new_plain(k, argc, argv, blk);
      return 1;
    }
    return 0;
  }
  if (c->receiver && fx_vis_denied(m, !PM_NODE_TYPE_P(c->receiver, PM_SELF_NODE), &f->self)) return 0;
  *out = fx_invoke_b(m, r, argc, argv, blk);
  return 1;
}

/* nil?, class, itself, is_a? and its kin, equal? and respond_to? of a value of a builtin class (k): the answers of
   fx_object_core. The caller knows that no method of the program and no undef takes the name. A String is not
   asked for equal? (encoding.c). */
static int fx_builtin_fast(const FxClass *k, sp_sym sym, sp_RbVal r, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (argc == 0) {
    if (sym == fx_ops.nilp) *out = sp_box_bool(r.tag == SP_TAG_NIL);
    else if (sym == fx_ops.itself) *out = r;
    else if (sym == fx_ops.klass) *out = fx_class_box(k);
    else return 0;
    return 1;
  }
  if (argc != 1) return 0;
  const sp_RbVal a = argv[0];
  if (sym == fx_ops.isap || sym == fx_ops.kindp || sym == fx_ops.instof) {
    const FxClass *of = fx_class_value(a);
    if (!of) return 0;
    *out = sp_box_bool(sym == fx_ops.instof ? fx_class_of(r) == of : fx_is_a(r, of));
    return 1;
  }
  if (sym == fx_ops.respondp && a.tag == SP_TAG_SYM) {
    *out = sp_box_bool(fx_responds_kept(k, 0, r, (sp_sym)a.v.i, 0));
    return 1;
  }
  if (sym == fx_ops.equalp && !(r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_STRBUF)) {
    *out = sp_box_bool(r.tag == a.tag && r.cls_id == a.cls_id && r.v.i == a.v.i);
    return 1;
  }
  return 0;
}

/* The method that the program gives the class of a builtin value, or of an instance of a subclass of Array, Hash or
   String (String#blank? of a library): the cache cc keeps the one that fx_send_v finds. The key is a number that no
   object of the program has. Answers 0 for a value that is not kept. */
static int fx_cache_on_value(FxCallCache *cc, sp_sym sym, sp_RbVal r) {
  int id;
  if (r.tag == SP_TAG_OBJ) {
    if (!r.v.p || fx_kernel_bsub(r) >= 0) return 0;
    const FxSubTail *sub = fx_bsub_tail(r);
    switch (r.cls_id) {
    case SP_BUILTIN_STRBUF: case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_POLY_POLY_HASH: case SP_BUILTIN_TIME:
    case SP_BUILTIN_THREAD: case SP_BUILTIN_REGEX: case SP_BUILTIN_PROC: case SP_BUILTIN_FIBER:
      /* (the thread of Process.detach has a pid of its own: fx_builtin_shadows) */
      if (r.cls_id == SP_BUILTIN_THREAD && fx_is_waiter_thread(r)) return 0;
      id = sub ? -2000000 - (int)sub->inst_id : -1000100 + r.cls_id;
      break;
    case SP_BUILTIN_METHOD:   /* (an UnboundMethod has the same class id) */
      id = ((const FxMethodValue *)r.v.p)->bm.unbound ? -1500000 : -1000100 + r.cls_id;
      break;
    /* (the id of the class, which no value of a class above has) */
    case SP_BUILTIN_EXCEPTION: case SP_BUILTIN_MUTEX: case SP_BCLS_BASIC_OBJECT: id = fx_class_of(r)->cls_id; break;
    default: return 0;
    }
    if (fx_nweak && fx_singleton_of(r, 0)) return 0;
  } else if (r.tag == SP_TAG_INT || r.tag == SP_TAG_FLT || r.tag == SP_TAG_SYM || r.tag == SP_TAG_NIL || r.tag == SP_TAG_BOOL) {
    id = -1000000 - 2 * r.tag - (r.tag == SP_TAG_BOOL && r.v.b);
  } else {
    return 0;
  }
  if (cc->on_class || cc->cls_id != id || cc->gen != fx_lookup_gen) {
    FxMethod *m = fx_find_method(fx_lookup_class(r), sym);
    /* (a method of Object comes after the builtin ones: fx_send_v runs it when CRuby has none of the name) */
    if (m && (m->owner == L.object ? !fx_object_fallback_ok(r, sp_sym_to_s(sym)) : fx_builtin_shadows(r, m, sp_sym_to_s(sym)))) m = NULL;
    if (!m && (id > -1000000 || r.cls_id == SP_BUILTIN_THREAD || r.cls_id == SP_BUILTIN_FIBER)) m = fx_direct_on_value(fx_class_of(r), r, sym);
    cc->on_class = 0;
    cc->m = m;
    cc->cls_id = id;
    cc->gen = fx_lookup_gen;
    cc->miss = FX_CM_NEW;
  }
  return 1;
}

/* A call on such a value. */
static int fx_call_on_value(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_sym sym, sp_RbVal r,
                            int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (!fx_cache_on_value(cc, sym, r)) return 0;
  const FxMethod *m = cc->m;
  if (!m) {
    if (argc > 1 || blk || fx_undef_hides(r, sym)) return 0;
    if (r.tag != SP_TAG_OBJ || r.cls_id == SP_BUILTIN_STRBUF || r.cls_id == SP_BUILTIN_POLY_ARRAY ||
        r.cls_id == SP_BUILTIN_POLY_POLY_HASH || r.cls_id == SP_BUILTIN_FIBER) {
      if (fx_builtin_fast(fx_class_of(r), sym, r, argc, argv, out)) return 1;
    }
    if (r.tag != SP_TAG_OBJ) return 0;
    if (!argc) {
      if (sym != fx_ops.emptyp) return 0;
      if (r.cls_id == SP_BUILTIN_STRBUF) *out = sp_box_bool(!sp_String_length((sp_String *)r.v.p));
      else if (r.cls_id == SP_BUILTIN_POLY_ARRAY) *out = sp_box_bool(!sp_PolyArray_length((sp_PolyArray *)r.v.p));
      else if (r.cls_id == SP_BUILTIN_POLY_POLY_HASH) *out = sp_box_bool(!sp_PolyPolyHash_length((sp_PolyPolyHash *)r.v.p));
      else return 0;
      return 1;
    }
    const sp_RbVal a = argv[0];
    if (r.cls_id == SP_BUILTIN_FIBER && (sym == fx_ops.eq || sym == fx_ops.ne)) {
      const int same = a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_FIBER && a.v.p == r.v.p;
      *out = sp_box_bool(sym == fx_ops.eq ? same : !same);
      return 1;
    }
    if (r.cls_id == SP_BUILTIN_THREAD && a.tag == SP_TAG_SYM && (sym == fx_ops.aref || sym == fx_ops.tvget)) {
      sp_thread *t = (sp_thread *)r.v.p;
      *out = sym == fx_ops.aref ? sp_Thread_tls_get(t, (sp_sym)a.v.i) : sp_Thread_tvar_get(t, (sp_sym)a.v.i);
      return 1;
    }
    /* an instance of a subclass of Hash: a key that it has (a miss asks default) */
    if (r.cls_id == SP_BUILTIN_POLY_POLY_HASH &&
        (sym == fx_ops.aref || sym == fx_ops.keyp || sym == fx_ops.has_keyp || sym == fx_ops.includep || sym == fx_ops.memberp) &&
        (a.tag == SP_TAG_SYM || a.tag == SP_TAG_INT || (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_STRBUF && !fx_bsub_tail(a))) &&
        sp_PolyPolyHash_has_key((sp_PolyPolyHash *)r.v.p, a)) {
      *out = sym == fx_ops.aref ? sp_PolyPolyHash_get((sp_PolyPolyHash *)r.v.p, a) : sp_box_bool(1);
      return 1;
    }
    if (r.cls_id == SP_BUILTIN_REGEX && sym == fx_ops.matchp && a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_STRBUF && a.v.p) {
      int d __attribute__((cleanup(fx_bt_builtin_exit))) = fx_bt_builtin_enter("Regexp", "match?", 0);
      *out = sp_box_bool(sp_poly_match_p(r, a));
      return 1;
    }
    return 0;
  }
  if (m->kind == FX_M_DIRECT) return fx_direct_run(m, f, r, argc, argv, blk, c->receiver != NULL, out);
  if (c->receiver && fx_vis_denied(m, !PM_NODE_TYPE_P(c->receiver, PM_SELF_NODE), &f->self)) return 0;
  if (!c->receiver && fx_is_block_given(m, argc)) return 0;
  *out = fx_invoke_b(m, r, argc, argv, blk);
  return 1;
}

/* Has the cache cc keep the method of the class of the object r of the program. Answers 0 for an object with a
   singleton class: the general path asks that class first. */
static int fx_cache_on_object(FxCallCache *cc, sp_sym sym, sp_RbVal r, int bare) {
  if (fx_nweak && fx_singleton_of(r, 0)) return 0;
  if (cc->on_class || cc->cls_id != r.cls_id || cc->gen != fx_lookup_gen) {
    cc->on_class = 0;
    FxClass *k = fx_class_by_id(r.cls_id);
    cc->m = fx_find_method(k, sym);
    if (!cc->m) cc->m = fx_direct_on_object(k, sym, bare);
    cc->cls_id = r.cls_id;
    cc->gen = fx_lookup_gen;
    cc->miss = FX_CM_NEW;
  }
  return 1;
}

/* A call on an object of the program, with the method that the cache cc
   of the call node keeps for the class of the object. The object is recv,
   or self for a call with no receiver. For such an object, fx_call_self
   and fx_send_v also look up the method first, so the cache changes no
   order. Answers 0 for any other value, for no method and for a method
   that the visibility denies: the general path then takes the call. */
static int fx_call_cached(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_sym sym, sp_RbVal recv,
                          int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  sp_RbVal r = c->receiver ? recv : f->self;
  if (r.tag == SP_TAG_CLASS) return fx_call_on_class(f, c, cc, sym, r, argc, argv, blk, out);
  if (!fx_is_fx_object(r)) return fx_call_on_value(f, c, cc, sym, r, argc, argv, blk, out);
  if (!fx_cache_on_object(cc, sym, r, !c->receiver)) return 0;
  const FxMethod *m = cc->m;
  if (!m) {
    if (!fx_miss_kept(fx_class_by_id(r.cls_id), sym)) return 0;
    const int why = PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_VARIABLE_CALL) ? FX_MISS_VCALL : FX_MISS_METHOD;
    return fx_miss_call(r, sym, argc, argv, blk, why, out);
  }
  if (m->kind == FX_M_DIRECT) return fx_direct_run(m, f, r, argc, argv, blk, c->receiver != NULL, out);
  /* a receiver other than `self.` sees the public methods, and the
     protected ones of a class of self */
  if (c->receiver && fx_vis_denied(m, !PM_NODE_TYPE_P(c->receiver, PM_SELF_NODE), &f->self)) return 0;
  if (!c->receiver && fx_is_block_given(m, argc)) { *out = sp_box_bool(f->block != NULL); return 1; }
  *out = fx_invoke_b(m, r, argc, argv, blk);
  return 1;
}

/* The name of the source of an eval with no file of its own: "(eval at
   FILE:LINE)" of the call under evaluation in the frame f, as CRuby names
   it; "(eval)" for a frame with no call yet. */
static const char *fx_eval_source_name(const FxFrame *f) {
  if (f && f->heap && fx_env_live(f)) f = f->stack;
  const FxFrameStack *fs = f ? NULL : fx_fs();   /* (NULL for a call by name) */
  const pm_node_t *at = f ? f->at : fx_at(fs, fs->depth - 1);
  if (!at) return SPL("(eval)");
  return sp_sprintf("(eval at %s:%d)", fx_source_of(at)->path, fx_line(at));
}

/* The same for a call with no frame of its own at hand (Binding#eval): the
   call under evaluation at the top of the frame stack. */
static const char *fx_eval_source_name_top(void) {
  FxFrameStack *s = fx_fs();
  const pm_node_t *at = fx_at(s, s->depth - 1);
  if (!at) return SPL("(eval)");
  return sp_sprintf("(eval at %s:%d)", fx_source_of(at)->path, fx_line(at));
}

/* The module Kernel as a receiver (`::Kernel.load`). */
static int fx_is_kernel(sp_RbVal v) {
  static const FxClass *kernel;
  if (!kernel) kernel = fx_builtin("Kernel");
  return v.tag == SP_TAG_CLASS && fx_class_value(v) == kernel;
}

/* The module functions of Kernel that read the frame of their call, on
   Kernel as the receiver (Kernel.eval, Kernel.caller,
   Kernel.block_given?, Kernel.sleep): the
   same as with no receiver. require and binding have arms of their own
   (fx_load_call, fx_binding_call). */
static int fx_kernel_frame_call(FxFrame *f, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (argc >= 1 && !strcmp(name, "eval")) { *out = fx_eval_string(f, fx_class_box(fx_builtin("Kernel")), argc, argv); return 1; }
  if (!strcmp(name, "caller") || !strcmp(name, "caller_locations") || !strcmp(name, "block_given?"))
    return fx_kernel_block(f, name, argc, argv, NULL, out);
  return fx_fiber_kernel(name, argc, argv, out);
}

/* Kernel#binding at the call node n: with no receiver, or on Kernel
   (`::Kernel.binding`). It needs the frame of the call, so it is answered
   here, unless the program defines a method of the name. */
static int fx_binding_call(FxFrame *f, const pm_node_t *n, int has_recv, sp_RbVal recv, const char *name, int argc,
                           const FxBlock *blk, sp_RbVal *out) {
  /* Module.nesting: the classes and modules of the scope of the call, the
     innermost first (fx_frame_nest) */
  if (has_recv && !argc && !blk && name[0] == 'n' && !strcmp(name, "nesting") && recv.tag == SP_TAG_CLASS) {
    FxClass *k = fx_class_value(recv);
    if (!k || k->cls_id >= 0 || strcmp(k->name, "Module")) return 0;
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (const FxNest *s = fx_frame_nest(f); s; s = s->outer) sp_PolyArray_push(a, fx_class_box(s->klass));
    *out = sp_box_poly_array(a);
    return 1;
  }
  if (argc || blk || name[0] != 'b' || strcmp(name, "binding")) return 0;
  if (has_recv) {
    if (!fx_is_kernel(recv)) return 0;
  } else if (fx_undef_hides(f->self, sp_sym_intern(name)) || fx_find_method(fx_lookup_class(f->self), sp_sym_intern(name))) {
    return 0;
  }
  *out = fx_binding_new(f, sp_re_home(), fx_source_of(n)->path, fx_line(n));
  return 1;
}

/* ---- refinements ----

   Module#refine C { ... } makes a refinement of C: an anonymous class
   under C, whose methods the block defines, kept in the module. `using M`
   makes the refinements of M active in the file of the call, from that
   call to the end of the file. A call in such a file asks the active
   refinements of a class of its receiver first (fx_refined_call); super
   in a refined method starts at C (fx_find_super). send, respond_to? and
   method at such a call see the refinement too, as in CRuby; Symbol#to_proc
   does not. A `using` in a class body ends with the body: the scope is a
   range of bytes of the file, as the nodes in it tell. */

/* Module#refine, in a module body. */
static int fx_refine(FxFrame *f, FxClass *k, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                     sp_RbVal *out) {
  if (strcmp(name, "refine") || argc != 1 || !k->is_module) return 0;
  FxClass *c = fx_class_value(argv[0]);
  if (!c)
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Class or Module)", fx_class_of(argv[0])->name));
  if (!blk) sp_raise_cls("ArgumentError", "no block given");
  /* a second refine of the same class in the module adds to the first */
  FxClass *r = NULL;
  for (int i = 0; i < k->x->nrefines; i++)
    if (k->x->refines[i]->x->refined == c) r = k->x->refines[i];
  if (!r) {
    r = fx_class_anon(0, c, f ? f->cref : k);
    fx_class_set_name(r, fx_name_dup(sp_sprintf("#<refinement:%s@%s>", c->name, k->name)));
    fx_class_more(r)->refined = c;
    FxClassMore *x = fx_class_more(k);
    fx_push_class(&x->refines, &x->nrefines, &x->refines_cap, r);
  }
  sp_RbVal rv = fx_class_box(r);
  fx_yield_under(blk, rv, r, 0, NULL);
  *out = rv;
  return 1;
}

/* `using M` at the call node n: at the top level or in a class body, with
   no receiver, unless the program defines a method of the name. */
static int fx_using_call(FxFrame *f, const pm_node_t *n, int has_recv, const char *name, int argc, sp_RbVal *argv,
                         const FxBlock *blk, sp_RbVal *out) {
  if (has_recv || argc != 1 || blk || name[0] != 'u' || strcmp(name, "using")) return 0;
  sp_RbVal self = f->self;
  FxClass *k = fx_class_value(self);
  int top = fx_main_like(self);
  if (!top && !k) return 0;
  if (k ? fx_find_smethod(k, sp_sym_intern(name)) != NULL : fx_find_method(fx_lookup_class(self), sp_sym_intern(name)) != NULL)
    return 0;
  if (fx_frame_method(f))
    sp_raise_cls("RuntimeError", top ? "main.using is permitted only at toplevel" : "Module#using is not permitted in methods");
  FxClass *m = fx_class_value(argv[0]);
  if (!m || !m->is_module)
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Module)", m ? "Class" : fx_class_of(argv[0])->name));
  FxSource *s = fx_source_of(n);
  /* to the end of the innermost class body around the call, or of the file */
  const uint8_t *to = s->end;
  for (const FxFrame *p = f; p; p = p->parent)
    if (p->bt_scope != FX_TR_METHOD && p->bt_scope != FX_TR_TOP && !p->bt_levels && p->bt_node) { to = p->bt_node->location.end; break; }
  for (int i = 0; i < m->x->nrefines; i++) {
    if (s->nusing == s->using_cap) {
      s->using_cap = s->using_cap ? s->using_cap * 2 : 4;
      s->using = realloc(s->using, sizeof *s->using * (size_t)s->using_cap);
    }
    s->using[s->nusing].r = m->x->refines[i];
    s->using[s->nusing].from = n->location.end;
    s->using[s->nusing].to = to;
    s->nusing++;
    L.nusing++;
    fx_jit_note(NULL, FX_NO_SYM);
  }
  *out = self;
  return 1;
}

/* A call at the node n under an active refinement: the newest active
   refinement of a class of recv that has the method answers it. A send,
   respond_to? or method with a Symbol asks for that name. The record cc of
   the call keeps the answer that no refinement is active at n, until the
   next using. */
static int fx_refined_call(FxCallCache *cc, const pm_node_t *n, sp_RbVal recv, sp_sym sym, int argc,
                           sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  const FxSource *s = fx_source_of(n);
  const char *name = sp_sym_to_s(sym);
  int dyn = argc >= 1 && argv[0].tag == SP_TAG_SYM &&
            (!strcmp(name, "send") || !strcmp(name, "__send__") || !strcmp(name, "public_send") ||
             !strcmp(name, "respond_to?") || !strcmp(name, "method"));
  sp_sym look = dyn ? (sp_sym)argv[0].v.i : sym;
  int active = 0;
  for (int i = s->nusing - 1; i >= 0 && !active; i--)
    active = n->location.start >= s->using[i].from && n->location.start < s->using[i].to;
  if (!active) {
    cc->no_using = L.nusing <= UINT16_MAX ? (uint16_t)L.nusing : 0;
    return 0;
  }
  for (int i = s->nusing - 1; i >= 0; i--) {
    if (n->location.start < s->using[i].from || n->location.start >= s->using[i].to) continue;
    FxClass *r = s->using[i].r;
    FxMethod *m = fx_table_get(&r->methods, look);
    if (!m || !fx_is_a(recv, r->x->refined)) continue;
    if (!dyn) *out = fx_invoke_b(m, recv, argc, argv, blk);
    else if (name[0] == 'r') *out = sp_box_bool(1);
    else if (name[0] == 'm') *out = fx_method_value_make(recv, m, look, NULL, 0);
    else *out = fx_invoke_b(m, recv, argc - 1, argv + 1, blk);
    return 1;
  }
  return 0;
}

/* `self.private`, `self.public` and `self.protected` with no arguments in a
   class body set the default visibility of the scope, as the bare call does */
static int fx_self_vis_call(const pm_call_node_t *c, const FxFrame *f, const char *name, int argc) {
  if (argc != 0 || !PM_NODE_TYPE_P(c->receiver, PM_SELF_NODE) || f->self.tag != SP_TAG_CLASS ||
      (strcmp(name, "private") && strcmp(name, "public") && strcmp(name, "protected")))
    return 0;
  /* not in a method, whose self is a class for a class method: the scope that holds the default is a class
     body, or a block with a scope of its own that is not a method's (Class.new) */
  const FxFrame *vf = f;
  while (vf->parent && !vf->vis_scope) vf = vf->parent;
  return !vf->method || (vf->parent && vf->method == vf->parent->method);
}

/* Whether fx_call answers a call of the name from the frame of the call,
   before the methods: the names of fx_eval_string_call, fx_load_call,
   fx_binding_call and fx_using_call. A call node keeps the answer in its
   record. */
static int fx_call_special(const char *name) {
  static const char *const names[] = { "instance_eval", "class_eval", "module_eval", "send", "__send__", "public_send",
                                       "__dir__", "require_relative", "require", "load", "nesting", "binding", "using" };
  for (size_t i = 0; i < sizeof names / sizeof *names; i++)
    if (!strcmp(name, names[i])) return 1;
  return 0;
}

/* The same for the method m of the program, which keeps the answer: a send of such a name goes to the arms ahead of
   the method. */
static inline int fx_method_special(FxMethod *m) {
  if (SP_UNLIKELY(!m->special)) m->special = fx_call_special(sp_sym_to_s(m->name)) ? 2 : 1;
  return m->special == 2;
}

static int fx_math_call(sp_RbVal recv, sp_sym sym, const char *name, int argc, const sp_RbVal *argv, sp_RbVal *out);

/* Whether the cache cc has the method of the receiver r, as fx_call_cached and fx_call_on_class fill it */
static inline int fx_direct_hit(const FxCallCache *cc, sp_RbVal r) {
  if (cc->cls_id != r.cls_id || cc->gen != fx_lookup_gen) return 0;
  return cc->on_class ? r.tag == SP_TAG_CLASS : fx_is_fx_object(r) && !(fx_nweak && fx_singleton_of(r, 0));
}

/* A call of the method of the program that the cache cc keeps for the class of the receiver r, or of self: no arm of
   fx_call_run ahead of fx_call_cached has an answer for one. Answers 0 for any other call. */
static SP_INLINE int fx_call_kept(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_sym sym, sp_RbVal r,
                                  int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (!cc->m || cc->gen != fx_lookup_gen || cc->special) return 0;
  if (fx_is_fx_object(r)) {
    if (cc->on_class || cc->cls_id != r.cls_id || (fx_nweak && fx_singleton_of(r, 0))) return 0;
  } else if (r.tag == SP_TAG_CLASS) {
    if (!cc->on_class || cc->cls_id != r.cls_id || !c->receiver) return 0;
    const FxClass *k = fx_class_by_id(r.cls_id);
    if (!k || (k->singleton && !k->attached)) return 0;
  } else if (!fx_cache_on_value(cc, sym, r) || !cc->m) {
    return 0;
  }
  const FxMethod *m = cc->m;
  if ((c->receiver && m->vis != FX_VIS_PUBLIC) || m->kind == FX_M_BUILTIN || m->kind == FX_M_DIRECT) return 0;
  *out = m->kind == FX_M_DEF ? fx_invoke_def(m, NULL, fx_bsub_unview(r), argc, argv, NULL, blk) : fx_invoke_b(m, r, argc, argv, blk);
  return 1;
}

/* Whether a call with no receiver on self has no method of the program to run, and no undef that hides the builtin
   one. The cache cc keeps the lookup. */
static int fx_self_builtin(FxCallCache *cc, sp_sym sym, sp_RbVal self) {
  if (self.tag == SP_TAG_CLASS) {
    if (self.cls_id < FX_CLS_BASE || !fx_cache_on_class(cc, sym, self, 1) || cc->m || fx_find_method(fx_lookup_class(self), sym)) return 0;
  } else if (fx_is_fx_object(self) ? !fx_cache_on_object(cc, sym, self, 1) : !fx_cache_on_value(cc, sym, self)) {
    return 0;
  } else if (cc->m || (!fx_is_fx_object(self) && fx_find_method(L.object, sym))) {
    return 0;
  }
  return !fx_undef_hides(self, sym) && !fx_basic_only(self, sp_sym_to_s(sym));
}

static int fx_method_value_run(FxCallCache *cc, sp_sym sym, sp_RbVal recv, int argc, sp_RbVal *argv, const FxBlock *blk,
                               sp_RbVal *out);   /* iter.c */

/* The calls of the program that a builtin method makes, straight from the call node: the block of a Proc
   (call, yield, [], ===), a Method, a block under another self (instance_exec, instance_eval), and block_given?.
   Each one holds back for a method of the program and for an undef. None of them has an entry in a backtrace. */
static int fx_call_block(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_sym sym, const char *name, sp_RbVal recv,
                         int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (!c->receiver) {
    if (sym != fx_ops.blockp || argc || blk || !fx_self_builtin(cc, sym, f->self)) return 0;
    *out = sp_box_bool(f->block != NULL);
    return 1;
  }
  if (recv.tag != SP_TAG_OBJ) return 0;
  if (recv.cls_id == SP_BUILTIN_PROC) {
    if ((sym != fx_ops.call && sym != fx_ops.yield && sym != fx_ops.aref && sym != fx_ops.eqq) || !fx_is_proc(recv) ||
        !fx_cache_on_value(cc, sym, recv) || cc->m || fx_undef_hides(recv, sym)) return 0;
    *out = fx_yield_xb(&((FxProc *)recv.v.p)->b, argc, argv, blk);
    return 1;
  }
  if (recv.cls_id == SP_BUILTIN_METHOD) return fx_method_value_run(cc, sym, recv, argc, argv, blk, out);
  if (!blk || (sym != fx_ops.iexec && sym != fx_ops.ieval) || !fx_is_fx_object(recv) || !fx_cache_on_object(cc, sym, recv, 0) ||
      cc->m || fx_undef_hides(recv, sym)) return 0;
  fx_flagged_kw = NULL;   /* (fx_passes_kept) */
  return fx_eval_block(recv, name, argc, argv, blk, out);
}

static int fx_miss_kind(sp_RbVal r, sp_sym sym, const char *name);   /* responds.c */

/* Whether the cache cc says the kind miss of the name for the object r. */
static SP_INLINE int fx_misses(const FxCallCache *cc, sp_RbVal r, int miss) {
  return cc->miss == miss && cc->gen == fx_lookup_gen && !cc->m && !cc->on_class && cc->cls_id == r.cls_id && fx_is_fx_object(r) &&
         !(fx_nweak && fx_singleton_of(r, 0));
}

/* A call of a name that the object r has no method for, with the hook method_missing of the program. */
static int fx_call_missing(const pm_call_node_t *c, const FxCallCache *cc, sp_RbVal r, sp_sym sym, int argc, sp_RbVal *argv,
                           const FxBlock *blk, sp_RbVal *out) {
  if (!fx_misses(cc, r, FX_CM_MISSING)) return 0;
  FxMethod *m = fx_find_method(fx_lookup_class(r), fx_ops.missing);
  if (!m) return 0;
  const int vcall = PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_VARIABLE_CALL);
  *out = fx_run_missing(m, r, sym, argc, argv, blk, vcall ? FX_MISS_VCALL : FX_MISS_METHOD);
  return 1;
}

static sp_RbVal fx_call_kernel(FxFrame *f, const char *name, sp_sym s, int why, int argc, sp_RbVal *argv, const FxBlock *blk);

/* A call with no receiver that no arm of fx_call_run answered. */
static sp_RbVal fx_call_bare(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_sym sym, const char *name,
                             int argc, sp_RbVal *argv, const FxBlock *blk) {
  const int vcall = PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_VARIABLE_CALL);
  if (fx_misses(cc, f->self, FX_CM_KERNEL))
    return fx_call_kernel(f, name, sym, vcall ? FX_MISS_VCALL : FX_MISS_METHOD, argc, argv, blk);
  L.vcall = vcall;
  return fx_call_self(f, name, argc, argv, blk);
}

/* The call of the node c, once the receiver, the arguments and the block
   are there: the arms of a call in their order. tried_fast is set when
   fx_fast_call turned the call away already. */
static sp_RbVal fx_call_run(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_sym sym, const char *name,
                            sp_RbVal recv, int argc, sp_RbVal *argv, const void *kw, const FxBlock *blk, int tried_fast) {
  sp_RbVal v;
  if (SP_UNLIKELY(!fx_ops.ready)) fx_ops_init();
  if (fx_is_own_block(recv)) {
    FxFrame *h = fx_block_param_frame(f, c->receiver);
    if ((!L.nusing || cc->no_using == L.nusing) && fx_cache_on_value(cc, sym, recv) && !cc->m && !fx_undef_hides(recv, sym))
      return fx_yield_xb(h->block, argc, argv, blk);
    recv = fx_block_param_real(h);
  }
  const sp_RbVal r = c->receiver ? recv : f->self;
  /* a call on self in a method of a builtin value is a call of that value: its own methods come ahead of Kernel's */
  const int own = !c->receiver && !blk && !kw && !cc->special && r.tag != SP_TAG_CLASS && !fx_is_fx_object(r);
  /* require_relative and __dir__ answer from the file of the call, unless
     the program defines its own */
  if (L.nusing && cc->no_using != L.nusing &&
      fx_refined_call(cc, (const pm_node_t *)c, r, sym, argc, argv, blk, &v)) {
  } else if (fx_call_kept(f, c, cc, sym, r, argc, argv, blk, &v)) {
  } else if (cc->m && cc->m->kind == FX_M_DIRECT && !cc->special && (!L.nusing || cc->no_using == L.nusing) &&
             fx_direct_hit(cc, r) && fx_direct_run(cc->m, f, r, argc, argv, blk, c->receiver != NULL, &v)) {
  } else if (fx_call_block(f, c, cc, sym, name, recv, argc, argv, blk, &v)) {
  } else if (fx_call_missing(c, cc, r, sym, argc, argv, blk, &v)) {
  } else if (own && !tried_fast && fx_fast_call(r, sym, argc, argv, &v)) {
  } else if (!tried_fast && c->receiver && !blk && !kw && fx_fast_call(recv, sym, argc, argv, &v)) {
  } else if (blk && !tried_fast && !kw && c->receiver && fx_kept_call(recv, sym, argc, argv, blk, 1, &v)) {
  } else if (argc == 1 && !blk && !kw && c->receiver && recv.tag != SP_TAG_CLASS &&
             (sym == fx_ops.isap || sym == fx_ops.kindp || sym == fx_ops.respondp) &&
             fx_call_cached(f, c, cc, sym, recv, argc, argv, blk, &v)) {
  } else if (recv.tag == SP_TAG_CLASS && !blk && !kw && c->receiver && fx_math_call(recv, sym, name, argc, argv, &v)) {
  } else if (cc->special && !blk && !kw && fx_eval_string_call(f, r, sym, argc, argv, &v)) {
  } else if (cc->special && (!c->receiver || fx_is_kernel(recv)) && !blk &&
             fx_load_call((const pm_node_t *)c, f->self, c->receiver != NULL, name, argc, argv, &v)) {
  } else if (cc->special && fx_binding_call(f, (const pm_node_t *)c, c->receiver != NULL, recv, name, argc, blk, &v)) {
  } else if (c->receiver && !blk && recv.tag == SP_TAG_CLASS && fx_is_kernel(recv) &&
             !fx_find_smethod(fx_class_value(recv), sym) && fx_kernel_frame_call(f, name, argc, argv, &v)) {
  } else if (cc->special && fx_using_call(f, (const pm_node_t *)c, c->receiver != NULL, name, argc, argv, blk, &v)) {
  } else if (fx_call_cached(f, c, cc, sym, recv, argc, argv, blk, &v)) {
  } else {
    /* (the second call that comes here with the answer of the lookup asks for the kind) */
    if (cc->miss <= FX_CM_SEEN && fx_misses(cc, r, cc->miss))
      cc->miss = cc->miss == FX_CM_NEW ? FX_CM_SEEN : fx_miss_kind(r, sym, name);
    /* a receiver other than `self.` sees the public methods, and the
       protected ones of a class of self */
    if (!c->receiver) return fx_call_bare(f, c, cc, sym, name, argc, argv, blk);
    L.vcall = PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_VARIABLE_CALL);
    if (fx_self_vis_call(c, f, name, argc)) v = fx_call_self(f, name, argc, argv, blk);
    else v = fx_send_v(recv, name, argc, argv, blk, !PM_NODE_TYPE_P(c->receiver, PM_SELF_NODE), &f->self);
  }
  return v;
}

static FX_TP_COLD sp_RbVal fx_tp_call(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_sym sym, const char *name, sp_RbVal recv,
                           int argc, sp_RbVal *argv, const void *kw, const FxBlock *blk);   /* trace.c */

/* fx_call_run, with the events of a TracePoint around it. */
static inline sp_RbVal fx_call_dispatch(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_sym sym, const char *name,
                                        sp_RbVal recv, int argc, sp_RbVal *argv, const void *kw, const FxBlock *blk,
                                        int tried_fast) {
  if (SP_UNLIKELY(fx_tp_on & (FX_TP_C_CALL | FX_TP_C_RETURN))) {
    if (fx_is_own_block(recv)) recv = fx_block_param_real(fx_block_param_frame(f, c->receiver));
    return fx_tp_call(f, c, cc, sym, name, recv, argc, argv, kw, blk);
  }
  return fx_call_run(f, c, cc, sym, name, recv, argc, argv, kw, blk, tried_fast);
}

/* The def or the body of define_method that a call with keywords runs: the method that fx_call_cached would take, or
   the initialize of a plain `new` of a class, which *made then names. NULL for any other call. argc counts the
   keywords as one Hash. */
static const FxMethod *fx_call_def(const FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_sym sym, sp_RbVal r,
                                   int argc, FxClass **made) {
  if (SP_UNLIKELY(fx_tp_on) || cc->special || SP_UNLIKELY(L.nusing && cc->no_using != L.nusing)) return NULL;
  if (r.tag == SP_TAG_CLASS) {
    FxClass *k = r.cls_id >= FX_CLS_BASE ? fx_cache_on_class(cc, sym, r, !c->receiver) : NULL;
    if (!k) return NULL;
    if (!cc->m) {
      if (sym != fx_ops.newm || !fx_new_ready(k, argc)) return NULL;
      *made = k;
      return k->new_init && k->new_init->kind == FX_M_DEF ? k->new_init : NULL;
    }
    if (!c->receiver && cc->m->owner == fx_builtin("Module")) return NULL;
  } else if (fx_is_fx_object(r) ? !fx_cache_on_object(cc, sym, r, !c->receiver) : !c->receiver || !fx_cache_on_value(cc, sym, r)) {
    return NULL;
  }
  const FxMethod *m = cc->m;
  if (!m || (m->kind != FX_M_DEF && m->kind != FX_M_PROC)) return NULL;
  return c->receiver && fx_vis_denied(m, !PM_NODE_TYPE_P(c->receiver, PM_SELF_NODE), &f->self) ? NULL : m;
}

/* The same for a send whose first argument is name, as fx_object_fast finds it, once fx_call_def has no answer. */
static SP_NOINLINE const FxMethod *fx_call_sent(FxCallCache *cc, sp_sym sym, sp_RbVal r, sp_RbVal name) {
  if (name.tag != SP_TAG_SYM || (sym != fx_ops.send && sym != fx_ops.usend && sym != fx_ops.psend) || SP_UNLIKELY(fx_tp_on) ||
      SP_UNLIKELY(L.nusing && cc->no_using != L.nusing) || !fx_is_fx_object(r) || !fx_cache_on_object(cc, sym, r, 0) ||
      (cc->m && cc->m->kind != FX_M_DIRECT)) return NULL;
  const FxClass *k = fx_class_by_id(r.cls_id);
  if (k->qkind != 1 || k->native || fx_record_of(k) || fx_undef_in(k, sym, 0) || !fx_is_a(r, L.object)) return NULL;
  FxMethod *m = fx_find_method(k, (sp_sym)name.v.i);
  return m && (m->kind == FX_M_DEF || m->kind == FX_M_PROC) && (sym != fx_ops.psend || m->vis == FX_VIS_PUBLIC) &&
         m->name == (sp_sym)name.v.i && !fx_method_special(m) ? m : NULL;
}

/* The block that call, .(), yield, [] or === of a Proc runs, as fx_call_block and fx_call_run find it, or NULL. */
static SP_NOINLINE const FxBlock *fx_call_proc(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_sym sym, sp_RbVal r) {
  if (!c->receiver || r.tag != SP_TAG_OBJ || r.cls_id != SP_BUILTIN_PROC || SP_UNLIKELY(fx_tp_on) ||
      SP_UNLIKELY(L.nusing && cc->no_using != L.nusing) ||
      (sym != fx_ops.call && sym != fx_ops.yield && sym != fx_ops.aref && sym != fx_ops.eqq)) return NULL;
  const int own = fx_is_own_block(r);
  if ((!own && !fx_is_proc(r)) || !fx_cache_on_value(cc, sym, r) || cc->m || fx_undef_hides(r, sym)) return NULL;
  return own ? fx_block_param_frame(f, c->receiver)->block : &((const FxProc *)r.v.p)->b;
}

static inline const FxShape *fx_method_shape(const FxMethod *m) {
  if (m->kind == FX_M_PROC) return fx_block_shape(&((const FxProc *)m->proc)->b);
  const pm_def_node_t *d = fx_def_node(m->def);
  return d->parameters ? fx_shape_of(d->parameters, &d->locals) : NULL;
}

/* The call c with the arguments s[1..argc] and the keywords ka after them. A def or a block that takes these names
   gets the values in its slots; for any other callee they become the Hash of the general path. */
static SP_INLINE sp_RbVal fx_call_flat(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_RbVal *s, int argc, FxKwArgs *ka, const FxBlock *blk) {
  const sp_sym sym = fx_sym(c->name);
  if (!c->receiver) s[0] = sp_box_nil();
  L.kwhash = NULL;
  fx_flagged_kw = NULL;
  f->at = (const pm_node_t *)c;
  sp_RbVal self = c->receiver ? s[0] : f->self;
  FxClass *made = NULL;
  const FxMethod *m = fx_call_def(f, c, cc, sym, self, argc + 1, &made);
  if (m && fx_is_own_block(self)) self = s[0] = fx_block_param_real(fx_block_param_frame(f, c->receiver));
  const int sent = !m && argc && (m = fx_call_sent(cc, sym, self, s[1])) != NULL;   /* (the name is no argument then) */
  const FxBlock *b = m ? NULL : fx_call_proc(f, c, cc, sym, self);
  const FxShape *sh = m ? fx_method_shape(m) : b ? fx_block_shape(b) : NULL;
  ka->map = sh ? fx_kw_map(ka, sh) : NULL;
  sp_RbVal v;
  if (!ka->map) {
    s[1 + argc] = fx_kw_box(ka);
    L.kwhash = s[++argc].v.p;
    v = fx_call_dispatch(f, c, cc, sym, sp_sym_to_s(sym), s[0], argc, s + 1, L.kwhash, blk, 0);
  } else if (made) {
    SP_GC_SAVE();
    v = fx_new_alloc(made);
    _sp_gc_root_push((void **)((uintptr_t)&v | (uintptr_t)1));
    fx_invoke_def(m, NULL, v, argc, s + 1, ka, blk);
  } else if (b) {
    v = fx_yield_as(b, argc, s + 1, 1, &(FxAs){ .blk = blk, .ka = ka });
  } else {
    v = (m->kind == FX_M_DEF ? fx_invoke_def : fx_invoke_proc)(m, NULL, fx_bsub_unview(self), argc - sent, s + 1 + sent, ka, blk);
  }
  L.kwhash = NULL;
  return v;
}

/* A call whose last argument is plain keywords (FxCallCache.kwf). s has the receiver, the arguments before them and
   the value of each, all rooted. */
static SP_NOINLINE sp_RbVal fx_call_kw(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_RbVal *s, sp_RbVal *bv) {
  SP_GC_SAVE();
  const pm_node_list_t *args = &c->arguments->arguments;
  const int argc = (int)args->size - 1;
  FxKwArgs ka = { .lit = (const pm_keyword_hash_node_t *)args->nodes[argc], .rec = fx_kw_rec(args->nodes[argc]), .v = s + 1 + argc };
  ka.n = (int)ka.lit->elements.size;
  if (!c->block) return fx_call_flat(f, c, cc, s, argc, &ka, NULL);
  FxBlock lit;
  sp_RbVal holder = sp_box_nil();
  SP_GC_ROOT_RBVAL(holder);
  const uint64_t outer = f->call;
  const FxBlock *blk = bv ? fx_block_of(f, c->block, *bv, &lit, bv) : fx_make_block(f, c->block, &lit, &holder);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  return fx_catch_break(f, outer, &lit, fx_call_flat(f, c, cc, s, argc, &ka, blk));
}

/* A call whose record says lean: the receiver and the arguments go into
   one root frame, and no block, keyword Hash or break is there to care
   for. The same as fx_call_full for such a node. have is how many of the
   receiver and the first argument the caller evaluated already: they are
   r0 and a0. */
static SP_NOINLINE sp_RbVal fx_call_lean(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, int have, sp_RbVal r0,
                                         sp_RbVal a0) {
  SP_GC_SAVE();
  const sp_sym sym = fx_sym(c->name);
  const int argc = c->arguments ? (int)c->arguments->arguments.size : 0;
  /* slot 0 is the receiver, and the arguments follow (FX_FRAME has the layout) */
  sp_RbVal buf[FX_LEAN_ARGS + 2];
  sp_RbVal *slots = &buf[1];
  sp_gc_frame_hdr *hdr = (sp_gc_frame_hdr *)((char *)slots - sizeof(sp_gc_frame_hdr));
  hdr->nv = argc + 1;
  hdr->np = 0;
  fx_fill_nil(slots, slots + argc + 1);
  if (have) slots[0] = r0;
  if (have > 1) slots[1] = a0;
  SP_GC_ROOT_FRAME(*hdr);
  if (c->receiver && !have) {
    slots[0] = fx_eval(f, c->receiver);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  }
  sp_RbVal *argv = slots + 1;
  for (int i = have > 1; i < argc; i++) {
    argv[i] = fx_eval(f, c->arguments->arguments.nodes[i]);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  }
  L.kwhash = NULL;
  f->at = (const pm_node_t *)c;   /* the line of this frame in a backtrace */
  sp_RbVal v;
  int tried = 0;
  /* the method of the program that the cache of the node keeps, as
     fx_call_cached finds it: no arm before that one takes such a call */
  const sp_RbVal self = c->receiver ? slots[0] : f->self;
  if (cc->gen == fx_lookup_gen && cc->m && cc->m->kind == FX_M_DEF && !cc->on_class && fx_is_fx_object(self) &&
      cc->cls_id == self.cls_id && (!c->receiver || cc->m->vis == FX_VIS_PUBLIC) && SP_LIKELY(!fx_tp_on) &&
      !(fx_nweak && fx_singleton_of(self, 0)) && SP_LIKELY(!L.nusing || cc->no_using == L.nusing))
    v = fx_invoke_b(cc->m, self, argc, argv, NULL);
  else
  if (SP_UNLIKELY(L.nusing && cc->no_using != L.nusing) || !c->receiver ||
      SP_UNLIKELY(fx_tp_on & (FX_TP_C_CALL | FX_TP_C_RETURN)) ||
      !(tried = 1, fx_fast_call(slots[0], sym, argc, argv, &v)))
    v = fx_call_dispatch(f, c, cc, sym, sp_sym_to_s(sym), slots[0], argc, argv, NULL, NULL, tried);
  L.kwhash = NULL;
  /* `obj.x = v` answers v, whatever x= returns */
  if (c->receiver && PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_ATTRIBUTE_WRITE) && argc > 0)
    return argv[argc - 1];
  return v;
}

static SP_NOINLINE void fx_call_prep(const pm_call_node_t *c, FxCallCache *cc) {
  const sp_sym sym = fx_sym(c->name);
  const char *name = sp_sym_to_s(sym);
  cc->dyn = (uint8_t)fx_args_dynamic(c->arguments);
  cc->fwd = (uint8_t)fx_has_forwarding(c->arguments);
  cc->special = (uint8_t)fx_call_special(name);
  const size_t nargs = c->arguments ? c->arguments->arguments.size : 0;
  cc->lean = !cc->dyn && !cc->fwd && !cc->special && !c->block && nargs <= FX_LEAN_ARGS &&
             !(nargs && PM_NODE_TYPE_P(c->arguments->arguments.nodes[nargs - 1], PM_KEYWORD_HASH_NODE)) &&
             !PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_SAFE_NAVIGATION);
  const int op = cc->lean && c->receiver && nargs == 1 ? fx_op_code(sym) : FX_OP_OTHER;
  cc->read = cc->lean && c->receiver && nargs == 0;
  cc->op = (uint8_t)(op == FX_OP_OTHER ? FX_OP_NONE : op);
  cc->kwf = nargs && !cc->dyn && !cc->fwd && PM_NODE_TYPE_P(c->arguments->arguments.nodes[nargs - 1], PM_KEYWORD_HASH_NODE) &&
            !PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_ATTRIBUTE_WRITE) &&
            fx_kw_flat((const pm_keyword_hash_node_t *)c->arguments->arguments.nodes[nargs - 1]);
  cc->ready = 1;
}

/* The arguments of a call with plain keywords, then fx_call_kw. */
static sp_RbVal fx_call_kw_args(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_RbVal recv) {
  const pm_node_list_t *args = &c->arguments->arguments;
  const int npos = (int)args->size - 1;
  const pm_keyword_hash_node_t *k = (const pm_keyword_hash_node_t *)args->nodes[npos];
  const int n = 1 + npos + (int)k->elements.size;
  SP_GC_SAVE();
  sp_RbVal buf[n + 1], *s = &buf[1];   /* (FX_FRAME has the layout) */
  sp_gc_frame_hdr *hdr = (sp_gc_frame_hdr *)((char *)s - sizeof(sp_gc_frame_hdr));
  hdr->nv = n;
  hdr->np = 0;
  s[0] = recv;
  for (int i = 1; i < n; i++) s[i] = sp_box_nil();
  SP_GC_ROOT_FRAME(*hdr);
  for (int i = 1; i < n; i++) {
    s[i] = fx_eval(f, i <= npos ? args->nodes[i - 1] : fx_kw_value(k, i - 1 - npos));
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  }
  return fx_call_kw(f, c, cc, s, NULL);
}

/* A call with a splat, `...` or a `**h`. vals: the values of the arguments when the caller has them, else NULL (fx_gather),
   and bv that of the expression of a block `&expr`. */
static SP_NOINLINE sp_RbVal fx_call_gather(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_RbVal recv,
                                           const sp_RbVal *vals, sp_RbVal *bv) {
  SP_GC_SAVE();
  FX_GATHER(g, recv);
  if (!fx_gather(f, c->arguments, &g, vals)) return sp_box_nil();
  FxBlock lit;
  sp_RbVal holder = sp_box_nil();
  SP_GC_ROOT_RBVAL(holder);
  const uint64_t outer = f->call;
  const FxBlock *blk = !c->block && cc->fwd ? fx_method_frame(f)->block
                       : bv                 ? fx_block_of(f, c->block, *bv, &lit, bv)
                                            : fx_make_block(f, c->block, &lit, &holder);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  sp_RbVal v;
  if (g.nkw) {
    FxKwArgs ka = fx_gather_kwargs(&g);
    v = fx_call_flat(f, c, cc, g.s, g.argc, &ka, blk);
  } else {
    const sp_sym sym = fx_sym(c->name);
    const sp_RbVal self = c->receiver ? recv : f->self;
    FxClass *made = NULL;
    const FxMethod *m = g.kw || (self.tag != SP_TAG_CLASS && !fx_is_fx_object(self)) ? NULL : fx_call_def(f, c, cc, sym, self, g.argc, &made);
    L.kwhash = g.kw;
    fx_flagged_kw = g.flagged;
    f->at = (const pm_node_t *)c;
    if (!m || m->kind != FX_M_DEF) {
      v = fx_call_dispatch(f, c, cc, sym, sp_sym_to_s(sym), recv, g.argc, g.v, g.kw, blk, 0);
    } else if (made) {
      v = fx_new_alloc(made);
      _sp_gc_root_push((void **)((uintptr_t)&v | (uintptr_t)1));
      fx_invoke_def(m, NULL, v, g.argc, g.v, NULL, blk);
    } else {
      v = fx_invoke_def(m, NULL, self, g.argc, g.v, NULL, blk);
    }
    L.kwhash = NULL;
  }
  v = fx_catch_break(f, outer, &lit, v);
  /* `obj[*i] = v` answers v */
  if (c->receiver && PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_ATTRIBUTE_WRITE) && g.argc > 0) return g.v[g.argc - 1];
  return v;
}

static SP_NOINLINE sp_RbVal fx_call_full(FxFrame *f, const pm_call_node_t *c) {
  SP_GC_SAVE();
  const sp_sym sym = fx_sym(c->name);
  const char *name = sp_sym_to_s(sym);
  FxCallCache *cc = &fx_side((const pm_node_t *)c)->call;
  if (!cc->ready) fx_call_prep(c, cc);
  sp_RbVal recv = sp_box_nil();
  SP_GC_ROOT_RBVAL(recv);
  if (c->receiver) {
    recv = fx_eval(f, c->receiver);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_SAFE_NAVIGATION) && recv.tag == SP_TAG_NIL)
      return recv;
  }
  if (cc->kwf) return fx_call_kw_args(f, c, cc, recv);
  if (cc->dyn) return fx_call_gather(f, c, cc, recv, NULL, NULL);
  FX_ARGS(f, c->arguments, argc, argv, kw, ok);
  if (!ok) return sp_box_nil();
  FxBlock lit;
  sp_RbVal holder = sp_box_nil();
  SP_GC_ROOT_RBVAL(holder);
  uint64_t outer = f->call;
  const FxBlock *blk = fx_make_block(f, c->block, &lit, &holder);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  /* the callee's binder takes the keyword Hash; a builtin leaves it, so
     it is cleared after the call, before its address can be reused */
  L.kwhash = kw;
  fx_flagged_kw = NULL;
  f->at = (const pm_node_t *)c;   /* the line of this frame in a backtrace */
  sp_RbVal v = fx_call_dispatch(f, c, cc, sym, name, recv, argc, argv, kw, blk, 0);
  L.kwhash = NULL;
  v = fx_catch_break(f, outer, &lit, v);
  if (!c->receiver) return v;
  /* `obj.x = v` answers v, whatever x= returns */
  if (PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_ATTRIBUTE_WRITE) && argc > 0) return argv[argc - 1];
  return v;
}

/* Whether the evaluation of n allocates nothing and runs no code, so that a
   value beside it needs no root. */
static inline int fx_eval_plain(const pm_node_t *n) {
  return PM_NODE_TYPE_P(n, PM_LOCAL_VARIABLE_READ_NODE) ||
         (PM_NODE_TYPE_P(n, PM_INTEGER_NODE) && !((const pm_integer_node_t *)n)->value.values);
}

/* A lean call of an operator. Two numbers, and an Array with an Integer,
   need no root frame: fx_call_lean takes every other call, with the values
   that are there. */
static SP_NOINLINE sp_RbVal fx_call_op(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc) {
  const pm_node_t *arg = c->arguments->arguments.nodes[0];
  sp_RbVal r = fx_eval_leaf(f, c->receiver), a, v;
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (r.tag != SP_TAG_INT && r.tag != SP_TAG_FLT && !fx_eval_plain(arg)) {
    if (cc->op != FX_OP_AREF || !fx_plain_array(r)) return fx_call_lean(f, c, cc, 1, r, r);
    SP_GC_ROOT_RBVAL(r);
    a = fx_eval(f, arg);
  } else {
    a = fx_eval_leaf(f, arg);
  }
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (SP_LIKELY((!L.nusing || cc->no_using == L.nusing) && !(fx_tp_on & (FX_TP_C_CALL | FX_TP_C_RETURN)))) {
    if (cc->op == FX_OP_AREF) {
      if (a.tag == SP_TAG_INT && fx_plain_array(r)) return sp_PolyArray_get((sp_PolyArray *)r.v.p, a.v.i);
    } else if (fx_num_op(cc->op, r, a, &v)) {
      f->at = (const pm_node_t *)c;
      return v;
    }
  }
  return fx_call_lean(f, c, cc, 2, r, a);
}

/* A lean call with a receiver and no argument. The public attr_reader that
   the cache of the node keeps for the class of the receiver, as
   fx_call_cached fills it, is the read of an ivar and needs no root frame:
   fx_call_lean takes every other call. */
static SP_NOINLINE sp_RbVal fx_call_read(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc) {
  const sp_RbVal r = fx_eval(f, c->receiver);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (cc->gen == fx_lookup_gen && cc->m && cc->m->kind == FX_M_READER && cc->m->vis == FX_VIS_PUBLIC && !cc->on_class &&
      fx_is_fx_object(r) && cc->cls_id == r.cls_id && !(fx_nweak && fx_singleton_of(r, 0)) &&
      (!L.nusing || cc->no_using == L.nusing) && SP_LIKELY(!(fx_tp_on & (FX_TP_C_CALL | FX_TP_C_RETURN)))) {
    L.kwhash = NULL;
    f->at = (const pm_node_t *)c;
    return fx_ivar_get_c(fx_bsub_unview(r), cc->m->ivar, &cc->m->ic);
  }
  return fx_call_lean(f, c, cc, 1, r, r);
}

static sp_RbVal fx_call(FxFrame *f, const pm_call_node_t *c) {
  FxCallCache *cc = &fx_side((const pm_node_t *)c)->call;
  if (cc->read) return fx_call_read(f, c, cc);
  if (cc->op) return fx_call_op(f, c, cc);
  if (SP_LIKELY(cc->lean)) return fx_call_lean(f, c, cc, 0, sp_box_nil(), sp_box_nil());
  return fx_call_full(f, c);
}

static sp_RbVal fx_loop(const FxBlock *blk);   /* the exceptions section */
static sp_RbVal fx_catch(int argc, sp_RbVal *argv, const FxBlock *blk);

/* The hook of at_exit: the runtime keeps a Proc of its own in its table of
   hooks (sp_at_exit_push), whose fn yields to the block of the Proc of
   Fluxpinel (cap). A jump out of the hook ends there. A hook that raises
   leaves its frames, which are gone for the next one (fx_frames_drop). */
static sp_int fx_at_exit_fn(void *cap, sp_int argc, sp_int *args) {
  (void)argc;
  (void)args;
  FxFrameStack *s = fx_fs();
  while (s->depth && !s->fr[s->depth - 1].serial) s->depth--;
  fx_yield(&((FxProc *)cap)->b, 0, NULL);
  L.ctl = FX_CTL_NONE;
  return 0;
}

/* END { }: the block is a hook of at_exit, over the scope where the
   statement runs. The statement registers it once, whatever times it runs
   (in a loop, in a method called twice). */
static sp_RbVal fx_end_block(FxFrame *f, const pm_node_t *n) {
  static const pm_node_t **seen;
  static int nseen, cap;
  for (int i = 0; i < nseen; i++)
    if (seen[i] == n) return sp_box_nil();
  if (nseen == cap) {
    cap = cap ? cap * 2 : 8;
    seen = realloc(seen, sizeof *seen * (size_t)cap);
  }
  seen[nseen++] = n;
  FxBlock b = { .node = n, .home = f, .serial = f->serial, .fs = f->fs, .depth = f->depth, .re_home = sp_re_home() };
  sp_RbVal pv = fx_block_proc(&b);
  SP_GC_ROOT_RBVAL(pv);
  sp_Proc *h = sp_proc_new((void *)fx_at_exit_fn, pv.v.p, sp_bm_cap_scan);
  sp_at_exit_push(h);
  return sp_box_nil();
}

/* The hook of trap: as at_exit, a Proc of the runtime whose fn yields to the
   block of the Proc of Fluxpinel (cap), with the number of the signal. The
   runtime runs it on its trap thread once the program has a thread, which
   is no thread of the walker: the yield takes the walker lock as an entry
   from the runtime does (FX_HOOKED), and the frame stack of the trap thread
   is made at its first frame (fx_fs). Main runs it at its own poll with the
   lock given up (fx_poll), and takes it back the same way. */
static sp_int fx_trap_fn(void *cap, sp_int argc, sp_int *args) {
  sp_RbVal no = sp_box_int(argc ? args[0] : 0);
  FX_HOOKED(fx_yield(&((FxProc *)cap)->b, 1, &no));
  L.ctl = FX_CTL_NONE;
  return 0;
}

#ifdef SP_THREADS
/* SIGINT and SIGTERM with no trap, where the raise does not reach the main
   thread. The standalone command raises in the OS thread that gets the
   signal, or records it for the next poll (main.c). With a second thread the
   main thread can wait where neither holds (TCPServer#accept beside a thread
   that sleeps). A host build hands the raise to the main thread through the
   trap thread of the runtime, and main does not take it inside a long C call
   (a File#flock, the digits of a large Integer) or while another thread holds
   the walker lock in one. The program did not end.

   A watch ends it: an OS thread that is no thread of the runtime. The handler
   tells it of the signal. It looks at the program FX_SIG_WATCH_TICKS times in
   FX_SIG_WATCH_SEC, and when the raise waited each time, it ends the process
   with the default of the system. A raise in that time is the one of CRuby,
   and the watch does nothing. It also does nothing while the program holds
   the signal back: set_backtrace runs (fx_bt_raise), the block of a trap
   runs, or a Thread.handle_interrupt mask is on.

   The first Thread.new starts the watch of the standalone command, whose trap
   thread could give the raise to the main thread, but a thread that waits for
   signals stops the deadlock check of Thread#join. The watch of a host build
   starts with Fluxpinel, since its kernel can compute with no poll, and again
   in the child of a fork. */
#define FX_SIG_WATCH_SEC 1
#define FX_SIG_WATCH_TICKS 20
static int fx_sig_watch_pipe[2] = { -1, -1 };
static pid_t fx_sig_watch_owner;   /* the process of the watch: the child of a fork has none */
enum { FX_SIG_REACHED, FX_SIG_WAITS, FX_SIG_HELD };

static void fx_sig_watch_tell(int no) {
  if (fx_sig_watch_owner != getpid()) return;
  int e = errno;
  char b = (char)no;
  ssize_t w = write(fx_sig_watch_pipe[1], &b, 1);
  (void)w;
  errno = e;
}

#ifdef FX_KERNEL
extern int sp_sig_dflt_waits(int no);         /* lib/sp_cold.c */
extern int sp_sig_trap_runs(void);
extern int sp_sched_unreached(int ending);    /* lib/sp_sched.c */
static volatile int fx_sig_told;   /* the last signal the watch was told of */
static volatile int fx_sig_ending;
static volatile unsigned fx_sig_tells;   /* how many times it was told, */
static unsigned fx_sig_heard;            /* and how many of them it has read */

static int fx_sig_state(int no) {
  static unsigned turns;
  if (SP_ATOMIC_LOAD(&sp_sig_hold, __ATOMIC_SEQ_CST)) return FX_SIG_HELD;
  /* a second signal ends a program whose trap block does not end */
  if (sp_sig_trap_runs() && fx_sig_tells == fx_sig_heard) return FX_SIG_HELD;
  if (sp_sig_dflt_waits(no)) return FX_SIG_WAITS;
  int u = sp_sched_unreached(fx_sig_ending);
  if (u) return u == 1 ? FX_SIG_WAITS : FX_SIG_HELD;
  /* main has the raise and waits for the walker lock: a lock that goes from
     thread to thread comes to main */
  if (!SP_ATOMIC_LOAD(&fx_lock_main_waits, __ATOMIC_ACQUIRE)) return FX_SIG_REACHED;
  unsigned was = turns;
  turns = SP_ATOMIC_LOAD(&fx_lock_turns, __ATOMIC_ACQUIRE);
  return turns == was ? FX_SIG_WAITS : FX_SIG_HELD;
}
#else
static int fx_sig_state(int no) {
  if (!sp_sig_default_pending[no == SIGTERM]) return FX_SIG_REACHED;
  return SP_ATOMIC_LOAD(&sp_sig_hold, __ATOMIC_SEQ_CST) ? FX_SIG_HELD : FX_SIG_WAITS;
}
#endif

static void *fx_sig_watch_body(void *arg) {
  (void)arg;
  sp_thread_tables_release();
  for (;;) {
    char b;
    ssize_t n = read(fx_sig_watch_pipe[0], &b, 1);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return NULL;
#ifdef FX_KERNEL
    fx_sig_heard++;
#endif
    int no = (unsigned char)b, waits = 0, reached = 0;
    /* (a raise on its way is in no place for a moment, so one look that
       finds none does not end the watch of this signal) */
    while (waits < FX_SIG_WATCH_TICKS && reached < FX_SIG_WATCH_TICKS) {
      struct timespec ts = { 0, FX_SIG_WATCH_SEC * 1000000000L / FX_SIG_WATCH_TICKS };
      while (nanosleep(&ts, &ts) < 0 && errno == EINTR) {}
      int st = fx_sig_state(no);
      waits = st == FX_SIG_WAITS ? waits + 1 : 0;
      reached = st == FX_SIG_REACHED ? reached + 1 : 0;
    }
    if (!waits) continue;
    signal(no, SIG_DFL);
    kill(getpid(), no);
  }
}

/* Starts the watch once for each process; 0 when there is none. */
static int fx_sig_watch_start(void) {
  if (fx_sig_watch_owner == getpid()) return 1;
  /* (the pipe of a child is the one of its parent) */
  if (fx_sig_watch_owner) { close(fx_sig_watch_pipe[0]); close(fx_sig_watch_pipe[1]); }
  fx_sig_watch_owner = 0;
  if (pipe(fx_sig_watch_pipe) != 0) return 0;
  for (int e = 0; e < 2; e++) {
    /* out of the way of a program that names low descriptors (spawn with 3 => io) */
    int up = fcntl(fx_sig_watch_pipe[e], F_DUPFD_CLOEXEC, 100);
    if (up >= 0) { close(fx_sig_watch_pipe[e]); fx_sig_watch_pipe[e] = up; }
    else fcntl(fx_sig_watch_pipe[e], F_SETFD, FD_CLOEXEC);
  }
  fcntl(fx_sig_watch_pipe[1], F_SETFL, O_NONBLOCK);
  fx_sig_watch_owner = getpid();
  /* the watch gets no signal: each one goes to a thread of the program */
  sigset_t all, old;
  sigfillset(&all);
  pthread_sigmask(SIG_BLOCK, &all, &old);
  pthread_t th;
  int made = pthread_create(&th, NULL, fx_sig_watch_body, NULL) == 0;
  pthread_sigmask(SIG_SETMASK, &old, NULL);
  if (made) pthread_detach(th);
  return made;
}

#ifdef FX_KERNEL
static void fx_sig_told_host(int no) {
  fx_sig_told = no;
  SP_ATOMIC_FETCH_ADD(&fx_sig_tells, 1, __ATOMIC_RELAXED);
  fx_sig_watch_tell(no);
}

/* The end of the process. An at_exit block that ends by a SignalException
   decides the end of the program, as in CRuby, by its signal and not by a
   status. (One that main raised has ended the process before this.) */
static void *fx_sig_end_parent;   /* what ended the parent of a fork, at the fork */
static void fx_sig_exit(void) {
  sp_Exception *e = (sp_Exception *)sp_at_exit_errinfo;
  if (e && e != fx_sig_end_parent) sp_exc_resignal(sp_exc_signal_of(e->cls_name, e->msg, e));
}

static int fx_sig_owns_fd(int fd) {
  return fx_sig_watch_owner && (fd == fx_sig_watch_pipe[0] || fd == fx_sig_watch_pipe[1]);
}

static void fx_sig_fork_child(void) {
  fx_sig_told = 0;
  fx_sig_tells = fx_sig_heard = 0;
  fx_sig_end_parent = sp_at_exit_errinfo;
  fx_sig_watch_start();
}

/* The end of the program kills the other threads and waits for them. After a
   signal, the watch looks at that wait too: a thread in a long C call does
   not take its kill. */
static void (*fx_exc_kill_threads)(void);
static void fx_sig_end_begin(void) {
  fx_sig_ending = 1;
  if (fx_sig_told) fx_sig_told_host(fx_sig_told);
}
static void fx_sig_kill_threads(void) {
  fx_sig_end_begin();
  if (fx_exc_kill_threads) fx_exc_kill_threads();
}

/* The threaded default of the runtime, with the watch. A trap that the kernel
   set, an ignored signal, and a handler that C code of the kernel set with
   sigaction stay. */
static void fx_sig_defaults_host(void) {
  extern void (*sp_sig_dflt_told_fn)(int);
  extern void (*sp_sig_fork_child_fn)(void);
  extern int (*sp_fd_owned_fn)(int);
  extern int sp_fd_floor;
  extern void (*sp_exc_kill_threads_fn)(void);
  static const int sigs[] = { SIGINT, SIGTERM };
  struct sigaction old[2];
  for (int i = 0; i < 2; i++) sigaction(sigs[i], NULL, &old[i]);
  if (fx_sig_watch_start()) {
    sp_sig_dflt_told_fn = fx_sig_told_host;
    fx_exc_kill_threads = sp_exc_kill_threads_fn;
    sp_exc_kill_threads_fn = fx_sig_kill_threads;
  }
  sp_sig_fork_child_fn = fx_sig_fork_child;
  sp_fd_owned_fn = fx_sig_owns_fd;
  sp_fd_floor = 100;   /* the trap thread starts here, and not at the first Thread.new */
  atexit(fx_sig_exit);
  sp_sig_install_thread_defaults();
  for (int i = 0; i < 2; i++)
    if (old[i].sa_handler != SIG_DFL) sigaction(sigs[i], &old[i], NULL);
}
#else
/* On a thread that is not main the signal is recorded: main raises it at its
   next poll, or takes it in its wait (sp_sched_sig_exc_fn). */
static void fx_sig_watch_handler(int no) {
  fx_sig_watch_tell(no);
  const sp_thread *cur = sp_Thread_current();
  if (cur && cur != sp_Thread_main()) {
    sp_sig_default_pending[no == SIGTERM] = 1;
    SP_ATOMIC_STORE(&sp_sig_pending_flag, 1, __ATOMIC_RELEASE);
    return;
  }
  sp_sig_default_handler(no);
}

/* The class, message and object of what sp_sig_default_raise raises. */
static void fx_sig_exc(int no, const char **cls, const char **msg, void **obj) {
  if (no == SIGINT) {
    *cls = "Interrupt";
    *msg = sp_exc_no_msg;
    return;
  }
  *obj = sp_signal_exc_new(sp_box_int(no));
  *cls = "SignalException";
  *msg = "SIGTERM";
}

static void fx_sig_defaults_threaded(void) {
  extern void (*sp_sched_sig_exc_fn)(int, const char **, const char **, void **);
  sp_sched_sig_exc_fn = fx_sig_exc;
  if (!fx_sig_watch_start()) return;
  static const int sigs[] = { SIGINT, SIGTERM };
  for (int i = 0; i < 2; i++) {
    struct sigaction sa;
    if (sigaction(sigs[i], NULL, &sa) != 0) continue;
    if (sa.sa_handler != sp_sig_default_handler && sa.sa_handler != fx_sig_watch_handler) continue;
    sa.sa_handler = fx_sig_watch_handler;
    sigaction(sigs[i], &sa, NULL);
  }
}
#endif
#endif

/* trap(sig) { }, trap(sig, handler) and Signal.trap: the runtime keeps
   the handler (sp_signal_trap) and runs it on the main thread. A Proc of
   Fluxpinel goes in a Proc of the runtime that yields to it; the previous
   handler comes back as the Proc of Fluxpinel it holds, or as a String. */
static sp_RbVal fx_trap(int argc, sp_RbVal *argv, const FxBlock *blk) {
  if (argc < 1 || argc > 2) fx_arity_error(argc, 1, 1, 0);
  sp_RbVal h = argc == 2 ? argv[1] : sp_box_nil();
  SP_GC_ROOT_RBVAL(h);
  if (blk) {
    FxBlock l = *blk;
    l.site = NULL;
    h = fx_block_proc(&l);
  } else if (argc == 1) {
    sp_raise_cls("ArgumentError", "tried to create Proc object without a block");
  }
  /* fx_trap_fn yields to the block of a Proc of the walker */
  h = fx_proc_in(h);
  if (fx_is_rt_proc(h) && ((sp_Proc *)h.v.p)->fn != (void *)fx_trap_fn)
    h = sp_box_proc(sp_proc_new((void *)fx_trap_fn, h.v.p, sp_bm_cap_scan));
  sp_RbVal prev = sp_signal_trap(argv[0], h);
  if (fx_is_rt_proc(prev) && ((sp_Proc *)prev.v.p)->fn == (void *)fx_trap_fn)
    prev = sp_box_proc(((sp_Proc *)prev.v.p)->cap);
  return prev;
}

/* The names of the locals that the frame f sees, as Symbols: those of f,
   then those of each scope out of it, each name once (Kernel#local_variables
   and Binding#local_variables). */
static sp_RbVal fx_frame_locals(FxFrame *f) {
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (FxFrame *p = f; p; p = p->parent)
    for (size_t i = 0; i < p->names->size; i++) {
      sp_sym s = fx_sym(p->names->ids[i]);
      int seen = 0;
      for (sp_int j = 0; j < a->len && !seen; j++) seen = (sp_sym)a->data[j].v.i == s;
      if (!seen) sp_PolyArray_push(a, sp_box_sym(s));
    }
  return sp_box_poly_array(a);
}

/* Whether the block blk is written at the call of the builtin method that runs now: its home is the last frame of the
   program. One that a method hands on as &b or & comes from a frame below. */
static int fx_block_written(const FxBlock *blk) {
  if (!blk->node || blk->proc) return 0;
  const FxFrameStack *s = fx_fs();
  int d = s->depth - 1;
  while (d >= 0 && !s->fr[d].f) d--;
  return d >= 0 && blk->fs == s && s->fr[d].serial == blk->serial;
}

/* The Kernel methods that take the block of the call. Answers 1 and sets
   *out when it handles the call. */
static int fx_kernel_block(FxFrame *f, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                             sp_RbVal *out) {
  if (argc == 0 && (!strcmp(name, "block_given?") || !strcmp(name, "iterator?"))) {
    *out = sp_box_bool(f->block != NULL);
    return 1;
  }
  if (!strcmp(name, "local_variables")) {
    if (argc) fx_arity_error(argc, 0, 0, 0);
    *out = fx_frame_locals(f);
    return 1;
  }
  /* __method__ and __callee__: the name of the running method, through
     the frames of its blocks; nil outside a method. __method__ of an
     alias is the name of the method that it copies */
  if (argc == 0 && (!strcmp(name, "__method__") || !strcmp(name, "__callee__"))) {
    const FxMethod *m = fx_frame_method(f);
    *out = m ? sp_box_sym(name[2] == 'm' && m->orig != FX_NO_SYM ? m->orig : m->name) : sp_box_nil();
    return 1;
  }
  /* caller(start = 1, length = nil) or caller(range): the backtrace of the
     frames out of this one (fx_bt_build); nil when start is past the
     outermost. A range takes the levels as Array#[] takes indexes.
     caller_locations takes the same and answers Locations (location.c). */
  int locs = !strcmp(name, "caller_locations");
  if (!blk && (locs || !strcmp(name, "caller")) && argc <= 2) {
    if (argc == 1 && (fx_is_range(argv[0]) || (argv[0].tag == SP_TAG_OBJ && argv[0].cls_id == SP_BUILTIN_FLOAT_RANGE))) {
      SP_GC_ROOT_RBVAL(argv[0]);
      sp_RbVal all = locs ? fx_locations_build(f->fs, f->fs->depth, 0, -1)
                          : fx_box_poly_arr(sp_box_nullable_obj((void *)fx_bt_build(f->fs, f->fs->depth, 0, -1), SP_BUILTIN_STR_ARRAY));
      SP_GC_ROOT_RBVAL(all);
      *out = fx_send(all, "[]", 1, argv);
      return 1;
    }
    sp_int start = argc >= 1 ? sp_poly_arg_int_chk(argv[0]) : 1;
    sp_int len = -1;   /* all */
    if (start < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative level (%d)", (int)start));
    if (argc == 2 && argv[1].tag != SP_TAG_NIL) {
      len = sp_poly_arg_int_chk(argv[1]);
      if (len < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative size (%d)", (int)len));
    }
    if (start > f->fs->depth) { *out = sp_box_nil(); return 1; }
    if (locs) { *out = fx_locations_build(f->fs, f->fs->depth, (int)start, len); return 1; }
    sp_StrArray *a = fx_bt_build(f->fs, f->fs->depth, (int)start, len);
    *out = fx_box_poly_arr(sp_box_nullable_obj((void *)a, SP_BUILTIN_STR_ARRAY));
    return 1;
  }
  if (!strcmp(name, "trap")) {
    *out = fx_trap(argc, argv, blk);
    return 1;
  }
  if (blk && !strcmp(name, "open")) {
    *out = fx_kernel_open(argc, argv, blk);
    return 1;
  }
  /* proc and lambda with no block */
  if (!blk && argc == 0 && (!strcmp(name, "proc") || !strcmp(name, "lambda")))
    sp_raise_cls("ArgumentError", "tried to create Proc object without a block");
  if (!blk) return 0;
  if (argc == 0 && !strcmp(name, "proc")) {
    *out = fx_block_proc(blk);
    return 1;
  }
  if (argc == 0 && !strcmp(name, "lambda")) {
    /* a block handed on, by &b or &, is none, unless it is a lambda or a Symbol */
    if (!blk->lambda && !fx_block_written(blk)) sp_raise_cls("ArgumentError", "the lambda method requires a literal block");
    FxBlock l = *blk;
    l.lambda = 1;
    *out = fx_block_proc(&l);
    return 1;
  }
  if (argc == 0 && !strcmp(name, "loop")) {
    *out = fx_loop(blk);
    return 1;
  }
  if (argc <= 1 && !strcmp(name, "catch")) {
    *out = fx_catch(argc, argv, blk);
    return 1;
  }
  /* at_exit: the Proc of the block, which the runtime runs as a hook when
     the program ends (sp_at_exit_run) */
  if (argc == 0 && !strcmp(name, "at_exit")) {
    FxBlock l = *blk;
    l.site = NULL;
    sp_RbVal pv = fx_block_proc(&l);
    SP_GC_ROOT_RBVAL(pv);
    sp_Proc *h = sp_proc_new((void *)fx_at_exit_fn, pv.v.p, sp_bm_cap_scan);
    sp_at_exit_push(h);
    *out = pv;
    return 1;
  }
  return 0;
}

/* A call with no receiver: a method of self, then Kernel, then a builtin
   method of self. In a class body or a class method, self is the class. */
static int fx_math_fn(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_enumerable_name(const char *name);

/* Whether Math is among the ancestors of self, for a call; for a super
   from the instance method m, among those of the owner of m, as Math is
   after m then. */
static int fx_math_in(sp_RbVal self, const FxMethod *m) {
  if (!fx_math_mixed) return 0;
  const FxClass *math = fx_builtin("Math");
  if (!m || m->single) return fx_is_a(self, math);
  for (const FxEntry *e = m->owner->chain; e; e = fx_entry_up(e))
    if (e->mod == math && !e->bare) return 1;
  return 0;
}

/* A function of Math as a private method of self: sqrt(x) in a class or
   a module that includes or extends Math, and at the top level after
   include Math. */
static int fx_math_self(sp_RbVal self, const FxMethod *m, const char *name, int argc, sp_RbVal *argv,
                        const FxBlock *blk, sp_RbVal *out) {
  return !blk && fx_math_in(self, m) && fx_math_fn(name, argc, argv, out);
}

/* The builtin classes with no new, as CRuby 4.0 has them. */
static int fx_class_without_new(const FxClass *k) {
  static const char *const names[] = { "Binding", "Complex", "Data", "Encoding", "Enumerator::ArithmeticSequence",
    "FalseClass", "Float", "Integer", "MatchData", "Method", "NilClass", "Process::Status", "Process::Waiter",
    "Rational", "Symbol", "Thread::Backtrace", "Thread::Backtrace::Location", "TrueClass", "UnboundMethod", NULL };
  for (int i = 0; names[i]; i++)
    if (!strcmp(k->name, names[i])) return 1;
  return 0;
}

static sp_RbVal fx_builtin_initialize(sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk);
/* The methods that main has in its singleton class: an undef in Object does not reach them. */
static int fx_main_own(sp_RbVal self, const char *name) {
  static const char *const names[] = { "to_s", "inspect", "include", "using", "public", "private", "define_method",
                                       "ruby2_keywords", NULL };
  for (int i = 0; names[i]; i++)
    if (!strcmp(name, names[i])) return fx_main_like(self);
  return 0;
}

static sp_RbVal fx_call_self(FxFrame *f, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk) {
  /* fx_call marks a call with no arguments and no parentheses */
  int why = L.vcall ? FX_MISS_VCALL : FX_MISS_METHOD;
  L.vcall = 0;
  sp_sym s = fx_name_sym(name);
  sp_RbVal self = f->self, out;
  /* an undefined name is not Kernel's or Module's to run: a method the program still has, method_missing, or a
     NoMethodError */
  if (fx_undef_hides(self, s) && !fx_main_own(self, name) &&
      !(self.tag == SP_TAG_CLASS ? fx_find_smethod(fx_class_value(self), s) : fx_find_method(fx_lookup_class(self), s))) {
    if (fx_method_missing(self, name, argc, argv, blk, why, &out)) return out;
    if (why == FX_MISS_VCALL) {   /* (NameError#local_variables, as at the end) */
      sp_exc_stage_key(fx_frame_locals(f));
      fx_no_method(self, name, why);
    }
    fx_no_method_args(self, name, argc, argv, why);
  }
  if (self.tag == SP_TAG_CLASS) {
    FxClass *k = fx_class_value(self);
    FxMethod *m = k ? fx_find_smethod(k, s) : NULL;
    /* include and the like that the program gives to Module */
    int gone;
    if (!m && k && fx_reopened_builtins) m = fx_module_method(k, s, &gone);
    /* Class has these itself, ahead of Module */
    if (m && !k->is_module && m->owner == fx_builtin("Module") &&
        (!strcmp(name, "new") || !strcmp(name, "allocate") || !strcmp(name, "superclass") ||
         !strcmp(name, "subclasses") || !strcmp(name, "attached_object")))
      m = NULL;
    if (m) return fx_invoke_b(m, self, argc, argv, blk);
    /* Enumerable comes ahead of Module among the ancestors of the singleton class, for a module that extends it */
    if ((!strcmp(name, "include?") || !strcmp(name, "member?")) && !fx_undef_hides(self, s) &&
        fx_enum_core(self, name, argc, argv, blk, &out))
      return out;
    if (fx_class_core(f, self, name, argc, argv, blk, &out)) return out;
    /* new of a builtin class, in a class method that the program gives it */
    if (k && k->cls_id < 0 && !k->is_module && !strcmp(name, "new") && !fx_class_without_new(k)) return fx_send_b(self, name, argc, argv, blk);
  }
  FxMethod *m = fx_find_method(fx_lookup_class(self), s);
  /* (block_given? of Kernel under define_method reads the frame of the call) */
  if (m && fx_is_block_given(m, argc)) return sp_box_bool(f->block != NULL);
  if (m) return fx_invoke_b(m, self, argc, argv, blk);
  /* a class with no initialize of its own has the builtin one, by its name on self too */
  if (self.tag != SP_TAG_CLASS && !strcmp(name, "initialize") && fx_is_fx_object(self) && !fx_undef_hides(self, s))
    return fx_builtin_initialize(self, argc, argv, blk);
  /* define_method, private, public and autoload of main act on Object, as
     a top-level def does; define_method there is public */
  if (fx_main_like(self)) {
    FxClass *wrap = fx_wrap_of(self);
    FxClass *target = wrap ? wrap : L.object;
    if (!strcmp(name, "define_method")) return fx_define_proc_method(target, 0, FX_VIS_PUBLIC, argc, argv, blk);
    /* extend M at the top level: M among the ancestors of main's singleton
       class, ahead of the includes of Object */
    if ((!strcmp(name, "singleton_methods") || (!strcmp(name, "extend") && !fx_undef_hides(self, s))) &&
        fx_singleton_core(self, name, argc, argv, blk, &out))
      return out;
    if ((!strcmp(name, "private") || !strcmp(name, "public") || !strcmp(name, "autoload") ||
         !strcmp(name, "autoload?") || !strcmp(name, "include") || !strcmp(name, "ruby2_keywords")) &&
        fx_class_core(f, fx_class_box(target), name, argc, argv, blk, &out))
      return out;
  }
  /* an instance of a subclass of BasicObject has no builtin method of
     Kernel or Object: method_missing, or a NoMethodError */
  if (fx_basic_only(self, name) &&
      !(fx_enumerable_name(name) && fx_is_a(self, fx_builtin("Enumerable")) && !fx_undef_hides(self, s))) {
    if (fx_method_missing(self, name, argc, argv, blk, why, &out)) return out;
    fx_no_method_args(self, name, argc, argv, why);
  }
  /* extend M in a method of an object, unless its class undefines extend */
  if (!strcmp(name, "extend") && !fx_undef_hides(self, s) && fx_singleton_core(self, name, argc, argv, blk, &out)) return out;
  /* a method of Queue, called on self in a subclass of Thread::Queue */
  if (fx_is_fx_object(self) && fx_class_by_id(self.cls_id)->qkind != 1 && fx_queue_delegate(self, name, argc, argv, blk, &out))
    return out;
  /* a method of a Struct or a Data, called on self in a class of the
     program below it (`to_a` in a method of class Opts < Struct) */
  if (fx_is_fx_object(self) && fx_record_own(self, name, argc, argv, blk, &out)) return out;
  /* a method of Enumerable, over the each of self: an object, or a class or module that extends Enumerable */
  if ((fx_is_fx_object(self) || self.tag == SP_TAG_CLASS) && fx_enumerable_name(name) && !fx_undef_hides(self, s)) {
    if (fx_enum_core(self, name, argc, argv, blk, &out)) return out;
    /* lazy and chain are not over the Array of the values: the call with self as the receiver */
    if ((!strcmp(name, "lazy") || !strcmp(name, "chain")) && fx_is_a(self, fx_builtin("Enumerable")))
      return fx_send_b(self, name, argc, argv, blk);
  }
  /* define_singleton_method of self with a Proc or a Method as the body
     (with a block it is among the methods that take the block, below) */
  if (argc == 2 && !blk && !strcmp(name, "define_singleton_method") && !fx_undef_hides(self, s) &&
      fx_singleton_core(self, name, argc, argv, blk, &out))
    return out;
  /* singleton_class of self in a method of an object */
  if (!argc && !strcmp(name, "singleton_class") && fx_singleton_core(self, name, argc, argv, blk, &out)) return out;
  if (fx_math_self(self, NULL, name, argc, argv, blk, &out)) return out;
  return fx_call_kernel(f, name, s, why, argc, argv, blk);
}

/* The rest of it: the functions of Kernel, and what comes after them. why is the reason of a miss. */
static sp_RbVal fx_call_kernel(FxFrame *f, const char *name, sp_sym s, int why, int argc, sp_RbVal *argv, const FxBlock *blk) {
  sp_RbVal self = f->self, out;
  /* a function of Kernel is in the backtrace from here to the return */
  int kd __attribute__((cleanup(fx_bt_builtin_exit))) = fx_bt_kernel_enter(name);
  if (fx_kernel_block(f, name, argc, argv, blk, &out)) return out;
  /* loop with no block (`loop(&nil)`): an Enumerator of self */
  if (!blk && !argc && !strcmp(name, "loop")) return fx_loop_enum(self);
  /* Kernel#eval needs the frame of the call for its locals */
  if (argc >= 1 && !blk && !strcmp(name, "eval")) return fx_eval_string(f, self, argc, argv);
  /* to_enum and enum_for of self (`return to_enum(:each) unless block_given?`) */
  if (!strcmp(name, "to_enum") || !strcmp(name, "enum_for")) return fx_to_enum_b(self, argc, argv, blk);
  /* class_eval "src" and its kin in a class body */
  if (fx_eval_block(self, name, argc, argv, blk, &out)) return out;
  if (blk && fx_kernel_drops_block(name)) blk = NULL;
  if (blk) return fx_send_b(self, name, argc, argv, blk);
  if (fx_exc_kernel(name, argc, argv, &out)) return out;
  if (fx_fiber_kernel(name, argc, argv, &out)) return out;
  if (fx_kernel(name, argc, argv, &out)) return out;
  if (fx_object_core(self, name, argc, argv, &out)) return out;
  /* a method of a Binding from a method that a refinement gives it */
  if (fx_is_binding(self) && fx_binding_core(self, name, argc, argv, blk, &out)) return out;
  /* a builtin value as self: its builtin method. A bare name that the
     value has no method for stays here, for the NameError of a name that
     could be a local variable. */
  if (!fx_is_fx_object(self) && self.tag != SP_TAG_CLASS && !(why == FX_MISS_VCALL && fx_rs_lacks(self, name)))
    return fx_send(self, name, argc, argv);
  /* a method that a class has as an object (eql?, singleton_method): the call with self as the receiver */
  if (self.tag == SP_TAG_CLASS && fx_rs_responds(self, name) && !fx_undef_hides(self, s)) return fx_send(self, name, argc, argv);
  /* a public method of Object that the arms above do not have (hash, singleton_methods): the same */
  if (fx_is_fx_object(self) && (fx_object_no_block(name) || !strcmp(name, "yield_self") || !strcmp(name, "then")) &&
      !fx_undef_hides(self, s))
    return fx_send(self, name, argc, argv);
  fx_direct_arity(self, s, argc, 1);
  if (fx_method_missing(self, name, argc, argv, NULL, why, &out)) return out;
  fx_trace_missing("Kernel#", name, argc);
  /* a bare name that could be a local variable is a NameError, which
     keeps the names of the locals of the scope (NameError#local_variables,
     for did_you_mean) where a NoMethodError keeps its arguments */
  if (why == FX_MISS_VCALL) {
    sp_exc_stage_key(fx_frame_locals(f));
    fx_no_method(self, name, why);
  }
  fx_no_method_args(self, name, argc, argv, why);
}

/* The frame of the program that runs now, under the builtin methods; NULL in a fiber that has none. */
static FxFrame *fx_frame_now(int *depth) {
  const FxFrameStack *s = fx_fs();
  int d = s->depth - 1;
  while (d >= 0 && !s->fr[d].f) d--;
  *depth = d;
  return d < 0 ? NULL : s->fr[d].f;
}

/* A function of Kernel that reads the frame of its call (eval, binding, block_given?, ...), or that takes a block for
   its own (catch, lambda, ...), in a call with no node: by send, through an alias or a super, or, where mv is set, of
   a Method. The frame is the one that runs now. Answers 0 for another name. */
static int fx_kernel_by_name(sp_RbVal self, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, int mv,
                             sp_RbVal *out) {
  static const char *const names[] = { "eval", "binding", "block_given?", "iterator?", "local_variables", "__method__",
                                       "__callee__", "__dir__", "caller", "caller_locations", "proc", "lambda", "loop",
                                       "catch", "at_exit", "trap", NULL };
  int i = 0, d;
  while (names[i] && strcmp(names[i], name)) i++;
  FxFrame *f = names[i] ? fx_frame_now(&d) : NULL;
  if (!f) return 0;
  if (i == 0) {
    *out = fx_eval_string(f, self, argc, argv);
    return 1;
  }
  const pm_node_t *at = f->at;
  if (i == 1) {
    if (argc) fx_arity_error(argc, 0, 0, 0);
    if (mv) sp_raise_cls("RuntimeError", "Cannot create Binding object for non-Ruby caller");
    *out = fx_binding_new(f, sp_re_home(), at ? fx_source_of(at)->path : "", at ? fx_line(at) : 0);
    return 1;
  }
  if (argc && i < 8) fx_arity_error(argc, 0, 0, 0);
  if (i == 7) return at && fx_load_call(at, self, 1, name, 0, NULL, out);
  if (mv && blk && !strcmp(name, "lambda") && !blk->lambda)
    sp_raise_cls("ArgumentError", "the lambda method requires a literal block");
  if (!blk && !argc && !strcmp(name, "loop")) {
    *out = fx_loop_enum(self);
    return 1;
  }
  return fx_kernel_block(f, name, argc, argv, blk, out);
}

/* The arguments that a bare super passes: the current values of the parameters, in order, with *rest spread, then
   **rest, then the keywords with their current values, which replace its entries, as CRuby orders them. */
static void fx_zsuper_args(FxFrame *f, const pm_node_t *n, FxGather *g) {
  f = fx_method_frame(f);   /* a super in a block reads the method's parameters */
  const pm_parameters_node_t *ps = f->method->kind == FX_M_DEF ? fx_def_node(f->method->def)->parameters : NULL;
  fx_flagged_kw = NULL;
  if (!ps) return;
  const pm_node_list_t *lists[3] = { &ps->requireds, &ps->optionals, NULL };
  for (int l = 0; lists[l]; l++)
    for (size_t i = 0; i < lists[l]->size; i++) {
      const pm_node_t *p = lists[l]->nodes[i];
      pm_constant_id_t name = PM_NODE_TYPE_P(p, PM_OPTIONAL_PARAMETER_NODE)
                                ? ((const pm_optional_parameter_node_t *)p)->name
                                : ((const pm_required_parameter_node_t *)p)->name;
      if (!PM_NODE_TYPE_P(p, PM_OPTIONAL_PARAMETER_NODE) && !PM_NODE_TYPE_P(p, PM_REQUIRED_PARAMETER_NODE))
        fx_unsupported(n, "bare super with a parameter pattern");
      fx_gather_value(g, *fx_local(f, n, name, 0));
    }
  const pm_node_t *kr = ps->keyword_rest;
  int fwd = kr && PM_NODE_TYPE_P(kr, PM_FORWARDING_PARAMETER_NODE);
  if (fwd || (ps->rest && PM_NODE_TYPE_P(ps->rest, PM_REST_PARAMETER_NODE))) {
    pm_constant_id_t rn = ps->rest ? ((const pm_rest_parameter_node_t *)ps->rest)->name : 0;
    fx_gather_splat(g, rn ? *fx_local(f, n, rn, 0) : fx_anon(f)[0]);
  }
  for (size_t i = 0; i < ps->posts.size; i++)
    fx_gather_value(g, *fx_local(f, n, ((const pm_required_parameter_node_t *)ps->posts.nodes[i])->name, 0));
  /* (the flagged Hash of a ruby2_keywords method is the keywords again, fx_gather_end) */
  if (ps->keywords.size || kr || ps->posts.size) g->last_splat = 0;
  if (fwd) {
    fx_gather_kwsplat(g, fx_anon(f)[1]);
  } else if (kr && PM_NODE_TYPE_P(kr, PM_KEYWORD_REST_PARAMETER_NODE)) {
    pm_constant_id_t rn = ((const pm_keyword_rest_parameter_node_t *)kr)->name;
    fx_gather_kwsplat(g, rn ? *fx_local(f, n, rn, 0) : fx_anon(f)[1]);
  }
  for (size_t i = 0; i < ps->keywords.size; i++) {
    const pm_node_t *p = ps->keywords.nodes[i];
    pm_constant_id_t name = PM_NODE_TYPE_P(p, PM_REQUIRED_KEYWORD_PARAMETER_NODE)
                              ? ((const pm_required_keyword_parameter_node_t *)p)->name
                              : ((const pm_optional_keyword_parameter_node_t *)p)->name;
    fx_gather_pair(g, sp_box_sym(fx_sym(name)), *fx_local(f, n, name, 0));
  }
  fx_gather_end(g);
}

static int fx_builtin_above(const char *cls, const char *name);
static sp_RbVal fx_super_call(FxFrame *f, const pm_node_t *n, const pm_arguments_node_t *args, int forward,
                                const pm_node_t *bnode, FxBlock *lit, sp_RbVal *holder);

/* The builtin method_missing: the error of the method that was missing. */
static __attribute__((noreturn)) void fx_super_of_hook(sp_RbVal self, int argc, sp_RbVal *argv, int why) {
  if (!argc) sp_raise_cls("ArgumentError", "no method name given");
  if (argv[0].tag != SP_TAG_SYM)
    sp_raise_cls("ArgumentError", sp_sprintf("method name must be a Symbol but %s is given", sp_poly_class_name(argv[0])));
  fx_no_method_args(self, sp_sym_to_s((sp_sym)argv[0].v.i), argc - 1, argv + 1, why);
}

/* A super that finds no method: method_missing, or a NoMethodError. A
   super from the method_missing hook does not call the hook again. */
static sp_RbVal fx_super_missing(sp_RbVal self, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk) {
  sp_RbVal out;
  if (!strcmp(name, "method_missing")) fx_super_of_hook(self, argc, argv, FX_MISS_SUPER);
  if (fx_method_missing(self, name, argc, argv, blk, FX_MISS_SUPER, &out)) return out;
  fx_trace_missing("super#", name, argc);
  fx_no_super(self, name, argc, argv);
}

/* Whether CRuby has a builtin method of name for a super in f. */
static int fx_super_has(const FxFrame *f, const char *name) {
  const FxClass *sk = f->self.tag == SP_TAG_CLASS ? fx_class_value(f->self) : NULL;
  return fx_super_has_builtin(sk ? fx_meta_find(sk) : fx_lookup_class(f->self), f->method, f->entry, f->gen, name);
}

/* super, and super with no arguments, which passes the parameters. Both
   pass the block of the method, unless the super has its own. */
static sp_RbVal fx_super(FxFrame *f, const pm_node_t *n, const pm_arguments_node_t *args, int forward,
                           const pm_node_t *bnode) {
  SP_GC_SAVE();
  if (!f->method) fx_unsupported(n, "super outside a method");
  FxBlock lit;
  sp_RbVal holder = sp_box_nil();
  SP_GC_ROOT_RBVAL(holder);
  uint64_t outer = f->call;
  sp_RbVal v = fx_super_call(f, n, args, forward, bnode, &lit, &holder);
  L.kwhash = NULL;
  return fx_catch_break(f, outer, &lit, v);
}

/* The builtin initialize of an object of the program: an exception takes its message, a Struct or a Data its
   members */
static sp_RbVal fx_builtin_initialize(sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk) {
  if (fx_is_exc(self)) fx_exc_init(self, argc, argv);
  else if (fx_arysub_of(self)) fx_arysub_init(self, argc, argv, blk);
  else if (fx_hashsub_of(self)) fx_hashsub_init(self, argc, argv, blk);
  else if (fx_strsub_of(self)) fx_strsub_init(self, argc, argv, blk);
  else if (fx_timesub_of(self)) { fx_timesub_init(self, argc, argv, blk); return self; }
  else if (fx_is_fx_object(self) && fx_record_of(fx_class_of(self))) fx_record_init(self, argc, argv);
  else if (fx_is_fx_object(self) && fx_queue_kind(fx_class_of(self)) != 1) fx_queue_init(self, argc, argv, blk);
  else if (self.tag == SP_TAG_CLASS && fx_class_value(self)->x->mod_class) {
    if (argc > 0) fx_arity_error(argc, 0, 0, 0);
    if (blk) {
      sp_RbVal cv = self;
      SP_GC_ROOT_RBVAL(cv);
      fx_yield_under(blk, cv, fx_class_value(cv), 1, &cv);
    }
  }
  return sp_box_nil();
}

/* The plain Times that dup and clone made and whose copy hook has not read
   its source yet: super from that hook is Time's initialize_copy, which
   fills a copy once. A ring, since a hook need not call super. */
static const void *fx_time_fresh[16];
static unsigned fx_time_fresh_n;

static void fx_time_fresh_drop(sp_RbVal t) {
  for (unsigned i = 0; i < 16; i++)
    if (fx_time_fresh[i] == t.v.p) fx_time_fresh[i] = NULL;
}

/* (a copy that is gone can have had the address, with a hook that did not call super) */
static void fx_time_fresh_add(sp_RbVal t) {
  fx_time_fresh_drop(t);
  fx_time_fresh[fx_time_fresh_n++ % 16] = t.v.p;
}

static void fx_time_copy_super(sp_RbVal self, sp_RbVal from) {
  unsigned i = 0;
  while (i < 16 && fx_time_fresh[i] != self.v.p) i++;
  if (i == 16) sp_raise_cls("TypeError", "already initialized Time");
  if (!fx_is_plain_time(from)) sp_raise_cls("TypeError", "initialize_copy should take same class object");
  if (from.v.p == self.v.p) sp_raise_cls("TypeError", "uninitialized Time");
  *(sp_Time *)self.v.p = *(const sp_Time *)from.v.p;
  fx_time_fresh[i] = NULL;
}

static sp_RbVal fx_super_builtin(FxFrame *f, const pm_node_t *n, const pm_node_t *bnode, const FxEntry *at, int argc,
                                 sp_RbVal *argv, const void *kw, const void *flagged, const FxBlock *blk);

/* Runs the method above f->method for the super n. ka has keywords that no Hash holds: argv has room for one more. */
static sp_RbVal fx_super_to(FxFrame *f, const pm_node_t *n, const pm_node_t *bnode, int argc, sp_RbVal *argv, const void *kw,
                            const void *flagged, FxKwArgs *ka, const FxBlock *blk) {
  const FxMethod *m = f->method;
  /* a class value: the entries of its singleton class, which go on with
     those of Class or Module */
  FxClass *sk = f->self.tag == SP_TAG_CLASS ? fx_class_value(f->self) : NULL;
  const FxEntry *at = NULL;
  FxMethod *s = fx_find_super(sk ? fx_meta_find(sk) : fx_lookup_class(f->self), m, f->entry, f->gen, &at);
  if (ka) {
    const FxShape *sh = s && (s->kind == FX_M_DEF || s->kind == FX_M_PROC) ? fx_method_shape(s) : NULL;
    ka->map = sh ? fx_kw_map(ka, sh) : NULL;
    if (ka->map) return (s->kind == FX_M_DEF ? fx_invoke_def : fx_invoke_proc)(s, at, fx_bsub_unview(f->self), argc, argv, ka, blk);
    argv[argc] = fx_kw_box(ka);
    kw = argv[argc++].v.p;
  }
  L.kwhash = kw;
  fx_flagged_kw = flagged;
  if (s) return fx_invoke_at(s, at, f->self, argc, argv, blk);
  return fx_super_builtin(f, n, bnode, at, argc, argv, kw, flagged, blk);
}

/* Whether the current values of the parameters sh go on in a bare super one by one: no pattern and no keyword
   splat is among them, and the names are those of the frame f of the method. */
static int fx_super_flat(const FxFrame *f, const FxShape *sh) {
  if (f->names != &fx_def_node(f->method->def)->locals || sh->kwrest != FX_NO_SLOT || sh->nkw > FX_KW_MAX) return 0;
  if (sh->any) {
    if (sh->rest == FX_NO_SLOT || fx_r2k_used) return 0;
    const sp_RbVal rest = fx_shape_val(f, sh->rest);
    if (!fx_plain_array(rest) && rest.tag != SP_TAG_NIL) return 0;
  }
  for (uint32_t i = 0; i < sh->npre + sh->nopt + sh->npost; i++)
    if (sh->p[i].slot == FX_NO_SLOT) return 0;
  return 1;
}

/* A bare super with such parameters. */
static sp_RbVal fx_super_values(FxFrame *f, const pm_node_t *n, const pm_node_t *bnode, const FxFrame *mf, const FxShape *sh,
                                FxBlock *lit, sp_RbVal *holder) {
  const sp_RbVal more = sh && sh->rest != FX_NO_SLOT ? fx_shape_val(mf, sh->rest) : sp_box_nil();
  const sp_PolyArray *rest = more.tag != SP_TAG_NIL ? (const sp_PolyArray *)more.v.p : NULL;
  const int npre = sh ? (int)(sh->npre + sh->nopt) : 0, nrest = rest ? (int)rest->len : 0;
  const int argc = npre + nrest + (sh ? (int)sh->npost : 0), nkw = sh ? (int)sh->nkw : 0, total = argc + 1 + nkw;
  SP_GC_SAVE();
  sp_RbVal buf[total + 1], *argv = &buf[1];   /* (FX_FRAME has the layout) */
  sp_gc_frame_hdr *hdr = (sp_gc_frame_hdr *)((char *)argv - sizeof(sp_gc_frame_hdr));
  hdr->nv = total;
  hdr->np = 0;
  for (int i = 0; i < npre; i++) argv[i] = mf->locals[sh->p[i].slot];
  for (int i = 0; i < nrest; i++) argv[npre + i] = rest->data[i];
  for (int i = npre + nrest; i < argc; i++) argv[i] = mf->locals[sh->p[i - nrest].slot];
  argv[argc] = sp_box_nil();
  for (int i = 0; i < nkw; i++) argv[argc + 1 + i] = mf->locals[fx_shape_kw(sh)[i].slot];
  SP_GC_ROOT_FRAME(*hdr);
  const FxBlock *blk = bnode ? fx_make_block(f, bnode, lit, holder) : f->block;
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  FxKwArgs ka = { .n = nkw, .v = argv + argc + 1, .params = nkw ? fx_shape_kw(sh) : NULL, .rec = fx_kw_rec(n) };
  return fx_super_to(f, n, bnode, argc, argv, NULL, NULL, nkw ? &ka : NULL, blk);
}

/* super(a, k: v): the arguments and the values of the keywords, with no Hash for them. */
static sp_RbVal fx_super_kw(FxFrame *f, const pm_node_t *n, const pm_node_list_t *args, const pm_node_t *bnode,
                            FxBlock *lit, sp_RbVal *holder) {
  const int argc = (int)args->size - 1;
  const pm_keyword_hash_node_t *k = (const pm_keyword_hash_node_t *)args->nodes[argc];
  const int nkw = (int)k->elements.size, total = argc + 1 + nkw;
  SP_GC_SAVE();
  sp_RbVal buf[total + 1], *argv = &buf[1];   /* (FX_FRAME has the layout) */
  sp_gc_frame_hdr *hdr = (sp_gc_frame_hdr *)((char *)argv - sizeof(sp_gc_frame_hdr));
  hdr->nv = total;
  hdr->np = 0;
  for (int i = 0; i < total; i++) argv[i] = sp_box_nil();
  SP_GC_ROOT_FRAME(*hdr);
  for (int i = 0; i < total; i++) {
    if (i == argc) continue;
    argv[i] = fx_eval(f, i < argc ? args->nodes[i] : fx_kw_value(k, i - 1 - argc));
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  }
  const FxBlock *blk = bnode ? fx_make_block(f, bnode, lit, holder) : f->block;
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  FxKwArgs ka = { .n = nkw, .v = argv + argc + 1, .lit = k, .rec = fx_kw_rec((const pm_node_t *)k) };
  return fx_super_to(f, n, bnode, argc, argv, NULL, NULL, &ka, blk);
}

/* Whether the last argument of a yield is plain keywords, which fx_yield_kw takes. */
static int fx_yields_kw(const pm_arguments_node_t *args) {
  if (!args || !args->arguments.size) return 0;
  const pm_node_t *last = args->arguments.nodes[args->arguments.size - 1];
  return PM_NODE_TYPE_P(last, PM_KEYWORD_HASH_NODE) && !fx_args_dynamic(args) && fx_kw_flat((const pm_keyword_hash_node_t *)last);
}

/* yield a, k: v: as fx_super_kw. */
static sp_RbVal fx_yield_kw(FxFrame *f, const pm_node_list_t *args) {
  const int argc = (int)args->size - 1;
  const pm_keyword_hash_node_t *k = (const pm_keyword_hash_node_t *)args->nodes[argc];
  const int nkw = (int)k->elements.size, total = argc + 1 + nkw;
  SP_GC_SAVE();
  sp_RbVal buf[total + 1], *argv = &buf[1];   /* (FX_FRAME has the layout) */
  sp_gc_frame_hdr *hdr = (sp_gc_frame_hdr *)((char *)argv - sizeof(sp_gc_frame_hdr));
  hdr->nv = total;
  hdr->np = 0;
  for (int i = 0; i < total; i++) argv[i] = sp_box_nil();
  SP_GC_ROOT_FRAME(*hdr);
  for (int i = 0; i < total; i++) {
    if (i == argc) continue;
    argv[i] = fx_eval(f, i < argc ? args->nodes[i] : fx_kw_value(k, i - 1 - argc));
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  }
  FxKwArgs ka = { .n = nkw, .v = argv + argc + 1, .lit = k, .rec = fx_kw_rec((const pm_node_t *)k) };
  const FxShape *sh = fx_block_shape(f->block);
  ka.map = sh ? fx_kw_map(&ka, sh) : NULL;
  if (!ka.map) argv[argc] = fx_kw_box(&ka);
  L.kwhash = ka.map ? NULL : argv[argc].v.p;
  fx_flagged_kw = NULL;
  const sp_RbVal v = fx_yield_as(f->block, ka.map ? argc : argc + 1, argv, 0, ka.map ? &(FxAs){ .ka = &ka } : NULL);
  L.kwhash = NULL;
  return v;
}

static sp_RbVal fx_super_call(FxFrame *f, const pm_node_t *n, const pm_arguments_node_t *args, int forward,
                                const pm_node_t *bnode, FxBlock *lit, sp_RbVal *holder) {
  SP_GC_SAVE();
  int dyn = 0;
  if (!forward && args) {
    FxCallCache *cc = &fx_side(n)->call;
    if (!cc->ready) {
      const pm_node_t *last = args->arguments.size ? args->arguments.nodes[args->arguments.size - 1] : NULL;
      cc->dyn = (uint8_t)fx_args_dynamic(args);
      cc->kwf = !cc->dyn && last && PM_NODE_TYPE_P(last, PM_KEYWORD_HASH_NODE) && fx_kw_flat((const pm_keyword_hash_node_t *)last);
      cc->ready = 1;
    }
    if (cc->kwf) return fx_super_kw(f, n, &args->arguments, bnode, lit, holder);
    dyn = cc->dyn;
  }
  if (forward && f->method->kind == FX_M_PROC)
    sp_raise_cls("RuntimeError", "implicit argument passing of super from method defined by define_method() is "
                                 "not supported. Specify all arguments explicitly.");
  if (forward && f->method->kind == FX_M_DEF) {
    const FxFrame *mf = fx_method_frame(f);   /* a super in a block reads the method's parameters */
    const FxShape *sh = fx_method_shape(f->method);
    if (!sh || fx_super_flat(mf, sh)) return fx_super_values(f, n, bnode, mf, sh, lit, holder);
  }
  if (forward || dyn) {
    FX_GATHER(g, sp_box_nil());
    if (forward) fx_zsuper_args(f, n, &g);
    else if (!fx_gather(f, args, &g, NULL)) return sp_box_nil();
    const FxBlock *blk = bnode ? fx_make_block(f, bnode, lit, holder) : f->block;
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    FxKwArgs ka = fx_gather_kwargs(&g);
    return fx_super_to(f, n, bnode, g.argc, g.v, g.kw, g.flagged, g.nkw ? &ka : NULL, blk);
  }
  FX_ARGS(f, args, argc, argv, kw, ok);
  if (!ok) return sp_box_nil();
  /* the block after the arguments, as a call does: `super((s = :b; a), &s)`
     reads the s that the argument wrote */
  const FxBlock *blk = bnode ? fx_make_block(f, bnode, lit, holder) : f->block;
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  return fx_super_to(f, n, bnode, argc, argv, kw, NULL, NULL, blk);
}

/* A super with no method of the program above: the builtin one of the name. at is set for an undef. */
static sp_RbVal fx_super_builtin(FxFrame *f, const pm_node_t *n, const pm_node_t *bnode, const FxEntry *at, int argc,
                                 sp_RbVal *argv, const void *kw, const void *flagged, const FxBlock *blk) {
  const FxMethod *m = f->method;
  const FxClass *sk = f->self.tag == SP_TAG_CLASS ? fx_class_value(f->self) : NULL;
  /* an undef at the entry at: no method after it answers, a builtin one
     neither */
  if (at) {
    const char *undef = sp_sym_to_s(m->orig != FX_NO_SYM ? m->orig : m->name);
    return fx_super_missing(f->self, undef, argc, argv, blk);
  }
  /* the builtin method of the name the method was written with, as the
     search above: an alias goes on to its first name */
  const char *name = sp_sym_to_s(m->orig != FX_NO_SYM ? m->orig : m->name);
  sp_RbVal out;
  /* the builtin method_missing: the error of the method that was missing;
     the builtin respond_to_missing?: false */
  if (!strcmp(name, "method_missing")) fx_super_of_hook(f->self, argc, argv, fx_fs()->mm_why);
  /* an instance of BasicObject with no builtin method of the name above:
     the defaults of Object are not its own */
  if (fx_is_fx_object(f->self) && !fx_is_a(f->self, L.object) && !fx_super_has(f, name))
    return fx_super_missing(f->self, name, argc, argv, blk);
  if (!strcmp(name, "respond_to_missing?")) return sp_box_bool(0);
  /* the builtin instance_variables_to_inspect: nil, each variable */
  if (!strcmp(name, "instance_variables_to_inspect") && argc == 0) return sp_box_nil();
  if (!strcmp(name, "initialize")) return fx_builtin_initialize(f->self, argc, argv, blk);
  if (fx_math_self(f->self, m, name, argc, argv, blk, &out)) return out;
  /* the builtin const_added does nothing, with a block or with none */
  if (f->self.tag == SP_TAG_CLASS && !strcmp(name, "const_added")) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    return sp_box_nil();
  }
  /* the [] that the program gives to Array itself has none above it */
  if (sk && sk->cls_id < 0 && !strcmp(name, "[]") && !strcmp(sk->name, "Array") && !m->owner->is_module)
    return fx_super_missing(f->self, name, argc, argv, blk);
  /* a method that the program gives to a builtin class is in the place of the builtin one, so a super goes on past
     the class */
  if (!m->single && !m->owner->is_module && m->owner->cls_id < FX_CLS_BASE && !m->owner->singleton &&
      m->owner != L.object && !fx_super_has(f, name) && !fx_builtin_above(m->owner->name, name))
    return fx_super_missing(f->self, name, argc, argv, blk);
  /* Kernel#require_relative goes by the file that holds the super */
  if (!strcmp(name, "require_relative") && fx_super_has(f, name)) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    if (fx_load_call(n, f->self, 1, name, argc, argv, &out)) return out;
  }
  if (f->self.tag == SP_TAG_CLASS && fx_class_core(NULL, f->self, name, argc, argv, blk, &out)) return out;
  /* The default Class and Module hooks return nil, including with a block. */
  if (sk && argc == 1 && (fx_class_hook_name(sk, name) || !strcmp(name, "singleton_method_added")))
    return sp_box_nil();
  /* an object of the program: the defaults of Object, which do not call
     the hooks (to_s through a hook would call the program's to_s again) */
  if (fx_is_fx_object(f->self)) {
    /* a Struct's or a Data's own method (each, to_a, select, ...) reads the members; the names of Enumerable alone
       go over the each of the object */
    /* (a Data that includes Enumerable answers to_h from Enumerable, which comes before Data's own) */
    const FxClass *rk = fx_record_of(fx_class_of(f->self));
    int data_enum_to_h = fx_data_enum_to_h(f->self, name);
    if (rk && !data_enum_to_h && (!fx_record_enum(name) || !strcmp(name, "select") || !strcmp(name, "filter")) &&
        fx_record_core(f->self, name, argc, argv, blk, &out))
      return out;
    /* Object#hash, by identity (a call by name would find the hash of the program again) */
    if (!rk && !strcmp(name, "hash") && fx_kernel_after(fx_lookup_class(f->self), m)) {
      if (argc) fx_arity_error(argc, 0, 0, 0);
      return sp_box_int(fx_identity_hash(f->self));
    }
    /* a method of Enumerable, over the each of the object */
    if (fx_enum_core(f->self, name, argc, argv, blk, &out)) return out;
    /* (a record whose class has no each of the program: the members) */
    if (rk && !data_enum_to_h && fx_record_core(f->self, name, argc, argv, blk, &out)) return out;
    if (fx_queue_delegate(f->self, name, argc, argv, blk, &out)) return out;
    /* the methods of Kernel and BasicObject that take the block: tap and then, instance_eval and instance_exec,
       loop and catch, define_singleton_method, and send and its kin */
    if (blk && fx_kernel_drops_block(name)) blk = NULL;
    if (blk && fx_super_has(f, name)) {
      /* lambda takes a block written at the call alone: a block handed on, by &blk or a bare super, is none */
      if (!strcmp(name, "lambda") && !(bnode && PM_NODE_TYPE(bnode) == PM_BLOCK_NODE))
        sp_raise_cls("ArgumentError", "the lambda method requires a literal block");
      if (argc >= 1 && (!strcmp(name, "send") || !strcmp(name, "__send__") || !strcmp(name, "public_send")))
        return fx_send_v(f->self, fx_name_arg(argv[0]), argc - 1, argv + 1, blk, name[0] == 'p' ? 2 : 0, NULL);
      if (fx_iter(f->self, name, argc, argv, blk, &out) || fx_eval_block(f->self, name, argc, argv, blk, &out) ||
          fx_kernel_block(f, name, argc, argv, blk, &out) || fx_singleton_core(f->self, name, argc, argv, blk, &out))
        return out;
      if (!fx_object_no_block(name)) fx_gap(sp_sprintf("super with a block to the builtin %s", name));
      blk = NULL;
    }
    if (fx_object_core(f->self, name, argc, argv, &out)) return out;
  } else if (argc == 1 && fx_bsub_tail(f->self) && (!strcmp(name, "<=>") || !strcmp(name, "==") || !strcmp(name, "eql?"))) {
    /* the builtin operator reads the values: on the instance it would run
       the operator of the program again */
    FxFrameStack *fs = fx_fs();
    const void *saved[2] = { fs->plain[0], fs->plain[1] };
    const int depth = fs->depth;
    FX_TRY_PUSH();
    if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
      fs->plain[0] = f->self.v.p;
      fs->plain[1] = fx_bsub_tail(argv[0]) ? argv[0].v.p : NULL;
      fx_plain_live++;
      int done = fx_builtin_call(f->self, name, 1, argv, NULL, &out);
      sp_exc_top--;
      fx_plain_live--;
      fs->plain[0] = saved[0];
      fs->plain[1] = saved[1];
      if (done) return out;
    } else {
      FX_TRY_LANDED(depth);
      fx_plain_live--;
      fs->plain[0] = saved[0];
      fs->plain[1] = saved[1];
      if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
      fx_reraise(fx_caught());
    }
  } else if (fx_builtin_call(f->self, name, argc, argv, blk, &out)) {
    return out;
  } else if (blk && !fx_kernel_drops_block(name) && fx_super_has(f, name)) {
    /* the method that CRuby finds is not a builtin one that Fluxpinel
       knows (a method of a module that a singleton class includes) */
    fx_gap(sp_sprintf("super with a block to the builtin %s", name));
  }
  /* a function of Kernel (warn, puts, ...): the super of a method of a
     module that Kernel or Object prepends, as prism's polyfill of warn; a
     BasicObject has no Kernel */
  if (!fx_basic_only(f->self, name) && fx_super_has(f, name) && fx_kernel_by_name(f->self, name, argc, argv, blk, 0, &out)) return out;
  if ((!blk || fx_kernel_drops_block(name)) && !fx_basic_only(f->self, name)) {
    if (fx_kernel(name, argc, argv, &out)) return out;
    if ((!strcmp(name, "require") || !strcmp(name, "load")) &&
        fx_load_call(NULL, f->self, 1, name, argc, argv, &out))
      return out;
  }
  /* initialize_copy and its kin of Object do nothing: a super from the
     program's answers the object */
  int tsub = fx_timesub_of(f->self) != NULL;
  /* (initialize_copy of a Time is Time's own, so not that of a plain one) */
  const int ptime = fx_is_plain_time(f->self) && strcmp(name, "initialize_copy");
  if ((fx_is_fx_object(f->self) || fx_is_array(f->self) || fx_is_hash(f->self) || fx_is_string(f->self) || tsub || ptime) &&
      (!strcmp(name, "initialize_copy") || !strcmp(name, "initialize_dup") || !strcmp(name, "initialize_clone"))) {
    /* one argument, and for initialize_clone the keywords of clone after it */
    int ckw = argc == 2 && !strcmp(name, "initialize_clone") && fx_is_hash(argv[1]) && argv[1].v.p == L.kwhash;
    if (argc != 1 && !ckw) sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 1)", argc));
    if (ckw) fx_clone_kwargs(argv[1]);
    /* initialize_dup and initialize_clone of Object call initialize_copy */
    /* (the copy of an Array, a Hash or a String ends in its builtin initialize_copy, which replaces the contents) */
    if (name[12] != 'o' && ((!fx_is_fx_object(f->self) && !tsub && !ptime) || fx_find_method(fx_lookup_class(f->self), sp_sym_intern("initialize_copy")) ||
                            ((tsub || ptime) && fx_undef_in(fx_lookup_class(f->self), sp_sym_intern("initialize_copy"), 0))))
      fx_send(f->self, "initialize_copy", 1, argv);
    else if (tsub) fx_timesub_copy_init(f->self, argv[0]);
    else if (ptime) fx_time_copy_super(f->self, argv[0]);
    return f->self;
  }
  /* the same of a class or a module, for the copy that clone and dup make */
  if (f->self.tag == SP_TAG_CLASS && argc >= 1 &&
      (!strcmp(name, "initialize_copy") || !strcmp(name, "initialize_dup") || !strcmp(name, "initialize_clone"))) {
    if (name[12] != 'o' && fx_find_hook(f->self, "initialize_copy"))
      fx_send(f->self, "initialize_copy", 1, argv);
    return f->self;
  }
  /* the hooks of BasicObject for a singleton method do the same on any
     receiver, but from a method that the program gives to BasicObject
     itself: no hook is after that one */
  if (argc == 1 && (m->single || m->owner->cls_id >= FX_CLS_BASE || strcmp(m->owner->name, "BasicObject")) &&
      (!strcmp(name, "singleton_method_added") || !strcmp(name, "singleton_method_removed") ||
       !strcmp(name, "singleton_method_undefined")))
    return sp_box_nil();
  /* Object#<=>: 0 for the same object or an equal one, else nil */
  if (!strcmp(name, "<=>") && fx_super_has(f, name)) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    int same = sp_poly_truthy(fx_send(f->self, "equal?", 1, argv)) || sp_poly_truthy(fx_send(f->self, "==", 1, argv));
    return same ? sp_box_int(0) : sp_box_nil();
  }
  if (fx_super_has(f, name)) {
    if (fx_direct_past(f->self, fx_name_sym(name), argc, argv, blk, &out)) return out;
    /* a builtin method that Fluxpinel lacks */
    fx_trace_missing("super#", name, argc);
    fx_no_super(f->self, name, argc, argv);
  }
  L.kwhash = kw;
  fx_flagged_kw = flagged;
  return fx_super_missing(f->self, name, argc, argv, blk);
}

/* ---- control flow ---- */

/* ---- the fill of the kernel (docs/design.md, section 3.3.19) ----

   A binary of `xpin build` reads each source file of its kernel once more,
   in fill mode (fx_fill_kernel, load.c). The table of the kernel has no
   row for some methods of a class: a method with a keyword parameter, and
   a private method. Fill mode defines those methods from the source, so
   the walker runs them on the object of the kernel. It runs nothing else
   of the file: a statement that is not a class body, a def or a call of
   visibility has its effect in the kernel already. */

static int fx_fill;   /* a source of the kernel runs in fill mode */

/* A method of the fill, for the list of FLUXPINEL_FILLS. kind is 'i' for
   an instance method, 's' for a method of the class, and 'n' for an
   initialize whose class the walker cannot make (no row of `new`). */
typedef struct {
  const char *cls, *name, *file;
  int line, kind, writes;
} FxFill;
static FxFill *fx_fills;
static int fx_nfills, fx_fills_cap;

static bool fx_fill_writes_visit(const pm_node_t *n, void *data) {
  switch (PM_NODE_TYPE(n)) {
  case PM_INSTANCE_VARIABLE_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_OR_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_AND_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_TARGET_NODE:
    *(int *)data = 1;
    return false;
  default:
    return true;
  }
}

static void fx_fill_note(FxClass *k, const pm_def_node_t *d, int kind) {
  if (fx_nfills == fx_fills_cap) {
    fx_fills_cap = fx_fills_cap ? fx_fills_cap * 2 : 16;
    fx_fills = realloc(fx_fills, sizeof *fx_fills * (size_t)fx_fills_cap);
  }
  int writes = 0;
  const pm_node_t *body = d->body;
  if (body) pm_visit_node(body, fx_fill_writes_visit, &writes);
  fx_fills[fx_nfills++] = (FxFill){ k->name, strdup(sp_sym_to_s(fx_sym(d->name))), fx_source_of(&d->base)->real,
                                    fx_line(&d->base), kind, writes };
}

/* Whether the kernel has the method as native code. */
static int fx_fill_native(FxClass *k, sp_sym name, int single) {
  FxMethod *m = fx_table_get(single ? &k->smethods : &k->methods, name);
  return m && (m->kind == FX_M_EXTM || m->kind == FX_M_ENTRY);
}

/* Whether the def has a keyword parameter (k:, k: 1 or **rest). */
static __attribute__((unused)) int fx_fill_keywords(const pm_def_node_t *d) {
  const pm_parameters_node_t *p = d->parameters;
  if (!p) return 0;
  return p->keywords.size > 0 || (p->keyword_rest && PM_NODE_TYPE_P(p->keyword_rest, PM_KEYWORD_REST_PARAMETER_NODE));
}

/* Whether the node names state of the top level that the kernel keeps in
   C variables of its own, so the walker has another copy of it: an
   instance variable of main, or a global variable. A read of a global
   that the walker takes from the runtime ($stdout, $0) is no such node. */
static bool fx_fill_state_visit(const pm_node_t *n, void *data) {
  static const char *const shared[] = { "$stdout", "$stderr", "$stdin", "$?", "$$", "$0", "$PROGRAM_NAME",
                                        "$LOAD_PATH", "$:", "$-I", "$LOADED_FEATURES", "$\"" };
  switch (PM_NODE_TYPE(n)) {
  case PM_GLOBAL_VARIABLE_READ_NODE: {
    const char *name = sp_sym_to_s(fx_sym(((const pm_global_variable_read_node_t *)n)->name));
    for (size_t i = 0; i < sizeof shared / sizeof shared[0]; i++)
      if (!strcmp(name, shared[i])) return true;
    *(int *)data = 1;
    return false;
  }
  case PM_GLOBAL_VARIABLE_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_OR_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_AND_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_TARGET_NODE:
  case PM_INSTANCE_VARIABLE_READ_NODE:
  case PM_INSTANCE_VARIABLE_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_OR_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_AND_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_TARGET_NODE:
    *(int *)data = 1;
    return false;
  default:
    return true;
  }
}

/* Whether fill mode defines a def of the top level of a file of the
   kernel. The kernel has the method as a C function with no row in a
   table, so the walker calls a copy of its own, a private method of
   Object. A method that names state of the top level stays undefined:
   its copy would read another value than the native method does. The
   list has such a method with the kind 'g'. */
static int fx_fill_wants_top(const pm_def_node_t *d) {
  int state = 0;
  if (d->parameters) pm_visit_node((const pm_node_t *)d->parameters, fx_fill_state_visit, &state);
  const pm_node_t *body = d->body;
  if (body) pm_visit_node(body, fx_fill_state_visit, &state);
  /* The last def of a name is the method of the kernel. The list has one
     row for the name, that of the last def: the row of an earlier def
     goes. When fill mode leaves this def, the copy of an earlier def
     goes too. */
  const char *name = sp_sym_to_s(fx_sym(d->name));
  int copy = 0;
  for (int i = 0; i < fx_nfills;) {
    if (fx_fills[i].cls != L.object->name || strcmp(fx_fills[i].name, name)) { i++; continue; }
    if (fx_fills[i].kind == 'i') copy = 1;
    for (int j = i; j + 1 < fx_nfills; j++) fx_fills[j] = fx_fills[j + 1];
    fx_nfills--;
  }
  if (state && copy) fx_remove_method(L.object, 0, fx_sym(d->name));
  fx_fill_note(L.object, d, state ? 'g' : 'i');
  return !state;
}

/* Whether fill mode defines the def: a method of a class of the kernel
   that the table does not have, or a method of the top level. It notes
   the method for the list. */
static int fx_fill_wants(FxFrame *f, const pm_def_node_t *d) {
  FxClass *k;
  int single;
  d = fx_def_node(fx_def_of(d));
  if (d->receiver) {
    if (!PM_NODE_TYPE_P(d->receiver, PM_SELF_NODE)) return 0;
    k = fx_class_value(f->self);
    single = 1;
  } else {
    k = f->definee ? f->definee : f->cref;
    single = f->singleton_defs == 1;
  }
  /* fill mode enters no body of Object, so the frame is the top level */
  if (k == L.object && !d->receiver) return fx_fill_wants_top(d);
  if (!k || !fx_kernel_cls(k->cls_id)) return 0;
  sp_sym name = fx_sym(d->name);
  /* A method with a keyword parameter has no row, or a row that takes
     the keywords as one positional Hash (a method whose keywords are all
     required). The fill defines it in both cases. A kernel of a spinel
     with the rows of the keywords (FX_EXT_KW, Makefile) has a row that
     works, also for `new`, and the fill leaves the method to it. */
#ifdef FX_EXT_KW
  int kw = 0;
#else
  int kw = fx_fill_keywords(d);
#endif
  /* initialize runs in `new` of the kernel. With a keyword parameter,
     `new` has no row that works, the walker cannot make the object, and
     a def of initialize does not change that. */
  if (!single && !strcmp(sp_sym_to_s(name), "initialize")) {
    if (kw || !fx_fill_native(k, sp_sym_intern("new"), 1)) fx_fill_note(k, d, 'n');
    return 0;
  }
  if (!kw) {
    if (fx_fill_native(k, name, single)) return 0;
    /* after module_function, the def is the method of the module too */
    if (f->singleton_defs == 2 && fx_fill_native(k, name, 1)) return 0;
  }
  fx_fill_note(k, d, single || f->singleton_defs == 2 ? 's' : 'i');
  return 1;
}

/* Whether the call is `private`, `public`, ... with no receiver. */
static int fx_fill_vis_call(const pm_call_node_t *c) {
  static const char *const names[] = { "private", "public", "protected", "module_function", "private_class_method",
                                       "public_class_method" };
  if (c->receiver || c->block) return 0;
  const char *name = sp_sym_to_s(fx_sym(c->name));
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
    if (!strcmp(name, names[i])) return 1;
  return 0;
}

/* Whether each argument of the call of visibility is the Symbol of a
   method that the fill defined in the class of the frame. */
static int fx_fill_vis_args(FxFrame *f, const pm_call_node_t *c) {
  FxClass *k = f->definee ? f->definee : f->cref;
  const pm_node_list_t *args = &c->arguments->arguments;
  int single = f->singleton_defs == 1 || strstr(sp_sym_to_s(fx_sym(c->name)), "class_method") != NULL;
  for (size_t i = 0; i < args->size; i++) {
    if (!PM_NODE_TYPE_P(args->nodes[i], PM_SYMBOL_NODE)) return 0;
    sp_RbVal s = fx_eval(f, args->nodes[i]);
    FxMethod *m = fx_table_get(single ? &k->smethods : &k->methods, (sp_sym)s.v.i);
    if (!m || m->kind != FX_M_DEF) return 0;
  }
  return 1;
}

/* The statements of the top level or of a class body, in fill mode. */
static sp_RbVal fx_fill_stmts(FxFrame *f, const pm_statements_node_t *s) {
  for (size_t i = 0; i < s->body.size && L.ctl == FX_CTL_NONE; i++) {
    const pm_node_t *n = s->body.nodes[i];
    f->at = n;
    switch (PM_NODE_TYPE(n)) {
    case PM_CLASS_NODE:
    case PM_MODULE_NODE:
      fx_eval(f, n);   /* fx_class_def enters a class of the kernel only */
      break;
    case PM_SINGLETON_CLASS_NODE: {
      FxClass *k = fx_class_value(f->self);
      if (PM_NODE_TYPE_P(((const pm_singleton_class_node_t *)n)->expression, PM_SELF_NODE) && k && fx_kernel_cls(k->cls_id))
        fx_eval(f, n);
      break;
    }
    case PM_DEF_NODE:
      if (fx_fill_wants(f, (const pm_def_node_t *)n)) fx_define(f, (const pm_def_node_t *)n);
      break;
    case PM_CALL_NODE: {
      const pm_call_node_t *c = (const pm_call_node_t *)n;
      if (!fx_fill_vis_call(c)) break;
      size_t argc = c->arguments ? c->arguments->arguments.size : 0;
      if (argc == 0) {
        fx_eval(f, n);   /* the visibility of the defs that follow */
      } else if (argc == 1 && PM_NODE_TYPE_P(c->arguments->arguments.nodes[0], PM_DEF_NODE)) {
        /* private def m: the call defines the method, then hides it */
        if (fx_fill_wants(f, (const pm_def_node_t *)c->arguments->arguments.nodes[0])) fx_eval(f, n);
      } else if (fx_fill_vis_args(f, c)) {
        fx_eval(f, n);
      }
      break;
    }
    default:
      break;
    }
  }
  return sp_box_nil();
}

static sp_RbVal fx_eval_stmts(FxFrame *f, const pm_statements_node_t *s) {
  sp_RbVal v = sp_box_nil();
  if (!s) return v;
  if (fx_fill) return fx_fill_stmts(f, s);
  for (size_t i = 0; i < s->body.size; i++) {
    if (SP_UNLIKELY(fx_tp_on)) return fx_tp_stmts(f, s, i);
    f->at = s->body.nodes[i];
    v = fx_eval(f, s->body.nodes[i]);
    if (L.ctl != FX_CTL_NONE) break;
  }
  return v;
}

/* while and until. post is set for `begin ... end while c`, whose body
   runs once before the first test. A redo runs the body again with no
   test. */
static sp_RbVal fx_while(FxFrame *f, const pm_node_t *pred, const pm_statements_node_t *body, int until,
                         int post) {
  for (int first = 1;; first = 0) {
    /* a back-edge lets another green thread run, as in AOT code */
    fx_poll();
    if (!(post && first)) {
      sp_RbVal c = fx_eval(f, pred);
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      if (sp_poly_truthy(c) == until) return sp_box_nil();
    }
    do {
      if (L.ctl == FX_CTL_REDO) L.ctl = FX_CTL_NONE;
      fx_eval_stmts(f, body);
    } while (L.ctl == FX_CTL_REDO);
    if (L.ctl == FX_CTL_BREAK) { L.ctl = FX_CTL_NONE; return L.ctl_val; }
    if (L.ctl == FX_CTL_NEXT) { L.ctl = FX_CTL_NONE; continue; }
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  }
}

/* The loop n in the tree walker. */
static sp_RbVal fx_loop_node(FxFrame *f, const pm_node_t *n) {
  const int post = PM_NODE_FLAG_P(n, PM_LOOP_FLAGS_BEGIN_MODIFIER);
  if (PM_NODE_TYPE_P(n, PM_WHILE_NODE)) return fx_while(f, ((const pm_while_node_t *)n)->predicate, ((const pm_while_node_t *)n)->statements, 0, post);
  return fx_while(f, ((const pm_until_node_t *)n)->predicate, ((const pm_until_node_t *)n)->statements, 1, post);
}

/* for x in c: each of c with a block of C. The index and the locals of the
   body are those of the scope, as in CRuby. A break ends the each, and
   answers its value; the loop answers what each answers. */
static int fx_mw_prepare(FxFrame *f, const pm_node_t *t, sp_PolyArray *pre);
static void fx_mw_assign(FxFrame *f, const pm_node_t *t, sp_RbVal v, sp_PolyArray *pre, sp_int *pi);

typedef struct {
  FxFrame *f;
  const pm_for_node_t *n;
  const FxBlock *self;
} FxFor;

static sp_RbVal fx_for_step(void *ctx, int argc, sp_RbVal *argv) {
  SP_GC_SAVE();
  FxFor *w = (FxFor *)ctx;
  /* as the parameters of a block: one index takes the first value that
     each yields, and `for a, b` takes them all */
  sp_RbVal v = argc >= 1 ? argv[0] : sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  if (argc > 1 && PM_NODE_TYPE_P(w->n->index, PM_MULTI_TARGET_NODE)) {
    sp_PolyArray *p = sp_PolyArray_new();
    v = sp_box_poly_array(p);
    for (int i = 0; i < argc; i++) sp_PolyArray_push(p, argv[i]);
  }
  sp_PolyArray *pre = sp_PolyArray_new();
  SP_GC_ROOT(pre);
  if (!fx_mw_prepare(w->f, w->n->index, pre)) return sp_box_nil();
  sp_int pi = 0;
  fx_mw_assign(w->f, w->n->index, v, pre, &pi);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  do {
    if (L.ctl == FX_CTL_REDO) L.ctl = FX_CTL_NONE;
    fx_eval_stmts(w->f, w->n->statements);
  } while (L.ctl == FX_CTL_REDO);
  if (L.ctl == FX_CTL_NEXT) L.ctl = FX_CTL_NONE;
  if (L.ctl == FX_CTL_BREAK) {
    L.ctl = FX_CTL_BREAK_BLOCK;
    L.ctl_target = w->self;
  }
  return sp_box_nil();
}

static sp_RbVal fx_for(FxFrame *f, const pm_for_node_t *n) {
  sp_RbVal c = fx_eval(f, n->collection);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(c);
  FxFor w = { .f = f, .n = n };
  FxBlock cb = { .cfn = fx_for_step, .ctx = &w };
  w.self = &cb;
  sp_RbVal v = fx_send_b(c, "each", 0, NULL, &cb);
  if (L.ctl == FX_CTL_BREAK_BLOCK && L.ctl_target == &cb) {
    L.ctl = FX_CTL_NONE;
    return L.ctl_val;
  }
  return v;
}

/* Whether the value v of a when clause takes the subject: v === subject,
   or v itself for a case with no subject. */
static int fx_when_hit(sp_RbVal v, const sp_RbVal *subject) {
  if (!subject) return sp_poly_truthy(v);
  sp_RbVal s = *subject, out;
  if (fx_fast_eqq(v, s, &out)) return sp_poly_truthy(out);
  return sp_poly_truthy(fx_send(v, "===", 1, &s));
}

/* case / when: the first when with a value that takes the subject runs,
   else the else clause. A splat (`when *list`) tests each element. */
static sp_RbVal fx_case(FxFrame *f, const pm_case_node_t *c) {
  SP_GC_SAVE();
  sp_RbVal subject = sp_box_nil(), v = sp_box_nil();
  SP_GC_ROOT_RBVAL(subject);
  SP_GC_ROOT_RBVAL(v);
  if (c->predicate) {
    subject = fx_eval(f, c->predicate);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  }
  const sp_RbVal *sp = c->predicate ? &subject : NULL;
  for (size_t i = 0; i < c->conditions.size; i++) {
    const pm_when_node_t *w = (const pm_when_node_t *)c->conditions.nodes[i];
    for (size_t j = 0; j < w->conditions.size; j++) {
      const pm_node_t *cn = w->conditions.nodes[j];
      int hit = 0;
      if (PM_NODE_TYPE_P(cn, PM_SPLAT_NODE)) {
        sp_PolyArray *list = sp_PolyArray_new();
        SP_GC_ROOT(list);
        v = fx_eval(f, ((const pm_splat_node_t *)cn)->expression);
        if (L.ctl != FX_CTL_NONE) return sp_box_nil();
        fx_spread(list, v);
        f->at = cn;
        for (sp_int k = 0; k < list->len && !hit; k++) hit = fx_when_hit(list->data[k], sp);
      } else {
        v = fx_eval(f, cn);
        if (L.ctl != FX_CTL_NONE) return sp_box_nil();
        f->at = cn;
        hit = fx_when_hit(v, sp);
      }
      if (hit) return fx_eval_stmts(f, w->statements);
    }
  }
  return c->else_clause ? fx_eval(f, (const pm_node_t *)c->else_clause) : sp_box_nil();
}

/* The state of one pattern match. With want set (a single pattern: `=>`,
   or a case/in with one `in` and no else), why keeps the check that failed
   last, for the message of NoMatchingPatternError, as CRuby gives it. */
typedef struct {
  int want;
  int key_missing;  /* why is a missing key: NoMatchingPatternKeyError */
  const char *why;
} FxPat;

/* a ++ b ++ c, in one allocation. The arguments stay rooted across it, so
   a long inspect survives. */
static const char *fx_cat3(const char *a, const char *b, const char *c) {
  SP_GC_ROOT_STR(a);
  SP_GC_ROOT_STR(b);
  SP_GC_ROOT_STR(c);
  size_t la = strlen(a), lb = strlen(b), lc = strlen(c);
  char *s = sp_str_alloc(la + lb + lc);
  memcpy(s, a, la);
  memcpy(s + la, b, lb);
  memcpy(s + la + lb, c, lc);
  s[la + lb + lc] = 0;
  return s;
}

static int fx_pat_fail(FxPat *p, const char *why, int key) {
  p->why = why;
  p->key_missing = key;
  return 0;
}

/* "<inspect of v><tail>", for a check on one value. */
static int fx_pat_fail_on(FxPat *p, sp_RbVal v, const char *tail) {
  if (!p->want) return 0;
  const char *s = sp_poly_inspect(v);
  return fx_pat_fail(p, fx_cat3(s, tail, ""), 0);
}

/* A value pattern (a literal, a constant, a Range, a pin, ...): pat === v. */
static int fx_pat_value(FxFrame *f, FxPat *p, const pm_node_t *n, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal pv = fx_eval(f, n);
  if (L.ctl != FX_CTL_NONE) return 0;
  SP_GC_ROOT_RBVAL(pv);
  sp_RbVal arg = v;
  if (fx_when_hit(pv, &arg)) return 1;
  if (!p->want) return 0;
  const char *a = sp_poly_inspect(pv);
  SP_GC_ROOT(a);
  const char *b = sp_poly_inspect(v);
  SP_GC_ROOT(b);
  return fx_pat_fail(p, fx_cat3(fx_cat3(a, " === ", b), " does not return true", ""), 0);
}

static int fx_pattern(FxFrame *f, FxPat *p, const pm_node_t *n, sp_RbVal v);

/* The Array that v.deconstruct gives, or nil when v has no deconstruct.
   An Array is its own. */
static sp_RbVal fx_pat_deconstruct(FxPat *p, sp_RbVal v) {
  if (fx_is_array_value(v)) return v;
  SP_GC_ROOT_RBVAL(v);
  if (!sp_poly_truthy(fx_respond_to(v, sp_box_sym(sp_sym_intern("deconstruct")), sp_box_bool(0)))) {
    fx_pat_fail_on(p, v, " does not respond to #deconstruct");
    return sp_box_nil();
  }
  sp_RbVal d = fx_send(v, "deconstruct", 0, NULL);
  if (!fx_is_array_value(d)) sp_raise_cls("TypeError", "deconstruct must return Array");
  return d;
}

/* Matches the elements [from, from + list->size) of the Array d. */
static int fx_pat_elems(FxFrame *f, FxPat *p, const pm_node_list_t *list, sp_RbVal d, sp_int from) {
  for (size_t i = 0; i < list->size; i++)
    if (!fx_pattern(f, p, list->nodes[i], sp_poly_arr_get(d, from + (sp_int)i))) return 0;
  return 1;
}

/* Binds the splat `*name` to the elements [from, to) of the Array d. A
   splat with no name, or an implicit rest (`in a,`), binds nothing. */
static void fx_pat_rest(FxFrame *f, const pm_node_t *rest, sp_RbVal d, sp_int from, sp_int to) {
  if (!rest || !PM_NODE_TYPE_P(rest, PM_SPLAT_NODE)) return;
  const pm_node_t *t = ((const pm_splat_node_t *)rest)->expression;
  if (!t) return;
  SP_GC_ROOT_RBVAL(d);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (sp_int i = from; i < to; i++) sp_PolyArray_push(a, sp_poly_arr_get(d, i));
  const pm_local_variable_target_node_t *x = (const pm_local_variable_target_node_t *)t;
  *fx_local(f, t, x->name, x->depth) = sp_box_poly_array(a);
}

/* [a, *rest, b] and Const(a, b): the constant takes v, then the elements
   of v.deconstruct take the patterns. */
static int fx_pat_array(FxFrame *f, FxPat *p, const pm_array_pattern_node_t *n, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  if (n->constant && !fx_pat_value(f, p, n->constant, v)) return 0;
  sp_RbVal d = fx_pat_deconstruct(p, v);
  if (d.tag == SP_TAG_NIL) return 0;
  SP_GC_ROOT_RBVAL(d);
  sp_int len = sp_poly_length(d), pre = (sp_int)n->requireds.size, post = (sp_int)n->posts.size;
  if (n->rest ? len < pre + post : len != pre + post) {
    if (!p->want) return 0;
    const char *s = sp_poly_inspect(d);
    SP_GC_ROOT(s);
    return fx_pat_fail(p, fx_cat3(s, sp_sprintf(" length mismatch (given %lld, expected %lld%s)", (long long)len,
                                                (long long)(pre + post), n->rest ? "+" : ""), ""), 0);
  }
  if (!fx_pat_elems(f, p, &n->requireds, d, 0)) return 0;
  if (!fx_pat_elems(f, p, &n->posts, d, len - post)) return 0;
  fx_pat_rest(f, n->rest, d, pre, len - post);
  return 1;
}

/* [*, a, b, *]: the first run of elements that takes the patterns. */
static int fx_pat_find(FxFrame *f, FxPat *p, const pm_find_pattern_node_t *n, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  if (n->constant && !fx_pat_value(f, p, n->constant, v)) return 0;
  sp_RbVal d = fx_pat_deconstruct(p, v);
  if (d.tag == SP_TAG_NIL) return 0;
  SP_GC_ROOT_RBVAL(d);
  sp_int len = sp_poly_length(d), k = (sp_int)n->requireds.size;
  if (len < k) {
    if (!p->want) return 0;
    const char *s = sp_poly_inspect(d);
    SP_GC_ROOT(s);
    return fx_pat_fail(p, fx_cat3(s, sp_sprintf(" length mismatch (given %lld, expected %lld+)", (long long)len,
                                                (long long)k), ""), 0);
  }
  /* a failed try is not the reason: the message names the find pattern */
  int want = p->want;
  p->want = 0;
  for (sp_int at = 0; at + k <= len; at++) {
    int hit = fx_pat_elems(f, p, &n->requireds, d, at);
    if (L.ctl != FX_CTL_NONE) { p->want = want; return 0; }
    if (hit) {
      p->want = want;
      fx_pat_rest(f, (const pm_node_t *)n->left, d, 0, at);
      fx_pat_rest(f, n->right, d, at + k, len);
      return 1;
    }
  }
  p->want = want;
  return fx_pat_fail_on(p, d, " does not match to find pattern");
}

/* {a:, b: pat, **rest} and Const(a:): the constant takes v, then
   v.deconstruct_keys gives a Hash. Each key must be there, and its value
   takes the pattern. `**rest` binds the other pairs, and `**nil` wants
   none. A Hash is its own deconstruct_keys. */
static int fx_pat_hash(FxFrame *f, FxPat *p, const pm_hash_pattern_node_t *n, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  if (n->constant && !fx_pat_value(f, p, n->constant, v)) return 0;
  const pm_node_t *rest = n->rest;
  int named_rest = rest && PM_NODE_TYPE_P(rest, PM_ASSOC_SPLAT_NODE) && ((const pm_assoc_splat_node_t *)rest)->value;
  sp_RbVal d = v;
  SP_GC_ROOT_RBVAL(d);
  if (!fx_is_hash(v)) {
    if (!sp_poly_truthy(fx_respond_to(v, sp_box_sym(sp_sym_intern("deconstruct_keys")), sp_box_bool(0))))
      return fx_pat_fail_on(p, v, " does not respond to #deconstruct_keys");
    /* the keys of the pattern, or nil for `**rest` and for no keys, as in
       CRuby: a Struct answers all its members for nil */
    sp_RbVal keys = sp_box_nil();
    SP_GC_ROOT_RBVAL(keys);
    if (!named_rest && n->elements.size > 0) {
      sp_PolyArray *a = sp_PolyArray_new();
      keys = sp_box_poly_array(a);
      for (size_t i = 0; i < n->elements.size; i++) {
        sp_RbVal k = fx_eval(f, ((const pm_assoc_node_t *)n->elements.nodes[i])->key);
        if (L.ctl != FX_CTL_NONE) return 0;
        sp_PolyArray_push(a, k);
      }
    }
    d = fx_send(v, "deconstruct_keys", 1, &keys);
    if (!fx_is_hash(d)) sp_raise_cls("TypeError", "deconstruct_keys must return Hash");
  }
  if (n->elements.size == 0 && !rest) {
    if (sp_poly_truthy(fx_send(d, "empty?", 0, NULL))) return 1;
    return fx_pat_fail_on(p, d, " is not empty");
  }
  sp_RbVal left = sp_box_nil();
  SP_GC_ROOT_RBVAL(left);
  if (rest) left = fx_send(d, "dup", 0, NULL);
  for (size_t i = 0; i < n->elements.size; i++) {
    const pm_assoc_node_t *a = (const pm_assoc_node_t *)n->elements.nodes[i];
    sp_RbVal k = fx_eval(f, a->key);
    if (L.ctl != FX_CTL_NONE) return 0;
    SP_GC_ROOT_RBVAL(k);
    if (!sp_poly_truthy(fx_send(d, "key?", 1, &k))) {
      if (!p->want) return 0;
      const char *s = sp_poly_inspect(k);
      return fx_pat_fail(p, fx_cat3("key not found: ", s, ""), 1);
    }
    sp_RbVal e = fx_send(d, "[]", 1, &k);
    if (!fx_pattern(f, p, a->value, e)) return 0;
    if (rest) fx_send(left, "delete", 1, &k);
  }
  if (named_rest) return fx_pattern(f, p, ((const pm_assoc_splat_node_t *)rest)->value, left);
  if (rest && PM_NODE_TYPE_P(rest, PM_NO_KEYWORDS_PARAMETER_NODE) &&
      !sp_poly_truthy(fx_send(left, "empty?", 0, NULL))) {
    if (!p->want) return 0;
    const char *s = sp_poly_inspect(left);
    return fx_pat_fail(p, fx_cat3("rest of ", s, " is not empty"), 0);
  }
  return 1;
}

/* Whether v takes the pattern n. A name in the pattern binds as the match
   goes, as in CRuby. Answers 0 also when a jump is pending. */
static int fx_pattern(FxFrame *f, FxPat *p, const pm_node_t *n, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  switch (PM_NODE_TYPE(n)) {
  case PM_LOCAL_VARIABLE_TARGET_NODE: {
    const pm_local_variable_target_node_t *x = (const pm_local_variable_target_node_t *)n;
    *fx_local(f, n, x->name, x->depth) = v;
    return 1;
  }
  case PM_IMPLICIT_NODE:
    return fx_pattern(f, p, ((const pm_implicit_node_t *)n)->value, v);
  case PM_CAPTURE_PATTERN_NODE: {
    const pm_capture_pattern_node_t *c = (const pm_capture_pattern_node_t *)n;
    if (!fx_pattern(f, p, c->value, v)) return 0;
    *fx_local(f, (const pm_node_t *)c->target, c->target->name, c->target->depth) = v;
    return 1;
  }
  case PM_ALTERNATION_PATTERN_NODE: {
    const pm_alternation_pattern_node_t *a = (const pm_alternation_pattern_node_t *)n;
    if (fx_pattern(f, p, a->left, v)) return 1;
    if (L.ctl != FX_CTL_NONE) return 0;
    return fx_pattern(f, p, a->right, v);
  }
  case PM_PINNED_VARIABLE_NODE:
    return fx_pat_value(f, p, ((const pm_pinned_variable_node_t *)n)->variable, v);
  case PM_PINNED_EXPRESSION_NODE:
    return fx_pat_value(f, p, ((const pm_pinned_expression_node_t *)n)->expression, v);
  case PM_ARRAY_PATTERN_NODE:
    return fx_pat_array(f, p, (const pm_array_pattern_node_t *)n, v);
  case PM_FIND_PATTERN_NODE:
    return fx_pat_find(f, p, (const pm_find_pattern_node_t *)n, v);
  case PM_HASH_PATTERN_NODE:
    return fx_pat_hash(f, p, (const pm_hash_pattern_node_t *)n, v);
  default:
    return fx_pat_value(f, p, n, v);
  }
}

/* Raises the NoMatchingPatternError of a subject that no pattern took:
   "<inspect>: <why>" for a single pattern, else the inspect alone. */
static __attribute__((noreturn)) void fx_pat_raise(FxPat *p, sp_RbVal subject) {
  SP_GC_ROOT_RBVAL(subject);
  const char *s = sp_poly_inspect(subject);
  SP_GC_ROOT(s);
  const char *msg = p->want && p->why ? fx_cat3(s, ": ", p->why) : s;
  sp_raise_cls(p->key_missing ? "NoMatchingPatternKeyError" : "NoMatchingPatternError", msg);
}

/* case / in: the first `in` whose pattern takes the subject, and whose
   guard (`if` / `unless`) holds, runs. With no else, no match raises. */
static sp_RbVal fx_case_match(FxFrame *f, const pm_case_match_node_t *c) {
  SP_GC_SAVE();
  sp_RbVal subject = fx_eval(f, c->predicate);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(subject);
  FxPat p = { c->conditions.size == 1 && !c->else_clause, 0, NULL };
  SP_GC_ROOT(p.why);
  for (size_t i = 0; i < c->conditions.size; i++) {
    const pm_in_node_t *in = (const pm_in_node_t *)c->conditions.nodes[i];
    const pm_node_t *pat = in->pattern, *guard = NULL;
    int unless = PM_NODE_TYPE_P(pat, PM_UNLESS_NODE);
    if (PM_NODE_TYPE_P(pat, PM_IF_NODE) || unless) {
      const pm_statements_node_t *st = unless ? ((const pm_unless_node_t *)pat)->statements
                                              : ((const pm_if_node_t *)pat)->statements;
      guard = unless ? ((const pm_unless_node_t *)pat)->predicate : ((const pm_if_node_t *)pat)->predicate;
      pat = st->body.nodes[0];
    }
    int hit = fx_pattern(f, &p, pat, subject);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (hit && guard) {
      sp_RbVal g = fx_eval(f, guard);
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      hit = sp_poly_truthy(g) != unless;
      if (!hit && p.want) fx_pat_fail(&p, "guard clause does not return true", 0);
    }
    if (hit) return fx_eval_stmts(f, in->statements);
  }
  if (c->else_clause) return fx_eval(f, (const pm_node_t *)c->else_clause);
  fx_pat_raise(&p, subject);
}

/* `v in pat` answers whether v takes pat; `v => pat` raises when not. */
static sp_RbVal fx_match(FxFrame *f, const pm_node_t *value, const pm_node_t *pat, int required) {
  SP_GC_SAVE();
  sp_RbVal v = fx_eval(f, value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  FxPat p = { required, 0, NULL };
  SP_GC_ROOT(p.why);
  int hit = fx_pattern(f, &p, pat, v);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (required) {
    if (!hit) fx_pat_raise(&p, v);
    return sp_box_nil();
  }
  return sp_box_bool(hit);
}

/* The value that return / break / next carry: nil, one value, or an Array.
   A splat (`next *x`) makes an Array of the values it spreads. */
static sp_RbVal fx_jump_value(FxFrame *f, const pm_arguments_node_t *args) {
  if (!args || args->arguments.size == 0) return sp_box_nil();
  if (args->arguments.size == 1 && !PM_NODE_TYPE_P(args->arguments.nodes[0], PM_SPLAT_NODE))
    return fx_eval(f, args->arguments.nodes[0]);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (size_t i = 0; i < args->arguments.size; i++) {
    const pm_node_t *e = args->arguments.nodes[i];
    if (PM_NODE_TYPE_P(e, PM_SPLAT_NODE)) {
      const pm_node_t *x = ((const pm_splat_node_t *)e)->expression;
      sp_RbVal v = x ? fx_eval(f, x) : fx_anon(fx_method_frame(f))[0];
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      fx_spread(a, v);
      continue;
    }
    sp_RbVal v = fx_eval(f, e);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    sp_PolyArray_push(a, v);
  }
  return sp_box_poly_array(a);
}

/* A next, break or return with the value v, which the callers find in L.ctl. */
static sp_RbVal fx_jump_with(FxFrame *f, FxCtl kind, sp_RbVal v) {
  L.ctl_val = v;
  L.ctl = kind;
  if (kind == FX_CTL_RETURN) {
    /* a return in a block leaves the method that holds it, or the lambda */
    FxFrame *t = f;
    while (t->parent && !t->lambda) t = t->parent;
    /* a heap frame returns from its frame on the C stack, which a Proc can
       outlive (CRuby: LocalJumpError). END { } has nothing to return from. */
    if (t->heap ? !fx_env_live(t) : !t->lambda && t->bt_node && PM_NODE_TYPE_P(t->bt_node, PM_POST_EXECUTION_NODE)) {
      L.ctl = FX_CTL_NONE;
      sp_raise_cls("LocalJumpError", "unexpected return");
    }
    if (t->heap) t = t->stack;
    L.ctl_target = t;
  }
  return sp_box_nil();
}
static sp_RbVal fx_jump(FxFrame *f, FxCtl kind, const pm_arguments_node_t *args) {
  const sp_RbVal v = fx_jump_value(f, args);
  return L.ctl == FX_CTL_NONE ? fx_jump_with(f, kind, v) : sp_box_nil();
}

/* ---- literals ---- */

/* An Integer literal: an Integer, or a Bignum when it does not fit 64 bits
   (in every mode, as in CRuby). The Bignum comes from the decimal text, as
   spinel's codegen makes it (sp_bigint_new_str). */
static sp_RbVal fx_integer(const pm_integer_t *iv) {
  uint64_t u = 0;
  int big = iv->values && iv->length > 2;
  if (!iv->values) u = iv->value;
  else if (iv->length == 2) u = (uint64_t)iv->values[1] << 32 | iv->values[0];
  if (big || u > (uint64_t)INT64_MAX + (iv->negative ? 1 : 0)) {
    pm_buffer_t buf;
    pm_buffer_init(&buf);
    pm_integer_string(&buf, iv);
    const char *s = sp_sprintf("%.*s", (int)pm_buffer_length(&buf), pm_buffer_value(&buf));
    pm_buffer_free(&buf);
    SP_GC_ROOT_STR(s);
    return sp_box_bigint(sp_bigint_new_str(s, 10));
  }
  return sp_box_int(iv->negative ? (sp_int)(0 - u) : (sp_int)u);
}

/* A new mutable String with the given bytes, as a literal makes one. */
static sp_RbVal fx_new_string(const uint8_t *p, size_t len) {
  char *d = sp_str_alloc(len);
  if (len) memcpy(d, p, len);
  d[len] = 0;
  return sp_box_str_new(d);
}

/* The same, in the encoding of the String src that the bytes come from: a
   substring of a binary String is binary. */
static sp_RbVal fx_new_string_like(const char *src, const uint8_t *p, size_t len) {
  char *d = sp_str_alloc(len);
  if (len) memcpy(d, p, len);
  d[len] = 0;
  sp_str_bin_like(src, d);
  return sp_box_str_new(d);
}

/* The frozen String of a literal. One text has one String, as in CRuby
   with frozen literals and in the code that spinel emits: two literals of
   the same bytes are equal?, and a literal answers the same object at each
   run. The String is the one of the table of the runtime (String#-@). The
   table here finds it with no new String at each run of a literal, and
   keeps it for the life of the process, as the loader keeps the tree of
   each source. A frozen String keeps its bytes, so they are the key. */
static struct {
  sp_String **v;
  size_t n, cap;   /* cap is 0 or a power of 2 */
  size_t n_old;    /* how many the last collection marked (fx_lit_mark) */
} fx_lits;

static sp_String **fx_lit_slot(sp_String **v, size_t cap, const uint8_t *p, size_t len) {
  uint64_t h = 1469598103934665603ULL;   /* FNV-1a */
  for (size_t i = 0; i < len; i++) h = (h ^ p[i]) * 1099511628211ULL;
  for (size_t i = (size_t)h & (cap - 1);; i = (i + 1) & (cap - 1)) {
    sp_String *s = v[i];
    if (!s || ((size_t)sp_String_length(s) == len && memcmp(sp_String_cstr(s), p, len) == 0)) return &v[i];
  }
}

static sp_RbVal fx_frozen_literal(const uint8_t *p, size_t len) {
  if (fx_lits.cap) {
    sp_String *s = *fx_lit_slot(fx_lits.v, fx_lits.cap, p, len);
    if (s) return sp_box_obj(s, SP_BUILTIN_STRBUF);
  }
  if ((fx_lits.n + 1) * 2 > fx_lits.cap) {
    size_t cap = fx_lits.cap ? fx_lits.cap * 2 : 256;
    sp_String **v = calloc(cap, sizeof *v);
    if (!v) sp_oom_die();
    for (size_t i = 0; i < fx_lits.cap; i++) {
      sp_String *s = fx_lits.v[i];
      if (s) *fx_lit_slot(v, cap, (const uint8_t *)sp_String_cstr(s), (size_t)sp_String_length(s)) = s;
    }
    sp_String **old = fx_lits.v;
    fx_lits.v = v;
    fx_lits.cap = cap;
    free(old);
  }
  /* the String that String#-@ answers for the text: `-s` of the same bytes
     is the object of the literal, as in CRuby */
  sp_RbVal str = sp_poly_neg_chk(fx_new_string(p, len));
  *fx_lit_slot(fx_lits.v, fx_lits.cap, p, len) = (sp_String *)str.v.p;
  fx_lits.n++;
  return str;
}

/* Whether the literal n is a BINARY String: a high \x escape in a US-ASCII
   source, or a literal of a BINARY source with no \u escape. */
static int fx_lit_binary(const pm_node_t *n) {
  if (!fx_other_encodings || PM_NODE_FLAG_P(n, PM_STRING_FLAGS_FORCED_UTF8_ENCODING)) return 0;
  return PM_NODE_FLAG_P(n, PM_STRING_FLAGS_FORCED_BINARY_ENCODING) ||
         fx_source_of(n)->encoding == PM_ENCODING_ASCII_8BIT_ENTRY;
}

static sp_RbVal fx_binary_literal(const pm_string_t *s) {
  size_t len = pm_string_length(s);
  char *d = sp_str_alloc(len);
  if (len) memcpy(d, pm_string_source(s), len);
  d[len] = 0;
  sp_str_mark_binary(d);
  return sp_box_str_new(d);
}

/* The collector keeps the Strings of the table (fx_hook_mark). A program that
   runs for a while adds none, and a minor collection then has nothing to do. */
static void fx_lit_mark(void) {
  if (sp_gc_minor_keeps_marked() && fx_lits.n == fx_lits.n_old) return;
  for (size_t i = 0; i < fx_lits.cap; i++)
    if (fx_lits.v[i]) sp_mark_rbval(sp_box_obj(fx_lits.v[i], SP_BUILTIN_STRBUF));
  fx_lits.n_old = fx_lits.n;
}

/* v is the String that String#-@ answers for its text, in the table of
   the runtime: each literal of the text is this object, and so is `-s` of
   a String of the same bytes. Many places of the program share it, so it
   takes no singleton class (fx_singleton_of), as in CRuby. A literal that
   runs after the `-s` gets the same String, so the test reads the table
   of the runtime and not the table of the literals. */
static int fx_str_interned(sp_RbVal v) {
  if (!fx_is_string(v)) return 0;
  const char *s = sp_rbval_string_bytes(v);
  if (!sp_str_is_frozen_val(s)) return 0;
  return sp_fstr_find(&sp_fstr_tab, &sp_fzl_lits, s) == s;
}

/* prism marks each plain literal frozen: by default (the option is on, and
   a file with no comment gets the mark), or with `# frozen_string_literal:
   true` at the top of the file. A file that says `false` leaves its
   literals mutable, as CRuby does. --disable=frozen-string-literal leaves
   the comment of the file to decide. A literal with a `#{}` part has no
   mark, and is a new mutable String at each run. */
static inline int fx_lit_frozen_p(const pm_node_t *n, pm_node_flags_t frozen) {
  return PM_NODE_FLAG_P(n, frozen);
}

/* The text of a part of an interpolated literal that is no String: its to_s, also one that the program gives to a builtin
   class, and `#<C:0x...>` when that answers no String. */
static sp_RbVal fx_as_string(sp_RbVal v);   /* builtin.c */
static inline sp_RbVal fx_part_text(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ || v.tag == SP_TAG_CLASS || SP_UNLIKELY(fx_display_plain) ? fx_as_string(v) : sp_poly_to_s_box(v);
}

/* fx_interpolate for the usual count of parts: the values stay in the frame, and the bytes of the parts go into the
   String at once. Answers 0 when a break, a next or a return left a part. */
enum { FX_INTERP_PARTS = 12 };
static sp_RbVal fx_interpolate(FxFrame *f, const pm_node_list_t *parts);
/* The String of the parts of an interpolated literal: v has the value of each, a String that the caller roots, or nil
   for a plain text. plain: no text is binary. */
static sp_RbVal fx_interp_join(const pm_node_list_t *parts, const sp_RbVal *v, int plain) {
  SP_GC_SAVE();
  const int n = (int)parts->size;
  size_t len = 0;
  for (int i = 0; i < n; i++) {
    if (v[i].tag == SP_TAG_NIL) { len += pm_string_length(&((const pm_string_node_t *)parts->nodes[i])->unescaped); continue; }
    const sp_String *s = (const sp_String *)v[i].v.p;
    len += (size_t)s->len;
    plain &= !s->binary;
  }
  if (!plain) {
    /* a part of another encoding: the rules of String#+ tell the one of the answer */
    sp_RbVal out = fx_new_string(NULL, 0), p = out;
    SP_GC_ROOT_RBVAL(out);
    SP_GC_ROOT_RBVAL(p);
    for (int i = 0; i < n; i++) {
      if (v[i].tag == SP_TAG_NIL) {
        const pm_string_t *s = &((const pm_string_node_t *)parts->nodes[i])->unescaped;
        p = fx_new_string(pm_string_source(s), pm_string_length(s));
      } else {
        p = v[i];
      }
      out = sp_poly_add(out, p);
    }
    return out;
  }
  char *d = sp_str_alloc(len), *to = d;
  int ascii = 1;
  for (int i = 0; i < n; i++) {
    const char *from;
    size_t k;
    if (v[i].tag == SP_TAG_NIL) {
      const pm_string_t *s = &((const pm_string_node_t *)parts->nodes[i])->unescaped;
      from = (const char *)pm_string_source(s);
      k = pm_string_length(s);
      ascii = ascii && sp_bytes_all_ascii7_small(from, k);
    } else {
      sp_String *s = (sp_String *)v[i].v.p;
      from = sp_String_cstr(s);
      k = (size_t)s->len;
      ascii = ascii && (!k || sp_fd_is_ascii7(s));
    }
    memcpy(to, from, k);
    to += k;
  }
  *to = 0;
  if (ascii) sp_str_mark_ascii7(d);
  return sp_box_str_new(d);
}

static int fx_interpolate_few(FxFrame *f, const pm_node_list_t *parts, sp_RbVal *out) {
  SP_GC_SAVE();
  const int n = (int)parts->size;
  sp_RbVal v[FX_INTERP_PARTS];
  int plain = 1;
  for (int i = 0; i < n; i++) {
    const pm_node_t *p = parts->nodes[i];
    v[i] = sp_box_nil();
    _sp_gc_root_push((void **)((uintptr_t)&v[i] | (uintptr_t)1));   /* (up to the end of the function) */
    switch (PM_NODE_TYPE(p)) {
    case PM_STRING_NODE:
      if (!fx_lit_binary(p)) continue;
      v[i] = fx_binary_literal(&((const pm_string_node_t *)p)->unescaped);
      plain = 0;
      continue;
    case PM_EMBEDDED_STATEMENTS_NODE: v[i] = fx_eval_stmts(f, ((const pm_embedded_statements_node_t *)p)->statements); break;
    /* "#@x", "#@@x" and "#$x": as "#{@x}" */
    case PM_EMBEDDED_VARIABLE_NODE: v[i] = fx_eval(f, ((const pm_embedded_variable_node_t *)p)->variable); break;
    /* a literal adjacent to this one ("a#{x}" "b#{y}"), a part of its own kind: it interpolates in turn */
    case PM_INTERPOLATED_STRING_NODE: v[i] = fx_interpolate(f, &((const pm_interpolated_string_node_t *)p)->parts); break;
    default: fx_unsupported(p, "interpolation part");
    }
    if (L.ctl != FX_CTL_NONE) return 0;
    if (fx_is_string(v[i])) continue;
    f->at = p;
    v[i] = fx_part_text(v[i]);
  }
  *out = fx_interp_join(parts, v, plain);
  return 1;
}

/* As CRuby does, a part that is not a String converts with to_s when it
   is evaluated, and the parts join after the last one: a String part
   shows a change that a later part makes to it. */
static sp_RbVal fx_interpolate(FxFrame *f, const pm_node_list_t *parts) {
  if (parts->size <= FX_INTERP_PARTS) {
    sp_RbVal out;
    return fx_interpolate_few(f, parts, &out) ? out : sp_box_nil();
  }
  sp_PolyArray *vals = sp_PolyArray_new();
  SP_GC_ROOT(vals);
  sp_RbVal acc = sp_box_nil(), v = sp_box_nil();
  SP_GC_ROOT_RBVAL(acc);
  SP_GC_ROOT_RBVAL(v);
  for (size_t i = 0; i < parts->size; i++) {
    const pm_node_t *p = parts->nodes[i];
    if (PM_NODE_TYPE_P(p, PM_STRING_NODE)) {
      const pm_string_t *s = &((const pm_string_node_t *)p)->unescaped;
      v = fx_lit_binary(p) ? fx_binary_literal(s) : fx_new_string(pm_string_source(s), pm_string_length(s));
    } else if (PM_NODE_TYPE_P(p, PM_EMBEDDED_STATEMENTS_NODE)) {
      v = fx_eval_stmts(f, ((const pm_embedded_statements_node_t *)p)->statements);
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      if (!fx_is_string(v)) v = fx_part_text(v);
    } else if (PM_NODE_TYPE_P(p, PM_EMBEDDED_VARIABLE_NODE)) {
      /* "#@x", "#@@x" and "#$x": as "#{@x}" */
      v = fx_eval(f, ((const pm_embedded_variable_node_t *)p)->variable);
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      if (!fx_is_string(v)) v = fx_part_text(v);
    } else if (PM_NODE_TYPE_P(p, PM_INTERPOLATED_STRING_NODE)) {
      /* a literal adjacent to this one ("a#{x}" "b#{y}"), a part of its
         own kind: it interpolates in turn */
      v = fx_interpolate(f, &((const pm_interpolated_string_node_t *)p)->parts);
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    } else {
      fx_unsupported(p, "interpolation part");
    }
    sp_PolyArray_push(vals, v);
  }
  acc = fx_new_string(NULL, 0);
  for (sp_int i = 0; i < vals->len; i++) acc = sp_poly_add(acc, vals->data[i]);
  return acc;
}

/* An Array literal, with room for its elements and no more. `*x` spreads x
   (fx_spread), and a bare `*` the anonymous rest of the method. */
static sp_RbVal fx_array(FxFrame *f, const pm_array_node_t *n) {
  const int splat = PM_NODE_FLAG_P(n, PM_ARRAY_NODE_FLAGS_CONTAINS_SPLAT);
  sp_PolyArray *a = splat ? sp_PolyArray_new() : sp_PolyArray_new_fit((sp_int)n->elements.size);
  SP_GC_ROOT(a);
  for (size_t i = 0; i < n->elements.size; i++) {
    const pm_node_t *e = n->elements.nodes[i];
    if (PM_NODE_TYPE_P(e, PM_SPLAT_NODE)) {
      const pm_node_t *x = ((const pm_splat_node_t *)e)->expression;
      sp_RbVal v = x ? fx_eval(f, x) : fx_anon(fx_method_frame(f))[0];
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      fx_spread(a, v);
      continue;
    }
    sp_RbVal v = fx_eval(f, e);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    sp_PolyArray_push(a, v);
  }
  return sp_box_poly_array(a);
}

/* `**v` in the literal of the Hash h, which the caller roots. */
static void fx_hash_spread(sp_PolyPolyHash *h, sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return;
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(v);
  sp_PolyPolyHash *o = fx_spread_hash(v);
  if (!o) return;
  SP_GC_ROOT(o);
  for (sp_int j = 0; j < SP_HLEN(o); j++) sp_PolyPolyHash_set(h, o->keys[j], o->vals[j]);
}

/* A Hash literal, or the keyword arguments of a call (`m(a: 1)`), as a
   poly Hash. `**h` copies the entries of h. The table has the size of the
   entries in the source, as the table of compiled code has. An empty literal
   keeps the default size: a program fills it later. */
static sp_RbVal fx_hash_lit(FxFrame *f, const pm_node_list_t *elts) {
  sp_PolyPolyHash *h = elts->size ? sp_PolyPolyHash_new_cap((sp_int)elts->size) : sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  sp_RbVal k = sp_box_nil(), v = sp_box_nil();
  SP_GC_ROOT_RBVAL(k);
  SP_GC_ROOT_RBVAL(v);
  for (size_t i = 0; i < elts->size; i++) {
    const pm_node_t *e = elts->nodes[i];
    if (PM_NODE_TYPE_P(e, PM_ASSOC_SPLAT_NODE)) {
      const pm_node_t *x = ((const pm_assoc_splat_node_t *)e)->value;
      v = x ? fx_eval(f, x) : fx_anon(fx_method_frame(f))[1];   /* `**` passes the method's **kwrest */
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      fx_hash_spread(h, v);
      continue;
    }
    const pm_assoc_node_t *a = (const pm_assoc_node_t *)e;
    k = fx_eval(f, a->key);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    /* `{x:}` reads x */
    v = fx_eval(f, fx_assoc_value(a));
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    sp_PolyPolyHash_set(h, k, v);
  }
  return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
}

/* The handle of a String end of a Range, or NULL for nil. The Range holds
   the String itself, as in CRuby. */
static sp_String *fx_range_text(sp_RbVal v) {
  return v.tag == SP_TAG_NIL ? NULL : (sp_String *)v.v.p;
}

/* A Range in the form of the runtime that spinel gives the same ends. A
   missing end makes a beginless or endless one.

   - Integer ends (or nil): sp_Range
   - an Integer begin and a Float end: sp_Range with the Float end
   - other Float ends (an Integer or nil on one side): sp_FloatRange
   - String or Symbol ends: sp_StrRange
   - other ends that compare by <=>: sp_ObjRange

   lit says both ends are String literals, whose Range CRuby makes once,
   with frozen ends. Ends that do not compare are ArgumentError, as CRuby
   raises. */
static sp_RbVal fx_range_make(sp_RbVal lo, sp_RbVal hi, int excl, int lit, const pm_node_t *at) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(lo);
  SP_GC_ROOT_RBVAL(hi);
  int lt = lo.tag, ht = hi.tag;
  int lnum = lt == SP_TAG_INT || lt == SP_TAG_FLT || lt == SP_TAG_NIL;
  int hnum = ht == SP_TAG_INT || ht == SP_TAG_FLT || ht == SP_TAG_NIL;
  if ((lt == SP_TAG_INT || lt == SP_TAG_NIL) && (ht == SP_TAG_INT || ht == SP_TAG_NIL)) {
    sp_oint first = { lt == SP_TAG_INT ? lo.v.i : 0, lt == SP_TAG_NIL };
    sp_oint last = { ht == SP_TAG_INT ? hi.v.i : 0, ht == SP_TAG_NIL };
    return sp_box_range(sp_range_new_o(first, last, excl));
  }
  if (lt == SP_TAG_INT && ht == SP_TAG_FLT) return sp_box_range(sp_range_new_fend(lo.v.i, hi.v.f, excl));
  if (lnum && hnum) {
    int om = (lt == SP_TAG_NIL ? SP_FRANGE_NO_BEGIN : lt == SP_TAG_INT ? SP_FRANGE_INT_BEGIN : 0) |
             (ht == SP_TAG_NIL ? SP_FRANGE_NO_END : ht == SP_TAG_INT ? SP_FRANGE_INT_END : 0);
    /* the runtime keeps an open side as an infinity */
    sp_float a = lt == SP_TAG_FLT ? lo.v.f : lt == SP_TAG_INT ? (sp_float)lo.v.i : -HUGE_VAL;
    sp_float b = ht == SP_TAG_FLT ? hi.v.f : ht == SP_TAG_INT ? (sp_float)hi.v.i : HUGE_VAL;
    return sp_box_frange(sp_frange_new_o(a, b, excl, om));
  }
  int lsym = lt == SP_TAG_SYM, hsym = ht == SP_TAG_SYM;
  if ((lsym || lt == SP_TAG_NIL) && (hsym || ht == SP_TAG_NIL)) {
    sp_String *a = lsym ? sp_sym_name_handle((sp_sym)lo.v.i) : NULL;
    SP_GC_ROOT(a);
    sp_String *b = hsym ? sp_sym_name_handle((sp_sym)hi.v.i) : NULL;
    sp_StrRange r = sp_srange_new(a, b, excl);
    r.sym = 1;
    return sp_box_srange(r);
  }
  if ((fx_is_string(lo) || lt == SP_TAG_NIL) && (fx_is_string(hi) || ht == SP_TAG_NIL)) {
    sp_String *a = fx_range_text(lo);
    sp_String *b = fx_range_text(hi);
    if (lit) {
      sp_String_freeze(a);
      sp_String_freeze(b);
    }
    return sp_box_srange(sp_srange_new(a, b, excl));
  }
  /* Other ends (objects of the program, a Time): the Range of objects of
     the runtime, which keeps the two values. A pair that does not compare
     by <=> is CRuby's ArgumentError; a Range with one end takes any value.
     The methods are in iter.c (fx_orange_core). */
  (void)at;
  if (lt != SP_TAG_NIL && ht != SP_TAG_NIL) {
    sp_RbVal c = fx_send(lo, "<=>", 1, &hi);
    if (c.tag == SP_TAG_NIL) sp_raise_cls("ArgumentError", "bad value for range");
  }
  return sp_box_orange(sp_orange_new(lo, hi, excl));
}

/* A Range literal: its ends, then fx_range_make. */
static sp_RbVal fx_range(FxFrame *f, const pm_range_node_t *n) {
  SP_GC_SAVE();
  sp_RbVal lo = n->left ? fx_eval(f, n->left) : sp_box_nil();
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(lo);
  sp_RbVal hi = n->right ? fx_eval(f, n->right) : sp_box_nil();
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(hi);
  int excl = PM_NODE_FLAG_P((const pm_node_t *)n, PM_RANGE_FLAGS_EXCLUDE_END);
  int lit = n->left && n->right && PM_NODE_TYPE_P(n->left, PM_STRING_NODE) && PM_NODE_TYPE_P(n->right, PM_STRING_NODE);
  return fx_range_make(lo, hi, excl, lit, (const pm_node_t *)n);
}

/* Range.new(first, last, exclude_end = false): the Range the literal of
   the ends makes; ArgumentError for ends the literal does not take. */
static int fx_range_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (k->cls_id >= 0 || strcmp(k->name, "Range") || strcmp(name, "new")) return 0;
  if (argc < 2 || argc > 3) fx_arity_error(argc, 2, 1, 0);
  *out = fx_range_make(argv[0], argv[1], argc == 3 && sp_poly_truthy(argv[2]), 0, NULL);
  return 1;
}

/* ---- classes, modules and constants ---- */

/* The scope and the name that a constant path writes or defines. */
static void fx_const_target(FxFrame *f, const pm_node_t *path, FxClass **scope, sp_sym *name) {
  if (PM_NODE_TYPE_P(path, PM_CONSTANT_READ_NODE)) {
    *scope = f->cref;
    *name = fx_sym(((const pm_constant_read_node_t *)path)->name);
    return;
  }
  if (!PM_NODE_TYPE_P(path, PM_CONSTANT_PATH_NODE)) fx_unsupported(path, "constant target");
  const pm_constant_path_node_t *cp = (const pm_constant_path_node_t *)path;
  *name = fx_sym(cp->name);
  if (!cp->parent) { *scope = L.object; return; }
  sp_RbVal pv = fx_eval(f, cp->parent);
  *scope = fx_class_value(pv);
  if (!*scope) sp_raise_cls("TypeError", sp_sprintf("%s is not a class/module", sp_poly_inspect(pv)));
}

/* `class N` over a constant that is no class, or `module N` over a class (and the reverse): TypeError, with the
   line of the earlier definition as CRuby gives it. */
static void fx_raise_not_kind(const FxConst *prev, const char *cname, int is_module) {
  const char *want = is_module ? "module" : "class";
  if (prev->internal)   /* a constant of the runtime (ObjectSpace): CRuby gives it no file */
    sp_raise_cls("TypeError", sp_sprintf("%s is not a %s\n:: previous definition of %s was here", cname, want, cname));
  if (prev->at)
    sp_raise_cls("TypeError", sp_sprintf("%s is not a %s\n%s:%d: previous definition of %s was here", cname, want,
                                         fx_source_at(prev->at)->path, fx_line_at(prev->at), cname));
  sp_raise_cls("TypeError", sp_sprintf("%s is not a %s", cname, want));
}

/* The class or module node n, with the parts of either kind. */
static sp_RbVal fx_class_def(FxFrame *f, const pm_node_t *n, const pm_node_t *path, const pm_node_t *super_node,
                               const pm_node_t *body, const pm_constant_id_list_t *locals, int is_module) {
  SP_GC_SAVE();
  FxClass *scope;
  sp_sym name;
  fx_const_target(f, path, &scope, &name);
  const char *cname = sp_sym_to_s(name);
  FxClass *k = NULL;
  /* an autoload constant loads its file first, so that the body reopens
     the class of the file */
  const FxConst *pre = is_module && !fx_fill ? fx_const_own(scope, name) : NULL;
  int autoloads = pre && pre->autoload && !pre->loading && !pre->provided;
  if (autoloads && fx_autoload_provided(pre->autoload)) {
    pre = fx_const_own(scope, name);
    autoloads = pre && pre->autoload && fx_autoloaded_has(pre->autoload);
  }
  FxConst *own = fx_const_find(scope, name, 1);
  /* a module whose autoload file defines no such constant is no new one, as in CRuby (a class is) */
  if (autoloads && !own)
    sp_raise_cls("NameError", sp_sprintf("uninitialized constant %s%s%s", scope == L.object ? "" : scope->name,
                                         scope == L.object ? "" : "::", cname));
  if (own) {
    k = fx_class_value(own->value);
    if (!k || k->is_module != is_module) fx_raise_not_kind(own, cname, is_module);
  } else if (scope == L.object) {
    k = fx_builtin_in(scope, name);   /* reopen a builtin class */
    if (!k && !fx_fill && fx_unknown_builtin(cname)) fx_gap(sp_sprintf("reopening of the builtin %s", cname));
  } else if (scope->cls_id < 0 || fx_kernel_cls(scope->cls_id)) {
    /* A builtin class nested in another one (Process::Status), or a class
       of the kernel, is no constant of scope: it is found by its full name,
       as a read of the constant finds it (fx_const_read_name). The body reopens
       that class. */
    k = fx_builtin_in(scope, name);
  }
  /* (a builtin reopened with the other keyword: `class Math`, `module String`) */
  if (k && k->cls_id < FX_CLS_BASE && !fx_fill && !k->is_module != !is_module)
    sp_raise_cls("TypeError", sp_sprintf("%s is not a %s\n:: previous definition of %s was here", cname,
                                         is_module ? "module" : "class", cname));
  /* fill mode enters a class of the kernel, and makes no class. The
     kernel names a nested class by its full name. */
  if (fx_fill && !k && scope != L.object) k = fx_builtin(sp_sprintf("%s::%s", scope->name, cname));
  if (fx_fill && (!k || !fx_kernel_cls(k->cls_id))) return sp_box_nil();
  /* the superclass is evaluated for a class that is there as well; one that does not match is not refused then */
  FxClass *super = is_module ? NULL : L.object;
  if (super_node && !is_module && (!fx_fill || !k)) {
    sp_RbVal sv = fx_eval(f, super_node);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    super = fx_class_value(sv);
    if (!super || super->is_module)
      sp_raise_cls("TypeError", sp_sprintf("superclass must be an instance of Class (given an instance of %s)",
                                           super ? "Module" : fx_class_of(sv)->name));
  }
  if (!k) {
    if (super_node && !is_module) fx_check_super(super);
    const char *full = scope == L.object ? cname : sp_sprintf("%s::%s", scope->name, cname);
    k = fx_class_new(fx_name_dup(full), is_module, super, scope);
    k->by_program = !fx_library_code(path);
    fx_const_set(scope, name, fx_class_box(k));
    fx_const_added(scope, name, fx_class_box(k));
    /* the hook of the superclass: inherited(subclass), before the body */
    FxMethod *hook = super ? fx_find_smethod(super, sp_sym_intern("inherited")) : NULL;
    if (hook) {
      sp_RbVal sub = fx_class_box(k);
      fx_invoke(hook, fx_class_box(super), 1, &sub);
    }
  }
  if (!body && !fx_tp_on) return sp_box_nil();
  FX_FRAME(cf, locals, fx_class_box(k), k);
  cf.nest = fx_nest(k, fx_frame_nest(f));
  fx_frame_tag(&cf, k->is_module ? FX_TR_MODULE : FX_TR_CLASS, NULL, cname, body, 0, 0);
  if (SP_UNLIKELY(fx_tp_on)) return fx_tp_eval(&cf, n, body, FX_TP_CLASS, FX_TP_END);
  sp_re_frame rf;   /* ($~ of a body is its own, and that of the blocks in it) */
  sp_re_frame_push_fresh(&rf);
  sp_RbVal v = fx_eval(&cf, body);
  sp_re_frame_pop(&rf);
  return v;
}

/* The singleton class of k as the scope of a body: `class << k`, an
   instance_eval String on k, a class_eval String on the singleton class.
   A constant that the body reads comes from the singleton class, then from
   the scope around the body (around), as in CRuby. As a class keeps the
   scope of its first body, the singleton class keeps the first around
   that is not the top level. */
static FxClass *fx_meta_scope(FxClass *k, FxClass *around) {
  FxClass *m = fx_meta_of(k);
  if (!m->lexical || m->lexical == L.object) m->lexical = around ? around : L.object;
  return m;
}

static sp_RbVal fx_singleton_class(FxFrame *f, const pm_singleton_class_node_t *n) {
  SP_GC_SAVE();
  sp_RbVal target = fx_eval(f, n->expression);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  FxClass *k = fx_class_value(target);
  if (k) {
    /* class << self in a class body: self is the singleton class (mc =
       class << self; self; end), the body reads and makes the constants
       of the singleton class, with the scope around it as the next one
       (fx_meta_scope), and the defs are the class methods of k */
    if (!n->body) return sp_box_nil();
    FX_FRAME(sf, &n->locals, fx_class_box(fx_meta_of(k)), fx_meta_scope(k, f->cref));
    sf.nest = fx_nest(sf.cref, fx_frame_nest(f));
    sf.definee = k;
    sf.singleton_defs = 1;
    fx_frame_tag(&sf, FX_TR_SCLASS, NULL, NULL, n->body, 0, 0);
    sp_re_frame rf;   /* ($~ of a body is its own, and that of the blocks in it) */
    sp_re_frame_push_fresh(&rf);
    sp_RbVal v = fx_eval(&sf, n->body);
    sp_re_frame_pop(&rf);
    return v;
  }
  /* class << obj: the body runs in the singleton class of the object, and
     its defs are the methods of that class */
  /* nil, true and false have their class for one */
  int own_class = target.tag == SP_TAG_NIL || target.tag == SP_TAG_BOOL;
  SP_GC_ROOT_RBVAL(target);
  k = own_class ? fx_class_of(target) : fx_singleton_of(target, 1);
  if (!k) sp_raise_cls("TypeError", "can't define singleton");
  if (!n->body) return sp_box_nil();
  /* the body reads a constant from the scope where it is written, as a
     class body does. A frame with no scopes of its own reads the scope of
     the last `class << obj` that ran. */
  if (!own_class) k->lexical = f->cref;
  FX_FRAME(of, &n->locals, fx_class_box(k), k);
  of.nest = fx_nest(k, fx_frame_nest(f));
  fx_frame_tag(&of, FX_TR_SCLASS, NULL, NULL, n->body, 0, 0);
  sp_re_frame rf;   /* ($~ of a body is its own, and that of the blocks in it) */
  sp_re_frame_push_fresh(&rf);
  sp_RbVal v = fx_eval(&of, n->body);
  sp_re_frame_pop(&rf);
  return v;
}

static sp_RbVal fx_const_missed_marked(const FxClass *scope, sp_sym name) {
  FxFrameStack *fs = fx_fs();
  const FxClass *prev = fs->const_private_ref;
  const int depth = fs->depth;
  sp_RbVal v = sp_box_nil();
  FX_TRY_PUSH();
  fs->const_private_ref = scope;
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = fx_const_missed(scope, name);
    sp_exc_top--;
    fs->const_private_ref = prev;
  } else {
    FX_TRY_LANDED(depth);
    fs->const_private_ref = prev;
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  return v;
}

/* The last value of a read of a constant, by the id of its node, for the
   scopes of the read (at is the class of a path A::B, and scope is NULL
   then). It holds until a constant or an ancestor of any class changes:
   the constant keeps the value alive for that time. No read is kept or
   answered while the file of an autoload runs, as a read in another thread
   waits for its end then. */
typedef struct {
  uint32_t id;
  unsigned consts, methods;
  const FxNest *scope;
  const FxClass *at;
  sp_RbVal v;
} FxConstSeen;
static FxConstSeen fx_const_seen[4096];

static inline FxConstSeen *fx_const_slot(const pm_node_t *n) { return &fx_const_seen[n->node_id & 4095]; }

static inline int fx_const_hit(const FxConstSeen *s, const pm_node_t *n, const FxNest *scope, const FxClass *at) {
  return s->id == n->node_id && s->consts == fx_consts_gen && s->methods == fx_lookup_gen && s->scope == scope &&
         s->at == at && !fx_const_loads;
}

static sp_RbVal fx_const_keep(const pm_node_t *n, const FxNest *scope, const FxClass *at, sp_RbVal v) {
  /* (the singleton class of an object goes with it, and its changes are its own: fx_class_changed) */
  if (!fx_const_loads && !(at && at->singleton && !at->attached))
    *fx_const_slot(n) = (FxConstSeen){ .id = n->node_id, .consts = fx_consts_gen, .methods = fx_lookup_gen,
                                       .scope = scope, .at = at, .v = v };
  return v;
}

static SP_NOINLINE sp_RbVal fx_const_read_name(FxFrame *f, const pm_node_t *n) {
  const FxConstSeen *s = fx_const_slot(n);
  if (SP_LIKELY(fx_const_hit(s, n, f->nest, f->cref))) return s->v;
  sp_RbVal v;
  sp_sym name = fx_sym(((const pm_constant_read_node_t *)n)->name);
  if (!fx_const_lookup_frame(f, name, &v)) return fx_const_missed(f->cref, name);
  return fx_const_keep(n, f->nest, f->cref, v);
}

static SP_NOINLINE sp_RbVal fx_const_read_path(FxFrame *f, const pm_node_t *n) {
  sp_RbVal v;
  const pm_constant_path_node_t *cp = (const pm_constant_path_node_t *)n;
  sp_sym name = fx_sym(cp->name);
  FxClass *scope = L.object;
  if (cp->parent) {
    sp_RbVal pv = fx_eval(f, cp->parent);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    scope = fx_class_value(pv);
    if (!scope) sp_raise_cls("TypeError", sp_sprintf("%s is not a class/module", sp_poly_inspect(pv)));
  }
  const FxConstSeen *s = fx_const_slot(n);
  if (SP_LIKELY(fx_const_hit(s, n, NULL, scope))) return s->v;
  /* a private constant goes to the const_missing of the program too, as an absent one */
  if (fx_const_private(scope, name) && fx_find_smethod((FxClass *)scope, sp_sym_intern("const_missing")))
    return fx_const_missed_marked(scope, name);
  fx_const_check_private(scope, name);
  const FxClass *priv_owner = NULL;
  if (!fx_const_path_checked(scope, name, &v, &priv_owner)) return fx_const_missed(scope, name);
  if (priv_owner) {
    if (fx_find_smethod((FxClass *)scope, sp_sym_intern("const_missing")))
      return fx_const_missed_marked(scope, name);
    fx_const_raise_private(priv_owner, name);
  }
  return fx_const_keep(n, NULL, scope, v);
}

/* A OP= v, A ||= v and A &&= v, also on a path X::A. A ||= v reads an
   undefined A as nil, as CRuby does (defined?); the others raise
   NameError for it. */
static sp_RbVal fx_op(sp_RbVal cur, pm_constant_id_t op, sp_RbVal v);
static inline int fx_op_of(uint8_t *rec, pm_constant_id_t op);

/* CRuby makes the value of a constant shareable; here it is frozen (the
   elements of a container stay as they are: a program with no Ractor
   shares nothing). */
static SP_NOINLINE void fx_make_shareable(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  fx_send(v, "freeze", 0, NULL);
}

static sp_RbVal fx_const_logic_write(FxFrame *f, const pm_node_t *n, int share) {
  SP_GC_SAVE();
  const pm_node_t *path = NULL, *value;
  pm_constant_id_t id = 0, op = 0;
  int kind;   /* 0: OP=, 1: ||=, 2: &&= */
  switch (PM_NODE_TYPE(n)) {
  case PM_CONSTANT_OPERATOR_WRITE_NODE: {
    const pm_constant_operator_write_node_t *w = (const pm_constant_operator_write_node_t *)n;
    id = w->name, value = w->value, op = w->binary_operator, kind = 0;
    break;
  }
  case PM_CONSTANT_OR_WRITE_NODE: {
    const pm_constant_or_write_node_t *w = (const pm_constant_or_write_node_t *)n;
    id = w->name, value = w->value, kind = 1;
    break;
  }
  case PM_CONSTANT_AND_WRITE_NODE: {
    const pm_constant_and_write_node_t *w = (const pm_constant_and_write_node_t *)n;
    id = w->name, value = w->value, kind = 2;
    break;
  }
  case PM_CONSTANT_PATH_OPERATOR_WRITE_NODE: {
    const pm_constant_path_operator_write_node_t *w = (const pm_constant_path_operator_write_node_t *)n;
    path = (const pm_node_t *)w->target, value = w->value, op = w->binary_operator, kind = 0;
    break;
  }
  case PM_CONSTANT_PATH_OR_WRITE_NODE: {
    const pm_constant_path_or_write_node_t *w = (const pm_constant_path_or_write_node_t *)n;
    path = (const pm_node_t *)w->target, value = w->value, kind = 1;
    break;
  }
  default: {
    const pm_constant_path_and_write_node_t *w = (const pm_constant_path_and_write_node_t *)n;
    path = (const pm_node_t *)w->target, value = w->value, kind = 2;
    break;
  }
  }
  FxClass *scope;
  sp_sym name;
  sp_RbVal cur = sp_box_nil();
  int hit;
  if (path) {
    fx_const_target(f, path, &scope, &name);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    /* ||= takes a private constant as undefined, as its defined? does */
    if (kind != 1) fx_const_check_private(scope, name);
    const FxClass *priv_owner = NULL;
    hit = !fx_const_private(scope, name) && fx_const_path_checked(scope, name, &cur, &priv_owner);
    if (hit && priv_owner) {
      if (fx_find_smethod((FxClass *)scope, sp_sym_intern("const_missing"))) {
        cur = fx_const_missed_marked(scope, name);
        if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      } else {
        fx_const_raise_private(priv_owner, name);
      }
    }
  } else {
    scope = f->cref, name = fx_sym(id);
    hit = fx_const_lookup_frame(f, name, &cur);
  }
  if (!hit && kind != 1) cur = fx_const_missed(scope, name);
  SP_GC_ROOT_RBVAL(cur);
  if (kind == 1 && sp_poly_truthy(cur)) return cur;
  if (kind == 2 && !sp_poly_truthy(cur)) return cur;
  sp_RbVal v = fx_eval(f, value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (kind == 0) v = fx_op(cur, op, v);
  /* (CRuby leaves the result of an operator write as it is) */
  if (share && kind != 0) fx_make_shareable(v);
  fx_const_set(scope, name, v);
  fx_const_added(scope, name, v);
  return v;
}

/* A constant write. With share, under `# shareable_constant_value:`, the
   value is frozen before the store, so const_added sees it frozen. */
static sp_RbVal fx_const_write(FxFrame *f, const pm_node_t *n, int share) {
  FxClass *scope = f->cref;
  sp_sym name;
  const pm_node_t *value;
  if (PM_NODE_TYPE_P(n, PM_CONSTANT_WRITE_NODE)) {
    const pm_constant_write_node_t *w = (const pm_constant_write_node_t *)n;
    name = fx_sym(w->name);
    value = w->value;
  } else if (PM_NODE_TYPE_P(n, PM_CONSTANT_PATH_WRITE_NODE)) {
    const pm_constant_path_write_node_t *w = (const pm_constant_path_write_node_t *)n;
    fx_const_target(f, (const pm_node_t *)w->target, &scope, &name);
    value = w->value;
  } else {
    return fx_const_logic_write(f, n, share);
  }
  sp_RbVal v = fx_eval(f, value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (share) fx_make_shareable(v);
  fx_const_set(scope, name, v);
  fx_const_added(scope, name, v);
  return v;
}

/* x op= v on a local, an ivar or an attribute: read, send op, write. */
static sp_RbVal fx_op(sp_RbVal cur, pm_constant_id_t op, sp_RbVal v) {
  sp_RbVal out;
  if (fx_fast_call(cur, fx_sym(op), 1, &v, &out)) return out;
  SP_GC_ROOT_RBVAL(cur);
  SP_GC_ROOT_RBVAL(v);
  return fx_send(cur, sp_sym_to_s(fx_sym(op)), 1, &v);
}

/* The operator (FX_OP_*) of an operator write, which the record of the node keeps. */
static inline int fx_op_of(uint8_t *rec, pm_constant_id_t op) {
  if (SP_UNLIKELY(!*rec)) *rec = (uint8_t)fx_op_code(fx_sym(op));
  return *rec;
}

static sp_RbVal fx_call_op_write(FxFrame *f, const pm_call_operator_write_node_t *n) {
  SP_GC_SAVE();
  if (!n->receiver) fx_unsupported((const pm_node_t *)n, "attribute op-assign with no receiver");
  sp_RbVal recv = fx_eval(f, n->receiver);
  SP_GC_ROOT_RBVAL(recv);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  /* a private reader and writer take `self.a`, not `(self).a` (prism's
     IGNORE_VISIBILITY) */
  int check = !PM_NODE_FLAG_P((const pm_node_t *)n, PM_CALL_NODE_FLAGS_IGNORE_VISIBILITY);
  sp_RbVal cur = fx_send_v(recv, sp_sym_to_s(fx_sym(n->read_name)), 0, NULL, NULL, check, &f->self);
  SP_GC_ROOT_RBVAL(cur);
  sp_RbVal v = fx_eval(f, n->value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  sp_RbVal nv = fx_op(cur, n->binary_operator, v);
  SP_GC_ROOT_RBVAL(nv);
  fx_send_v(recv, sp_sym_to_s(fx_sym(n->write_name)), 1, &nv, NULL, check, &f->self);
  return nv;
}

/* A call that an assignment stands for (x[i] ||= v, x.a, y = 1, 2): n says whether its receiver is self, which reaches the
   private methods. */
static sp_RbVal fx_send_for(FxFrame *f, const pm_node_t *n, sp_RbVal recv, const char *name, int argc, sp_RbVal *argv) {
  return fx_send_v(recv, name, argc, argv, NULL, !PM_NODE_FLAG_P(n, PM_CALL_NODE_FLAGS_IGNORE_VISIBILITY), &f->self);
}

/* recv[argv[0]] = nv after the operator of x[i] op= v; argv has room for nv. */
static sp_RbVal fx_index_store(FxFrame *f, const pm_node_t *n, sp_RbVal recv, sp_RbVal *argv, sp_RbVal nv) {
  SP_GC_ROOT_RBVAL(nv);
  sp_PolyArray *a = (sp_PolyArray *)recv.v.p;
  const sp_int i = argv[0].v.i;
  if (SP_LIKELY(i >= 0 && i < a->len && !a->frozen && !sp_gc_is_frozen(a) && fx_plain_array(recv))) {
    sp_PolyArray_set(a, i, nv);
    return nv;
  }
  argv[1] = nv;
  sp_RbVal set;
  if (!fx_fast_call(recv, fx_ops.aset, 2, argv, &set)) fx_send_for(f, n, recv, "[]=", 2, argv);
  return nv;
}

/* a[i] op= v of a plain Array, where i is a local variable or an Integer of
   the source and a[i] holds a number. Answers 0 with nothing done for any
   other: fx_index_op_write then takes the node. */
static int fx_index_op_plain(FxFrame *f, const pm_index_operator_write_node_t *n, sp_RbVal *out) {
  if (n->block || !n->arguments || n->arguments->arguments.size != 1 || !PM_NODE_TYPE_P(n->receiver, PM_LOCAL_VARIABLE_READ_NODE) ||
      !fx_eval_plain(n->arguments->arguments.nodes[0])) return 0;
  sp_RbVal recv = fx_eval_leaf(f, n->receiver);
  if (!fx_plain_array(recv)) return 0;
  sp_RbVal argv[2] = { fx_eval_leaf(f, n->arguments->arguments.nodes[0]), sp_box_nil() }, nv, v;
  if (argv[0].tag != SP_TAG_INT) return 0;
  const sp_RbVal cur = sp_PolyArray_get((sp_PolyArray *)recv.v.p, argv[0].v.i);
  if (cur.tag != SP_TAG_INT && cur.tag != SP_TAG_FLT) return 0;
  *out = sp_box_nil();
  SP_GC_ROOT_RBVAL(recv);   /* the value can assign the variable */
  v = fx_eval(f, n->value);
  if (L.ctl != FX_CTL_NONE) return 1;
  if (!fx_num_op(fx_op_of(&fx_side((const pm_node_t *)n)->index_op, n->binary_operator), cur, v, &nv))
    nv = fx_op(cur, n->binary_operator, v);
  *out = fx_index_store(f, (const pm_node_t *)n, recv, argv, nv);
  return 1;
}

static SP_NOINLINE sp_RbVal fx_index_op_slow(FxFrame *f, const pm_index_operator_write_node_t *n);

static SP_NOINLINE sp_RbVal fx_index_op_write(FxFrame *f, const pm_index_operator_write_node_t *n) {
  sp_RbVal v;
  return fx_index_op_plain(f, n, &v) ? v : fx_index_op_slow(f, n);
}

static SP_NOINLINE sp_RbVal fx_index_op_slow(FxFrame *f, const pm_index_operator_write_node_t *n) {
  SP_GC_SAVE();
  if (n->block) fx_unsupported((const pm_node_t *)n, "block");
  sp_RbVal recv = fx_eval(f, n->receiver);
  SP_GC_ROOT_RBVAL(recv);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  int argc = fx_argc(n->arguments);
  sp_RbVal argv[argc + 1];
  if (!fx_args(f, n->arguments, argc, argv)) return sp_box_nil();
  if (argc == 1 && argv[0].tag == SP_TAG_INT && fx_plain_array(recv)) {
    /* an Integer or a Float in an Array, and a number to go in its place */
    sp_RbVal cur = sp_PolyArray_get((sp_PolyArray *)recv.v.p, argv[0].v.i), nv;
    if (cur.tag == SP_TAG_INT || cur.tag == SP_TAG_FLT) {
      sp_RbVal v = fx_eval(f, n->value);
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      if (!fx_num_op(fx_op_of(&fx_side((const pm_node_t *)n)->index_op, n->binary_operator), cur, v, &nv))
        nv = fx_op(cur, n->binary_operator, v);
      return fx_index_store(f, (const pm_node_t *)n, recv, argv, nv);
    }
  }
  sp_RbVal cur;
  if (!fx_fast_call(recv, sp_sym_intern("[]"), argc, argv, &cur)) cur = fx_send_for(f, (const pm_node_t *)n, recv, "[]", argc, argv);
  SP_GC_ROOT_RBVAL(cur);
  sp_RbVal v = fx_eval(f, n->value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  argv[argc] = fx_op(cur, n->binary_operator, v);
  _sp_gc_root_push((void **)((uintptr_t)&argv[argc] | (uintptr_t)1));
  sp_RbVal set;
  if (!fx_fast_call(recv, sp_sym_intern("[]="), argc + 1, argv, &set)) fx_send_for(f, (const pm_node_t *)n, recv, "[]=", argc + 1, argv);
  return argv[argc];
}

/* ---- multiple assignment ----

   As CRuby does, the receivers and the arguments of the targets come
   first, left to right, then the value, then each target takes its part.
   fx_mw_prepare keeps in pre what a target needs at its write: the
   receiver of `x.a`, the receiver and an Array of the arguments of
   `x[i]`, and the scope of `X::A` (nil for `::A`). */
static int fx_mw_prepare(FxFrame *f, const pm_node_t *t, sp_PolyArray *pre);

static int fx_mw_prepare_list(FxFrame *f, const pm_node_list_t *lefts, const pm_node_t *rest,
                                const pm_node_list_t *rights, sp_PolyArray *pre) {
  for (size_t i = 0; i < lefts->size; i++)
    if (!fx_mw_prepare(f, lefts->nodes[i], pre)) return 0;
  if (rest && !fx_mw_prepare(f, rest, pre)) return 0;
  for (size_t i = 0; i < rights->size; i++)
    if (!fx_mw_prepare(f, rights->nodes[i], pre)) return 0;
  return 1;
}

/* Evaluates n into pre. */
static int fx_mw_keep(FxFrame *f, const pm_node_t *n, sp_PolyArray *pre) {
  SP_GC_SAVE();
  sp_RbVal v = n ? fx_eval(f, n) : sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray_push(pre, v);
  return L.ctl == FX_CTL_NONE;
}

/* x[i]: the receiver, then an Array of the arguments. */
static int fx_mw_prepare_index(FxFrame *f, const pm_index_target_node_t *x, sp_PolyArray *pre) {
  SP_GC_SAVE();
  if (x->block) fx_unsupported((const pm_node_t *)x, "block");
  if (!fx_mw_keep(f, x->receiver, pre)) return 0;
  int argc = fx_argc(x->arguments);
  sp_RbVal argv[argc > 0 ? argc : 1];
  if (!fx_args(f, x->arguments, argc, argv)) return 0;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
  sp_PolyArray_push(pre, sp_box_poly_array(a));
  return 1;
}

static int fx_mw_prepare(FxFrame *f, const pm_node_t *t, sp_PolyArray *pre) {
  switch (PM_NODE_TYPE(t)) {
  case PM_CALL_TARGET_NODE:
    return fx_mw_keep(f, ((const pm_call_target_node_t *)t)->receiver, pre);
  case PM_INDEX_TARGET_NODE:
    return fx_mw_prepare_index(f, (const pm_index_target_node_t *)t, pre);
  case PM_CONSTANT_PATH_TARGET_NODE:
    return fx_mw_keep(f, ((const pm_constant_path_target_node_t *)t)->parent, pre);
  case PM_MULTI_TARGET_NODE: {
    const pm_multi_target_node_t *mt = (const pm_multi_target_node_t *)t;
    return fx_mw_prepare_list(f, &mt->lefts, mt->rest, &mt->rights, pre);
  }
  case PM_SPLAT_NODE: {
    const pm_node_t *e = ((const pm_splat_node_t *)t)->expression;
    return e ? fx_mw_prepare(f, e, pre) : 1;
  }
  default:
    break;
  }
  return L.ctl == FX_CTL_NONE;
}

/* The elements that the targets take from v: an Array as it is, the
   to_ary of an object of the program, else [v]. */
static sp_RbVal fx_mw_array(sp_RbVal v) {
  if (fx_is_array_value(v)) return v;
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal c = fx_to_ary_of(v);
  if (fx_is_array_value(c)) return c;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray_push(a, v);
  return sp_box_poly_array(a);
}

static void fx_mw_split(FxFrame *f, const pm_node_t *n, const pm_node_list_t *lefts, const pm_node_t *rest,
                          const pm_node_list_t *rights, sp_RbVal arr, sp_PolyArray *pre, sp_int *pi);

/* Writes v to the target t, with what fx_mw_prepare kept for it. */
static void fx_mw_assign(FxFrame *f, const pm_node_t *t, sp_RbVal v, sp_PolyArray *pre, sp_int *pi) {
  SP_GC_ROOT_RBVAL(v);
  switch (PM_NODE_TYPE(t)) {
  case PM_LOCAL_VARIABLE_TARGET_NODE: {
    const pm_local_variable_target_node_t *x = (const pm_local_variable_target_node_t *)t;
    *fx_local(f, t, x->name, x->depth) = v;
    return;
  }
  case PM_INSTANCE_VARIABLE_TARGET_NODE:
    fx_ivar_set_c(f->self, fx_sym(((const pm_instance_variable_target_node_t *)t)->name), v, &fx_side(t)->ivar);
    return;
  case PM_CLASS_VARIABLE_TARGET_NODE:
    fx_cvar_set(fx_cvar_base(f), fx_sym(((const pm_class_variable_target_node_t *)t)->name), v);
    return;
  case PM_GLOBAL_VARIABLE_TARGET_NODE:
    fx_gvar_set(sp_sym_to_s(fx_sym(((const pm_global_variable_target_node_t *)t)->name)), v);
    return;
  case PM_CONSTANT_TARGET_NODE: {
    sp_sym sym = fx_sym(((const pm_constant_target_node_t *)t)->name);
    fx_const_set(f->cref, sym, v);
    fx_const_added(f->cref, sym, v);
    return;
  }
  case PM_CONSTANT_PATH_TARGET_NODE: {
    sp_RbVal sv = pre->data[(*pi)++];
    FxClass *scope = sv.tag == SP_TAG_NIL ? L.object : fx_class_value(sv);
    if (!scope) sp_raise_cls("TypeError", sp_sprintf("%s is not a class/module", sp_poly_inspect(sv)));
    sp_sym sym = fx_sym(((const pm_constant_path_target_node_t *)t)->name);
    fx_const_set(scope, sym, v);
    fx_const_added(scope, sym, v);
    return;
  }
  case PM_CALL_TARGET_NODE: {
    sp_RbVal recv = pre->data[(*pi)++];
    fx_send_for(f, t, recv, sp_sym_to_s(fx_sym(((const pm_call_target_node_t *)t)->name)), 1, &v);
    return;
  }
  case PM_INDEX_TARGET_NODE: {
    sp_RbVal recv = pre->data[(*pi)++], args = pre->data[(*pi)++];
    sp_int argc = sp_poly_length(args);
    sp_RbVal argv[argc + 1];
    for (sp_int i = 0; i < argc; i++) argv[i] = sp_poly_arr_get(args, i);
    argv[argc] = v;
    fx_send_for(f, t, recv, "[]=", (int)argc + 1, argv);
    return;
  }
  case PM_MULTI_TARGET_NODE: {
    const pm_multi_target_node_t *mt = (const pm_multi_target_node_t *)t;
    fx_mw_split(f, t, &mt->lefts, mt->rest, &mt->rights, fx_mw_array(v), pre, pi);
    return;
  }
  default:
    fx_unsupported(t, "target of a multiple assignment");
  }
}

/* What the writes of some targets can do to the array they read: store a
   constant, whose const_added can change it, and run code of the program,
   which can define that hook on the way. A nested target runs code only
   for a value with a to_ary, which the values tell (FX_MW_NEST). */
#define FX_MW_READY 1   /* the record of the node has the answer */
#define FX_MW_CONST 2
#define FX_MW_CODE  4
#define FX_MW_NEST  8

static int fx_mw_list_kinds(const pm_node_list_t *lefts, const pm_node_t *rest, const pm_node_list_t *rights);

static int fx_mw_kinds(const pm_node_t *t) {
  switch (PM_NODE_TYPE(t)) {
  case PM_LOCAL_VARIABLE_TARGET_NODE:
  case PM_INSTANCE_VARIABLE_TARGET_NODE:
  case PM_CLASS_VARIABLE_TARGET_NODE:
    return 0;
  case PM_CONSTANT_TARGET_NODE:
  case PM_CONSTANT_PATH_TARGET_NODE:
    return FX_MW_CONST;
  case PM_SPLAT_NODE: {
    const pm_node_t *e = ((const pm_splat_node_t *)t)->expression;
    return e ? fx_mw_kinds(e) : 0;
  }
  case PM_MULTI_TARGET_NODE: {
    const pm_multi_target_node_t *mt = (const pm_multi_target_node_t *)t;
    int kinds = fx_mw_list_kinds(&mt->lefts, mt->rest, &mt->rights);
    /* (the values of a target nested twice are not looked at) */
    return kinds | (kinds & FX_MW_NEST ? FX_MW_CODE : FX_MW_NEST);
  }
  default:
    return FX_MW_CODE;
  }
}

static int fx_mw_list_kinds(const pm_node_list_t *lefts, const pm_node_t *rest, const pm_node_list_t *rights) {
  int kinds = rest ? fx_mw_kinds(rest) : 0;
  for (size_t i = 0; i < lefts->size; i++) kinds |= fx_mw_kinds(lefts->nodes[i]);
  for (size_t i = 0; i < rights->size; i++) kinds |= fx_mw_kinds(rights->nodes[i]);
  return kinds;
}

/* arr, or a copy of it where a const_added can change it: the later
   targets take the elements it had, as in CRuby. */
static SP_NOINLINE sp_RbVal fx_mw_elements(int kinds, sp_RbVal arr) {
  sp_int len = sp_poly_length(arr);
  int copy = fx_const_added_seen || (kinds & FX_MW_CODE);
  if (!copy && (kinds & FX_MW_NEST))
    for (sp_int i = 0; i < len && !copy; i++) copy = fx_is_fx_object(sp_poly_arr_get(arr, i));
  if (!copy) return arr;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (sp_int i = 0; i < len; i++) sp_PolyArray_push(a, sp_poly_arr_get(arr, i));
  return sp_box_poly_array(a);
}

/* The targets take the elements of arr: the lefts from the start, the
   rights from the end, and a splat the rest. */
static void fx_mw_split(FxFrame *f, const pm_node_t *n, const pm_node_list_t *lefts, const pm_node_t *rest,
                          const pm_node_list_t *rights, sp_RbVal arr, sp_PolyArray *pre, sp_int *pi) {
  SP_GC_ROOT_RBVAL(arr);
  uint8_t *kinds = &fx_side(n)->mw;
  if (!*kinds) *kinds = (uint8_t)(FX_MW_READY | fx_mw_list_kinds(lefts, rest, rights));
  if ((*kinds & FX_MW_CONST) && (fx_const_added_seen || (*kinds & (FX_MW_CODE | FX_MW_NEST))))
    arr = fx_mw_elements(*kinds, arr);
  sp_int len = sp_poly_length(arr), nl = (sp_int)lefts->size, nr = (sp_int)rights->size;
  for (sp_int i = 0; i < nl && L.ctl == FX_CTL_NONE; i++)
    fx_mw_assign(f, lefts->nodes[i], i < len ? sp_poly_arr_get(arr, i) : sp_box_nil(), pre, pi);
  sp_int rstart = len - nr > nl ? len - nr : nl;
  if (rest && PM_NODE_TYPE_P(rest, PM_SPLAT_NODE) && ((const pm_splat_node_t *)rest)->expression) {
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (sp_int i = nl; i < rstart; i++) sp_PolyArray_push(a, sp_poly_arr_get(arr, i));
    if (L.ctl == FX_CTL_NONE)
      fx_mw_assign(f, ((const pm_splat_node_t *)rest)->expression, sp_box_poly_array(a), pre, pi);
  }
  for (sp_int i = 0; i < nr && L.ctl == FX_CTL_NONE; i++)
    fx_mw_assign(f, rights->nodes[i], rstart + i < len ? sp_poly_arr_get(arr, rstart + i) : sp_box_nil(), pre, pi);
}

/* a, b = v: answers v. */
static sp_RbVal fx_multi_write(FxFrame *f, const pm_multi_write_node_t *w) {
  SP_GC_SAVE();
  sp_PolyArray *pre = sp_PolyArray_new();
  SP_GC_ROOT(pre);
  if (!fx_mw_prepare_list(f, &w->lefts, w->rest, &w->rights, pre)) return sp_box_nil();
  sp_RbVal v = fx_eval(f, w->value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  sp_int pi = 0;
  fx_mw_split(f, (const pm_node_t *)w, &w->lefts, w->rest, &w->rights, fx_mw_array(v), pre, &pi);
  return v;
}

/* x.a ||= v and x.a &&= v: read, test, and write only when needed. x&.a
   answers nil for a nil x, and does not evaluate v. */
static sp_RbVal fx_call_logic_write(FxFrame *f, const pm_node_t *n) {
  SP_GC_SAVE();
  int is_or = PM_NODE_TYPE_P(n, PM_CALL_OR_WRITE_NODE);
  const pm_node_t *recv_n, *value;
  pm_constant_id_t read, write;
  if (is_or) {
    const pm_call_or_write_node_t *w = (const pm_call_or_write_node_t *)n;
    recv_n = w->receiver, value = w->value, read = w->read_name, write = w->write_name;
  } else {
    const pm_call_and_write_node_t *w = (const pm_call_and_write_node_t *)n;
    recv_n = w->receiver, value = w->value, read = w->read_name, write = w->write_name;
  }
  if (!recv_n) fx_unsupported(n, "attribute logic-assign with no receiver");
  sp_RbVal recv = fx_eval(f, recv_n);
  SP_GC_ROOT_RBVAL(recv);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (PM_NODE_FLAG_P(n, PM_CALL_NODE_FLAGS_SAFE_NAVIGATION) && recv.tag == SP_TAG_NIL) return recv;
  int check = !PM_NODE_FLAG_P(n, PM_CALL_NODE_FLAGS_IGNORE_VISIBILITY);
  sp_RbVal cur = fx_send_v(recv, sp_sym_to_s(fx_sym(read)), 0, NULL, NULL, check, &f->self);
  if (sp_poly_truthy(cur) == is_or) return cur;
  sp_RbVal v = fx_eval(f, value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  fx_send_v(recv, sp_sym_to_s(fx_sym(write)), 1, &v, NULL, check, &f->self);
  return v;
}

/* x[i] ||= v and x[i] &&= v: read, test, and write only when needed. */
static sp_RbVal fx_index_logic_write(FxFrame *f, const pm_node_t *n) {
  SP_GC_SAVE();
  int is_or = PM_NODE_TYPE_P(n, PM_INDEX_OR_WRITE_NODE);
  const pm_node_t *recv_n, *value, *block;
  const pm_arguments_node_t *args;
  if (is_or) {
    const pm_index_or_write_node_t *w = (const pm_index_or_write_node_t *)n;
    recv_n = w->receiver, args = w->arguments, value = w->value, block = (const pm_node_t *)w->block;
  } else {
    const pm_index_and_write_node_t *w = (const pm_index_and_write_node_t *)n;
    recv_n = w->receiver, args = w->arguments, value = w->value, block = (const pm_node_t *)w->block;
  }
  if (block) fx_unsupported(n, "block");
  sp_RbVal recv = fx_eval(f, recv_n);
  SP_GC_ROOT_RBVAL(recv);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  int argc = fx_argc(args);
  sp_RbVal argv[argc + 1];
  if (!fx_args(f, args, argc, argv)) return sp_box_nil();
  sp_RbVal cur;
  if (fx_tp_on || !fx_fast_call(recv, sp_sym_intern("[]"), argc, argv, &cur)) cur = fx_send_for(f, n, recv, "[]", argc, argv);
  if (sp_poly_truthy(cur) == is_or) return cur;
  argv[argc] = fx_eval(f, value);
  _sp_gc_root_push((void **)((uintptr_t)&argv[argc] | (uintptr_t)1));
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  sp_RbVal set;
  if (fx_tp_on || !fx_fast_call(recv, sp_sym_intern("[]="), argc + 1, argv, &set)) fx_send_for(f, n, recv, "[]=", argc + 1, argv);
  return argv[argc];
}

/* ---- exceptions ---- */

/* The exception that a handler caught, as the runtime left it at the
   landing: the class of the last raise, and the message and the object of
   the slot past top. FX_TRY_LANDED reads it before anything that can park
   (fluxpinel.h), and the sites read its copy, fx_caught(). */
static FxCaught fx_caught_slot(void) {
  return (FxCaught){ (const char *)sp_last_exc_cls, sp_exc_msg[sp_exc_top], sp_exc_obj[sp_exc_top] };
}

/* The object of a caught exception, made now when the runtime raised by
   name. It takes as its cause the exception that a rescue handled when
   the raise happened (sp_pending_cause), as the code of spinel does. */
static sp_Exception *fx_caught_obj(FxCaught *c) {
  int made = !c->obj;
  sp_Exception *e = made ? sp_exc_new_for_catch(c->cls, c->msg) : (sp_Exception *)c->obj;
  /* The caught message is in the handler stack of the runtime only, in the
     slot that the next handler takes: nothing else holds it. The object
     keeps a message of its own, a copy for a raise by name. *c reads the
     message of the object from here on, so a re-raise after code that can
     collect (an ensure clause, the classes of a rescue clause) gives a live
     String, as sp_exc_ensure_obj of the runtime does. The caller roots the
     object. */
  if (c->msg && !sp_exc_msg_empty_given(c->msg) && e->msg) c->msg = e->msg;
  c->obj = e;
  /* the backtrace that the landing read (fx_bt_land) for a raise by name */
  if (!e->backtrace && L.bt_locs.tag != SP_TAG_NIL && !sp_gc_is_frozen(e)) {
    fx_exc_set_locs(e, L.bt_locs);
    e->raise_site = &sp_raise_site_frames;
    fx_mark_note(e, L.bt_node);
  }
  L.bt_locs = sp_box_nil();
  L.bt_node = NULL;
  if (!e->cause) {
    sp_gc_wb(e);
    e->cause = (sp_Exception *)sp_pending_cause;
  }
  sp_pending_cause = NULL;
  return e;
}

/* Raises a caught exception again, the same object. */
static __attribute__((noreturn)) void fx_reraise(FxCaught c) {
  L.bt_keep = c.obj ? NULL : c.cls;
  L.tp_again = fx_tp_on;
  sp_pending_exc_obj = c.obj;
  sp_bt_keep = 1;
  sp_raise_cls(c.cls, c.msg);
}

/* Binds `=> target` of a rescue clause. */
static void fx_rescue_bind(FxFrame *f, const pm_node_t *t, sp_RbVal v) {
  if (PM_NODE_TYPE_P(t, PM_LOCAL_VARIABLE_TARGET_NODE)) {
    const pm_local_variable_target_node_t *l = (const pm_local_variable_target_node_t *)t;
    *fx_local(f, t, l->name, l->depth) = v;
    return;
  }
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *pre = sp_PolyArray_new();
  SP_GC_ROOT(pre);
  sp_int pi = 0;
  if (fx_mw_prepare(f, t, pre)) fx_mw_assign(f, t, v, pre, &pi);
}

/* Whether a rescue clause takes the exception ev of class cls. A clause
   with no class takes a StandardError. */
static int fx_rescue_takes(FxFrame *f, const pm_rescue_node_t *r, const char *cls, sp_RbVal ev) {
  /* Fiber#kill unwinds with this: ensure clauses run, no rescue takes it */
  if (!strcmp(cls, "FiberKillSignal")) return 0;
  if (r->exceptions.size == 0) return sp_exc_is_standard_error(cls);
  sp_RbVal t = sp_box_nil();
  SP_GC_ROOT_RBVAL(t);
  for (size_t i = 0; i < r->exceptions.size; i++) {
    const pm_node_t *x = r->exceptions.nodes[i];
    if (PM_NODE_TYPE_P(x, PM_SPLAT_NODE)) {
      t = fx_eval(f, ((const pm_splat_node_t *)x)->expression);
      for (sp_int j = 0; fx_is_array_value(t) && j < sp_poly_length(t); j++)
        if (fx_exc_matches(cls, ev, sp_poly_arr_get(t, j))) return 1;
      continue;
    }
    t = fx_eval(f, x);
    if (fx_exc_matches(cls, ev, t)) return 1;
  }
  return 0;
}

/* The rescue clauses for a caught exception: the first that takes it
   runs, else the exception goes on. Sets *retry for a retry. */
static sp_RbVal fx_rescue_run(FxFrame *f, const pm_rescue_node_t *r, FxCaught c, int *retry) {
  sp_Exception *e = fx_caught_obj(&c);
  SP_GC_ROOT(e);
  sp_RbVal ev = fx_exc_box(e);
  SP_GC_ROOT_RBVAL(ev);
  for (; r; r = r->subsequent) {
    sp_rescue_push(e);   /* $! in the classes of the clause and their === */
    const int takes = fx_rescue_takes(f, r, c.cls, ev);
    sp_rescue_sp--;
    if (!takes) continue;
    sp_rescue_push(e);
    if (r->reference) fx_rescue_bind(f, r->reference, ev);
    sp_RbVal v = fx_eval_stmts(f, r->statements);
    sp_rescue_sp--;
    if (L.ctl == FX_CTL_RETRY) {
      L.ctl = FX_CTL_NONE;
      *retry = 1;
    }
    return v;
  }
  fx_reraise(c);
}

/* begin/rescue/else: the body under a handler, then the else clause when
   nothing was raised. A rescue clause runs outside the handler, so a raise
   in it goes to the next handler out. */
static sp_RbVal fx_rescue(FxFrame *f, const pm_begin_node_t *b) {
  SP_GC_SAVE();
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  const int depth = fx_fs()->depth;
  /* the empty statement: FX_TRY_PUSH starts with a declaration, which a
     label cannot stand before */
retry:;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = fx_run_part(f, b->statements);
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    FxCaught c = fx_caught();
    int again = 0;
    v = fx_rescue_run(f, b->rescue_clause, c, &again);
    if (again) goto retry;
    return v;
  }
  if (L.ctl == FX_CTL_NONE && b->else_clause) v = fx_eval(f, (const pm_node_t *)b->else_clause);
  return v;
}

/* begin/ensure: the ensure clause runs after the body, after a jump out of
   it, and after a raise, which then goes on. A jump in the ensure clause
   takes the place of the jump or the raise that was passing. */
static sp_RbVal fx_begin(FxFrame *f, const pm_begin_node_t *b) {
  if (!b->ensure_clause) return b->rescue_clause ? fx_rescue(f, b) : fx_run_part(f, b->statements);
  SP_GC_SAVE();
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  const int depth = fx_fs()->depth;
  FxCaught c = { NULL, NULL, NULL };
  /* (an object raised with no message, of raise C or a killed Fiber, has none to read later, so c keeps the text of
     the raise, which the landing roots in its own scope only) */
  SP_GC_ROOT_STR(c.msg);
  sp_Exception *exc = NULL;
  SP_GC_ROOT(exc);
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = b->rescue_clause ? fx_rescue(f, b) : fx_run_part(f, b->statements);
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    if (sp_unwind_kind != SP_UNWIND_NONE) {
      /* the throw waits while the clause runs, which can catch, throw, rescue
         and switch threads itself; a jump out of the clause replaces it */
      const int kind = sp_unwind_kind, target = sp_unwind_target, exc_top = sp_unwind_exc_top;
      __typeof__(sp_unwind_home) const home = sp_unwind_home;
      sp_unwind_kind = SP_UNWIND_NONE;
      L.ctl = FX_CTL_NONE;
      fx_eval_stmts(f, b->ensure_clause->statements);
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      sp_unwind_kind = kind;
      sp_unwind_target = target;
      sp_unwind_exc_top = exc_top;
      sp_unwind_home = home;
      sp_unwind_resume();
    }
    c = fx_caught();
    exc = fx_caught_obj(&c);
  }
  /* the jump that passes through the ensure clause */
  FxCtl ctl = L.ctl;
  sp_RbVal ctl_val = L.ctl_val;
  SP_GC_ROOT_RBVAL(ctl_val);
  const void *ctl_target = L.ctl_target;
  L.ctl = FX_CTL_NONE;
  if (exc) sp_rescue_push(exc);
  fx_eval_stmts(f, b->ensure_clause->statements);
  if (exc) sp_rescue_sp--;
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  L.ctl = ctl;
  L.ctl_val = ctl_val;
  L.ctl_target = ctl_target;
  if (exc) fx_reraise(c);
  return v;
}

/* Kernel#loop: a StopIteration ends the loop, as Enumerator#next raises
   it at the end, and the loop answers its result. Any other exception
   goes on. */
static sp_RbVal fx_loop(const FxBlock *blk) {
  SP_GC_SAVE();
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    for (;;) {
      fx_yield(blk, 0, NULL);
      if (L.ctl != FX_CTL_NONE) break;
    }
    sp_exc_top--;
    return sp_box_nil();
  }
  FX_TRY_LANDED(depth);
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  FxCaught c = fx_caught();
  if (!sp_exc_cls_matches(c.cls, "StopIteration")) fx_reraise(c);
  return sp_exc_result(fx_caught_obj(&c));
}

/* Kernel#catch: the block under a catch entry, as the code that spinel
   emits does (src/codegen_call_kernel.c). A throw of the tag lands here,
   and the catch answers the value of the throw. With no tag, a new Object
   is the tag. The landing restores the GC roots, the frame stack, and the
   exception that an ensure clause had in flight when it threw. */
static sp_RbVal fx_catch(int argc, sp_RbVal *argv, const FxBlock *blk) {
  SP_GC_SAVE();
  sp_RbVal tag = argc ? argv[0] : fx_new_object(L.object);
  SP_GC_ROOT_RBVAL(tag);
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  const int depth = fx_fs()->depth, lockmark = fx_lock_depth();
  void *const cause = sp_inflight_cause;
  const int rescue_sp = sp_rescue_sp;
  sp_catch_check_depth();
  const int top = sp_catch_top;
  /* a throw out of a method of the kernel leaves the break scope of its
     call (fx_extm_invoke_landed): the landing drops the scopes above */
  const int brk_top = sp_brk_top;
  sp_catch_tag[top] = sp_catch_tag_of(tag, &sp_catch_tag_kind[top]);
  sp_catch_val[top] = sp_box_nil();
  sp_catch_exc_top[top] = sp_exc_top;
  sp_catch_rootmark[top] = sp_gc_nroots;
  sp_catch_top++;
  if (setjmp(sp_catch_stack[top]) == 0) {
    v = fx_yield(blk, 1, &tag);
    sp_catch_top = top;
    return v;
  }
  sp_gc_nroots = sp_catch_rootmark[top];
  sp_inflight_cause = cause;
  sp_rescue_sp = rescue_sp;
  /* a throw from a script that the kernel ran gave the walker lock up on
     its way (FX_LOCKED). The entry marks the value of the throw until the
     lock is back: a lock can park and collect. */
  fx_lock_set_depth(lockmark);
  sp_catch_top = top;
  sp_brk_top = brk_top;
  fx_fs()->depth = depth;
  fx_load_path_landed(__builtin_frame_address(0));
  L.ctl = FX_CTL_NONE;
  L.kwhash = NULL;
  return sp_catch_val[top];
}

/* expr rescue fallback: a StandardError from expr gives fallback. */
static sp_RbVal fx_rescue_modifier(FxFrame *f, const pm_rescue_modifier_node_t *n) {
  SP_GC_SAVE();
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = fx_eval(f, n->expression);
    sp_exc_top--;
    return v;
  }
  FX_TRY_LANDED(depth);
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  FxCaught c = fx_caught();
  if (!sp_exc_is_standard_error(c.cls) || !strcmp(c.cls, "FiberKillSignal")) fx_reraise(c);
  /* $! is the exception while the fallback runs */
  sp_Exception *e = fx_caught_obj(&c);
  SP_GC_ROOT(e);
  sp_rescue_push(e);
  v = fx_eval(f, n->rescue_expression);
  sp_rescue_sp--;
  return v;
}

/* ---- defined? ---- */

/* Evaluates n for defined?: 0 when it raises a StandardError, which
   defined? answers as nil. */
static int fx_defined_eval(FxFrame *f, const pm_node_t *n, sp_RbVal *out) {
  SP_GC_SAVE();
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    *out = fx_eval(f, n);
    sp_exc_top--;
    return L.ctl == FX_CTL_NONE;
  }
  FX_TRY_LANDED(depth);
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  FxCaught c = fx_caught();
  if (!sp_exc_is_standard_error(c.cls) || !strcmp(c.cls, "FiberKillSignal")) fx_reraise(c);
  return 0;
}

/* The name of the global variable of an alias: $x, or a back reference
   ($&), whose node is its own kind. */
static pm_constant_id_t fx_gvar_node_name(const pm_node_t *n) {
  if (PM_NODE_TYPE_P(n, PM_GLOBAL_VARIABLE_READ_NODE)) return ((const pm_global_variable_read_node_t *)n)->name;
  if (PM_NODE_TYPE_P(n, PM_BACK_REFERENCE_READ_NODE)) return ((const pm_back_reference_read_node_t *)n)->name;
  fx_unsupported(n, "alias of a global variable of this kind");
}

/* The globals that are there with no assignment (the back references
   among them for an alias of one: the node of the name itself is its
   own kind, defined by the last match). */
static int fx_gvar_builtin(const char *g) {
  static const char *const names[] = { "$!", "$~", "$_", "$stdout", "$stderr", "$stdin", "$/", "$?", "$$",
                                       "$0", "$PROGRAM_NAME", "$*", "$LOAD_PATH", "$LOADED_FEATURES",
                                       "$VERBOSE", "$DEBUG", "$,", "$;", "$\\", "$@", "$&", "$`", "$'", "$+",
                                       NULL };
  for (int i = 0; names[i]; i++) if (!strcmp(g, names[i])) return 1;
  return 0;
}

static const char *fx_defined(FxFrame *f, const pm_node_t *n);

/* Whether each of the nodes is defined. */
static int fx_defined_all(FxFrame *f, const pm_node_list_t *list) {
  for (size_t i = 0; i < list->size; i++) {
    const pm_node_t *e = list->nodes[i];
    if (PM_NODE_TYPE_P(e, PM_SPLAT_NODE)) e = ((const pm_splat_node_t *)e)->expression;
    if (e && !fx_defined(f, e)) return 0;
  }
  return 1;
}

/* Whether a call with no receiver reaches a method: one of the program, a
   builtin one, a method of Kernel, or a method of Module (and Class) when
   self is a module (or a class). */
/* An instance of a subclass of BasicObject has the methods of its class
   and those of BasicObject, but not those of Kernel. */
static int fx_defined_basic(sp_RbVal self, sp_RbVal name, int priv, int *hit) {
  if (fx_is_a(self, L.object)) return 0;
  const FxMethod *m = fx_find_method(fx_lookup_class(self), (sp_sym)name.v.i);
  *hit = (m && (priv || m->vis == FX_VIS_PUBLIC)) || !fx_basic_only(self, sp_sym_to_s((sp_sym)name.v.i));
  return 1;
}

static int fx_defined_fcall(sp_RbVal self, sp_RbVal name) {
  int hit;
  if (fx_defined_basic(self, name, 1, &hit)) return hit;
  const char *n = sp_sym_to_s((sp_sym)name.v.i);
  FxClass *k = fx_class_value(self);
  /* a module has no superclass, new or allocate */
  if (k && k->is_module && (!strcmp(n, "superclass") || !strcmp(n, "new") || !strcmp(n, "allocate"))) return 0;
  if (sp_poly_truthy(fx_respond_to(self, name, sp_box_bool(1)))) return 1;
  if (fx_object_method_name(n)) return 1;
  if (!k) return 0;
  static const char *const mod[] = {
    "name", "to_s", "inspect", "ancestors", "attr", "attr_accessor", "attr_reader", "attr_writer",
    "private", "public", "protected", "module_function", "private_constant", "public_constant",
    "private_class_method", "public_class_method", "define_method", "alias_method", "remove_method",
    "undef_method", "instance_method", "public_instance_method", "method_defined?", "instance_methods",
    "include", "include?", "prepend", "extend", "const_get", "const_set", "const_defined?", "constants",
    "class_eval", "module_eval", "class_exec", "module_exec", "class_variable_get", "class_variable_set",
    "class_variable_defined?", "class_variables", "remove_class_variable", NULL };
  static const char *const cls[] = { "new", "allocate", "superclass", "subclasses", NULL };
  for (int i = 0; mod[i]; i++) if (!strcmp(n, mod[i])) return strcmp(n, "module_function") || k->is_module;
  if (!k->is_module)
    for (int i = 0; cls[i]; i++) if (!strcmp(n, cls[i])) return 1;
  return 0;
}

/* The method of the running frame, through the frames of its blocks. */
static const FxMethod *fx_frame_method(const FxFrame *f) {
  for (; f; f = f->parent) if (f->method) return f->method;
  return NULL;
}

/* What defined?(n) answers, as CRuby's defined_expr: the kind of the
   expression, or NULL (nil) when a name in it is not defined. A receiver
   runs; a StandardError that it raises answers nil. */
static const char *fx_defined(FxFrame *f, const pm_node_t *n) {
  switch (PM_NODE_TYPE(n)) {
  case PM_NIL_NODE:
    return "nil";
  case PM_TRUE_NODE:
    return "true";
  case PM_FALSE_NODE:
    return "false";
  case PM_SELF_NODE:
    return "self";
  case PM_PARENTHESES_NODE: {
    const pm_node_t *b = ((const pm_parentheses_node_t *)n)->body;
    if (!b) return "nil";
    if (b && PM_NODE_TYPE_P(b, PM_STATEMENTS_NODE) && ((const pm_statements_node_t *)b)->body.size == 1)
      return fx_defined(f, ((const pm_statements_node_t *)b)->body.nodes[0]);
    return "expression";
  }
  case PM_ARRAY_NODE:
    return fx_defined_all(f, &((const pm_array_node_t *)n)->elements) ? "expression" : NULL;
  case PM_LOCAL_VARIABLE_READ_NODE:
  case PM_IT_LOCAL_VARIABLE_READ_NODE:
    return "local-variable";
  case PM_INSTANCE_VARIABLE_READ_NODE: {
    return fx_ivar_defined(f->self, fx_sym(((const pm_instance_variable_read_node_t *)n)->name)) ? "instance-variable"
                                                                                                 : NULL;
  }
  case PM_CLASS_VARIABLE_READ_NODE: {
    if (!f->cref || f->cref == L.object) return NULL;
    return fx_cvar_find(f->cref, fx_sym(((const pm_class_variable_read_node_t *)n)->name), NULL) ? "class variable"
                                                                                                 : NULL;
  }
  case PM_GLOBAL_VARIABLE_READ_NODE: {
    const char *g = fx_gvar_canon(sp_sym_to_s(fx_sym(((const pm_global_variable_read_node_t *)n)->name)));
    return fx_gvar_builtin(g) || fx_gvar_slot(sp_sym_intern(g)) ? "global-variable" : NULL;
  }
  case PM_BACK_REFERENCE_READ_NODE:
    return fx_re_last().tag == SP_TAG_NIL ? NULL : "global-variable";
  case PM_NUMBERED_REFERENCE_READ_NODE: {
    sp_RbVal m = fx_re_last();
    if (m.tag == SP_TAG_NIL) return NULL;
    SP_GC_ROOT_RBVAL(m);
    sp_RbVal i = sp_box_int((sp_int)((const pm_numbered_reference_read_node_t *)n)->number);
    return fx_send(m, "[]", 1, &i).tag == SP_TAG_NIL ? NULL : "global-variable";
  }
  case PM_CONSTANT_READ_NODE: {
    /* a lookup with no read, so that a missing constant is not a gap of
       Fluxpinel (fx_const_missing) */
    sp_RbVal v;
    return fx_const_lookup_peek(f, fx_sym(((const pm_constant_read_node_t *)n)->name), &v) ? "constant" : NULL;
  }
  case PM_CONSTANT_PATH_NODE: {
    const pm_constant_path_node_t *p = (const pm_constant_path_node_t *)n;
    FxClass *scope = L.object;
    if (p->parent) {
      if (!fx_defined(f, p->parent)) return NULL;
      sp_RbVal pv;
      if (!fx_defined_eval(f, p->parent, &pv)) return NULL;
      scope = fx_class_value(pv);
      if (!scope) return NULL;
    }
    sp_RbVal v;
    sp_sym name = fx_sym(p->name);
    if (fx_const_private(scope, name)) return NULL;
    if (scope == L.object) return fx_const_scoped_peek(L.object, name, &v) ? "constant" : NULL;
    /* A::X looks in A and its ancestors, but not in Object, as CRuby's
       rb_const_defined_from; a builtin class also has its nested ones */
    for (const FxEntry *e = fx_anc_first(scope); e; e = fx_anc_next(e)) {
      if (e->mod == L.object) continue;
      if (fx_const_autoload_dead(e->mod, name)) return NULL;
      if (fx_const_find(e->mod, name, 0)) return "constant";
    }
    if ((scope->cls_id < 0 || fx_kernel_cls(scope->cls_id)) && fx_const_scoped_peek(scope, name, &v)) return "constant";
    return NULL;
  }
  case PM_CALL_NODE: {
    const pm_call_node_t *c = (const pm_call_node_t *)n;
    if (c->arguments && !fx_defined_all(f, &c->arguments->arguments)) return NULL;
    sp_RbVal name = sp_box_sym(fx_sym(c->name));
    if (!c->receiver) return fx_defined_fcall(f->self, name) ? "method" : NULL;
    if (!fx_defined(f, c->receiver)) return NULL;
    sp_RbVal r;
    if (!fx_defined_eval(f, c->receiver, &r)) return NULL;
    SP_GC_ROOT_RBVAL(r);
    /* a call with a receiver, self.x too, asks for a public method, as CRuby */
    int hit;
    if (fx_defined_basic(r, name, 0, &hit)) return hit ? "method" : NULL;
    return sp_poly_truthy(fx_respond_to_as(r, name, sp_box_bool(0), 0)) ? "method" : NULL;
  }
  case PM_YIELD_NODE:
    return f->block ? "yield" : NULL;
  case PM_SUPER_NODE:
  case PM_FORWARDING_SUPER_NODE: {
    const FxFrame *mf = f;
    while (mf && !mf->method) mf = mf->parent;
    const FxMethod *m = mf ? mf->method : NULL;
    if (!m) return NULL;
    const FxEntry *at = NULL;
    FxClass *sk = f->self.tag == SP_TAG_CLASS ? fx_class_value(f->self) : NULL;
    if (fx_find_super(sk ? fx_meta_find(sk) : fx_lookup_class(f->self), m, mf->entry, mf->gen, &at)) return "super";
    if (at) return NULL;   /* an undef */
    /* the builtin method of the first name of an alias, as the super does;
       a private one counts too */
    const char *sn = sp_sym_to_s(m->orig != FX_NO_SYM ? m->orig : m->name);
    if (fx_builtin_responds(f->self, sn)) return "super";
    /* a method of a builtin module that the class includes (clamp of
       Comparable, map of Enumerable), or a function of Math */
    if (fx_is_fx_object(f->self) && !m->single && fx_rs_responds(f->self, sn)) return "super";
    if (fx_math_in(f->self, m) && fx_rs_singleton("Math", sn)) return "super";
    return fx_builtin_private(sk ? fx_builtin(sk->is_module ? "Module" : "Class") : fx_class_of(f->self), m->owner,
                              m->single, sn) ? "super" : NULL;
  }
  case PM_LOCAL_VARIABLE_WRITE_NODE:
  case PM_LOCAL_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_LOCAL_VARIABLE_OR_WRITE_NODE:
  case PM_LOCAL_VARIABLE_AND_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_OR_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_AND_WRITE_NODE:
  case PM_CLASS_VARIABLE_WRITE_NODE:
  case PM_CLASS_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_CLASS_VARIABLE_OR_WRITE_NODE:
  case PM_CLASS_VARIABLE_AND_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_OR_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_AND_WRITE_NODE:
  case PM_CONSTANT_WRITE_NODE:
  case PM_CONSTANT_OPERATOR_WRITE_NODE:
  case PM_CONSTANT_OR_WRITE_NODE:
  case PM_CONSTANT_AND_WRITE_NODE:
  case PM_CONSTANT_PATH_WRITE_NODE:
  case PM_CONSTANT_PATH_OPERATOR_WRITE_NODE:
  case PM_CONSTANT_PATH_OR_WRITE_NODE:
  case PM_CONSTANT_PATH_AND_WRITE_NODE:
  case PM_CALL_OPERATOR_WRITE_NODE:
  case PM_CALL_OR_WRITE_NODE:
  case PM_CALL_AND_WRITE_NODE:
  case PM_INDEX_OPERATOR_WRITE_NODE:
  case PM_INDEX_OR_WRITE_NODE:
  case PM_INDEX_AND_WRITE_NODE:
  case PM_MULTI_WRITE_NODE:
    return "assignment";
  default:
    return "expression";
  }
}

/* ---- the evaluator ---- */

/* Every node kind. fx_eval answers the commonest kinds itself and sends
   the others here: this function has a large stack frame and saves every
   register, which a read of a local variable has no use for. */
static SP_NOINLINE sp_RbVal fx_eval_slow(FxFrame *f, const pm_node_t *n) {
  switch (PM_NODE_TYPE(n)) {
  case PM_STATEMENTS_NODE:
    return fx_eval_stmts(f, (const pm_statements_node_t *)n);
  case PM_PARENTHESES_NODE: {
    const pm_node_t *b = ((const pm_parentheses_node_t *)n)->body;
    return b ? fx_eval(f, b) : sp_box_nil();
  }
  case PM_INTEGER_NODE:
    return fx_integer(&((const pm_integer_node_t *)n)->value);
  case PM_RATIONAL_NODE: {
    /* prism gives the parts reduced: 1.5r is 3/2 */
    const pm_rational_node_t *r = (const pm_rational_node_t *)n;
    sp_RbVal num = fx_integer(&r->numerator);
    SP_GC_ROOT_RBVAL(num);
    sp_RbVal den = fx_integer(&r->denominator);
    SP_GC_ROOT_RBVAL(den);
    /* a part beyond 64 bits makes a big Rational */
    if (num.tag == SP_TAG_BIGINT || den.tag == SP_TAG_BIGINT) {
      sp_Bigint *bn = sp_poly_as_bigint(num);
      SP_GC_ROOT(bn);
      return sp_box_brat(bn, sp_poly_as_bigint(den));
    }
    return sp_box_rational(sp_rational_new(num.v.i, den.v.i));
  }
  case PM_IMAGINARY_NODE: {
    /* 2i, 1.5i and 3ri: the number is the imaginary part, of its kind */
    sp_RbVal v = fx_eval(f, ((const pm_imaginary_node_t *)n)->numeric);
    return sp_poly_i(v);
  }
  case PM_FLOAT_NODE:
    return sp_box_float(((const pm_float_node_t *)n)->value);
  case PM_STRING_NODE: {
    sp_String **lit = &fx_side(n)->lit;
    if (*lit) return sp_box_obj(*lit, SP_BUILTIN_STRBUF);
    const pm_string_t *s = &((const pm_string_node_t *)n)->unescaped;
    if (fx_lit_binary(n)) {
      sp_RbVal v = fx_binary_literal(s);
      return fx_lit_frozen_p(n, PM_STRING_FLAGS_FROZEN) ? sp_poly_neg_chk(v) : v;
    }
    if (fx_lit_frozen_p(n, PM_STRING_FLAGS_FROZEN)) {
      const sp_RbVal v = fx_frozen_literal(pm_string_source(s), pm_string_length(s));
      if (fx_is_string(v)) *lit = (sp_String *)v.v.p;   /* (the table of the literals keeps it) */
      return v;
    }
    return fx_new_string(pm_string_source(s), pm_string_length(s));
  }
  case PM_INTERPOLATED_STRING_NODE: {
    const pm_node_list_t *parts = &((const pm_interpolated_string_node_t *)n)->parts;
    sp_RbVal v = fx_interpolate(f, parts);
    /* adjacent literals ("a" "b") and "a" "#{'b'}" are one frozen String of
       the joined text: prism sets the mark only when every part is a static
       string. A `#{}` of another kind, or the mark of a file that says
       `false`, leaves the literal mutable. */
    if (fx_lit_frozen_p(n, PM_INTERPOLATED_STRING_NODE_FLAGS_FROZEN) &&
        L.ctl == FX_CTL_NONE && fx_is_string(v)) {
      SP_GC_ROOT_RBVAL(v);
      const char *s = sp_rbval_string_bytes(v);
      return fx_frozen_literal((const uint8_t *)s, sp_str_byte_len(s));
    }
    return v;
  }
  /* a backtick literal is a call of the method ` of self with the command,
     frozen when it is a plain literal, as in CRuby: a method of the program
     by that name answers it, else Kernel's runs the command */
  case PM_X_STRING_NODE: {
    SP_GC_SAVE();
    const pm_string_t *s = &((const pm_x_string_node_t *)n)->unescaped;
    sp_RbVal cmd = fx_new_string(pm_string_source(s), pm_string_length(s));
    SP_GC_ROOT_RBVAL(cmd);
    cmd = fx_send(cmd, "freeze", 0, NULL);
    return fx_call_self(f, "`", 1, &cmd, NULL);
  }
  case PM_INTERPOLATED_X_STRING_NODE: {
    SP_GC_SAVE();
    sp_RbVal cmd = fx_interpolate(f, &((const pm_interpolated_x_string_node_t *)n)->parts);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    SP_GC_ROOT_RBVAL(cmd);
    return fx_call_self(f, "`", 1, &cmd, NULL);
  }
  case PM_INTERPOLATED_SYMBOL_NODE: {
    sp_RbVal s = fx_interpolate(f, &((const pm_interpolated_symbol_node_t *)n)->parts);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    return fx_send(s, "to_sym", 0, NULL);
  }
  case PM_TRUE_NODE: return sp_box_bool(1);
  case PM_FALSE_NODE: return sp_box_bool(0);
  case PM_NIL_NODE: return sp_box_nil();
  case PM_ARRAY_NODE:
    return fx_array(f, (const pm_array_node_t *)n);
  case PM_LOCAL_VARIABLE_READ_NODE: {
    const pm_local_variable_read_node_t *r = (const pm_local_variable_read_node_t *)n;
    return *fx_local_c(f, n, r->name, r->depth, 0);
  }
  case PM_IF_NODE: {
    const pm_if_node_t *i = (const pm_if_node_t *)n;
    sp_RbVal c = fx_eval(f, i->predicate);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (sp_poly_truthy(c)) return fx_eval_stmts(f, i->statements);
    return i->subsequent ? fx_eval(f, i->subsequent) : sp_box_nil();
  }
  case PM_UNLESS_NODE: {
    const pm_unless_node_t *u = (const pm_unless_node_t *)n;
    sp_RbVal c = fx_eval(f, u->predicate);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (!sp_poly_truthy(c)) return fx_eval_stmts(f, u->statements);
    return u->else_clause ? fx_eval(f, (const pm_node_t *)u->else_clause) : sp_box_nil();
  }
  case PM_ELSE_NODE:
    return fx_eval_stmts(f, ((const pm_else_node_t *)n)->statements);
  case PM_CASE_NODE:
    return fx_case(f, (const pm_case_node_t *)n);
  case PM_CASE_MATCH_NODE:
    return fx_case_match(f, (const pm_case_match_node_t *)n);
  case PM_DEFINED_NODE: {
    const char *k = fx_defined(f, ((const pm_defined_node_t *)n)->value);
    /* CRuby answers a frozen String */
    return fx_box_str_frozen(k);
  }
  case PM_MATCH_PREDICATE_NODE: {
    const pm_match_predicate_node_t *m = (const pm_match_predicate_node_t *)n;
    return fx_match(f, m->value, m->pattern, 0);
  }
  case PM_MATCH_REQUIRED_NODE: {
    const pm_match_required_node_t *m = (const pm_match_required_node_t *)n;
    return fx_match(f, m->value, m->pattern, 1);
  }
  case PM_WHILE_NODE: case PM_UNTIL_NODE:
    return fx_run_body(f, n, 2);
  case PM_FOR_NODE:
    return fx_for(f, (const pm_for_node_t *)n);
  case PM_REDO_NODE:
    L.ctl = FX_CTL_REDO;
    L.ctl_val = sp_box_nil();
    return sp_box_nil();
  case PM_RETURN_NODE:
    return fx_jump(f, FX_CTL_RETURN, ((const pm_return_node_t *)n)->arguments);
  case PM_BREAK_NODE:
    return fx_jump(f, FX_CTL_BREAK, ((const pm_break_node_t *)n)->arguments);
  case PM_NEXT_NODE:
    return fx_jump(f, FX_CTL_NEXT, ((const pm_next_node_t *)n)->arguments);
  case PM_DEF_NODE: {
    const pm_def_node_t *d = (const pm_def_node_t *)n;
    fx_define(f, d);
    return sp_box_sym(fx_sym(d->name));
  }
  case PM_ALIAS_METHOD_NODE: {
    const pm_alias_method_node_t *a = (const pm_alias_method_node_t *)n;
    if (!PM_NODE_TYPE_P(a->new_name, PM_SYMBOL_NODE) || !PM_NODE_TYPE_P(a->old_name, PM_SYMBOL_NODE))
      fx_unsupported(n, "alias of an interpolated name");
    sp_RbVal to = fx_eval(f, a->new_name), from = fx_eval(f, a->old_name);
    int sing = 0;
    FxClass *k = fx_eval_method_target(f, &sing);
    fx_alias(k, sing, (sp_sym)to.v.i, (sp_sym)from.v.i);
    return sp_box_nil();
  }
  /* alias $new $old: the names are one variable (fx_gvar_alias); a name
     of a back reference ($&) is a node of its own */
  case PM_ALIAS_GLOBAL_VARIABLE_NODE: {
    const pm_alias_global_variable_node_t *a = (const pm_alias_global_variable_node_t *)n;
    fx_gvar_alias(fx_sym(fx_gvar_node_name(a->new_name)), sp_sym_to_s(fx_sym(fx_gvar_node_name(a->old_name))));
    return sp_box_nil();
  }
  /* `# shareable_constant_value:` wraps each constant write */
  case PM_SHAREABLE_CONSTANT_NODE:
    return fx_const_write(f, ((const pm_shareable_constant_node_t *)n)->write, 1);
  case PM_UNDEF_NODE: {
    const pm_undef_node_t *u = (const pm_undef_node_t *)n;
    int sing = 0;
    FxClass *k = fx_eval_method_target(f, &sing);
    for (size_t i = 0; i < u->names.size; i++) {
      if (!PM_NODE_TYPE_P(u->names.nodes[i], PM_SYMBOL_NODE)) fx_unsupported(n, "undef of an interpolated name");
      sp_RbVal s = fx_eval(f, u->names.nodes[i]);
      fx_undef(k, sing, (sp_sym)s.v.i);
    }
    return sp_box_nil();
  }
  case PM_CALL_NODE:
    return fx_call(f, (const pm_call_node_t *)n);
  case PM_CALL_OPERATOR_WRITE_NODE:
    return fx_call_op_write(f, (const pm_call_operator_write_node_t *)n);
  case PM_MULTI_WRITE_NODE:
    return fx_multi_write(f, (const pm_multi_write_node_t *)n);
  case PM_SUPER_NODE: {
    const pm_super_node_t *s = (const pm_super_node_t *)n;
    return fx_super(f, n, s->arguments, 0, s->block);
  }
  case PM_FORWARDING_SUPER_NODE:
    return fx_super(f, n, NULL, 1, (const pm_node_t *)((const pm_forwarding_super_node_t *)n)->block);
  case PM_YIELD_NODE: {
    SP_GC_SAVE();
    const pm_arguments_node_t *args = ((const pm_yield_node_t *)n)->arguments;
    if (SP_UNLIKELY(!f->block)) {   /* (after the arguments ran) */
      FX_GATHER(g, sp_box_nil());
      if (args && !fx_gather(f, args, &g, NULL)) return sp_box_nil();
      sp_raise_cls("LocalJumpError", "no block given (yield)");
    }
    if (fx_yields_kw(args)) return fx_yield_kw(f, &args->arguments);
    if (fx_args_dynamic(args)) {
      FX_GATHER(g, sp_box_nil());
      if (!fx_gather(f, args, &g, NULL)) return sp_box_nil();
      fx_gather_box(&g);
      L.kwhash = g.kw;
      fx_flagged_kw = g.flagged;
      const sp_RbVal v = fx_yield(f->block, g.argc, g.v);
      L.kwhash = NULL;
      return v;
    }
    FX_ARGS(f, args, argc, argv, kw, ok);
    if (!ok) return sp_box_nil();
    L.kwhash = kw;
    fx_flagged_kw = NULL;
    sp_RbVal v = fx_yield(f->block, argc, argv);
    L.kwhash = NULL;
    return v;
  }
  case PM_LAMBDA_NODE: {
    FxBlock b = { .node = n, .home = f, .serial = f->serial, .fs = f->fs, .depth = f->depth, .re_home = sp_re_home(), .lambda = 1 };
    return fx_block_proc(&b);
  }
  case PM_IT_LOCAL_VARIABLE_READ_NODE:
    return *f->it;
  case PM_RANGE_NODE:
    return fx_range(f, (const pm_range_node_t *)n);
  case PM_HASH_NODE:
    return fx_hash_lit(f, &((const pm_hash_node_t *)n)->elements);
  case PM_KEYWORD_HASH_NODE:
    return fx_hash_lit(f, &((const pm_keyword_hash_node_t *)n)->elements);
  case PM_INDEX_OR_WRITE_NODE:
  case PM_INDEX_AND_WRITE_NODE:
    return fx_index_logic_write(f, n);
  case PM_CALL_OR_WRITE_NODE:
  case PM_CALL_AND_WRITE_NODE:
    return fx_call_logic_write(f, n);
  case PM_SELF_NODE:
    return f->self;
  case PM_CLASS_NODE: {
    const pm_class_node_t *c = (const pm_class_node_t *)n;
    return fx_class_def(f, n, c->constant_path, c->superclass, c->body, &c->locals, 0);
  }
  case PM_MODULE_NODE: {
    const pm_module_node_t *m = (const pm_module_node_t *)n;
    return fx_class_def(f, n, m->constant_path, NULL, m->body, &m->locals, 1);
  }
  case PM_SINGLETON_CLASS_NODE:
    return fx_singleton_class(f, (const pm_singleton_class_node_t *)n);
  case PM_CONSTANT_WRITE_NODE:
  case PM_CONSTANT_PATH_WRITE_NODE:
  case PM_CONSTANT_OPERATOR_WRITE_NODE:
  case PM_CONSTANT_OR_WRITE_NODE:
  case PM_CONSTANT_AND_WRITE_NODE:
  case PM_CONSTANT_PATH_OPERATOR_WRITE_NODE:
  case PM_CONSTANT_PATH_OR_WRITE_NODE:
  case PM_CONSTANT_PATH_AND_WRITE_NODE:
    return fx_const_write(f, n, 0);
  case PM_CLASS_VARIABLE_READ_NODE:
    return fx_cvar_get(fx_cvar_base(f), fx_sym(((const pm_class_variable_read_node_t *)n)->name));
  case PM_CLASS_VARIABLE_WRITE_NODE: {
    const pm_class_variable_write_node_t *w = (const pm_class_variable_write_node_t *)n;
    FxClass *c = fx_cvar_base(f);
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    fx_cvar_set(c, fx_sym(w->name), v);
    return v;
  }
  case PM_CLASS_VARIABLE_OPERATOR_WRITE_NODE: {
    const pm_class_variable_operator_write_node_t *w = (const pm_class_variable_operator_write_node_t *)n;
    FxClass *c = fx_cvar_base(f);
    sp_sym name = fx_sym(w->name);
    sp_RbVal cur = fx_cvar_get(c, name);
    SP_GC_ROOT_RBVAL(cur);
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    sp_RbVal nv = fx_op(cur, w->binary_operator, v);
    fx_cvar_set(c, name, nv);
    return nv;
  }
  case PM_CLASS_VARIABLE_OR_WRITE_NODE:
  case PM_CLASS_VARIABLE_AND_WRITE_NODE: {
    /* @@x ||= v reads an undefined @@x as nil, as CRuby does (defined?) */
    int is_or = PM_NODE_TYPE_P(n, PM_CLASS_VARIABLE_OR_WRITE_NODE);
    pm_constant_id_t id = is_or ? ((const pm_class_variable_or_write_node_t *)n)->name
                                : ((const pm_class_variable_and_write_node_t *)n)->name;
    const pm_node_t *value = is_or ? ((const pm_class_variable_or_write_node_t *)n)->value
                                   : ((const pm_class_variable_and_write_node_t *)n)->value;
    FxClass *c = fx_cvar_base(f);
    sp_sym name = fx_sym(id);
    FxConst *k = fx_cvar_find(c, name, NULL);
    if (!k && !is_or) fx_cvar_get(c, name);
    sp_RbVal cur = k ? k->value : sp_box_nil();
    if (sp_poly_truthy(cur) == is_or) return cur;
    sp_RbVal v = fx_eval(f, value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    fx_cvar_set(c, name, v);
    return v;
  }
  case PM_INSTANCE_VARIABLE_READ_NODE:
    return fx_ivar_get_c(f->self, fx_sym(((const pm_instance_variable_read_node_t *)n)->name), &fx_side(n)->ivar);
  case PM_INSTANCE_VARIABLE_OR_WRITE_NODE: {
    const pm_instance_variable_or_write_node_t *w = (const pm_instance_variable_or_write_node_t *)n;
    sp_sym name = fx_sym(w->name);
    FxIvarCache *ic = &fx_side(n)->ivar;
    sp_RbVal cur = fx_ivar_get_c(f->self, name, ic);
    if (sp_poly_truthy(cur)) return cur;
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    fx_ivar_set_c(f->self, name, v, ic);
    return v;
  }
  case PM_INSTANCE_VARIABLE_AND_WRITE_NODE: {
    const pm_instance_variable_and_write_node_t *w = (const pm_instance_variable_and_write_node_t *)n;
    sp_sym name = fx_sym(w->name);
    FxIvarCache *ic = &fx_side(n)->ivar;
    sp_RbVal cur = fx_ivar_get_c(f->self, name, ic);
    if (!sp_poly_truthy(cur)) return cur;
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    fx_ivar_set_c(f->self, name, v, ic);
    return v;
  }
  case PM_LOCAL_VARIABLE_OR_WRITE_NODE: {
    const pm_local_variable_or_write_node_t *w = (const pm_local_variable_or_write_node_t *)n;
    sp_RbVal cur = *fx_local(f, n, w->name, w->depth);
    if (sp_poly_truthy(cur)) return cur;
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    *fx_local(f, n, w->name, w->depth) = v;   /* after: the slots can move */
    return v;
  }
  case PM_LOCAL_VARIABLE_AND_WRITE_NODE: {
    const pm_local_variable_and_write_node_t *w = (const pm_local_variable_and_write_node_t *)n;
    sp_RbVal cur = *fx_local(f, n, w->name, w->depth);
    if (!sp_poly_truthy(cur)) return cur;
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    *fx_local(f, n, w->name, w->depth) = v;   /* after: the slots can move */
    return v;
  }
  case PM_BEGIN_NODE:
    return fx_begin(f, (const pm_begin_node_t *)n);
  case PM_RESCUE_MODIFIER_NODE:
    return fx_rescue_modifier(f, (const pm_rescue_modifier_node_t *)n);
  case PM_RETRY_NODE:
    L.ctl = FX_CTL_RETRY;
    L.ctl_val = sp_box_nil();
    return sp_box_nil();
  case PM_GLOBAL_VARIABLE_READ_NODE: {
    /* $!: the exception that a rescue handles; $~: the last match; an
       alias of either reads the same */
    const sp_sym s = fx_sym(((const pm_global_variable_read_node_t *)n)->name);
    const FxConst *kept = fx_gvar_kept(n, s);
    if (kept) {
      if (SP_UNLIKELY(kept->value.v.p == fx_lp.key)) fx_load_path_touch();
      return kept->value;
    }
    const char *g = fx_gvar_canon(sp_sym_to_s(s));
    if (!strcmp(g, "$~")) return fx_re_last();
    if (strcmp(g, "$!")) return fx_gvar_eval(f, n);
    /* nil while a kill unwinds the thread (sp_errinfo) */
    void *e = sp_errinfo();
    return e ? fx_exc_box((sp_Exception *)e) : sp_box_nil();
  }
  case PM_GLOBAL_VARIABLE_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_OR_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_AND_WRITE_NODE:
    return fx_gvar_eval(f, n);
  case PM_REGULAR_EXPRESSION_NODE:
  case PM_INTERPOLATED_REGULAR_EXPRESSION_NODE:
    return fx_re_literal(f, n);
  /* a regexp literal as a condition: a match with $_ */
  case PM_MATCH_LAST_LINE_NODE:
  case PM_INTERPOLATED_MATCH_LAST_LINE_NODE: {
    sp_RbVal re = fx_re_literal(f, n);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    SP_GC_ROOT_RBVAL(re);
    sp_RbVal line = fx_gvar_get("$_");
    return fx_send(re, "=~", 1, &line);
  }
  case PM_FLIP_FLOP_NODE:
    return fx_flip_flop(f, (const pm_flip_flop_node_t *)n);
  case PM_SOURCE_ENCODING_NODE:
    return sp_encoding_find(sp_box_str_fresh(fx_source_of(n)->encoding->name));
  case PM_SOURCE_FILE_NODE: {
    const pm_string_t *s = &((const pm_source_file_node_t *)n)->filepath;
    if (fx_lit_frozen_p(n, PM_STRING_FLAGS_FROZEN))
      return fx_frozen_literal(pm_string_source(s), pm_string_length(s));
    return fx_new_string(pm_string_source(s), pm_string_length(s));
  }
  case PM_SOURCE_LINE_NODE:
    return sp_box_int(fx_line(n));
  case PM_MATCH_WRITE_NODE:
    return fx_re_match_write(f, (const pm_match_write_node_t *)n);
  case PM_NUMBERED_REFERENCE_READ_NODE:
    return fx_re_nth((int)((const pm_numbered_reference_read_node_t *)n)->number);
  case PM_BACK_REFERENCE_READ_NODE:
    return fx_re_backref(sp_sym_to_s(fx_sym(((const pm_back_reference_read_node_t *)n)->name)));
  case PM_PRE_EXECUTION_NODE:
    /* BEGIN { }: it ran before the first statement (fx_run_begin_blocks) */
    return sp_box_nil();
  case PM_POST_EXECUTION_NODE:
    return fx_end_block(f, n);
  default:
    fx_unsupported(n, "node");
  }
}

/* Evaluates a node. The kinds that most runs meet are here, each the same
   as its case in fx_eval_slow, which takes every other kind. */
static SP_NOINLINE sp_RbVal fx_eval_local_write(FxFrame *f, const pm_node_t *n) {
  const pm_local_variable_write_node_t *w = (const pm_local_variable_write_node_t *)n;
  sp_RbVal v = fx_eval(f, w->value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  *fx_local_c(f, n, w->name, w->depth, 1) = v;
  return v;
}

static SP_NOINLINE sp_RbVal fx_eval_local_op_write(FxFrame *f, const pm_node_t *n) {
  const pm_local_variable_operator_write_node_t *w = (const pm_local_variable_operator_write_node_t *)n;
  /* x OP= v reads x before v runs, as CRuby does. The operand can make
     a Proc, which moves the slots: the write looks the slot up again. */
  sp_RbVal cur = *fx_local_c(f, n, w->name, w->depth, 0), v, r;
  if (cur.tag != SP_TAG_INT && cur.tag != SP_TAG_FLT) {
    SP_GC_ROOT_RBVAL(cur);
    v = fx_eval(f, w->value);
  } else {
    v = fx_eval_leaf(f, w->value);   /* a number needs no root */
  }
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (!fx_num_op(fx_op_of(&fx_side(n)->local_op, w->binary_operator), cur, v, &r)) r = fx_op(cur, w->binary_operator, v);
  return *fx_local_c(f, n, w->name, w->depth, 1) = r;
}

static SP_NOINLINE sp_RbVal fx_eval_if(FxFrame *f, const pm_if_node_t *i) {
  sp_RbVal c = fx_eval(f, i->predicate);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (sp_poly_truthy(c)) return fx_eval_stmts(f, i->statements);
  return i->subsequent ? fx_eval(f, i->subsequent) : sp_box_nil();
}

static SP_NOINLINE sp_RbVal fx_eval_local_miss(FxFrame *f, const pm_node_t *n) {
  const pm_local_variable_read_node_t *r = (const pm_local_variable_read_node_t *)n;
  return *fx_local_c(f, n, r->name, r->depth, 0);
}

static SP_NOINLINE sp_RbVal fx_eval_ivar(FxFrame *f, const pm_node_t *n) {
  return fx_ivar_get_c(f->self, fx_sym(((const pm_instance_variable_read_node_t *)n)->name), &fx_side(n)->ivar);
}

static SP_NOINLINE sp_RbVal fx_eval_and(FxFrame *f, const pm_and_node_t *a) {
  sp_RbVal l = fx_eval(f, a->left);
  if (L.ctl != FX_CTL_NONE || !sp_poly_truthy(l)) return l;
  return fx_eval(f, a->right);
}

static SP_NOINLINE sp_RbVal fx_eval_or(FxFrame *f, const pm_or_node_t *o) {
  sp_RbVal l = fx_eval(f, o->left);
  if (L.ctl != FX_CTL_NONE || sp_poly_truthy(l)) return l;
  return fx_eval(f, o->right);
}

static SP_NOINLINE sp_RbVal fx_eval_ivar_write(FxFrame *f, const pm_node_t *n) {
  const pm_instance_variable_write_node_t *w = (const pm_instance_variable_write_node_t *)n;
  sp_RbVal v = fx_eval_leaf(f, w->value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  fx_ivar_set_c(f->self, fx_sym(w->name), v, &fx_side(n)->ivar);
  return v;
}

static SP_NOINLINE sp_RbVal fx_eval_ivar_op_write(FxFrame *f, const pm_node_t *n) {
  const pm_instance_variable_operator_write_node_t *w = (const pm_instance_variable_operator_write_node_t *)n;
  sp_sym name = fx_sym(w->name);
  FxIvarCache *ic = &fx_side(n)->ivar;
  /* @x OP= v reads @x before v runs, as CRuby does */
  sp_RbVal cur = fx_ivar_get_c(f->self, name, ic), v, nv;
  if (cur.tag != SP_TAG_INT && cur.tag != SP_TAG_FLT) {
    SP_GC_ROOT_RBVAL(cur);
    v = fx_eval(f, w->value);
  } else {
    v = fx_eval_leaf(f, w->value);   /* a number needs no root */
  }
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (!fx_num_op(fx_op_of(&fx_side(n)->ivar_op, w->binary_operator), cur, v, &nv)) nv = fx_op(cur, w->binary_operator, v);
  /* a result of fx_op can be a new object */
  SP_GC_ROOT_RBVAL(nv);
  fx_ivar_set_c(f->self, name, nv, ic);
  return nv;
}

/* A Symbol of the source: the side record of the node keeps it. */
static SP_NOINLINE sp_RbVal fx_eval_symbol(const pm_node_t *n) {
  FxSide *side = fx_side(n);
  if (SP_UNLIKELY(!side->symbol)) {
    const pm_string_t *s = &((const pm_symbol_node_t *)n)->unescaped;
    side->symbol = (uint32_t)fx_sym_intern_n((const char *)pm_string_source(s), pm_string_length(s)) + 1;
  }
  return sp_box_sym((sp_sym)(side->symbol - 1));
}

/* The commonest nodes. Each case is a value at hand or a call in tail
   position, so that this function saves no registers: a case that needs
   more is a function of its own. */
static sp_RbVal fx_eval(FxFrame *f, const pm_node_t *n) {
  switch (PM_NODE_TYPE(n)) {
  case PM_CALL_NODE:
    return fx_call(f, (const pm_call_node_t *)n);
  case PM_LOCAL_VARIABLE_READ_NODE: {
    const sp_RbVal *p = fx_local_hit(f, n);
    if (SP_LIKELY(p != NULL)) return *p;
    return fx_eval_local_miss(f, n);
  }
  case PM_INTEGER_NODE: {
    const pm_integer_t *iv = &((const pm_integer_node_t *)n)->value;
    if (!iv->values) return sp_box_int(iv->negative ? -(sp_int)iv->value : (sp_int)iv->value);
    return fx_integer(iv);
  }
  case PM_STATEMENTS_NODE:
    return fx_eval_stmts(f, (const pm_statements_node_t *)n);
  case PM_PARENTHESES_NODE: {
    const pm_node_t *b = ((const pm_parentheses_node_t *)n)->body;
    return b ? fx_eval(f, b) : sp_box_nil();
  }
  case PM_FLOAT_NODE:
    return sp_box_float(((const pm_float_node_t *)n)->value);
  case PM_LOCAL_VARIABLE_WRITE_NODE:
    return fx_eval_local_write(f, n);
  case PM_LOCAL_VARIABLE_OPERATOR_WRITE_NODE:
    return fx_eval_local_op_write(f, n);
  case PM_SELF_NODE:
    return f->self;
  case PM_TRUE_NODE: return sp_box_bool(1);
  case PM_FALSE_NODE: return sp_box_bool(0);
  case PM_NIL_NODE: return sp_box_nil();
  case PM_INSTANCE_VARIABLE_READ_NODE:
    return fx_eval_ivar(f, n);
  case PM_IF_NODE:
    return fx_eval_if(f, (const pm_if_node_t *)n);
  case PM_AND_NODE:
    return fx_eval_and(f, (const pm_and_node_t *)n);
  case PM_OR_NODE:
    return fx_eval_or(f, (const pm_or_node_t *)n);
  case PM_INSTANCE_VARIABLE_WRITE_NODE:
    return fx_eval_ivar_write(f, n);
  case PM_INSTANCE_VARIABLE_OPERATOR_WRITE_NODE:
    return fx_eval_ivar_op_write(f, n);
  case PM_INDEX_OPERATOR_WRITE_NODE:
    return fx_index_op_write(f, (const pm_index_operator_write_node_t *)n);
  case PM_SYMBOL_NODE:
    return fx_eval_symbol(n);
  case PM_CONSTANT_READ_NODE:
    return fx_const_read_name(f, n);
  case PM_CONSTANT_PATH_NODE:
    return fx_const_read_path(f, n);
  default:
    return fx_eval_slow(f, n);
  }
}
