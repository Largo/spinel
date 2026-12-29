/* lib/sp_constget.c -- const_get and const_defined? of a class or module
   and a name that only the run gives (`mod.const_get(name)`).

   The generated unit describes the program's constants once, in a
   sp_ConstTable (spinel_rt.h): one row for each constant of each class or
   module that holds it, in the order of the names. The search is here, as
   CRuby's is: a class's own constants, its ancestors', and Object's for a
   module too; a String of several names ("A::B") goes on from the class
   each one finds, and past the first name Object's constants are reached
   through Object alone. */
#define SPINEL_EXT_HOST 1
#include "sp_compat.h"
#undef SP_CONSTRUCTOR
#define SP_CONSTRUCTOR SP_UNUSED
#define sp_sym_to_s sp_poly_cold_sym_to_s
#define sp_class_to_s sp_poly_cold_class_to_s
#define sp_sym_intern sp_poly_cold_sym_intern
#define sp_sym_intern_n sp_poly_cold_sym_intern_n
#include "spinel_rt.h"
#include "sp_rtclass.h"

const char *sp_poly_arg_str_chk_slow(sp_RbVal v);

#define CONST_OBJECT ((sp_Class){-116, NULL})
#define CONST_BASIC_OBJECT ((sp_Class){SP_BCLS_BASIC_OBJECT, NULL})
/* Is o Object, as the owner of a row says it? */
static inline int is_object(sp_Class o) { return o.cls_id == -116 && !o.name; }

/* strcmp of row name r with the len bytes at n (most rows a search meets differ in the first bytes) */
static inline int name_cmp(const char *r, const char *n, size_t len) {
  for (size_t i = 0; i < len; i++) {
    int d = (unsigned char)r[i] - (unsigned char)n[i];
    if (d || !r[i]) return d ? d : -1;
  }
  return r[len] != 0;
}

/* The first row of name n[0..len), or t->n. A name found before is tried first where its bytes put it. */
static int first_row(const sp_ConstTable *t, const char *n, size_t len) {
  static int seen[64];
  int *at = &seen[(len * 7 + (unsigned char)n[0] * 5 + (unsigned char)n[len - 1]) & 63];
  int lo = SP_ATOMIC_LOAD(at, __ATOMIC_RELAXED), hi = t->n;
  if (lo < hi && !name_cmp(t->rows[lo].name, n, len) && (!lo || name_cmp(t->rows[lo - 1].name, n, len))) return lo;
  lo = 0;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (name_cmp(t->rows[mid].name, n, len) < 0) lo = mid + 1; else hi = mid;
  }
  if (lo == t->n || name_cmp(t->rows[lo].name, n, len)) return t->n;
  SP_ATOMIC_STORE(at, lo, __ATOMIC_RELAXED);
  return lo;
}

/* The row of the constant n[0..len) as class or module k finds it, or -1: k's own ahead of all, then its ancestors' in
   their order, and Object's for a module too. own: k's own alone. past: a name after the first of several, which finds
   none of Object's constants unless k is Object. */
static int const_row(const sp_ConstTable *t, sp_Class k, const char *n, size_t len, int own, int past) {
  int lo = first_row(t, n, len), hi = lo;
  if (lo == t->n) return -1;
  int top = -1, best = -1, more = 0;
  for (; hi < t->n && !name_cmp(t->rows[hi].name, n, len); hi++) {
    const sp_Class o = t->rows[hi].owner;
    if (!t->set(hi)) continue;
    if (t->eq(k, o)) return hi;
    if (own) continue;
    if (is_object(o)) { if (top < 0) top = hi; }
    else if (best >= 0 && t->eq(t->rows[best].owner, o)) continue;
    else if (t->le(k, o)) { if (best < 0) best = hi; else more = 1; }
  }
  if (own) return -1;
  int module = t->is_module(k);
  /* (a module looks on in Object as Object itself does, in what Object's ancestors hold too) */
  if (best < 0 && module && !past) return top >= 0 ? top : const_row(t, CONST_OBJECT, n, len, 0, 0);
  if (top >= 0 && (past || !t->le(k, CONST_OBJECT))) top = -1;
  /* (what an ancestor of Object holds, Kernel say, comes after Object's own) */
  if (best >= 0 && top >= 0 && t->le(CONST_OBJECT, t->rows[best].owner)) more = 1;
  if (best >= 0 && more) {
    sp_PolyArray *a = t->ancestors(k);
    for (sp_int j = 0; a && j < a->len; j++)
      for (int i = lo; i < hi; i++)
        if ((!is_object(t->rows[i].owner) || i == top) && t->eq(sp_unbox_class(a->data[j]), t->rows[i].owner) && t->set(i)) return i;
  }
  return best >= 0 ? best : top;
}

