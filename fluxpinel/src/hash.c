/* hash.c -- Hash in the walker.

   A Hash that the walker makes is a spinel sp_PolyPolyHash (keys and
   values are sp_RbVal; the entries keep their insertion order). A Hash
   from the runtime can be a typed one (sp_StrIntHash, ...): the methods
   that read take a poly copy, []= and store write a pair of its kinds
   in place, and the other methods that change it stop as a gap.

   The Enumerable methods of a Hash are in iter.c, which yields [key,
   value] pairs. This file has the methods that are special to Hash, and
   the hooks that hash a user object as a key. */

#include "fluxpinel.h"

#define FX_IS(s) (!strcmp(name, (s)))

static sp_PolyPolyHash *fx_hash_mut(sp_RbVal r, const char *name) {
  if (r.cls_id != SP_BUILTIN_POLY_POLY_HASH) fx_gap(sp_sprintf("Hash#%s on a typed Hash", name));
  if (sp_gc_is_frozen(r.v.p)) sp_raise_frozen_hash_at(r.v.p, r.cls_id);
  return (sp_PolyPolyHash *)r.v.p;
}

static sp_RbVal fx_hash_box(sp_PolyPolyHash *h) {
  return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
}

/* The place of the key k in h, as the lookups of the runtime find it: a number below 0 for a key that h has not, and
   SP_PPH_ASK for one that the runtime has to compare (its hash or eql? can run code of the program). A String of the class
   itself is its bytes, whatever the program defines. */
static SP_NOINLINE sp_int fx_hash_str_slot(const sp_PolyPolyHash *h, const sp_String *k) {
  const uint32_t hs = sp_pph_hash32((sp_int)sp_str_hash(k->data));
  sp_int at = sp_pph_start(h, hs);
  for (sp_int p; (p = sp_pph_next(h, hs, &at)) >= 0;) {
    if (h->keys[p].tag != SP_TAG_OBJ || h->keys[p].cls_id != SP_BUILTIN_STRBUF) continue;
    const sp_String *s = (const sp_String *)h->keys[p].v.p;
    if (s == k) return p;
    if (s && s->len == k->len && !memcmp(s->data, k->data, (size_t)k->len) &&
        (s->binary == k->binary || !sp_str_cmp_bytes(s->data, k->data))) return p;
  }
  return -1;
}
static inline sp_int fx_hash_slot(const sp_PolyPolyHash *h, sp_RbVal k) {
  if (!h->len) return h->ident || k.tag != SP_TAG_OBJ || (k.cls_id == SP_BUILTIN_STRBUF && !fx_bsub_tail(k)) ? -1 : SP_PPH_ASK;
  if (h->ident) return SP_PPH_ASK;
  if (k.tag == SP_TAG_SYM || k.tag == SP_TAG_INT) return sp_pph_probe_imm(h, k);
  if (k.tag == SP_TAG_OBJ && k.cls_id == SP_BUILTIN_STRBUF && k.v.p && !fx_bsub_tail(k)) return fx_hash_str_slot(h, (const sp_String *)k.v.p);
  return SP_PPH_ASK;
}
/* h[k] of a Hash with the [] of the class. */
static inline sp_RbVal fx_hash_at(sp_PolyPolyHash *h, sp_RbVal k) {
  const sp_int i = fx_hash_slot(h, k);
  if (SP_LIKELY(i >= 0)) return h->vals[i];
  if (SP_UNLIKELY(i == SP_PPH_ASK)) return sp_PolyPolyHash_get(h, k);
  return h->dproc ? sp_PolyPolyHash_miss(h, k) : h->default_v;
}
static inline int fx_hash_try(sp_PolyPolyHash *h, sp_RbVal k, sp_RbVal *out) {
  const sp_int i = fx_hash_slot(h, k);
  if (SP_UNLIKELY(i == SP_PPH_ASK)) return sp_PolyPolyHash_try_get(h, k, out);
  if (i < 0) return 0;
  *out = h->vals[i];
  return 1;
}
static inline int fx_hash_has(sp_PolyPolyHash *h, sp_RbVal k) {
  const sp_int i = fx_hash_slot(h, k);
  return i == SP_PPH_ASK ? sp_PolyPolyHash_has_key(h, k) : i >= 0;
}
/* Whether k is found with no hash and no eql? of the program. Another key is looked for in the frame of the method that was
   called, which a backtrace of its hash names. */
static inline int fx_hash_plain_key(sp_RbVal k) {
  return (k.tag == SP_TAG_OBJ && k.cls_id == SP_BUILTIN_STRBUF && k.v.p && !fx_bsub_tail(k)) || k.tag == SP_TAG_SYM || k.tag == SP_TAG_INT ||
         k.tag == SP_TAG_NIL || k.tag == SP_TAG_BOOL || k.tag == SP_TAG_FLT;
}

/* Whether the place s of h still has the very key k, stored under the hash
   hs. (A key that the program changed can be in two entries.) */
static int fx_hash_in_slot(const sp_PolyPolyHash *h, sp_int s, sp_RbVal k, sp_int hs) {
  return sp_pph_live(h, s) && h->hs[s] == (uint32_t)hs && h->keys[s].tag == k.tag && h->keys[s].v.i == k.v.i;
}

/* The default proc of Hash.new { |h, k| }: it calls the FxProc in self. */
static sp_RbVal fx_hash_dproc(sp_PolyPolyHash *h, sp_RbVal k, void *self) {
  sp_RbVal argv[2] = { fx_hash_box(h), k };
  SP_GC_ROOT_RBVAL(argv[0]);
  SP_GC_ROOT_RBVAL(argv[1]);
  return fx_yield(&((FxProc *)self)->b, 2, argv);
}

/* A copy of the Hash h with the same default. */
static sp_PolyPolyHash *fx_hash_dup(sp_PolyPolyHash *h) {
  return sp_PolyPolyHash_dup(h);   /* the entries as stored: no hash of a key is computed again */
}

/* The ruby2_keywords flag of a Hash: an ivar under a name that instance_variables
   does not list (sp_bivar_marker_p), whose value is the address of the Hash,
   so a copy (dup, merge) that copies the ivar is not flagged. */
static sp_sym fx_r2k_sym(void) {
  static sp_sym s;
  if (!s) s = sp_sym_intern("@\001ruby2_keywords");
  return s;
}

static int fx_r2k_flagged(sp_RbVal v) {
  return fx_r2k_used && fx_is_hash(v) && sp_bivar_defined(v, fx_r2k_sym()) &&
         sp_bivar_get(v, fx_r2k_sym()).v.i == (sp_int)(intptr_t)v.v.p;
}

/* The Hash v, flagged. */
static sp_RbVal fx_r2k_flag(sp_RbVal v) {
  fx_r2k_used = 1;
  SP_GC_ROOT_RBVAL(v);
  sp_bivar_set(v, fx_r2k_sym(), sp_box_int((sp_int)(intptr_t)v.v.p));
  return v;
}

/* A plain copy of h with the flag (the keywords of a call). */
static sp_RbVal fx_r2k_flag_copy(sp_PolyPolyHash *h) {
  sp_PolyPolyHash *o = fx_hash_dup(h);
  SP_GC_ROOT(o);
  return fx_r2k_flag(fx_hash_box(o));
}