static SP_COLD void wrong_name(sp_Class k, const char *name, int sym) {
  SP_GC_ROOT_STR(name);
  const char *msg = sp_exc_cat(2, SPL("wrong constant name "), name);
  SP_GC_ROOT_STR(msg);
  sp_exc_stage_recv(sp_box_class(k));
  if (sym) sp_exc_stage_name(name); else sp_exc_stage_name_str(name);
  sp_raise_cls("NameError", sp_exc_msg_given(msg));
}

static SP_COLD void no_constant(const sp_ConstTable *t, sp_Class k, const char *name) {
  SP_GC_ROOT_STR(name);
  const char *msg;
  if (t->eq(k, CONST_OBJECT)) msg = sp_exc_cat(2, SPL("uninitialized constant "), name);
  else {
    const char *kn = sp_class_val_display(sp_box_class(k));
    SP_GC_ROOT_STR(kn);
    msg = sp_exc_cat(4, SPL("uninitialized constant "), kn, SPL("::"), name);
  }
  SP_GC_ROOT_STR(msg);
  sp_exc_stage_recv(sp_box_class(k));
  sp_raise_cls("NameError", msg);
}

/* The constant of class or module *k under name into *out (left alone when
   def: only whether there is one is asked). 0 when there is none, and -1
   when one of a path's names has none: *part is the name missing, and *k
   the class it was asked of. */
static int const_search(const sp_ConstTable *t, sp_Class *k, sp_RbVal name, int inherit, int def, sp_RbVal *out,
                        const char **part) {
  int sym = name.tag == SP_TAG_SYM && sp_sym_name_fn;
  const char *s = sym ? sp_sym_name_fn((sp_sym)name.v.i) : sp_poly_arg_str_chk_slow(name);
  if (!s) s = sp_str_empty;
  SP_GC_ROOT_STR(s);
  size_t size = sp_str_byte_len(s);
  const char *end = s + size, *seg = s;
  int past = 0;
  if (!sym && size > 2 && seg[0] == ':' && seg[1] == ':') { *k = CONST_OBJECT; seg += 2; }
  for (;; past = 1) {
    const char *sep = seg;
    if (sym) sep = end; else while (sep < end && *sep != ':') sep++;
    size_t len = (size_t)(sep - seg);
    int last = sep == end;
    if (!len || (!last && (end - sep <= 2 || sep[1] != ':'))) wrong_name(*k, s, sym);
    /* a class made at run time holds what its site's class holds, a singleton class what Class does */
    sp_Class at = *k;
    if (sp_class_sclass_p(at)) at = (sp_Class){-109, NULL};
    else if (!at.name) at.cls_id = sp_rtclass_site(at.cls_id);
    sp_RbVal v = sp_box_nil();
    char buf[128];
    int found = 0, row = -1;
    if (t->builtin && len < sizeof buf && !memchr(seg, 0, len)) {
      memcpy(buf, seg, len); buf[len] = 0;
      found = t->builtin(at, buf, inherit, def && last, &v);
    }
    /* (BasicObject holds its own name, which a class below it sees and Object's constants hide) */
    if (!found && len == 11 && !memcmp(seg, "BasicObject", len) &&
        (t->eq(at, CONST_BASIC_OBJECT) || (inherit && !t->is_module(at) && t->le(at, CONST_BASIC_OBJECT) && !t->le(at, CONST_OBJECT)))) {
      found = 1;
      v = sp_box_class(CONST_BASIC_OBJECT);
    }
    if (!found) {
      row = const_row(t, at, seg, len, !inherit, past);
      if (row >= 0) {
        const sp_ConstRow *r = &t->rows[row];
        found = def || r->how < SP_CONST_KNOWN;
        if (!found || (def && last)) {}
        else if (r->how == SP_CONST_CLASS) v = sp_box_class((sp_Class){r->cls, NULL});
        else if (r->how == SP_CONST_VALUE) v = t->value(row);
        else if (r->how == SP_CONST_KNOWN_CLASS) v = sp_box_class((sp_Class){r->cls, r->name});
      }
    }
    if (!found) {
      const char *miss = len == size ? s : sp_str_byteslice(s, seg - s, (sp_int)len);
      SP_GC_ROOT_STR(miss);
      if (!sp_const_name_p(miss)) wrong_name(*k, miss, sym);
      *part = miss;
      return len == size ? 0 : -1;
    }
    if (last) { if (!def) *out = v; return 1; }
    if (v.tag != SP_TAG_CLASS) sp_raise_cls("TypeError", sp_exc_msg_given(sp_exc_cat(2, s, SPL(" does not refer to class/module"))));
    *k = sp_unbox_class(v);
    seg = sep + 2;
  }
}