/* Hash.new, Hash.new(default) and Hash.new { |h, k| }. */
static int fx_hash_class(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out) {
  FxClass *k = fx_class_value(r);
  if (!k || strcmp(k->name, "Hash")) return 0;
  if (FX_IS("try_convert")) return fx_try_convert_call(argc, argv, "to_hash", "Hash", fx_is_hash, out);
  /* Hash[h], Hash[[[k, v], ...]] and Hash[k, v, ...]: the entries, with no
     default */
  if (FX_IS("[]") && !blk) {
    sp_PolyPolyHash *h = sp_PolyPolyHash_new();
    SP_GC_ROOT(h);
    /* one argument by its to_hash, or by its to_ary */
    sp_RbVal from = argc == 1 ? fx_try_convert_by(argv[0], "to_hash", "Hash", fx_is_hash) : sp_box_nil();
    if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    if (argc == 1 && from.tag == SP_TAG_NIL) from = fx_try_convert_by(argv[0], "to_ary", "Array", fx_is_array);
    if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    SP_GC_ROOT_RBVAL(from);
    if (fx_is_hash(from)) {
      sp_PolyPolyHash *o = sp_poly_as_poly_poly_hash(from);
      SP_GC_ROOT(o);
      for (sp_int i = 0; i < SP_HLEN(o); i++) sp_PolyPolyHash_set(h, o->keys[i], o->vals[i]);
    } else if (fx_is_array(from)) {
      for (sp_int i = 0; i < sp_poly_length(from); i++) {
        sp_RbVal given = sp_poly_arr_get(from, i), pair = fx_try_convert_by(given, "to_ary", "Array", fx_is_array);
        if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
        SP_GC_ROOT_RBVAL(pair);
        if (pair.tag == SP_TAG_NIL)
          sp_raise_cls("ArgumentError", sp_sprintf("wrong element type %s at %lld (expected array)",
                                                   given.tag == SP_TAG_NIL || given.tag == SP_TAG_BOOL ? sp_poly_inspect(given) : sp_poly_class_name(given), (long long)i));
        sp_int pn = sp_poly_length(pair);
        if (pn < 1 || pn > 2)
          sp_raise_cls("ArgumentError", sp_sprintf("invalid number of elements (%lld for 1..2)", (long long)pn));
        sp_PolyPolyHash_set(h, sp_poly_arr_get(pair, 0), pn == 2 ? sp_poly_arr_get(pair, 1) : sp_box_nil());
      }
    } else {
      if (argc % 2) sp_raise_cls("ArgumentError", "odd number of arguments for Hash");
      for (int i = 0; i < argc; i += 2) sp_PolyPolyHash_set(h, argv[i], argv[i + 1]);
    }
    *out = fx_hash_box(h);
    return 1;
  }
  /* ruby2_keywords_hash(h) is a copy of h with the flag, and
     ruby2_keywords_hash?(h) reads it */
  if (FX_IS("ruby2_keywords_hash") || FX_IS("ruby2_keywords_hash?")) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    sp_PolyPolyHash *h = fx_is_hash(argv[0]) ? sp_poly_as_poly_poly_hash(argv[0]) : NULL;
    if (!h) sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Hash)", fx_conv_name(argv[0])));
    *out = FX_IS("ruby2_keywords_hash?") ? sp_box_bool(fx_r2k_flagged(argv[0])) : fx_r2k_flag(fx_bsub_tail(argv[0]) ? fx_bsub_copy(argv[0], 0) : sp_poly_dup(argv[0], 0));
    return 1;
  }
  if (!FX_IS("new")) return 0;
  /* Hash.new(capacity: n) sizes the table; the size is not visible */
  if (argc >= 1 && fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash) argc--;
  if (argc > 1) return 0;
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  sp_gc_wb(h);
  if (argc == 1) h->default_v = argv[0];
  if (blk) {
    if (argc) sp_raise_cls("ArgumentError", "wrong number of arguments (given 1, expected 0)");
    sp_RbVal p = fx_block_proc(blk);
    /* h can be old after the allocation of p */
    sp_gc_wb(h);
    h->dproc = fx_hash_dproc;
    h->dproc_self = p.v.p;
  }
  *out = fx_hash_box(h);
  return 1;
}

/* The Hash that the argument v of merge stands for: v itself, or the Hash
   that to_hash of an object, a class or a module of the program returns, its method or one that
   method_missing answers. NULL when v has no
   to_hash, or when the to_hash leaves a control flow pending (L.ctl), which
   the caller then lets go; TypeError when to_hash returns another class.
   to_hash is found as a call finds it, so an Array subclass or a singleton
   method has one, and a private one counts. */
static sp_PolyPolyHash *fx_hash_arg(sp_RbVal v) {
  sp_PolyPolyHash *x = sp_poly_as_poly_poly_hash(v);
  SP_GC_ROOT_RBVAL(v);
  /* a respond_to? of the program that says no to to_hash: no conversion */
  int conv = !x && (v.tag == SP_TAG_OBJ || v.tag == SP_TAG_CLASS);   /* a class or a module converts too */
  FxMethod *rt = conv ? fx_find_hook(v, "respond_to?") : NULL;
  if (rt) {
    sp_RbVal args[2] = { sp_box_sym(sp_sym_intern("to_hash")), sp_box_bool(1) };
    sp_RbVal yes = fx_invoke(rt, v, fx_respond_to_two_args(rt) ? 2 : 1, args);
    if (L.ctl != FX_CTL_NONE || !sp_poly_truthy(yes)) return NULL;
  }
  FxMethod *m = conv ? fx_find_hook(v, "to_hash") : NULL;
  sp_RbVal c;
  if (m) {
    c = fx_invoke(m, v, 0, NULL);
    if (L.ctl != FX_CTL_NONE) return NULL;
  } else if (!conv || !fx_check_missing(v, "to_hash", 0, NULL, rt != NULL, &c)) {
    return x;
  } else if (L.ctl != FX_CTL_NONE) {
    return NULL;
  }
  x = sp_poly_as_poly_poly_hash(c);
  if (!x)
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Hash (%s#to_hash gives %s)", sp_poly_class_name(v),
                                         sp_poly_class_name(v), sp_poly_class_name(c)));
  return x;
}

/* Hash#compact! of a Hash of the runtime: the pairs with a value move
   down to the places of the others. No hash method of a key runs. */
static void fx_hash_compact_in_place(sp_PolyPolyHash *h) {
  const sp_int n = SP_HLEN(h);
  sp_int w = 0;
  sp_gc_wb(h);
  for (sp_int i = 0; i < n; i++) {
    if (h->vals[i].tag == SP_TAG_NIL) continue;
    h->keys[w] = h->keys[i];
    h->vals[w] = h->vals[i];
    h->hs[w++] = h->hs[i];
  }
  if (w < n) sp_PolyPolyHash_keep_first(h, w);
}

/* A Hash that is being walked loses the pairs one by one, which moves the
   places of its walks. */
static void fx_hash_compact(sp_PolyPolyHash *h) {
  if (!sp_hash_iter_active(h)) { fx_hash_compact_in_place(h); return; }
  sp_PolyArray *ks = sp_PolyArray_new();
  SP_GC_ROOT(ks);
  for (sp_int i = 0; i < SP_HLEN(h); i++)
    if (h->vals[i].tag == SP_TAG_NIL) sp_PolyArray_push(ks, h->keys[i]);
  for (sp_int i = 0; i < ks->len; i++) sp_PolyPolyHash_delete(h, ks->data[i]);
}

static sp_bool fx_hash_eql(sp_RbVal a, sp_RbVal b);
/* x.eql?(y) for a value of Hash#eql?: a program's eql? of x's class (a subclass of Array or Hash, a Struct, an
   object) where it has one, as rb_eql calls it; a plain Array or Hash element by element with this, so a nested
   subclass's eql? still answers; anything else by the runtime's eql?. */
static sp_bool fx_value_eql(sp_RbVal x, sp_RbVal y) {
  if (x.tag == SP_TAG_OBJ && y.tag == SP_TAG_OBJ && x.v.p && x.v.p == y.v.p) return TRUE;
  SP_GC_ROOT_RBVAL(x);
  SP_GC_ROOT_RBVAL(y);
  if (x.tag == SP_TAG_OBJ && x.v.p) {
    sp_sym eq = sp_sym_intern("eql?");
    const FxClass *xk = fx_lookup_class(x);
    /* (a class that undefines eql? sends it too: NoMethodError, or its method_missing) */
    if (fx_find_method(xk, eq) || fx_undef_in(xk, eq, 0)) return sp_poly_truthy(fx_send(x, "eql?", 1, &y)) ? TRUE : FALSE;
  }
  int ax = x.tag == SP_TAG_OBJ && x.v.p && sp_poly_is_array_kind(x.cls_id);
  int ay = y.tag == SP_TAG_OBJ && y.v.p && sp_poly_is_array_kind(y.cls_id);
  if (ax && ay) {
    sp_int n = sp_poly_length(x);
    if (n != sp_poly_length(y)) return FALSE;
    if (sp_poly_recur_seen(SP_POLY_RECUR_EQ, x.v.p, y.v.p)) return TRUE;
    int mark = sp_poly_recur_push(SP_POLY_RECUR_EQ, x.v.p, y.v.p);
    sp_bool same = TRUE;
    for (sp_int i = 0; same && i < sp_poly_length(x); i++) {
      if (i >= sp_poly_length(y)) { same = FALSE; break; }
      same = fx_value_eql(sp_poly_arr_get(x, i), sp_poly_arr_get(y, i));
    }
    sp_poly_recur_pop(mark);
    return same;
  }
  if (fx_is_hash(x) && fx_is_hash(y)) return fx_hash_eql(x, y);
  return sp_poly_rb_eql(x, y);
}
/* Hash#eql?: the same keys, and each value eql? to the other's for its key */
static sp_bool fx_hash_eql(sp_RbVal a, sp_RbVal b) {
  if (a.v.p == b.v.p) return TRUE;
  SP_GC_ROOT_RBVAL(a);
  SP_GC_ROOT_RBVAL(b);
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(a);
  if (!h) return FALSE;
  SP_GC_ROOT(h);
  sp_PolyPolyHash *o = sp_poly_as_poly_poly_hash(b);
  if (!o) return FALSE;
  SP_GC_ROOT(o);
  if (h->len != o->len) return FALSE;
  if (h->len == 0) return TRUE;
  if (h->ident != o->ident) return FALSE;
  if (sp_poly_recur_seen(SP_POLY_RECUR_EQ, a.v.p, b.v.p)) return TRUE;
  int mark = sp_poly_recur_push(SP_POLY_RECUR_EQ, a.v.p, b.v.p);
  sp_RbVal hb = sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
  sp_RbVal ob = sp_box_obj(o, SP_BUILTIN_POLY_POLY_HASH);
  sp_hash_cursor cur = {0};
  SP_GC_ROOT(cur.hashes);
  sp_PolyArray *ks = sp_hash_snapshot_begin(hb, &cur);
  SP_GC_ROOT(ks);
  sp_bool same = TRUE;
  sp_RbVal rk = sp_box_nil(), rv = sp_box_nil();
  SP_GC_ROOT_RBVAL(rk);
  SP_GC_ROOT_RBVAL(rv);
  for (sp_int i = 0; same && ks && i < ks->len; i++) {
    rk = ks->data[i];
    if (!sp_hash_snapshot_value(hb, &cur, rk, &rv)) continue;
    sp_bool found = FALSE;
    sp_RbVal ov = sp_poly_hash_probe(ob, rk, &found);
    same = found && fx_value_eql(rv, ov);
  }
  sp_poly_recur_pop(mark);
  return same;
}

/* Hash#to_proc: lambda { |k| self[k] }. */
typedef struct {
  sp_RbVal hash;
} FxHashProc;

static void fx_hash_proc_scan(void *p) {
  sp_mark_rbval(((FxHashProc *)p)->hash);
}

/* transform_values, select and reject with a block (how: 't', 's', 'r'). As in CRuby, they walk a copy of the entries, which
   keeps compare_by_identity and drops the default, and the copy is the answer: no hash of a key is computed again. */
static int fx_hash_sift(sp_PolyPolyHash *h, int how, const FxBlock *blk, sp_RbVal *out) {
  sp_PolyPolyHash *o = fx_hash_dup(h);
  SP_GC_ROOT(o);
  o->dproc = NULL;
  o->dproc_self = NULL;
  o->default_v = sp_box_nil();
  sp_int w = 0;   /* (the pairs that stay move down to the first places) */
  FX_LOOP(lp);
  const sp_int n = SP_HLEN(o);
  for (sp_int i = 0; i < n; i++) {
    const sp_RbVal y = how == 't' ? fx_ly1(&lp, blk, o->vals[i]) : fx_ly2(&lp, blk, o->keys[i], o->vals[i]);
    if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    if (how == 't') {
      sp_gc_wb(o);
      o->vals[i] = y;
    } else if (sp_poly_truthy(y) == (how == 's')) {
      if (w != i) {
        sp_gc_wb(o);
        o->keys[w] = o->keys[i];
        o->vals[w] = o->vals[i];
        o->hs[w] = o->hs[i];
      }
      w++;
    }
  }
  if (how != 't' && w < n) {
    sp_PolyPolyHash_keep_first(o, w);
    if (w * 2 < n) o = fx_hash_dup(o);   /* (a table of the size of what is left) */
  }
  *out = fx_hash_box(o);
  return 1;
}

/* transform_keys with a block alone */
static int fx_hash_rekey(sp_PolyPolyHash *h, const FxBlock *blk, sp_RbVal *out) {
  sp_PolyPolyHash *o = sp_PolyPolyHash_new();
  SP_GC_ROOT(o);
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  FX_LOOP(lp);
  FX_HASH_WALK(mark, h);
  for (sp_int s; (s = fx_hash_step(h, mark)) >= 0;) {
    v = h->vals[s];
    const sp_RbVal y = fx_ly1(&lp, blk, h->keys[s]);
    if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    sp_PolyPolyHash_set(o, y, v);
  }
  *out = fx_hash_box(o);
  return 1;
}