static sp_Class class_asked(const char *m, sp_RbVal recv, sp_RbVal name) {
  sp_Class k = recv.tag == SP_TAG_CLASS ? sp_unbox_class(recv) : SP_CLASS_NIL;
  if (sp_class_nil_p(k)) sp_raise_nomethod(sp_nomethod_msg_args(m, recv, 1, &name));
  return k;
}

/* a builtin top-level name the program never writes, which a lookup that reaches Object finds in CRuby */
static void builtin_unnamed(const sp_ConstTable *t, sp_Class k, int inherit, const char *name) {
  if (!inherit || !t->unnamed(name) || !(t->is_module(k) || t->le(k, CONST_OBJECT))) return;
  sp_raise_cls("NotImplementedError", sp_exc_msg_given(sp_exc_cat(3, SPL("const_get of "), name,
               SPL(", a builtin constant the program does not name, is not supported"))));
}

int sp_const_find_in(const sp_ConstTable *t, sp_RbVal recv, sp_RbVal name, int inherit, sp_RbVal *out) {
  SP_GC_ROOT_RBVAL(recv);
  SP_GC_ROOT_RBVAL(name);
  sp_Class k = class_asked("const_get", recv, name);
  const char *part = NULL;
  int r = const_search(t, &k, name, inherit, 0, out, &part);
  if (r < 0) no_constant(t, k, part);
  if (!r) builtin_unnamed(t, k, inherit, part);
  return r > 0;
}

sp_RbVal sp_const_get_in(const sp_ConstTable *t, sp_RbVal recv, sp_RbVal name, int inherit) {
  SP_GC_ROOT_RBVAL(recv);
  SP_GC_ROOT_RBVAL(name);
  sp_Class k = class_asked("const_get", recv, name);
  sp_RbVal v = sp_box_nil();
  const char *part = NULL;
  int r = const_search(t, &k, name, inherit, 0, &v, &part);
  if (!r) builtin_unnamed(t, k, inherit, part);
  if (r <= 0) no_constant(t, k, part);
  return v;
}

/* Is the Symbol a constant's name? Asked ahead of a search that is not to raise for one that is none. */
sp_bool sp_const_name_ok(sp_RbVal name) {
  const char *s = name.tag == SP_TAG_SYM && sp_sym_name_fn ? sp_sym_name_fn((sp_sym)name.v.i) : NULL;
  return s && sp_str_valid_encoding(s) && sp_const_name_p(s);
}

sp_bool sp_const_defined_in(const sp_ConstTable *t, sp_RbVal recv, sp_RbVal name, int inherit) {
  SP_GC_ROOT_RBVAL(recv);
  SP_GC_ROOT_RBVAL(name);
  sp_Class k = class_asked("const_defined?", recv, name);
  const char *part = NULL;
  return const_search(t, &k, name, inherit, 1, NULL, &part) > 0;
}