/* The builtin [], as CRuby's Hash#to_proc calls it: a subclass's own [] is not sent. */
static int fx_hash_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static sp_RbVal fx_hash_proc_step(void *ctx, int argc, sp_RbVal *argv) {
  if (argc != 1) fx_arity_error(argc, 1, 0, 0);
  sp_RbVal v = sp_box_nil();
  fx_hash_core(((FxHashProc *)ctx)->hash, "[]", 1, argv, NULL, &v);
  return v;
}

/* The methods of a Hash. Answers 1 and sets *out when it handles the call. */
static int fx_hash_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                          sp_RbVal *out) {
  if (r.tag == SP_TAG_CLASS) return fx_hash_class(r, name, argc, argv, blk, out);
  if (!fx_is_hash(r)) return 0;
  SP_GC_ROOT_RBVAL(r);
  if (FX_IS("rehash")) {
    if (argc != 0) fx_arity_error(argc, 0, 0, 0);
    if (r.cls_id == SP_BUILTIN_POLY_POLY_HASH) sp_PolyPolyHash_rehash((sp_PolyPolyHash *)r.v.p);
    else if (sp_gc_is_frozen(r.v.p)) sp_raise_frozen_hash_at(r.v.p, r.cls_id);
    *out = r;
    return 1;
  }
  if (FX_IS("to_proc")) {
    if (argc != 0) fx_arity_error(argc, 0, 0, 0);
    FxHashProc *hp = (FxHashProc *)sp_gc_alloc(sizeof *hp, NULL, fx_hash_proc_scan);
    hp->hash = r;
    SP_GC_ROOT(hp);
    FxBlock b = { .lambda = 1, .cfn = fx_hash_proc_step, .ctx = hp };
    *out = fx_block_proc(&b);
    return 1;
  }
  /* A store comes ahead of the poly copy below: it writes the receiver in
     place, and a copy for each store would take the time of all the
     entries. */
  if (argc == 2 && (FX_IS("[]=") || FX_IS("store"))) {
    /* A Hash of the runtime whose keys are Strings or Symbols (the tree
       of JSON.parse, which the Ruby side of the json package writes back
       into) takes a key of its kind in place. */
    if (r.cls_id == SP_BUILTIN_STR_POLY_HASH && fx_is_string(argv[0])) {
      if (sp_gc_is_frozen(r.v.p)) sp_raise_frozen_hash_at(r.v.p, r.cls_id);
      sp_StrPolyHash_set((sp_StrPolyHash *)r.v.p, sp_str_dup(sp_String_cstr((sp_String *)argv[0].v.p)), argv[1]);
      *out = argv[1];
      return 1;
    }
    if (r.cls_id == SP_BUILTIN_SYM_POLY_HASH && argv[0].tag == SP_TAG_SYM) {
      if (sp_gc_is_frozen(r.v.p)) sp_raise_frozen_hash_at(r.v.p, r.cls_id);
      sp_SymPolyHash_set((sp_SymPolyHash *)r.v.p, (sp_sym)argv[0].v.i, argv[1]);
      *out = argv[1];
      return 1;
    }
    /* Each other typed Hash of the runtime takes a pair of its kinds in
       place, as the AOT code stores into a boxed Hash. A pair of another
       kind raises TypeError there. */
    if (r.cls_id != SP_BUILTIN_POLY_POLY_HASH) {
      sp_poly_set_poly(r, argv[0], argv[1]);
      *out = argv[1];
      return 1;
    }
    sp_PolyPolyHash_set(fx_hash_mut(r, name), argv[0], argv[1]);
    *out = argv[1];
    return 1;
  }
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(r);
  SP_GC_ROOT(h);
  sp_RbVal v = sp_box_nil(), y = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  SP_GC_ROOT_RBVAL(y);
  if (argc == 1 && FX_IS("[]")) {
    /* a missing key of a subclass of Hash with a default of its own */
    if (fx_bsub_tail(r)) {
      const FxMethod *d = fx_find_method(fx_lookup_class(r), sp_sym_intern("default"));
      if (d && d->owner != L.object) {
        if (!sp_PolyPolyHash_try_get(h, argv[0], out)) *out = fx_invoke_b(d, r, 1, argv, NULL);
        return 1;
      }
    }
    *out = sp_PolyPolyHash_get(h, argv[0]);
    return 1;
  }
  /* default(key): the answer of the default proc for the key, with no
     store of its own; the default value when there is no proc */
  if (argc == 1 && FX_IS("default")) {
    *out = h->dproc ? h->dproc(h, argv[0], h->dproc_self) : h->default_v;
    return 1;
  }
  if (argc == 1 && (FX_IS("key?") || FX_IS("has_key?") || FX_IS("include?") || FX_IS("member?"))) {
    *out = sp_box_bool(sp_PolyPolyHash_has_key(h, argv[0]));
    return 1;
  }
  if (argc == 1 && (FX_IS("value?") || FX_IS("has_value?"))) {
    *out = sp_box_bool(sp_PolyPolyHash_has_value(h, argv[0]));
    return 1;
  }
  if ((argc == 1 || argc == 2) && FX_IS("fetch")) {
    if (fx_hash_try(h, argv[0], out)) return 1;
    if (blk) { *out = fx_y1(blk, argv[0]); return 1; }
    if (argc == 2) { *out = argv[1]; return 1; }
    fx_key_missing(r, argv[0]);
  }
  /* fetch_values: fetch of each key; the block gets a missing key */
  if (FX_IS("fetch_values")) {
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (int i = 0; i < argc; i++) {
      /* the live receiver: a block may change it */
      sp_bool found = 0;
      y = sp_poly_hash_probe(r, argv[i], &found);
      if (found) sp_PolyArray_push(a, y);
      else if (blk) {
        y = fx_y1(blk, argv[i]);
        if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
        sp_PolyArray_push(a, y);
      } else {
        fx_key_missing(r, argv[i]);
      }
    }
    *out = sp_box_poly_array(a);
    return 1;
  }
  /* compact!: nil when no value was nil. The table is rebuilt once, in
     time in proportion to its size: the pairs with a value keep their
     order and their stored hash, so no hash method of a key runs. A typed
     Hash of a kind with no nil value deletes through the runtime. */
  if (FX_IS("compact!")) {
    if (argc != 0) fx_arity_error(argc, 0, 0, 0);
    if (sp_gc_is_frozen(r.v.p)) sp_raise_frozen_hash_at(r.v.p, r.cls_id);
    sp_int n = SP_HLEN(h), kept = 0;
    for (sp_int i = 0; i < n; i++) kept += h->vals[i].tag != SP_TAG_NIL;
    if (kept == n) { *out = sp_box_nil(); return 1; }
    if (r.cls_id == SP_BUILTIN_POLY_POLY_HASH) {
      fx_hash_compact((sp_PolyPolyHash *)r.v.p);
      *out = r;
      return 1;
    }
    sp_PolyArray *ks = sp_PolyArray_new();
    SP_GC_ROOT(ks);
    sp_PolyArray *vs = sp_PolyArray_new();
    SP_GC_ROOT(vs);
    for (sp_int i = 0; i < n; i++) {
      if (h->vals[i].tag == SP_TAG_NIL) continue;
      sp_PolyArray_push(ks, h->keys[i]);
      sp_PolyArray_push(vs, h->vals[i]);
    }
    /* the keys of these kinds hash with no method of the program */
    if (r.cls_id == SP_BUILTIN_STR_POLY_HASH || r.cls_id == SP_BUILTIN_SYM_POLY_HASH ||
        r.cls_id == SP_BUILTIN_STR_INT_HASH || r.cls_id == SP_BUILTIN_INT_INT_HASH) {
      sp_poly_clear(r);
      for (sp_int i = 0; i < ks->len; i++) {
        sp_RbVal k = ks->data[i], v = vs->data[i];
        switch (r.cls_id) {
          case SP_BUILTIN_STR_POLY_HASH:
            sp_StrPolyHash_set((sp_StrPolyHash *)r.v.p, sp_str_dup(sp_String_cstr((sp_String *)k.v.p)), v);
            break;
          case SP_BUILTIN_SYM_POLY_HASH: sp_SymPolyHash_set((sp_SymPolyHash *)r.v.p, (sp_sym)k.v.i, v); break;
          case SP_BUILTIN_STR_INT_HASH:
            sp_StrIntHash_set((sp_StrIntHash *)r.v.p, sp_str_dup(sp_String_cstr((sp_String *)k.v.p)), v.v.i);
            break;
          default: sp_IntIntHash_set((sp_IntIntHash *)r.v.p, k.v.i, v.v.i); break;
        }
      }
    } else {
      for (sp_int i = 0; i < n; i++)
        if (h->vals[i].tag == SP_TAG_NIL) sp_poly_delete_key(r, h->keys[i]);
    }
    *out = r;
    return 1;
  }
  if (argc == 1 && FX_IS("delete")) {
    sp_PolyPolyHash *m = fx_hash_mut(r, name);
    const sp_int n = m->len;
    *out = sp_PolyPolyHash_delete_value(m, argv[0]);
    if (m->len == n) *out = blk ? fx_y1(blk, argv[0]) : sp_box_nil();
    return 1;
  }
  if (argc == 1 && FX_IS("key")) {
    for (sp_int i = 0; i < SP_HLEN(h); i++) {
      sp_RbVal key = h->keys[i];
      SP_GC_ROOT_RBVAL(key);
      if (sp_poly_truthy(sp_poly_eq_value(h->vals[i], argv[0], 0))) {
        *out = key;
        return 1;
      }
    }
    *out = sp_box_nil();
    return 1;
  }
  if (argc == 0 && !blk) {
    if (FX_IS("size") || FX_IS("length") || FX_IS("count")) { *out = sp_box_int(h->len); return 1; }
    if (FX_IS("empty?")) { *out = sp_box_bool(h->len == 0); return 1; }
    if (FX_IS("keys") || FX_IS("values")) {
      sp_PolyArray *a = sp_PolyArray_new();
      SP_GC_ROOT(a);
      for (sp_int i = 0; i < SP_HLEN(h); i++) sp_PolyArray_push(a, name[0] == 'k' ? h->keys[i] : h->vals[i]);
      *out = sp_box_poly_array(a);
      return 1;
    }
    if (FX_IS("to_a") || FX_IS("entries")) { *out = sp_box_poly_array(fx_seq_array(r)); return 1; }
    /* compare_by_identity: the runtime finds the keys by equal? from then on */
    if (FX_IS("compare_by_identity")) {
      sp_PolyPolyHash_compare_by_identity(fx_hash_mut(r, name));
      *out = r;
      return 1;
    }
    if (FX_IS("default")) { *out = h->default_v; return 1; }
    if (FX_IS("default_proc")) { *out = h->dproc_self ? sp_box_obj(h->dproc_self, SP_BUILTIN_PROC) : sp_box_nil(); return 1; }
    /* shift: the first pair, taken out; nil when empty */
    if (FX_IS("shift")) {
      fx_hash_mut(r, name);
      *out = sp_poly_hash_shift(r);
      return 1;
    }
    /* flatten: the pairs, one level */
    if (FX_IS("flatten")) { *out = sp_box_poly_array(sp_poly_flatten_d(sp_box_poly_array(fx_seq_array(r)), 1, 1)); return 1; }
    if (FX_IS("invert")) {
      sp_PolyPolyHash *o = sp_PolyPolyHash_new();
      SP_GC_ROOT(o);
      for (sp_int i = 0; i < SP_HLEN(h); i++) sp_PolyPolyHash_set(o, h->vals[i], h->keys[i]);
      *out = fx_hash_box(o);
      return 1;
    }
    if (FX_IS("compact")) {
      /* a copy keeps the default and the default proc */
      sp_PolyPolyHash *o = fx_hash_dup(h);
      SP_GC_ROOT(o);
      for (sp_int i = 0; i < SP_HLEN(h); i++)
        if (h->vals[i].tag == SP_TAG_NIL) sp_PolyPolyHash_delete(o, h->keys[i]);
      *out = fx_hash_box(o);
      return 1;
    }
    if (FX_IS("first")) {
      *out = h->len ? fx_pair(h->keys[SP_HHEAD(h)], h->vals[SP_HHEAD(h)]) : sp_box_nil();
      return 1;
    }
    if (FX_IS("sort") || FX_IS("min") || FX_IS("max") || FX_IS("minmax")) {
      sp_RbVal s = fx_sorted(fx_seq_array(r), NULL, NULL);
      SP_GC_ROOT_RBVAL(s);
      sp_int n = sp_poly_length(s);
      if (FX_IS("minmax")) {
        *out = fx_pair(n ? sp_poly_arr_get(s, 0) : sp_box_nil(), n ? sp_poly_arr_get(s, n - 1) : sp_box_nil());
        return 1;
      }
      *out = name[0] == 's' ? s : n == 0 ? sp_box_nil() : sp_poly_arr_get(s, name[1] == 'i' ? 0 : n - 1);
      return 1;
    }
  }
  /* methods of Enumerable with a count or a start value, and uniq: the
     Array of the pairs takes them */
  int first = FX_IS("first");
  if (first && argc > 1)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0..1)", argc));
  if (!argc && (FX_IS("take") || FX_IS("drop")))
    sp_raise_cls("ArgumentError", "wrong number of arguments (given 0, expected 1)");
  if (!blk && (FX_IS("take") || FX_IS("drop") || (argc == 0 && FX_IS("uniq")) ||
               (argc == 1 && (first || FX_IS("min") || FX_IS("max") || FX_IS("sum"))))) {
    sp_RbVal a = sp_box_poly_array(fx_seq_array(r));
    SP_GC_ROOT_RBVAL(a);
    /* (Enumerable#first is worded as take, Array#first is not) */
    *out = fx_send(a, first ? "take" : name, argc, argv);
    return 1;
  }
  if (argc == 1 && !blk && FX_IS("default=")) {
    sp_PolyPolyHash *m = fx_hash_mut(r, name);
    sp_gc_wb(m);
    m->dproc = NULL;
    m->dproc_self = NULL;
    m->default_v = argv[0];
    *out = argv[0];
    return 1;
  }
  /* default_proc=: a Proc, or nil for none; the default value goes */
  if (argc == 1 && !blk && FX_IS("default_proc=")) {
    sp_RbVal p = fx_proc_in(argv[0]);
    SP_GC_ROOT_RBVAL(p);
    if (p.tag != SP_TAG_NIL && !fx_is_proc(p))
      sp_raise_cls("TypeError", sp_sprintf("wrong default_proc type %s (expected Proc)", sp_poly_class_name(p)));
    sp_PolyPolyHash *m = fx_hash_mut(r, name);
    sp_gc_wb(m);
    m->dproc = p.tag == SP_TAG_NIL ? NULL : fx_hash_dproc;
    m->dproc_self = p.tag == SP_TAG_NIL ? NULL : p.v.p;
    m->default_v = sp_box_nil();
    *out = p;
    return 1;
  }
  /* replace(other): the entries of other, and its default */
  if (argc == 1 && !blk && (FX_IS("replace") || FX_IS("initialize_copy"))) {
    fx_hash_mut(r, name);
    sp_PolyPolyHash *x = fx_hash_arg(argv[0]);
    if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    if (!x)
      sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Hash", fx_conv_name(argv[0])));
    *out = sp_poly_hash_replace(r, fx_is_hash(argv[0]) ? argv[0] : fx_hash_box(x), 0);
    return 1;
  }
  /* flatten(depth): the pairs, depth levels deep */
  if (argc == 1 && !blk && FX_IS("flatten")) {
    sp_int d = sp_poly_arg_int_chk(argv[0]);
    sp_PolyArray *pairs = fx_seq_array(r);
    SP_GC_ROOT(pairs);
    *out = d <= 0 ? sp_box_poly_array(pairs) : sp_box_poly_array(sp_poly_flatten_d(sp_box_poly_array(pairs), d, 1));
    return 1;
  }
  /* assoc(key) and rassoc(value): the pair, or nil; find_index(pair) */
  if (argc == 1 && !blk && (FX_IS("assoc") || FX_IS("rassoc") || FX_IS("find_index"))) {
    sp_RbVal x = argv[0];
    SP_GC_ROOT_RBVAL(x);
    *out = sp_box_nil();
    for (sp_int i = 0; i < SP_HLEN(h); i++) {
      sp_RbVal k = h->keys[i], val = h->vals[i];
      if (FX_IS("find_index")) {
        sp_RbVal pair = fx_pair(k, val);
        SP_GC_ROOT_RBVAL(pair);
        if (sp_poly_rb_equal(pair, x)) { *out = sp_box_int(i); return 1; }
      } else if (sp_poly_rb_equal(x, name[0] == 'a' ? k : val)) {   /* (the == of the argument) */
        *out = fx_pair(k, val);
        return 1;
      }
    }
    return 1;
  }
  if (argc == 1 && FX_IS("!=")) {
    *out = sp_box_bool(!sp_poly_truthy(fx_send(r, "==", 1, argv)));
    return 1;
  }
  if (argc == 1 && (FX_IS("==") || FX_IS("eql?"))) {
    /* an object of the program that responds to a public to_hash (or whose
       respond_to_missing? says it does): the answer of other == self
       (other.eql?(self) for eql?), as CRuby's rb_hash_equal */
    if (!fx_is_hash(argv[0]) && fx_is_fx_object(argv[0])) {
      /* (asked once: the comparison of the runtime would ask a second time) */
      *out = sp_box_bool(fx_responds_to_conv(argv[0], "to_hash") && sp_poly_truthy(fx_send(argv[0], name, 1, &r)));
      return 1;
    }
    if (FX_IS("eql?")) {
      *out = sp_box_bool(fx_is_hash(argv[0]) && fx_hash_eql(r, argv[0]));
      return 1;
    }
    *out = sp_poly_eq_value(r, argv[0], 0);
    return 1;
  }
  /* a <= b: every entry of a is in b with an == value */
  if (argc == 1 && (FX_IS("<=") || FX_IS("<") || FX_IS(">=") || FX_IS(">"))) {
    sp_PolyPolyHash *o = fx_hash_arg(argv[0]);
    if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    if (!o) sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Hash", fx_conv_name(argv[0])));
    SP_GC_ROOT(o);
    h = sp_poly_as_poly_poly_hash(r);   /* (a to_hash can write the receiver; a typed one was read as a copy) */
    sp_PolyPolyHash *small = name[0] == '<' ? h : o, *big = name[0] == '<' ? o : h;
    int sub = small->len <= big->len && (name[1] == '=' || small->len < big->len);
    for (sp_int i = 0; sub && i < SP_HLEN(small); i++) {
      sp_RbVal k = small->keys[i];
      sub = sp_PolyPolyHash_has_key(big, k) &&
            sp_poly_truthy(sp_poly_eq_value(small->vals[i], sp_PolyPolyHash_get(big, k), 0));
    }
    *out = sp_box_bool(sub);
    return 1;
  }
  if (argc >= 1 && FX_IS("dig")) {
    v = sp_PolyPolyHash_get(h, argv[0]);
    *out = fx_dig_rest(v, argc - 1, argv + 1);
    return 1;
  }
  /* values_at with each count of keys */
  if (FX_IS("values_at")) {
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (int i = 0; i < argc; i++) sp_PolyArray_push(a, sp_PolyPolyHash_get(h, argv[i]));
    *out = sp_box_poly_array(a);
    return 1;
  }
  /* slice and except, with each count of keys */
  if (FX_IS("except") || FX_IS("slice")) {
    sp_PolyPolyHash *o = FX_IS("slice") ? sp_PolyPolyHash_new() : fx_hash_dup(h);
    SP_GC_ROOT(o);
    if (name[0] == 's') o->ident = h->ident;
    for (int i = 0; i < argc; i++) {
      if (name[0] == 'e' && fx_hash_slot(o, argv[i]) != -1) sp_PolyPolyHash_delete(o, argv[i]);
      else if (name[0] == 's' && sp_PolyPolyHash_has_key(h, argv[i])) sp_PolyPolyHash_set(o, argv[i], sp_PolyPolyHash_get(h, argv[i]));
    }
    sp_gc_wb(o);
    o->dproc = NULL;
    o->dproc_self = NULL;
    o->default_v = sp_box_nil();
    *out = fx_hash_box(o);
    return 1;
  }
  /* transform_keys(mapping) and transform_keys!(mapping): the key of the
     mapping, else the block's answer for the key, else the key itself */
  if (argc > 1 && (FX_IS("transform_keys") || FX_IS("transform_keys!")))
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0..1)", argc));
  if (argc == 1 && (FX_IS("transform_keys") || FX_IS("transform_keys!"))) {
    sp_PolyPolyHash *mp = sp_poly_as_poly_poly_hash(argv[0]);
    if (!mp)
      sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Hash", fx_conv_name(argv[0])));
    SP_GC_ROOT(mp);
    int bang = name[14] == '!';
    if (bang) {
      /* CRuby's order: a snapshot of the pairs; each pair is deleted from
         the receiver (unless a new key equal to it was set) and then the
         new key is set, so a block sees its own earlier changes */
      sp_PolyPolyHash *m = fx_hash_mut(r, name);
      sp_PolyArray *pairs = sp_PolyArray_new();
      SP_GC_ROOT(pairs);
      for (sp_int i = 0; i < SP_HLEN(h); i++) {
        sp_PolyArray_push(pairs, h->keys[i]);
        sp_PolyArray_push(pairs, h->vals[i]);
      }
      sp_PolyPolyHash *nk = sp_PolyPolyHash_new();
      SP_GC_ROOT(nk);
      for (sp_int i = 0; i < pairs->len; i += 2) {
        sp_RbVal k = pairs->data[i];
        v = pairs->data[i + 1];
        if (sp_PolyPolyHash_has_key(mp, k)) y = sp_PolyPolyHash_get(mp, k);
        else if (blk) {
          y = fx_y1(blk, k);
          if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
        } else y = k;
        if (!sp_PolyPolyHash_has_key(nk, k)) sp_PolyPolyHash_delete(m, k);
        fx_hash_mut(r, name);
        sp_PolyPolyHash_set(m, y, v);
        sp_PolyPolyHash_set(nk, y, sp_box_nil());
      }
      *out = r;
      return 1;
    }
    sp_PolyPolyHash *o = sp_PolyPolyHash_new();
    SP_GC_ROOT(o);
    FX_HASH_WALK(mark, h);
    for (sp_int s; (s = fx_hash_step(h, mark)) >= 0;) {
      sp_RbVal k = h->keys[s];
      v = h->vals[s];
      if (sp_PolyPolyHash_has_key(mp, k)) y = sp_PolyPolyHash_get(mp, k);
      else if (blk) {
        y = fx_y1(blk, k);
        if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
      } else y = k;
      sp_PolyPolyHash_set(o, y, v);
    }
    *out = fx_hash_box(o);
    return 1;
  }
  /* merge and update: a block picks the value of a key in both. The table
     has merge with no argument and no block. */
  int bang = FX_IS("merge!") || FX_IS("update");
  if (bang || (FX_IS("merge") && (argc >= 1 || blk))) {
    sp_PolyPolyHash *o = bang ? fx_hash_mut(r, name) : fx_hash_dup(h);
    SP_GC_ROOT(o);
    for (int a = 0; a < argc; a++) {
      sp_RbVal env = sp_box_nil();
      SP_GC_ROOT_RBVAL(env);
      /* ENV has a to_hash, unless the program gave it one of its own */
      if (fx_is_env(argv[a]) && !fx_find_hook(argv[a], "to_hash")) env = fx_env_hash();
      sp_PolyPolyHash *x = fx_hash_arg(env.tag == SP_TAG_NIL ? argv[a] : env);
      if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
      if (bang) fx_hash_mut(r, name);   /* a to_hash can freeze the receiver */
      if (!x) sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Hash", fx_conv_name(argv[a])));
      SP_GC_ROOT(x);
      for (sp_int i = 0; i < SP_HLEN(x); i++) {
        sp_RbVal k = x->keys[i];
        v = x->vals[i];
        if (blk && sp_PolyPolyHash_has_key(o, k)) {
          sp_RbVal args[3] = { k, sp_PolyPolyHash_get(o, k), v };
          SP_GC_ROOT_RBVAL(args[0]);
          SP_GC_ROOT_RBVAL(args[1]);
          SP_GC_ROOT_RBVAL(args[2]);
          v = fx_yield(blk, 3, args);
          if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
          if (bang) fx_hash_mut(r, name);   /* so can the block */
        }
        sp_PolyPolyHash_set(o, k, v);
      }
    }
    *out = bang ? r : fx_hash_box(o);
    return 1;
  }
  if (!blk) return 0;
  FX_LOOP(lp);
  /* the methods with a block that answer a Hash */
  int sel = FX_IS("select") || FX_IS("filter"), rej = FX_IS("reject");
  int msel = FX_IS("select!") || FX_IS("filter!") || FX_IS("keep_if");
  int mrej = FX_IS("reject!") || FX_IS("delete_if");
  int tv = FX_IS("transform_values"), tk = FX_IS("transform_keys");
  int tvb = FX_IS("transform_values!"), tkb = FX_IS("transform_keys!");
  /* transform_values! and transform_keys! change the receiver entry by
     entry, so the entries before a break stay changed. */
  if (argc == 0 && tvb) {
    sp_PolyPolyHash *m = fx_hash_mut(r, name);
    /* The walk reads a copy of the keys and of their stored hashes: the block can delete a key. It
       skips a key that is gone, and it does not read its own result. A key
       in its place needs no lookup, so a key whose content the block changed
       is still an entry. Where entries before it are gone, its place is
       lower by as many (down). */
    sp_PolyArray *ks = sp_PolyArray_new();
    SP_GC_ROOT(ks);
    sp_IntArray *hs = sp_IntArray_new();
    SP_GC_ROOT(hs);
    for (sp_int i = 0; i < SP_HLEN(m); i++) {
      sp_PolyArray_push(ks, m->keys[i]);
      sp_IntArray_push(hs, (sp_int)m->hs[i]);
    }
    sp_int down = 0;
    FX_HASH_WALK(mark, m);
    for (sp_int i = 0; i < ks->len; i++) {
      sp_RbVal k = ks->data[i];
      sp_int s = i - down;
      int in = fx_hash_in_slot(m, s, k, hs->data[i]);
      if (!in) {
        sp_int t = s < SP_HOLEN(m) ? s : SP_HOLEN(m);
        while (--t >= 0 && !fx_hash_in_slot(m, t, k, hs->data[i])) { }
        if (t >= 0) { in = 1; s = t; down = i - t; }
      }
      if (!in && !sp_PolyPolyHash_has_key(m, k)) continue;
      y = fx_ly1(&lp, blk, in ? m->vals[s] : sp_PolyPolyHash_get(m, k));
      if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
      /* the block can freeze the receiver */
      fx_hash_mut(r, name);
      if (fx_hash_in_slot(m, s, k, hs->data[i])) {
        sp_gc_wb(m);
        m->vals[s] = y;
      } else {
        /* (a key that the block deleted comes back, as in CRuby) */
        fx_hash_walked(&mark);
        mark = -1;
        sp_PolyPolyHash_set(m, k, y);
        mark = fx_hash_walk(m);
      }
    }
    *out = r;
    return 1;
  }
  if (argc == 0 && tkb) {
    sp_PolyPolyHash *m = fx_hash_mut(r, name);
    /* The walk reads a copy of the entries, in two Arrays: a Hash that
       compares by identity can have two keys with the same content. An old
       key that is already a new key of an earlier entry stays. */
    sp_PolyArray *ks = sp_PolyArray_new();
    SP_GC_ROOT(ks);
    sp_PolyArray *vs = sp_PolyArray_new();
    SP_GC_ROOT(vs);
    sp_PolyPolyHash *fresh = sp_PolyPolyHash_new();
    SP_GC_ROOT(fresh);
    for (sp_int i = 0; i < SP_HLEN(m); i++) {
      sp_PolyArray_push(ks, m->keys[i]);
      sp_PolyArray_push(vs, m->vals[i]);
    }
    sp_RbVal nk = sp_box_nil();
    SP_GC_ROOT_RBVAL(nk);
    for (sp_int i = 0; i < ks->len; i++) {
      nk = fx_ly1(&lp, blk, ks->data[i]);
      if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
      if (!sp_PolyPolyHash_has_key(fresh, ks->data[i])) sp_PolyPolyHash_delete(m, ks->data[i]);
      /* the block can freeze the receiver: CRuby deletes the old key, then
         refuses the new one */
      sp_PolyPolyHash_set(fx_hash_mut(r, name), nk, vs->data[i]);
      sp_PolyPolyHash_set(fresh, nk, sp_box_nil());
    }
    *out = r;
    return 1;
  }
  /* select!, reject! and the others delete from the receiver as the walk
     goes, as in CRuby: the block can change the Hash (a delete, a store, a
     compact!), and the walk reads a copy of the keys, skipping a key that
     is gone and reading the value of the entry as it is now */
  if (argc == 0 && (msel || mrej)) {
    /* a frozen receiver raises at the call, before the block runs */
    if (sp_gc_is_frozen(r.v.p)) sp_raise_frozen_hash_at(r.v.p, r.cls_id);
    sp_PolyArray *ks = sp_PolyArray_new();
    SP_GC_ROOT(ks);
    for (sp_int i = 0; i < SP_HLEN(h); i++) sp_PolyArray_push(ks, h->keys[i]);
    /* (a bang answers nil when the size is the same at the end, as CRuby does) */
    const sp_int n0 = sp_poly_size_n(r, &(sp_bool){0});
    FX_HASH_WALK(mark, h);
    for (sp_int i = 0; i < ks->len; i++) {
      sp_RbVal k = ks->data[i];
      sp_bool found = 0;
      v = sp_poly_hash_probe(r, k, &found);
      if (!found) continue;
      y = fx_ly2(&lp, blk, k, v);
      if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
      if (sp_poly_truthy(y) == msel) continue;
      sp_PolyPolyHash *m = fx_hash_mut(r, name);
      if (sp_PolyPolyHash_has_key(m, k)) sp_PolyPolyHash_delete(m, k);
    }
    int bangname = name[strlen(name) - 1] == '!';
    *out = bangname && sp_poly_size_n(r, &(sp_bool){0}) == n0 ? sp_box_nil() : r;
    return 1;
  }
  if (argc == 0 && (sel || rej || tv)) return fx_hash_sift(h, sel ? 's' : rej ? 'r' : 't', blk, out);
  if (argc == 0 && tk) return fx_hash_rekey(h, blk, out);
  if (argc == 0 && (FX_IS("each_key") || FX_IS("each_value"))) {
    FX_HASH_WALK(mark, h);
    for (sp_int s; (s = fx_hash_step(h, mark)) >= 0;) {
      fx_ly1(&lp, blk, name[5] == 'k' ? h->keys[s] : h->vals[s]);
      if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    }
    *out = r;
    return 1;
  }
  return 0;
}

/* to_h with no block, on an Array. */
static int fx_array_hash(sp_RbVal r, const char *name, int argc, sp_RbVal *out) {
  if (!fx_is_array(r) || argc != 0) return 0;
  if (!FX_IS("to_h")) return 0;
  SP_GC_ROOT_RBVAL(r);
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  for (sp_int i = 0; i < sp_poly_length(r); i++) {
    sp_RbVal e = sp_poly_arr_get(r, i);
    e = fx_to_h_pair(e, i);
    sp_PolyPolyHash_set(h, sp_poly_arr_get(e, 0), sp_poly_arr_get(e, 1));
  }
  *out = fx_hash_box(h);
  return 1;
}

/* ---- user objects as keys ---- */

/* The hash of Object for an object of the program. */
static sp_int fx_identity_hash(sp_RbVal v) { return (sp_int)(uintptr_t)v.v.p; }

/* A user object hashes by its hash method, else by identity. An object of
   the kernel hashes as the kernel's own code hashes it: its Hashes use this
   hook too. */
static sp_int fx_hook_hash(int cls_id, void *p) {
  if (fx_kernel_cls(cls_id) && fx_kernel_hooks.hash) return fx_kernel_hooks.hash(cls_id, p);
  sp_RbVal obj = sp_box_obj(p, cls_id);
  if (!fx_is_fx_object(obj)) return fx_identity_hash(obj);
  SP_GC_ROOT_RBVAL(obj);
  FxMethod *m = fx_find_method(fx_lookup_class(obj), sp_sym_intern("hash"));
  sp_RbVal held = m ? sp_box_nil() : fx_native_held(obj);
  if (held.tag != SP_TAG_NIL && fx_is_ostruct(held)) return sp_rbval_hash_key(held);
  int rec = !m && fx_record_of(fx_class_of(obj));   /* a Struct hashes by its members */
  if (!m && !rec) return fx_identity_hash(obj);
  sp_RbVal h = rec ? fx_send(obj, "hash", 0, NULL) : fx_invoke(m, obj, 0, NULL);
  if (h.tag == SP_TAG_INT) return h.v.i;
  return sp_rbval_hash_key(h);
}

/* A user object is eql? by its eql? method, else by identity; one of the
   kernel, as the kernel compares it. */
static sp_bool fx_hook_eql(int cls_id, void *a, void *b) {
  if (fx_kernel_cls(cls_id) && fx_kernel_hooks.eql) return fx_kernel_hooks.eql(cls_id, a, b);
  sp_RbVal x = sp_box_obj(a, cls_id), y = sp_box_obj(b, cls_id);
  if (a == b) return TRUE;
  if (!fx_is_fx_object(x)) return FALSE;
  SP_GC_ROOT_RBVAL(x);
  SP_GC_ROOT_RBVAL(y);
  FxMethod *m = fx_find_method(fx_lookup_class(x), sp_sym_intern("eql?"));
  sp_RbVal held = m ? sp_box_nil() : fx_native_held(x);
  if (held.tag != SP_TAG_NIL && fx_is_ostruct(held)) {
    sp_RbVal other = fx_native_held(y);
    return other.tag != SP_TAG_NIL && fx_is_ostruct(other) &&
           sp_OpenStruct_eql((sp_OpenStruct *)held.v.p, (sp_OpenStruct *)other.v.p);
  }
  if (!m && fx_record_of(fx_class_of(x))) return sp_poly_truthy(fx_send(x, "eql?", 1, &y)) ? TRUE : FALSE;
  if (!m) return FALSE;
  return sp_poly_truthy(fx_invoke(m, x, 1, &y)) ? TRUE : FALSE;
}

static void fx_hash_init(void) {
  SP_INSTALL_HOOK(sp_obj_hash_hook, fx_hook_hash);
  SP_INSTALL_HOOK(sp_obj_eql_hook, fx_hook_eql);
}

#undef FX_IS
