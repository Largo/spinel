/* kept.c -- the kept answers of calls on builtin values.

   A builtin method is found by its name: the stages of fx_builtin_call_2
   compare it one after the other, and each looks at the receiver and at the
   arguments again. The answer to who takes a call depends only on the kind of
   the receiver, the name, the count of the arguments, their kinds and
   whether there is a block, as long as the program defines no such method
   for the class. fx_kept_call keeps it under these, until fx_lookup_gen
   changes, and the next call goes straight to the function. */

#include "fluxpinel.h"

/* The kinds of receiver that fx_kept_call knows. An instance of a class of the
   program, of a subclass of a builtin class, a value with a singleton class and
   $LOAD_PATH are of none. */
enum { FX_VK_NONE, FX_VK_INT, FX_VK_FLT, FX_VK_SYM, FX_VK_NIL, FX_VK_TRUE, FX_VK_FALSE, FX_VK_STR, FX_VK_ARY, FX_VK_HASH,
       FX_VK_RANGE, FX_VK_TIME, FX_VK_REGEX, FX_VK_MATCH, FX_VK_BIG, FX_VK_FILE, FX_VK_IO, FX_VK_COUNT };   /* (5 bits of a key) */
static const char *const fx_vk_class[FX_VK_COUNT] = { NULL, "Integer", "Float", "Symbol", "NilClass", "TrueClass", "FalseClass",
                                                      "String", "Array", "Hash", "Range", "Time", "Regexp", "MatchData", "Integer",
                                                      "File", "IO" };

/* A builtin method of its own. For a call that it does not take it answers FX_V_STAGE, before it changes anything: the
   stage that has the method takes the call then, with an entry in the backtrace. */
enum { FX_V_STAGE = -1 };
typedef int (*FxKeptFn)(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);

/* What a row of fx_kept_rows says of its function. */
enum {
  FX_KF_ENTRY = 1,    /* it can raise or run program code: the call has an entry in the backtrace */
  FX_KF_ANY = 2,      /* an argument can be an object of the program, or an instance of a subclass */
  FX_KF_CHECK = 4,    /* it changes nothing: a build with FX_FAST_VERIFY asks the chain too */
  FX_KF_CHANGE = 8,   /* it changes the receiver alone: such a build asks the chain for a copy of it */
  FX_KF_ARG_EQ = 16,  /* it holds while the program has no == for the class of the argument */
  FX_KF_LAST = 32,    /* the last argument can be any value */
  FX_KF_CMP = 64,     /* it holds while the program has no <=> for the class of the receiver */
  FX_KF_OPEN = 128,   /* (of a FxKept) the row is for a first argument of any kind */
};

/* The stages of fx_builtin_call_2 for the kinds above, in its order. FX_SG_ITER is fx_iter for a Range, a Time and a
   Regexp; the stages from FX_SG_UPTO to FX_SG_PATTERN are its parts for a value of a core kind (fx_core_kind).
   FX_SG_NONE is a call that the whole chain has to take. */
enum { FX_SG_SINGLETON, FX_SG_EVAL, FX_SG_RANGE, FX_SG_HASH, FX_SG_ARRAY_HASH, FX_SG_ARRAY, FX_SG_RE, FX_SG_STRING, FX_SG_IO, FX_SG_TIME,
       FX_SG_COMPLEX, FX_SG_TO_C, FX_SG_ITER, FX_SG_UPTO, FX_SG_TAP, FX_SG_INJECT, FX_SG_STEP, FX_SG_COLLECT, FX_SG_SEQ,
       FX_SG_INT, FX_SG_STR, FX_SG_PATTERN, FX_SG_CORE, FX_SG_HELPER, FX_SG_COUNT, FX_SG_ROW = FX_SG_COUNT, FX_SG_PRELUDE,
       FX_SG_OBJECT, FX_SG_NEW, FX_SG_NONE };

/* How a call goes: to the whole chain, to a function with no entry in the backtrace or with one, or to a stage.
   FX_HOW_SHADOW is the first call of a key under FX_TRACE_SHADOW: the chain takes it, to report. */
enum { FX_HOW_CHAIN, FX_HOW_PLAIN, FX_HOW_FN, FX_HOW_STAGE, FX_HOW_SHADOW };

typedef struct {
  uint64_t key;
  unsigned gen;          /* fx_lookup_gen of the answer */
  uint8_t how;
  uint8_t stage;         /* FX_SG_*, also of the calls that the function does not take; FX_SG_NEW: not known yet */
  uint8_t flags;         /* FX_KF_* */
  uint8_t each;          /* a method of Enumerable with a block: the backtrace has the each of the receiver above it */
  union { FxKeptFn fn; fx_bop_fn row; const FxMethod *m; } u;   /* the function, or what FX_SG_ROW and FX_SG_PRELUDE call */
} FxKept;

static FxKept fx_kept[1024];
static int fx_kept_call(sp_RbVal r, sp_sym s, int argc, sp_RbVal *argv, const FxBlock *blk, int walker, sp_RbVal *out);

/* The stage at. Answers 1 and sets *out when it takes the call. */
static int fx_stage_run(int at, sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  switch (at) {
  case FX_SG_SINGLETON: return fx_singleton_core(r, name, argc, argv, blk, out);
  case FX_SG_EVAL: return fx_eval_block(r, name, argc, argv, blk, out);
  case FX_SG_RANGE: return !blk && fx_range_core(r, name, argc, argv, out);
  case FX_SG_TIME: return !blk && fx_time_core(r, name, argc, argv, out);
  case FX_SG_IO: return fx_io_console(r, name, argc, argv, blk, out) || (!blk && fx_io_core(r, name, argc, argv, out));
  case FX_SG_ITER: return fx_iter(r, name, argc, argv, blk, out);
  case FX_SG_HASH: return fx_hash_core(r, name, argc, argv, blk, out);
  case FX_SG_ARRAY_HASH: return !blk && fx_array_hash(r, name, argc, out);
  case FX_SG_ARRAY: return fx_array_core(r, name, argc, argv, blk, out);
  case FX_SG_RE: return fx_re_call(r, name, argc, argv, blk, out);
  case FX_SG_STRING: return fx_string_core(r, name, argc, argv, blk, out);
  case FX_SG_COMPLEX: return !blk && fx_complex_core(r, name, argc, argv, out);
  case FX_SG_TO_C: return !blk && fx_to_c(r, name, argc, out);
  case FX_SG_UPTO: return fx_str_upto(r, name, argc, argv, blk, out);
  case FX_SG_TAP: return fx_tap_then(r, name, argc, blk, out);
  case FX_SG_INJECT: return !blk && fx_inject_sym(r, name, argc, argv, out);
  case FX_SG_STEP: return !blk && fx_num_step(r, name, argc, argv, out);
  case FX_SG_COLLECT: return !blk && fx_seq_collector(r, name, argc, argv, out);
  case FX_SG_SEQ: return blk && fx_seq_iter(r, name, argc, argv, blk, out);
  case FX_SG_INT: return fx_int_iter(r, name, argc, argv, blk, out);
  case FX_SG_STR: return blk && fx_str_iter(r, name, argc, blk, out);
  case FX_SG_PATTERN: return !blk && fx_seq_pattern(r, name, argc, argv, out);
  case FX_SG_CORE: return !blk && fx_core(r, name, argc, argv, out);
  case FX_SG_HELPER: return !blk && fx_poly_helper(r, name, argc, argv, out);
  case FX_SG_OBJECT: return !blk && fx_object_core(r, name, argc, argv, out);
  default: return 0;
  }
}

/* The stages that can answer the name for a value of the kind k, as bits of FX_SG_*. */
static unsigned fx_stage_mask(const char *name, unsigned k) {
  static const unsigned of[] = {
    [FX_SG_SINGLETON] = FX_ST_fx_singleton_core, [FX_SG_EVAL] = FX_ST_fx_eval_block, [FX_SG_HASH] = FX_ST_fx_hash_core,
    [FX_SG_ARRAY_HASH] = FX_ST_fx_array_hash, [FX_SG_ARRAY] = FX_ST_fx_array_core, [FX_SG_RE] = FX_ST_fx_re_call,
    [FX_SG_STRING] = FX_ST_fx_string_core, [FX_SG_COMPLEX] = FX_ST_fx_complex_core, [FX_SG_TO_C] = FX_ST_fx_to_c,
    [FX_SG_UPTO] = FX_ST_fx_iter_core, [FX_SG_TAP] = FX_ST_fx_iter_core, [FX_SG_INJECT] = FX_ST_fx_iter_core,
    [FX_SG_STEP] = FX_ST_fx_iter_core, [FX_SG_COLLECT] = FX_ST_fx_iter_core, [FX_SG_SEQ] = FX_ST_fx_iter_core,
    [FX_SG_INT] = FX_ST_fx_iter_core, [FX_SG_STR] = FX_ST_fx_iter_core, [FX_SG_PATTERN] = FX_ST_fx_iter_core,
    [FX_SG_CORE] = FX_ST_fx_core, [FX_SG_HELPER] = FX_ST_fx_poly_helper };
  if (k >= FX_VK_FILE)   /* (the chain asks them all) */
    return ((1u << FX_SG_COUNT) - 1) & ~((1u << (FX_SG_PATTERN + 1)) - (1u << FX_SG_UPTO)) & ~(1u << FX_SG_RANGE | 1u << FX_SG_TIME);
  const unsigned stages = fx_name_info(name)->stages;
  unsigned m = 0;
  for (int i = 0; i < FX_SG_COUNT; i++)
    if (stages & of[i]) m |= 1u << i;
  if (k <= FX_VK_HASH || k == FX_VK_BIG) return m;
  /* (the names of these three stages are in no list) */
  m &= ~((1u << (FX_SG_PATTERN + 1)) - (1u << FX_SG_UPTO));
  return m | 1u << FX_SG_ITER | (k == FX_VK_RANGE ? 1u << FX_SG_RANGE : k == FX_VK_TIME ? 1u << FX_SG_TIME : 0);
}

/* ---- the methods ---- */

#define FX_KEPT_FN(fn) \
  static int fn(sp_RbVal r SP_UNUSED, const char *name SP_UNUSED, int argc SP_UNUSED, sp_RbVal *argv SP_UNUSED, \
                const FxBlock *blk SP_UNUSED, sp_RbVal *out)
#define FX_V_STR(x) ((sp_String *)(x).v.p)
#define FX_V_ARY(x) ((sp_PolyArray *)(x).v.p)
#define FX_V_HASH(x) ((sp_PolyPolyHash *)(x).v.p)
#define FX_V_IS_STR(x) ((x).tag == SP_TAG_OBJ && (x).cls_id == SP_BUILTIN_STRBUF)

/* any value */
FX_KEPT_FN(fx_v_not) { *out = sp_box_bool(!sp_poly_truthy(r)); return 1; }
FX_KEPT_FN(fx_v_nil_p) { *out = sp_box_bool(r.tag == SP_TAG_NIL); return 1; }
FX_KEPT_FN(fx_v_self) { *out = r; return 1; }
FX_KEPT_FN(fx_v_is_a) {
  const FxClass *k = fx_class_value(argv[0]);
  if (!k) return FX_V_STAGE;
  *out = sp_box_bool(fx_is_a(r, k));
  return 1;
}
FX_KEPT_FN(fx_v_equal) {
  const sp_RbVal a = argv[0];
  *out = sp_box_bool(r.tag == a.tag && r.cls_id == a.cls_id && r.v.i == a.v.i);
  return 1;
}
FX_KEPT_FN(fx_v_frozen) { *out = sp_box_bool(sp_poly_frozen(r)); return 1; }
FX_KEPT_FN(fx_v_freeze) {
  if (FX_V_IS_STR(r) && FX_V_STR(r)->temporarily_locked) return FX_V_STAGE;   /* (it raises) */
  *out = sp_poly_freeze(r);
  return 1;
}
FX_KEPT_FN(fx_v_eql) { *out = sp_box_bool((!FX_V_IS_STR(r) || FX_V_IS_STR(argv[0])) && sp_poly_eql(r, argv[0])); return 1; }
FX_KEPT_FN(fx_v_hash) { *out = sp_box_int(sp_rbval_hash_key(r)); return 1; }

/* nil, true, false and a Symbol: the argument is not asked */
static int fx_v_same_value(sp_RbVal r, sp_RbVal a) {
  return a.tag == r.tag && (r.tag == SP_TAG_NIL || (r.tag == SP_TAG_SYM ? a.v.i == r.v.i : !a.v.b == !r.v.b));
}
FX_KEPT_FN(fx_v_word_eq) { *out = sp_box_bool(fx_v_same_value(r, argv[0])); return 1; }
FX_KEPT_FN(fx_v_word_ne) { *out = sp_box_bool(!fx_v_same_value(r, argv[0])); return 1; }

/* Integer and Float */
FX_KEPT_FN(fx_v_int_even) { *out = sp_box_bool(!(r.v.i & 1)); return 1; }
FX_KEPT_FN(fx_v_int_odd) { *out = sp_box_bool(r.v.i & 1); return 1; }
FX_KEPT_FN(fx_v_num_zero) { *out = sp_box_bool(r.tag == SP_TAG_INT ? r.v.i == 0 : r.v.f == 0.0); return 1; }
FX_KEPT_FN(fx_v_int_to_f) { *out = sp_box_float((sp_float)r.v.i); return 1; }
FX_KEPT_FN(fx_v_to_s) { *out = sp_poly_to_s_box(r); return 1; }
FX_KEPT_FN(fx_v_num_cmp) {
  const sp_RbVal a = argv[0];
  if (a.tag != r.tag || (r.tag == SP_TAG_FLT && !(isfinite(r.v.f) && isfinite(a.v.f)))) return FX_V_STAGE;
  *out = sp_box_int(r.tag == SP_TAG_INT ? (r.v.i > a.v.i) - (r.v.i < a.v.i) : (r.v.f > a.v.f) - (r.v.f < a.v.f));
  return 1;
}
FX_KEPT_FN(fx_v_num_neg) { *out = r.tag == SP_TAG_INT ? sp_poly_neg(r) : sp_box_float(-r.v.f); return 1; }
FX_KEPT_FN(fx_v_int_succ) { *out = sp_poly_add(r, sp_box_int(1)); return 1; }
FX_KEPT_FN(fx_v_int_pred) { *out = sp_poly_sub(r, sp_box_int(1)); return 1; }
FX_KEPT_FN(fx_v_int_chr) {
  if (fx_int_past_fixnum(r)) return FX_V_STAGE;
  *out = sp_box_str_new(sp_int_chr(r.v.i));
  return 1;
}
FX_KEPT_FN(fx_v_flt_to_i) {
  /* NaN and an infinity raise, and a value past these can need a Bignum */
  if (!(r.v.f > -1e18 && r.v.f < 1e18)) return FX_V_STAGE;
  *out = sp_box_int((sp_int)r.v.f);
  return 1;
}
/* a number asks the == of any other argument: FX_KF_ARG_EQ tells it for the class, and a singleton class is in no key */
FX_KEPT_FN(fx_v_num_other) {
  if (argv[0].tag == SP_TAG_OBJ && fx_singleton_of(argv[0], 0)) return FX_V_STAGE;
  *out = sp_box_bool(name[0] == '!');
  return 1;
}
/* the operators of an Integer with a Float, while the program has none for either */
#define FX_V_MIXED(fn, answer) FX_KEPT_FN(fn) {                                      \
    const sp_RbVal a = argv[0];                                                     \
    if (SP_UNLIKELY(fx_fast_dirty)) fx_fast_recheck();                              \
    if (fx_fast_off & (FX_FAST_INT | FX_FAST_FLT) || r.tag == a.tag) return FX_V_STAGE; \
    *out = answer;                                                                  \
    return 1;                                                                       \
  }
FX_V_MIXED(fx_v_num_eq, sp_poly_eq_value(r, a, name[0] == '!'))
FX_V_MIXED(fx_v_num_add, sp_poly_add(r, a))
FX_V_MIXED(fx_v_num_sub, sp_poly_sub(r, a))
FX_V_MIXED(fx_v_num_mul, sp_poly_mul(r, a))
FX_V_MIXED(fx_v_num_div, sp_poly_div(r, a))
FX_V_MIXED(fx_v_num_lt, sp_box_bool(sp_poly_lt(r, a)))
FX_V_MIXED(fx_v_num_le, sp_box_bool(sp_poly_le(r, a)))
FX_V_MIXED(fx_v_num_gt, sp_box_bool(sp_poly_gt(r, a)))
FX_V_MIXED(fx_v_num_ge, sp_box_bool(sp_poly_ge(r, a)))
/* two Integers of which one is a Bignum, or a Bignum and a Float */
FX_KEPT_FN(fx_v_big_order) {
  const sp_RbVal a = argv[0];
  *out = sp_box_bool(name[0] == '<' ? (name[1] ? sp_poly_le(r, a) : sp_poly_lt(r, a)) : name[1] ? sp_poly_ge(r, a) : sp_poly_gt(r, a));
  return 1;
}
FX_KEPT_FN(fx_v_big_eq) { *out = sp_poly_eq_value(r, argv[0], name[0] == '!'); return 1; }
FX_KEPT_FN(fx_v_big_cmp) { *out = sp_box_int(sp_poly_lt(r, argv[0]) ? -1 : sp_poly_gt(r, argv[0])); return 1; }

/* Symbol */
FX_KEPT_FN(fx_v_sym_to_s) { *out = sp_box_obj(sp_sym_to_s_new((sp_sym)r.v.i), SP_BUILTIN_STRBUF); return 1; }
FX_KEPT_FN(fx_v_sym_encoding) { *out = fx_sym_encoding(r); return 1; }
FX_KEPT_FN(fx_v_sym_to_proc) {
  FxBlock b = { .sym = (sp_sym)r.v.i, .lambda = 1 };
  *out = fx_block_proc(&b);
  return 1;
}

/* String */
FX_KEPT_FN(fx_v_str_length) { *out = sp_box_int(sp_poly_length_m(r)); return 1; }
FX_KEPT_FN(fx_v_str_bytesize) { *out = sp_box_int(sp_poly_bytesize(r)); return 1; }
FX_KEPT_FN(fx_v_str_empty) { *out = sp_box_bool(sp_str_byte_len(sp_String_cstr(FX_V_STR(r))) == 0); return 1; }
FX_KEPT_FN(fx_v_str_encoding) { *out = sp_str_encoding_box(sp_String_cstr(FX_V_STR(r))); return 1; }
FX_KEPT_FN(fx_v_str_to_i) { *out = fx_str_to_i(sp_String_cstr(FX_V_STR(r)), -1); return 1; }
FX_KEPT_FN(fx_v_str_eq) {
  *out = sp_box_bool(FX_V_IS_STR(argv[0]) && sp_str_eq(sp_String_cstr(FX_V_STR(r)), sp_String_cstr(FX_V_STR(argv[0]))));
  return 1;
}
FX_KEPT_FN(fx_v_str_ne) { fx_v_str_eq(r, name, argc, argv, blk, out); out->v.b = !out->v.b; return 1; }
FX_KEPT_FN(fx_v_str_cmp) {
  *out = sp_box_int(sp_str_cmp_bytes(sp_String_cstr(FX_V_STR(r)), sp_String_cstr(FX_V_STR(argv[0]))));
  return 1;
}
/* <, <=, > and >= of Comparable */
FX_KEPT_FN(fx_v_str_order) {
  int c = sp_str_cmp_bytes(sp_String_cstr(FX_V_STR(r)), sp_String_cstr(FX_V_STR(argv[0])));
  if (name[0] == '>') c = -c;
  *out = sp_box_bool(c < 0 || (c == 0 && name[1]));
  return 1;
}
/* Whether the Strings a and b go together in any case: of one encoding, or one of the two has only ASCII. For other ones the
   stage tells, which has the entry for the error. */
static inline int fx_v_str_with(sp_RbVal a, sp_RbVal b) {
  const sp_String *x = FX_V_STR(a), *y = FX_V_STR(b);
  if (SP_LIKELY(x->binary == y->binary && x->enc == y->enc)) return 1;
  return !x->enc && !y->enc && (sp_fd_is_ascii7(x) || sp_fd_is_ascii7(y));
}
FX_KEPT_FN(fx_v_str_append) {
  /* a frozen receiver raises. (So do two encodings, but CRuby shows no entry of << for them.) */
  if (sp_String_is_frozen(FX_V_STR(r)) || !FX_V_IS_STR(argv[0])) return FX_V_STAGE;
  *out = sp_poly_str_shl_builtin(r, argv[0]);
  return 1;
}
/* << of a character of ASCII */
FX_KEPT_FN(fx_v_str_append_int) {
  sp_String *s = FX_V_STR(r);
  const char ch = (char)argv[0].v.i;
  if (argv[0].v.i < 0 || argv[0].v.i > 127 || s->binary || s->enc || s->temporarily_locked || sp_String_is_frozen(s)) return FX_V_STAGE;
  sp_String_append_n(s, &ch, 1);
  *out = r;
  return 1;
}
FX_KEPT_FN(fx_v_str_case) {
  if (!sp_fd_is_ascii7(FX_V_STR(r))) return FX_V_STAGE;
  const char *t = sp_String_cstr(FX_V_STR(r));
  *out = sp_box_str_new(name[0] == 'u' ? sp_str_upcase(t) : sp_str_downcase(t));
  return 1;
}
FX_KEPT_FN(fx_v_sym_affix) {
  const sp_String *t = FX_V_STR(argv[0]);
  if (!sp_fd_is_ascii7(t)) return FX_V_STAGE;
  const char *s = sp_sym_name_str((sp_sym)r.v.i);
  const sp_int n = (sp_int)sp_str_byte_len(s) - t->len;
  *out = sp_box_bool(n >= 0 && !memcmp(name[0] == 's' ? s : s + n, t->data, (size_t)t->len));
  return 1;
}
FX_KEPT_FN(fx_v_str_add) {
  if (!fx_v_str_with(r, argv[0])) return FX_V_STAGE;
  *out = sp_poly_add(r, argv[0]);
  return 1;
}
FX_KEPT_FN(fx_v_str_include) {
  if (!fx_v_str_with(r, argv[0])) return FX_V_STAGE;
  *out = sp_box_bool(sp_str_include(sp_String_cstr(FX_V_STR(r)), sp_String_cstr(FX_V_STR(argv[0]))));
  return 1;
}
FX_KEPT_FN(fx_v_str_affix) {
  if (!fx_v_str_with(r, argv[0])) return FX_V_STAGE;
  *out = sp_box_bool(sp_poly_str_affix(r, name[0] == 's', 1, argv));
  return 1;
}
FX_KEPT_FN(fx_v_str_aref) { *out = sp_poly_index_poly(r, argv[0]); return 1; }
FX_KEPT_FN(fx_v_str_aref_str) { *out = sp_poly_get_str(r, sp_String_cstr(FX_V_STR(argv[0]))); return 1; }
FX_KEPT_FN(fx_v_str_slice) {
  if (argv[1].tag != SP_TAG_INT) return FX_V_STAGE;
  *out = sp_poly_slice(r, argv[0].v.i, argv[1].v.i);
  return 1;
}
FX_KEPT_FN(fx_v_str_getbyte) { *out = sp_poly_getbyte(r, argv[0].v.i); return 1; }
/* a frozen String and an index out of it raise */
FX_KEPT_FN(fx_v_str_setbyte) {
  if (argv[1].tag != SP_TAG_INT || sp_String_is_frozen(FX_V_STR(r)) || argv[0].v.i < 0 ||
      argv[0].v.i >= sp_poly_bytesize(r)) return FX_V_STAGE;
  sp_String_setbyte(FX_V_STR(r), argv[0].v.i, argv[1].v.i);
  *out = argv[1];
  return 1;
}
/* a frozen String gives a copy that can change, with its encoding */
FX_KEPT_FN(fx_v_str_plus) {
  *out = sp_String_is_frozen(FX_V_STR(r)) ? sp_box_str_new(sp_str_dup(sp_String_cstr(FX_V_STR(r)))) : r;
  return 1;
}
FX_KEPT_FN(fx_v_str_concat) {
  fx_str_mut(r, name);
  sp_strbuf_concat_list(FX_V_STR(r), 1, argv, name[0] == 'p');
  *out = r;
  return 1;
}
FX_KEPT_FN(fx_v_str_replace) { fx_str_mut(r, name); *out = sp_poly_replace_any(r, argv[0]); return 1; }
FX_KEPT_FN(fx_v_str_aset) {
  if (!FX_V_IS_STR(argv[1])) return FX_V_STAGE;
  fx_str_mut(r, name);
  if (name[0] == 'i') { *out = sp_poly_insert(r, argv[0].v.i, argv[1]); return 1; }
  sp_poly_arr_widen_and_set(r, argv[0].v.i, argv[1]);
  *out = argv[1];
  return 1;
}
/* A copy with the bytes alone */
FX_KEPT_FN(fx_v_str_b) { *out = sp_box_obj(sp_String_binary_copy(sp_String_cstr(FX_V_STR(r))), SP_BUILTIN_STRBUF); return 1; }
FX_KEPT_FN(fx_v_str_force_encoding) {
  if (argv[0].tag != SP_TAG_ENCODING || sp_String_is_frozen(FX_V_STR(r))) return FX_V_STAGE;   /* (which can raise) */
  sp_String_force_encoding(FX_V_STR(r), sp_force_encoding_mode(argv[0]));
  *out = r;
  return 1;
}
FX_KEPT_FN(fx_v_sym_name) { *out = sp_box_str_new(sp_sym_name_str((sp_sym)r.v.i)); return 1; }
FX_KEPT_FN(fx_v_sym_empty) { *out = sp_box_bool(!sp_sym_to_s((sp_sym)r.v.i)[0]); return 1; }

/* Whether the Regexp re matches in the String s: 1 or 0, and -1 for a search that raises or that the runtime has to
   make. The registers stay. */
static int fx_v_re_try(sp_RbVal re, sp_RbVal s) {
  const char *t = sp_String_cstr(FX_V_STR(s));
  if (!sp_fd_is_ascii7(FX_V_STR(s)) && !sp_str_valid_encoding(t)) return -1;
  const mrb_regexp_pattern *pat = (const mrb_regexp_pattern *)re.v.p;
  const int binary = sp_str_is_binary(t);
  if (sp_re_enc_apart(pat, binary)) return -1;   /* (a String of a multibyte encoding is searched by its characters) */
  return spinel_re_try(pat, t, FX_V_STR(s)->len, binary);
}
FX_KEPT_FN(fx_v_match_p) {
  const int yes = r.cls_id == SP_BUILTIN_REGEX ? fx_v_re_try(r, argv[0]) : fx_v_re_try(argv[0], r);
  if (yes < 0) return FX_V_STAGE;
  *out = sp_box_bool(yes);
  return 1;
}
/* sub! and gsub! that find nothing */
FX_KEPT_FN(fx_v_str_subst) {
  if (!FX_V_IS_STR(argv[1]) || sp_String_is_frozen(FX_V_STR(r)) || fx_v_re_try(argv[0], r)) return FX_V_STAGE;
  sp_re_clear_last_match();
  *out = sp_box_nil();
  return 1;
}
FX_KEPT_FN(fx_v_str_split) {
  const char *s = sp_String_cstr(FX_V_STR(r)), *x = sp_String_cstr(FX_V_STR(argv[0]));
  *out = fx_box_poly_arr(sp_box_nullable_obj(!strcmp(x, " ") ? fx_str_split_ws(s, 0) : sp_str_split_drop_trailing(s, x),
                                             SP_BUILTIN_STR_ARRAY));
  return 1;
}

/* Array and Hash */
FX_KEPT_FN(fx_v_ary_empty) { *out = sp_box_bool(FX_V_ARY(r)->len == 0); return 1; }
FX_KEPT_FN(fx_v_ary_first) { const sp_PolyArray *a = FX_V_ARY(r); *out = a->len ? a->data[0] : sp_box_nil(); return 1; }
FX_KEPT_FN(fx_v_ary_last) { const sp_PolyArray *a = FX_V_ARY(r); *out = a->len ? a->data[a->len - 1] : sp_box_nil(); return 1; }
FX_KEPT_FN(fx_v_ary_eq) { *out = sp_poly_eq_value(r, argv[0], name[0] == '!'); return 1; }
FX_KEPT_FN(fx_v_ary_include) { *out = sp_box_bool(sp_PolyArray_include(FX_V_ARY(r), argv[0])); return 1; }
FX_KEPT_FN(fx_v_ary_join) {
  const char *sep = argc && argv[0].tag != SP_TAG_NIL ? sp_poly_arg_str_chk(argv[0]) : "";
  SP_GC_ROOT_STR(sep);
  *out = sp_box_str_new(sp_poly_join(r, sep));
  return 1;
}
/* a frozen Array raises */
FX_KEPT_FN(fx_v_ary_push) {
  sp_PolyArray *a = FX_V_ARY(r);
  if (a->frozen || sp_gc_is_frozen(a)) return FX_V_STAGE;
  sp_PolyArray_push(a, argv[0]);
  *out = r;
  return 1;
}
/* any? and none? with no block */
FX_KEPT_FN(fx_v_ary_any) {
  const sp_PolyArray *a = FX_V_ARY(r);
  sp_int i = 0;
  while (i < a->len && !sp_poly_truthy(a->data[i])) i++;
  *out = sp_box_bool((i < a->len) == (name[0] == 'a'));
  return 1;
}
FX_KEPT_FN(fx_v_ary_pop) {
  if (sp_gc_is_frozen(r.v.p) || FX_V_ARY(r)->frozen) return FX_V_STAGE;
  *out = name[0] == 'p' ? sp_poly_pop(r) : sp_poly_shift(r);
  return 1;
}
FX_KEPT_FN(fx_v_hash_size) { *out = sp_box_int(FX_V_HASH(r)->len); return 1; }
FX_KEPT_FN(fx_v_hash_empty) { *out = sp_box_bool(FX_V_HASH(r)->len == 0); return 1; }
/* (another key than these can ask a hash or an eql? of the program, and needs the entry of the call) */
FX_KEPT_FN(fx_v_hash_key_p) {
  *out = sp_box_bool(fx_hash_has(FX_V_HASH(r), argv[0]));
  return 1;
}
FX_KEPT_FN(fx_v_hash_fetch) {
  if (fx_hash_try(FX_V_HASH(r), argv[0], out)) return 1;
  if (argc == 1) return FX_V_STAGE;   /* a KeyError, or the block */
  *out = argv[1];
  return 1;
}
static inline unsigned fx_kept_kind(sp_RbVal r);
/* Whether the program has a method s for the class of v, or took that of Ruby away. */
static int fx_v_changed(sp_RbVal v, sp_sym s) {
  return fx_undef_marked(s) || (fx_reopened_builtins && fx_find_method(fx_lookup_class(v), s));
}
/* dig through the Arrays and Hashes that have the dig of Ruby. Any other step goes to the stage, from the first key: these
   steps change nothing. */
FX_KEPT_FN(fx_v_dig) {
  sp_RbVal v = r;
  const unsigned kind = fx_kept_kind(r);
  for (int i = 0; i < argc && v.tag != SP_TAG_NIL; i++) {
    const sp_RbVal key = argv[i];
    const unsigned k = i ? fx_kept_kind(v) : kind;
    if (k != kind && fx_v_changed(v, fx_name_sym(name))) return FX_V_STAGE;
    if (k == FX_VK_ARY && key.tag == SP_TAG_INT) {
      v = sp_poly_arr_get(v, key.v.i);
    } else if (k == FX_VK_HASH && (key.tag != SP_TAG_OBJ || FX_V_IS_STR(key))) {
      sp_PolyPolyHash *h = FX_V_HASH(v);
      if (sp_PolyPolyHash_try_get(h, key, &v)) continue;
      if (h->dproc) return FX_V_STAGE;
      v = h->default_v;
    } else {
      return FX_V_STAGE;
    }
  }
  *out = v;
  return 1;
}
FX_KEPT_FN(fx_v_hash_delete) {
  sp_PolyPolyHash *h = FX_V_HASH(r);
  if (sp_gc_is_frozen(h)) return FX_V_STAGE;
  const sp_int n = h->len;
  *out = sp_PolyPolyHash_delete_value(h, argv[0]);
  return h->len == n && blk ? FX_V_STAGE : 1;   /* (the block gets a missing key) */
}
FX_KEPT_FN(fx_v_hash_merge) {
  if (!blk && !fx_is_env(argv[0])) {
    sp_PolyPolyHash *o = fx_hash_dup(FX_V_HASH(r)), *x = FX_V_HASH(argv[0]);
    SP_GC_ROOT(o);
    for (sp_int i = 0; i < SP_HLEN(x); i++) sp_PolyPolyHash_set(o, x->keys[i], x->vals[i]);
    *out = fx_hash_box(o);
  } else if (!fx_hash_core(r, name, argc, argv, blk, out)) return 0;
  sp_bivar_copy(r, *out);
  return 1;
}

/* dup and clone of an Array, a Hash or a String: a program with a hook of the copy takes the chain (fx_kept_make) */
FX_KEPT_FN(fx_v_dup) {
  *out = FX_V_IS_STR(r) ? sp_poly_dup(r, 0) : r.cls_id == SP_BUILTIN_POLY_ARRAY ? sp_box_poly_array(sp_PolyArray_dup(FX_V_ARY(r)))
         : fx_hash_box(fx_hash_dup(FX_V_HASH(r)));
  sp_bivar_copy(r, *out);   /* (the ivars that the runtime keeps for the receiver go along) */
  if (name[0] == 'c' && sp_poly_frozen(r)) sp_poly_freeze(*out);
  return 1;
}

FX_KEPT_FN(fx_v_time_dup) {
  *out = sp_box_time(sp_time_dup((sp_Time *)r.v.p));
  fx_time_fresh_add(*out);
  sp_bivar_copy(r, *out);
  return 1;
}

/* Range of two Integers */
FX_KEPT_FN(fx_v_range_first) { *out = sp_box_int(((const sp_Range *)r.v.p)->first); return 1; }
FX_KEPT_FN(fx_v_range_last) { *out = sp_box_int(((const sp_Range *)r.v.p)->last); return 1; }
FX_KEPT_FN(fx_v_range_excl) { *out = sp_box_bool(((const sp_Range *)r.v.p)->excl != 0); return 1; }
FX_KEPT_FN(fx_v_range_size) {
  const sp_Range *g = (const sp_Range *)r.v.p;
  const sp_int last = g->excl ? g->last - 1 : g->last;
  *out = sp_box_int(last >= g->first ? last - g->first + 1 : 0);
  return 1;
}
FX_KEPT_FN(fx_v_match_aref) { *out = sp_poly_md_group((sp_MatchData *)r.v.p, argv[0]); return 1; }
FX_KEPT_FN(fx_v_time_utc) { *out = sp_box_bool(((const sp_Time *)r.v.p)->is_utc == 1); return 1; }
FX_KEPT_FN(fx_v_range_cover) {
  const sp_Range *g = (const sp_Range *)r.v.p;
  const sp_int x = argv[0].v.i;
  *out = sp_box_bool(x >= g->first && (g->excl ? x < g->last : x <= g->last));
  return 1;
}

/* ---- the methods with a block, on an Array, a Range of two Integers or a Hash ---- */

typedef struct {
  const sp_PolyArray *a;   /* an Array, read live: the block can append to it */
  sp_PolyPolyHash *h;
  sp_int i, last;          /* the next place in an Array, or the next Integer of a Range and its last */
  int mark;                /* the walk of a Hash (fx_hash_walk) */
  int two;                 /* the block takes the key and the value of a pair: no Array is made for it */
  sp_RbVal k, v;           /* the element is v, or k and v with two set */
} FxVSeq;

static void fx_v_close(FxVSeq *s) { fx_hash_walked(&s->mark); }

/* Whether the block takes a pair apart into its first two parameters. */
static int fx_v_two(const FxBlock *b) {
  if (b->cfn || !b->node || b->lambda || !PM_NODE_TYPE_P(b->node, PM_BLOCK_NODE)) return 0;
  const pm_node_t *params = ((const pm_block_node_t *)b->node)->parameters;
  if (!params || !PM_NODE_TYPE_P(params, PM_BLOCK_PARAMETERS_NODE)) return 0;
  const pm_parameters_node_t *ps = ((const pm_block_parameters_node_t *)params)->parameters;
  return ps && ps->requireds.size == 2 && PM_NODE_TYPE_P(ps->requireds.nodes[0], PM_REQUIRED_PARAMETER_NODE) &&
         PM_NODE_TYPE_P(ps->requireds.nodes[1], PM_REQUIRED_PARAMETER_NODE) && !ps->optionals.size && !ps->rest &&
         !ps->posts.size && !ps->keywords.size && !ps->keyword_rest && !ps->block;
}

/* Answers 0 for a Range up to the end of the words, which the stage counts. */
static int fx_v_open(FxVSeq *s, sp_RbVal r) {
  *s = (FxVSeq){ .mark = -1, .last = -1 };
  if (r.cls_id == SP_BUILTIN_POLY_ARRAY) {
    s->a = FX_V_ARY(r);
  } else if (r.cls_id == SP_BUILTIN_POLY_POLY_HASH) {
    s->h = FX_V_HASH(r);
    s->mark = fx_hash_walk(s->h);
  } else {
    const sp_Range *g = (const sp_Range *)r.v.p;
    if (g->last == INT64_MAX || g->last == INT64_MIN) return 0;
    s->i = g->first;
    s->last = g->excl ? g->last - 1 : g->last;
  }
  return 1;
}

static inline int fx_v_next(FxVSeq *s) {
  if (s->a) {
    if (s->i >= s->a->len) return 0;
    s->v = s->a->data[s->i++];
  } else if (!s->h) {
    if (s->i > s->last) return 0;
    s->v = sp_box_int(s->i++);
  } else {
    const sp_int at = fx_hash_step(s->h, s->mark);
    if (at < 0) return 0;
    s->k = s->h->keys[at];
    s->v = s->h->vals[at];
    if (!s->two) s->v = fx_pair(s->k, s->v);
  }
  return 1;
}

static inline sp_RbVal fx_v_yield(FxVSeq *s, FxLoop *lp, const FxBlock *b) {
  return s->two ? fx_ly2(lp, b, s->k, s->v) : fx_ly1(lp, b, s->v);
}

/* The walk s of r, with the loop lp of the block. */
#define FX_V_WALK(s, lp)                 \
  FxVSeq SP_CLEANUP(fx_v_close) s;       \
  if (!fx_v_open(&s, r)) return FX_V_STAGE; \
  SP_GC_ROOT_RBVAL(r);                   \
  SP_GC_ROOT_RBVAL(s.k);                 \
  SP_GC_ROOT_RBVAL(s.v);                 \
  FX_LOOP(lp)

/* a break, a next out of a loop, a return: the call ends */
#define FX_STOP() do { if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; } } while (0)

/* The loop in machine code (jit.c). */
#define FX_V_LOOP() do { if (fx_jit_loop(r, name, argc, argv, blk, out)) return 1; } while (0)

FX_KEPT_FN(fx_v_each) {
  FX_V_LOOP();
  FX_V_WALK(s, lp);
  s.two = s.h && fx_v_two(blk);
  while (fx_v_next(&s)) { fx_v_yield(&s, &lp, blk); FX_STOP(); }
  *out = r;
  return 1;
}
FX_KEPT_FN(fx_v_each_with_index) {
  FX_V_LOOP();
  FX_V_WALK(s, lp);
  for (sp_int i = 0; fx_v_next(&s); i++) { fx_ly2(&lp, blk, s.v, sp_box_int(i)); FX_STOP(); }
  *out = r;
  return 1;
}
FX_KEPT_FN(fx_v_each_with_object) {
  sp_RbVal memo = argv[0];
  SP_GC_ROOT_RBVAL(memo);
  FX_V_WALK(s, lp);
  while (fx_v_next(&s)) { fx_ly2(&lp, blk, s.v, memo); FX_STOP(); }
  *out = memo;
  return 1;
}
FX_KEPT_FN(fx_v_inject) {
  sp_RbVal a = argc ? argv[0] : sp_box_nil();
  SP_GC_ROOT_RBVAL(a);
  FX_V_WALK(s, lp);
  if (!argc && fx_v_next(&s)) a = s.v;
  while (fx_v_next(&s)) { a = fx_ly2(&lp, blk, a, s.v); FX_STOP(); }
  *out = a;
  return 1;
}

/* The collectors (fx_collector_kind) that answer an Array of what the block tells. */
static int fx_v_collect(int k, sp_RbVal r, const FxBlock *blk, sp_RbVal *out) {
  FX_V_WALK(s, lp);
  s.two = s.h && fx_v_two(blk);
  sp_PolyArray *acc = sp_PolyArray_new();
  SP_GC_ROOT(acc);
  while (fx_v_next(&s)) {
    const sp_RbVal y = fx_v_yield(&s, &lp, blk);
    FX_STOP();
    if (k == 1) sp_PolyArray_push(acc, y);
    else fx_collect(k, acc, s.v, y);
  }
  *out = sp_box_poly_array(acc);
  return 1;
}
FX_KEPT_FN(fx_v_map) { FX_V_LOOP(); return fx_v_collect(1, r, blk, out); }
FX_KEPT_FN(fx_v_flat_map) { return fx_v_collect(2, r, blk, out); }
FX_KEPT_FN(fx_v_select) { FX_V_LOOP(); return fx_v_collect(3, r, blk, out); }
FX_KEPT_FN(fx_v_reject) { FX_V_LOOP(); return fx_v_collect(4, r, blk, out); }
FX_KEPT_FN(fx_v_filter_map) { return fx_v_collect(5, r, blk, out); }

/* find, any?, all? and none?: the walk ends at the first element whose answer tells */
FX_KEPT_FN(fx_v_find) {
  FX_V_LOOP();
  FX_V_WALK(s, lp);
  s.two = s.h && fx_v_two(blk);
  const int find = name[0] == 'f' || name[0] == 'd', all = name[1] == 'l';
  while (fx_v_next(&s)) {
    const sp_RbVal y = fx_v_yield(&s, &lp, blk);
    FX_STOP();
    if (sp_poly_truthy(y) == all) continue;
    *out = find ? s.two ? fx_pair(s.k, s.v) : s.v : sp_box_bool(name[1] == 'n');
    return 1;
  }
  *out = find ? sp_box_nil() : sp_box_bool(name[1] != 'n');
  return 1;
}

/* Hash alone */
FX_KEPT_FN(fx_v_hash_sift) {
  SP_GC_ROOT_RBVAL(r);
  return fx_hash_sift(FX_V_HASH(r), name[0] == 'f' ? 's' : name[0], blk, out);
}
FX_KEPT_FN(fx_v_hash_rekey) {
  SP_GC_ROOT_RBVAL(r);
  return fx_hash_rekey(FX_V_HASH(r), blk, out);
}
FX_KEPT_FN(fx_v_each_of_pair) {   /* each_key and each_value */
  sp_PolyPolyHash *h = FX_V_HASH(r);
  SP_GC_ROOT(h);
  FX_LOOP(lp);
  FX_HASH_WALK(mark, h);
  for (sp_int s; (s = fx_hash_step(h, mark)) >= 0;) { fx_ly1(&lp, blk, name[5] == 'k' ? h->keys[s] : h->vals[s]); FX_STOP(); }
  *out = r;
  return 1;
}

/* Integer#times, #upto and #downto */
static int fx_v_count(sp_RbVal r, sp_int from, sp_int to, int step, const FxBlock *blk, sp_RbVal *out) {
  if (to >= INT64_MAX - 1 || to <= INT64_MIN + 1) return FX_V_STAGE;
  FX_LOOP(lp);
  for (sp_int i = from; step > 0 ? i <= to : i >= to; i += step) { fx_ly1(&lp, blk, sp_box_int(i)); FX_STOP(); }
  *out = r;
  return 1;
}
FX_KEPT_FN(fx_v_times) { FX_V_LOOP(); return fx_v_count(r, 0, r.v.i <= 0 ? -1 : r.v.i - 1, 1, blk, out); }
FX_KEPT_FN(fx_v_upto) { FX_V_LOOP(); return fx_v_count(r, r.v.i, argv[0].v.i, name[0] == 'u' ? 1 : -1, blk, out); }
#undef FX_STOP

/* send, __send__ and public_send of any builtin value */
FX_KEPT_FN(fx_v_send) {
  const char *to = fx_name_arg(argv[0]);
  if (!fx_kept_call(r, fx_name_sym(to), argc - 1, argv + 1, blk, 1, out))
    *out = fx_send_v(r, to, argc - 1, argv + 1, blk, name[0] == 'p' ? 2 : 0, NULL);
  return 1;
}

#define FX_K(k) (1u << FX_VK_##k)
#define FX_K_SEQ (FX_K(ARY) | FX_K(RANGE))
#define FX_K_WORD (FX_K(NIL) | FX_K(TRUE) | FX_K(FALSE))
#define FX_K_NUM (FX_K(INT) | FX_K(FLT))
#define FX_K_COLL (FX_K(STR) | FX_K(ARY) | FX_K(HASH))
#define FX_K_VALUE (FX_K_NUM | FX_K_WORD | FX_K(SYM))
#define FX_K_ALL (FX_K_VALUE | FX_K_COLL | FX_K(RANGE) | FX_K(TIME) | FX_K(REGEX) | FX_K(MATCH) | FX_K(BIG))

/* The kinds of the first argument that a row takes, by tag; FX_A_STR is a plain String, FX_A_STR_SUB an instance of a
   subclass of it, FX_A_ANY any builtin value. */
enum { FX_A_INT = 1 << SP_TAG_INT, FX_A_FLT = 1 << SP_TAG_FLT, FX_A_SYM = 1 << SP_TAG_SYM, FX_A_CLASS = 1 << SP_TAG_CLASS,
       FX_A_STR = 1 << 10, FX_A_ARY = 1 << 11, FX_A_HASH = 1 << 12, FX_A_RANGE = 1 << 13, FX_A_REGEX = 1 << 14,
       FX_A_STR_SUB = 1 << 15, FX_A_BIG = 1 << SP_TAG_BIGINT, FX_A_NOT_NUM = 1 << SP_TAG_NIL | 1 << SP_TAG_BOOL | FX_A_SYM, FX_A_WORD = FX_A_NOT_NUM | FX_A_INT | FX_A_FLT, FX_A_ANY = 0xffff };

/* The rows of one name stay together. blk: 0 for a call with no block, 1 with one, 2 for either. */
static const struct FxKeptRow {
  const char *name;
  FxKeptFn fn;
  uint16_t kinds, arg;
  uint8_t argc, blk, flags;
} fx_kept_rows[] = {
  { "!", fx_v_not, FX_K_ALL, 0, 0, 0, FX_KF_CHECK },
  { "nil?", fx_v_nil_p, FX_K_ALL, 0, 0, 0, FX_KF_CHECK },
  { "is_a?", fx_v_is_a, FX_K_ALL, FX_A_CLASS, 1, 0, FX_KF_CHECK },
  { "kind_of?", fx_v_is_a, FX_K_ALL, FX_A_CLASS, 1, 0, FX_KF_CHECK },
  { "equal?", fx_v_equal, FX_K_ALL, FX_A_ANY, 1, 0, FX_KF_CHECK | FX_KF_ANY },
  { "itself", fx_v_self, FX_K_ALL, 0, 0, 0, FX_KF_CHECK },
  { "send", fx_v_send, FX_K_ALL, FX_A_SYM | FX_A_STR, 1, 2, FX_KF_ANY },
  { "send", fx_v_send, FX_K_ALL, FX_A_SYM | FX_A_STR, 2, 2, FX_KF_ANY },
  { "send", fx_v_send, FX_K_ALL, FX_A_SYM | FX_A_STR, 3, 2, FX_KF_ANY },
  { "__send__", fx_v_send, FX_K_ALL, FX_A_SYM | FX_A_STR, 1, 2, FX_KF_ANY },
  { "__send__", fx_v_send, FX_K_ALL, FX_A_SYM | FX_A_STR, 2, 2, FX_KF_ANY },
  { "__send__", fx_v_send, FX_K_ALL, FX_A_SYM | FX_A_STR, 3, 2, FX_KF_ANY },
  { "public_send", fx_v_send, FX_K_ALL, FX_A_SYM | FX_A_STR, 1, 2, FX_KF_ANY | FX_KF_ENTRY },
  { "public_send", fx_v_send, FX_K_ALL, FX_A_SYM | FX_A_STR, 2, 2, FX_KF_ANY | FX_KF_ENTRY },
  { "public_send", fx_v_send, FX_K_ALL, FX_A_SYM | FX_A_STR, 3, 2, FX_KF_ANY | FX_KF_ENTRY },
  { "frozen?", fx_v_frozen, FX_K_VALUE | FX_K_COLL | FX_K(BIG), 0, 0, 0, FX_KF_CHECK },
  { "freeze", fx_v_freeze, FX_K_VALUE | FX_K_COLL, 0, 0, 0, 0 },
  { "hash", fx_v_hash, FX_K_VALUE | FX_K(STR), 0, 0, 0, FX_KF_CHECK },
  { "hash", fx_v_hash, FX_K(ARY) | FX_K(HASH), 0, 0, 0, FX_KF_ENTRY },
  { "dup", fx_v_self, FX_K_VALUE | FX_K(BIG), 0, 0, 0, FX_KF_CHECK },
  { "dup", fx_v_dup, FX_K_COLL, 0, 0, 0, 0 },
  { "dup", fx_v_time_dup, FX_K(TIME), 0, 0, 0, 0 },
  { "clone", fx_v_self, FX_K_VALUE | FX_K(BIG), 0, 0, 0, FX_KF_CHECK },
  { "clone", fx_v_dup, FX_K_COLL, 0, 0, 0, 0 },
  { "==", fx_v_word_eq, FX_K_WORD | FX_K(SYM), FX_A_ANY, 1, 0, FX_KF_CHECK | FX_KF_ANY },
  { "==", fx_v_str_eq, FX_K(STR), FX_A_STR | FX_A_WORD, 1, 0, FX_KF_CHECK },
  { "==", fx_v_num_eq, FX_K_NUM, FX_A_INT | FX_A_FLT, 1, 0, FX_KF_CHECK },
  { "==", fx_v_big_eq, FX_K(BIG), FX_A_INT | FX_A_FLT | FX_A_BIG, 1, 0, FX_KF_CHECK },
  { "==", fx_v_big_eq, FX_K(INT), FX_A_BIG, 1, 0, FX_KF_CHECK },
  { "==", fx_v_num_other, FX_K_NUM, FX_A_STR | FX_A_NOT_NUM, 1, 0, FX_KF_CHECK | FX_KF_ARG_EQ },
  { "==", fx_v_ary_eq, FX_K(ARY), FX_A_ARY | FX_A_STR | FX_A_HASH | FX_A_WORD, 1, 0, FX_KF_ENTRY },
  { "eql?", fx_v_eql, FX_K_VALUE | FX_K(STR), FX_A_STR | FX_A_WORD, 1, 0, FX_KF_CHECK },
  { "===", fx_v_word_eq, FX_K_WORD | FX_K(SYM), FX_A_ANY, 1, 0, FX_KF_CHECK | FX_KF_ANY },
  { "===", fx_v_str_eq, FX_K(STR), FX_A_STR | FX_A_WORD, 1, 0, FX_KF_CHECK },
  { "===", fx_v_num_eq, FX_K_NUM, FX_A_INT | FX_A_FLT, 1, 0, FX_KF_CHECK },
  { "===", fx_v_num_other, FX_K_NUM, FX_A_STR | FX_A_NOT_NUM, 1, 0, FX_KF_CHECK | FX_KF_ARG_EQ },
  { "===", fx_v_range_cover, FX_K(RANGE), FX_A_INT, 1, 0, FX_KF_CHECK },
  { "!=", fx_v_word_ne, FX_K_WORD | FX_K(SYM), FX_A_ANY, 1, 0, FX_KF_CHECK | FX_KF_ANY },
  { "!=", fx_v_str_ne, FX_K(STR), FX_A_STR | FX_A_WORD, 1, 0, FX_KF_CHECK },
  { "!=", fx_v_num_eq, FX_K_NUM, FX_A_INT | FX_A_FLT, 1, 0, FX_KF_CHECK },
  { "!=", fx_v_num_other, FX_K_NUM, FX_A_STR | FX_A_NOT_NUM, 1, 0, FX_KF_CHECK | FX_KF_ARG_EQ },
  { "!=", fx_v_ary_eq, FX_K(ARY), FX_A_ARY | FX_A_STR | FX_A_HASH | FX_A_WORD, 1, 0, FX_KF_ENTRY },
  { "<=>", fx_v_big_cmp, FX_K(BIG), FX_A_INT | FX_A_BIG, 1, 0, FX_KF_CHECK },
  { "<=>", fx_v_big_cmp, FX_K(INT), FX_A_BIG, 1, 0, FX_KF_CHECK },
  { "<=>", fx_v_num_cmp, FX_K_NUM, FX_A_INT | FX_A_FLT, 1, 0, FX_KF_CHECK },
  { "<=>", fx_v_str_cmp, FX_K(STR), FX_A_STR, 1, 0, FX_KF_CHECK },
  { "even?", fx_v_int_even, FX_K(INT), 0, 0, 0, FX_KF_CHECK },
  { "odd?", fx_v_int_odd, FX_K(INT), 0, 0, 0, FX_KF_CHECK },
  { "zero?", fx_v_num_zero, FX_K_NUM, 0, 0, 0, FX_KF_CHECK },
  { "to_i", fx_v_self, FX_K(INT), 0, 0, 0, FX_KF_CHECK },
  { "to_i", fx_v_flt_to_i, FX_K(FLT), 0, 0, 0, FX_KF_CHECK },
  { "to_i", fx_v_str_to_i, FX_K(STR), 0, 0, 0, FX_KF_CHECK },
  { "to_f", fx_v_int_to_f, FX_K(INT), 0, 0, 0, FX_KF_CHECK },
  { "to_f", fx_v_self, FX_K(FLT), 0, 0, 0, FX_KF_CHECK },
  { "to_s", fx_v_to_s, FX_K(INT) | FX_K_WORD, 0, 0, 0, FX_KF_CHECK },
  { "to_s", fx_v_self, FX_K(STR), 0, 0, 0, FX_KF_CHECK },
  { "to_s", fx_v_sym_to_s, FX_K(SYM), 0, 0, 0, FX_KF_CHECK },
  { "to_str", fx_v_self, FX_K(STR), 0, 0, 0, FX_KF_CHECK },
  { "to_sym", fx_v_self, FX_K(SYM), 0, 0, 0, FX_KF_CHECK },
  { "to_proc", fx_v_sym_to_proc, FX_K(SYM), 0, 0, 0, FX_KF_ENTRY },
  { "to_a", fx_v_self, FX_K(ARY), 0, 0, 0, FX_KF_CHECK },
  { "-@", fx_v_num_neg, FX_K_NUM, 0, 0, 0, FX_KF_CHECK },
  { "+@", fx_v_self, FX_K_NUM, 0, 0, 0, FX_KF_CHECK },
  { "+@", fx_v_str_plus, FX_K(STR), 0, 0, 0, FX_KF_CHECK },
  { "succ", fx_v_int_succ, FX_K(INT), 0, 0, 0, FX_KF_CHECK },
  { "pred", fx_v_int_pred, FX_K(INT), 0, 0, 0, FX_KF_CHECK },
  { "chr", fx_v_int_chr, FX_K(INT), 0, 0, 0, FX_KF_CHECK | FX_KF_ENTRY },
  { "+", fx_v_num_add, FX_K_NUM, FX_A_INT | FX_A_FLT, 1, 0, FX_KF_CHECK },
  { "+", fx_v_str_add, FX_K(STR), FX_A_STR, 1, 0, FX_KF_CHECK },
  { "-", fx_v_num_sub, FX_K_NUM, FX_A_INT | FX_A_FLT, 1, 0, FX_KF_CHECK },
  { "*", fx_v_num_mul, FX_K_NUM, FX_A_INT | FX_A_FLT, 1, 0, FX_KF_CHECK },
  { "/", fx_v_num_div, FX_K_NUM, FX_A_INT | FX_A_FLT, 1, 0, FX_KF_CHECK },
  { "<", fx_v_big_order, FX_K(BIG), FX_A_INT | FX_A_FLT | FX_A_BIG, 1, 0, FX_KF_CHECK },
  { "<", fx_v_big_order, FX_K(INT), FX_A_BIG, 1, 0, FX_KF_CHECK },
  { "<", fx_v_num_lt, FX_K_NUM, FX_A_INT | FX_A_FLT, 1, 0, FX_KF_CHECK },
  { "<", fx_v_str_order, FX_K(STR), FX_A_STR, 1, 0, FX_KF_CHECK | FX_KF_CMP },
  { "<=", fx_v_big_order, FX_K(BIG), FX_A_INT | FX_A_FLT | FX_A_BIG, 1, 0, FX_KF_CHECK },
  { "<=", fx_v_big_order, FX_K(INT), FX_A_BIG, 1, 0, FX_KF_CHECK },
  { "<=", fx_v_num_le, FX_K_NUM, FX_A_INT | FX_A_FLT, 1, 0, FX_KF_CHECK },
  { "<=", fx_v_str_order, FX_K(STR), FX_A_STR, 1, 0, FX_KF_CHECK | FX_KF_CMP },
  { ">", fx_v_big_order, FX_K(BIG), FX_A_INT | FX_A_FLT | FX_A_BIG, 1, 0, FX_KF_CHECK },
  { ">", fx_v_big_order, FX_K(INT), FX_A_BIG, 1, 0, FX_KF_CHECK },
  { ">", fx_v_num_gt, FX_K_NUM, FX_A_INT | FX_A_FLT, 1, 0, FX_KF_CHECK },
  { ">", fx_v_str_order, FX_K(STR), FX_A_STR, 1, 0, FX_KF_CHECK | FX_KF_CMP },
  { ">=", fx_v_big_order, FX_K(BIG), FX_A_INT | FX_A_FLT | FX_A_BIG, 1, 0, FX_KF_CHECK },
  { ">=", fx_v_big_order, FX_K(INT), FX_A_BIG, 1, 0, FX_KF_CHECK },
  { ">=", fx_v_num_ge, FX_K_NUM, FX_A_INT | FX_A_FLT, 1, 0, FX_KF_CHECK },
  { ">=", fx_v_str_order, FX_K(STR), FX_A_STR, 1, 0, FX_KF_CHECK | FX_KF_CMP },
  { "length", fx_v_str_length, FX_K(STR), 0, 0, 0, FX_KF_CHECK },
  { "length", fx_v_hash_size, FX_K(HASH), 0, 0, 0, FX_KF_CHECK },
  { "size", fx_v_str_length, FX_K(STR), 0, 0, 0, FX_KF_CHECK },
  { "size", fx_v_hash_size, FX_K(HASH), 0, 0, 0, FX_KF_CHECK },
  { "size", fx_v_range_size, FX_K(RANGE), 0, 0, 0, FX_KF_CHECK },
  { "bytesize", fx_v_str_bytesize, FX_K(STR), 0, 0, 0, FX_KF_CHECK },
  { "empty?", fx_v_str_empty, FX_K(STR), 0, 0, 0, FX_KF_CHECK },
  { "empty?", fx_v_ary_empty, FX_K(ARY), 0, 0, 0, FX_KF_CHECK },
  { "empty?", fx_v_hash_empty, FX_K(HASH), 0, 0, 0, FX_KF_CHECK },
  { "empty?", fx_v_sym_empty, FX_K(SYM), 0, 0, 0, FX_KF_CHECK },
  { "name", fx_v_sym_name, FX_K(SYM), 0, 0, 0, FX_KF_CHECK },
  { "b", fx_v_str_b, FX_K(STR), 0, 0, 0, FX_KF_CHECK },
  { "force_encoding", fx_v_str_force_encoding, FX_K(STR), FX_A_ANY, 1, 0, FX_KF_CHANGE | FX_KF_ANY },
  { "match?", fx_v_match_p, FX_K(STR), FX_A_REGEX, 1, 0, FX_KF_CHECK },
  { "match?", fx_v_match_p, FX_K(REGEX), FX_A_STR, 1, 0, FX_KF_CHECK },
  { "sub!", fx_v_str_subst, FX_K(STR), FX_A_REGEX, 2, 0, FX_KF_CHANGE },
  { "gsub!", fx_v_str_subst, FX_K(STR), FX_A_REGEX, 2, 0, FX_KF_CHANGE },
  { "encoding", fx_v_str_encoding, FX_K(STR), 0, 0, 0, FX_KF_CHECK },
  { "encoding", fx_v_sym_encoding, FX_K(SYM), 0, 0, 0, FX_KF_CHECK },
  { "<<", fx_v_str_append, FX_K(STR), FX_A_STR | FX_A_STR_SUB, 1, 0, FX_KF_CHANGE | FX_KF_LAST },
  { "<<", fx_v_str_append_int, FX_K(STR), FX_A_INT, 1, 0, FX_KF_CHANGE },
  { "upcase", fx_v_str_case, FX_K(STR), 0, 0, 0, FX_KF_CHECK },
  { "downcase", fx_v_str_case, FX_K(STR), 0, 0, 0, FX_KF_CHECK },
  { "concat", fx_v_str_concat, FX_K(STR), FX_A_STR, 1, 0, FX_KF_ENTRY | FX_KF_CHANGE },
  { "prepend", fx_v_str_concat, FX_K(STR), FX_A_STR, 1, 0, FX_KF_ENTRY | FX_KF_CHANGE },
  { "replace", fx_v_str_replace, FX_K(STR), FX_A_STR, 1, 0, FX_KF_ENTRY | FX_KF_CHANGE },
  { "insert", fx_v_str_aset, FX_K(STR), FX_A_INT, 2, 0, FX_KF_ENTRY | FX_KF_CHANGE },
  { "[]=", fx_v_str_aset, FX_K(STR), FX_A_INT, 2, 0, FX_KF_ENTRY | FX_KF_CHANGE },
  { "include?", fx_v_str_include, FX_K(STR), FX_A_STR, 1, 0, FX_KF_CHECK },
  { "include?", fx_v_ary_include, FX_K(ARY), FX_A_ANY, 1, 0, FX_KF_ENTRY | FX_KF_ANY },
  { "include?", fx_v_hash_key_p, FX_K(HASH), FX_A_INT | FX_A_FLT | FX_A_SYM | FX_A_STR, 1, 0, FX_KF_CHECK },
  { "include?", fx_v_range_cover, FX_K(RANGE), FX_A_INT, 1, 0, FX_KF_CHECK },
  { "member?", fx_v_hash_key_p, FX_K(HASH), FX_A_INT | FX_A_FLT | FX_A_SYM | FX_A_STR, 1, 0, FX_KF_CHECK },
  { "member?", fx_v_range_cover, FX_K(RANGE), FX_A_INT, 1, 0, FX_KF_CHECK },
  { "cover?", fx_v_range_cover, FX_K(RANGE), FX_A_INT, 1, 0, FX_KF_CHECK },
  { "key?", fx_v_hash_key_p, FX_K(HASH), FX_A_INT | FX_A_FLT | FX_A_SYM | FX_A_STR, 1, 0, FX_KF_CHECK },
  { "has_key?", fx_v_hash_key_p, FX_K(HASH), FX_A_INT | FX_A_FLT | FX_A_SYM | FX_A_STR, 1, 0, FX_KF_CHECK },
  { "fetch", fx_v_hash_fetch, FX_K(HASH), FX_A_INT | FX_A_FLT | FX_A_SYM | FX_A_STR, 1, 2, 0 },
  { "fetch", fx_v_hash_fetch, FX_K(HASH), FX_A_INT | FX_A_FLT | FX_A_SYM | FX_A_STR, 2, 0, FX_KF_LAST },
  { "dig", fx_v_dig, FX_K(ARY) | FX_K(HASH), FX_A_WORD | FX_A_STR, 1, 0, FX_KF_CHECK },
  { "dig", fx_v_dig, FX_K(ARY) | FX_K(HASH), FX_A_WORD | FX_A_STR, 2, 0, FX_KF_CHECK },
  { "dig", fx_v_dig, FX_K(ARY) | FX_K(HASH), FX_A_WORD | FX_A_STR, 3, 0, FX_KF_CHECK },
  { "delete", fx_v_hash_delete, FX_K(HASH), FX_A_INT | FX_A_FLT | FX_A_SYM | FX_A_STR, 1, 2, FX_KF_CHANGE },
  { "merge", fx_v_hash_merge, FX_K(HASH), FX_A_HASH, 1, 2, FX_KF_ENTRY },
  { "start_with?", fx_v_sym_affix, FX_K(SYM), FX_A_STR, 1, 0, FX_KF_CHECK },
  { "start_with?", fx_v_str_affix, FX_K(STR), FX_A_STR, 1, 0, FX_KF_CHECK },
  { "end_with?", fx_v_sym_affix, FX_K(SYM), FX_A_STR, 1, 0, FX_KF_CHECK },
  { "end_with?", fx_v_str_affix, FX_K(STR), FX_A_STR, 1, 0, FX_KF_CHECK },
  { "[]", fx_v_str_aref, FX_K(STR), FX_A_INT | FX_A_RANGE, 1, 0, FX_KF_CHECK },
  { "[]", fx_v_str_aref_str, FX_K(STR), FX_A_STR, 1, 0, FX_KF_CHECK | FX_KF_ENTRY },
  { "[]", fx_v_str_slice, FX_K(STR), FX_A_INT, 2, 0, FX_KF_CHECK },
  { "[]", fx_v_match_aref, FX_K(MATCH), FX_A_INT, 1, 0, FX_KF_CHECK },
  { "getbyte", fx_v_str_getbyte, FX_K(STR), FX_A_INT, 1, 0, FX_KF_CHECK },
  { "setbyte", fx_v_str_setbyte, FX_K(STR), FX_A_INT, 2, 0, FX_KF_CHANGE },
  { "split", fx_v_str_split, FX_K(STR), FX_A_STR, 1, 0, FX_KF_CHECK | FX_KF_ENTRY },
  { "join", fx_v_ary_join, FX_K(ARY), 0, 0, 0, FX_KF_ENTRY },
  { "join", fx_v_ary_join, FX_K(ARY), FX_A_ANY, 1, 0, FX_KF_ENTRY | FX_KF_ANY },
  { "first", fx_v_ary_first, FX_K(ARY), 0, 0, 0, FX_KF_CHECK },
  { "first", fx_v_range_first, FX_K(RANGE), 0, 0, 0, FX_KF_CHECK },
  { "last", fx_v_ary_last, FX_K(ARY), 0, 0, 0, FX_KF_CHECK },
  { "last", fx_v_range_last, FX_K(RANGE), 0, 0, 0, FX_KF_CHECK },
  { "begin", fx_v_range_first, FX_K(RANGE), 0, 0, 0, FX_KF_CHECK },
  { "end", fx_v_range_last, FX_K(RANGE), 0, 0, 0, FX_KF_CHECK },
  { "exclude_end?", fx_v_range_excl, FX_K(RANGE), 0, 0, 0, FX_KF_CHECK },
  { "push", fx_v_ary_push, FX_K(ARY), FX_A_ANY, 1, 0, FX_KF_CHANGE | FX_KF_ANY },
  { "append", fx_v_ary_push, FX_K(ARY), FX_A_ANY, 1, 0, FX_KF_CHANGE | FX_KF_ANY },
  { "utc?", fx_v_time_utc, FX_K(TIME), 0, 0, 0, FX_KF_CHECK },
  { "gmt?", fx_v_time_utc, FX_K(TIME), 0, 0, 0, FX_KF_CHECK },
  { "pop", fx_v_ary_pop, FX_K(ARY), 0, 0, 0, FX_KF_CHANGE },
  { "shift", fx_v_ary_pop, FX_K(ARY), 0, 0, 0, FX_KF_CHANGE },
  { "each", fx_v_each, FX_K_SEQ | FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "each_pair", fx_v_each, FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "each_with_index", fx_v_each_with_index, FX_K_SEQ | FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "each_with_object", fx_v_each_with_object, FX_K_SEQ | FX_K(HASH), FX_A_ANY, 1, 1, FX_KF_ENTRY | FX_KF_ANY },
  { "map", fx_v_map, FX_K_SEQ | FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "collect", fx_v_map, FX_K_SEQ | FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "flat_map", fx_v_flat_map, FX_K_SEQ | FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "filter_map", fx_v_filter_map, FX_K_SEQ | FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "select", fx_v_select, FX_K_SEQ, 0, 0, 1, FX_KF_ENTRY },
  { "select", fx_v_hash_sift, FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "filter", fx_v_select, FX_K_SEQ, 0, 0, 1, FX_KF_ENTRY },
  { "filter", fx_v_hash_sift, FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "reject", fx_v_reject, FX_K_SEQ, 0, 0, 1, FX_KF_ENTRY },
  { "reject", fx_v_hash_sift, FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "transform_values", fx_v_hash_sift, FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "transform_keys", fx_v_hash_rekey, FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "each_key", fx_v_each_of_pair, FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "each_value", fx_v_each_of_pair, FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "find", fx_v_find, FX_K_SEQ | FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "detect", fx_v_find, FX_K_SEQ | FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "any?", fx_v_ary_any, FX_K(ARY), 0, 0, 0, FX_KF_CHECK },
  { "any?", fx_v_find, FX_K_SEQ | FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "all?", fx_v_find, FX_K_SEQ | FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "none?", fx_v_ary_any, FX_K(ARY), 0, 0, 0, FX_KF_CHECK },
  { "none?", fx_v_find, FX_K_SEQ | FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "inject", fx_v_inject, FX_K_SEQ | FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "inject", fx_v_inject, FX_K_SEQ | FX_K(HASH), FX_A_ANY, 1, 1, FX_KF_ENTRY | FX_KF_ANY },
  { "reduce", fx_v_inject, FX_K_SEQ | FX_K(HASH), 0, 0, 1, FX_KF_ENTRY },
  { "reduce", fx_v_inject, FX_K_SEQ | FX_K(HASH), FX_A_ANY, 1, 1, FX_KF_ENTRY | FX_KF_ANY },
  { "times", fx_v_times, FX_K(INT), 0, 0, 1, FX_KF_ENTRY },
  { "upto", fx_v_upto, FX_K(INT), FX_A_INT, 1, 1, FX_KF_ENTRY },
  { "downto", fx_v_upto, FX_K(INT), FX_A_INT, 1, 1, FX_KF_ENTRY },
};

/* ---- the table ---- */

/* The kind of the receiver for fx_kept_call, or FX_VK_NONE. */
static inline unsigned fx_kept_kind(sp_RbVal r) {
  switch (r.tag) {
  case SP_TAG_INT: return FX_VK_INT;
  case SP_TAG_FLT: return FX_VK_FLT;
  case SP_TAG_SYM: return FX_VK_SYM;
  case SP_TAG_NIL: return FX_VK_NIL;
  case SP_TAG_BIGINT: return FX_VK_BIG;
  case SP_TAG_BOOL: return r.v.b ? FX_VK_TRUE : FX_VK_FALSE;
  case SP_TAG_OBJ: break;
  default: return FX_VK_NONE;
  }
  if (!r.v.p) return FX_VK_NONE;
  unsigned k;
  switch (r.cls_id) {
  case SP_BUILTIN_STRBUF: k = FX_VK_STR; break;
  case SP_BUILTIN_POLY_ARRAY: k = FX_VK_ARY; break;
  case SP_BUILTIN_POLY_POLY_HASH: k = FX_VK_HASH; break;
  case SP_BUILTIN_RANGE: {
    const sp_Range *g = (const sp_Range *)r.v.p;
    if (g->nobeg | g->noend | g->fe) return FX_VK_NONE;   /* (other stages have the methods of an open one) */
    k = FX_VK_RANGE;
    break;
  }
  case SP_BUILTIN_TIME:
    if (fx_ntime_zones) return FX_VK_NONE;   /* (a Time in a zone of the program) */
    k = FX_VK_TIME;
    break;
  case SP_BUILTIN_REGEX: k = FX_VK_REGEX; break;
  case SP_BUILTIN_MATCHDATA: k = FX_VK_MATCH; break;
  case SP_BUILTIN_IO: {
    const sp_File *f = (const sp_File *)r.v.p;
    /* (a socket, a File::Stat, whose mode is a word, and the streams of a program with an IO.popen have ways of their own) */
    if (f->is_sock || (f->mode && (f->mode[0] == 's' || f->mode[0] == 'l')) || L.popens.tag != SP_TAG_NIL) return FX_VK_NONE;
    k = f->is_file ? FX_VK_FILE : FX_VK_IO;
    break;
  }
  default: return FX_VK_NONE;
  }
  if (r.v.p == fx_lp.key || fx_builtin_sub(r)) return FX_VK_NONE;
  if (SP_UNLIKELY(*fx_singleton_word(r.cls_id) & fx_singleton_bit(r.cls_id)) && fx_singleton_of(r, 0)) return FX_VK_NONE;
  return k;
}

/* The kind of an argument, in 8 bits. An object of the program is FX_ARG_OBJECT, and so are the values that a
   method converts or asks as one. */
enum { FX_ARG_BUILTIN = 0x40, FX_ARG_SUB = 0x80, FX_ARG_OBJECT = 0xff };
static inline uint64_t fx_kept_arg(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ) return (uint64_t)v.tag + 1;
  if (v.cls_id >= 0 || v.cls_id <= -FX_ARG_BUILTIN + 1 || v.cls_id == SP_BUILTIN_OBJ_RANGE || !v.v.p || v.v.p == fx_lp.key)
    return FX_ARG_OBJECT;
  const uint64_t k = FX_ARG_BUILTIN | (uint64_t)-v.cls_id;
  return fx_builtin_sub(v) ? k | FX_ARG_SUB : k;
}

/* The bit of FX_A_* of an argument of the kind a (fx_kept_arg). */
static uint16_t fx_kept_arg_bit(uint64_t a) {
  switch (a) {
  case FX_ARG_BUILTIN | -SP_BUILTIN_STRBUF: return FX_A_STR;
  case FX_ARG_BUILTIN | FX_ARG_SUB | -SP_BUILTIN_STRBUF: return FX_A_STR_SUB;
  case FX_ARG_BUILTIN | -SP_BUILTIN_POLY_ARRAY: return FX_A_ARY;
  case FX_ARG_BUILTIN | -SP_BUILTIN_POLY_POLY_HASH: return FX_A_HASH;
  case FX_ARG_BUILTIN | -SP_BUILTIN_RANGE: return FX_A_RANGE;
  case FX_ARG_BUILTIN | -SP_BUILTIN_REGEX: return FX_A_REGEX;
  default: return a <= 10 ? (uint16_t)(1u << (a - 1)) : 0;
  }
}

static uint16_t fx_kept_row(const char *name) {
  uint16_t i = 0;
  while (i < sizeof fx_kept_rows / sizeof *fx_kept_rows && strcmp(fx_kept_rows[i].name, name)) i++;
  return i;
}

/* The methods of a stream that fx_kept_call knows: those that no state of the stream or of the program sends another way. */
static int fx_kept_io_name(const char *name) {
  static const char *const names[] = { "gets", "each_line", "each", "puts", "write", "print", "<<", "read", "eof?", "eof", "getc", "getbyte",
                                       "readline", "putc", "flush", "close", "closed?", "fileno", "sync", "sync=", "pos", "tell",
                                       "seek", "rewind", "lineno", "size", "path", "tty?", "isatty", "each_char", "each_byte", NULL };
  int i = 0;
  while (names[i] && strcmp(names[i], name)) i++;
  return names[i] != NULL;
}

/* Whether the program has a hook of dup or clone for the class k, which fx_builtin_call_k runs. */
static int fx_copy_hooked(const FxClass *k, const char *name) {
  const sp_sym own = sp_sym_intern(name[0] == 'd' ? "initialize_dup" : "initialize_clone"), copy = sp_sym_intern("initialize_copy");
  return fx_find_method(k, own) || fx_find_method(k, copy) || fx_undef_in(k, own, 0) || fx_undef_in(k, copy, 0);
}

/* Who takes the calls of the key, as the lookup of fx_send_v tells it for a value of the kind k. */
static SP_NOINLINE FxKept fx_kept_make(uint64_t key, unsigned k, sp_RbVal r, sp_sym s, const char *name, int argc,
                                       const sp_RbVal *argv, const FxBlock *blk) {
  FxKept e = { .key = key, .gen = fx_lookup_gen, .how = FX_HOW_CHAIN, .stage = FX_SG_NONE };
  if (!fx_ops.ready) fx_ops_init();
  FxClass *cls = fx_lookup_class(r);
  if (fx_undef_marked(s) && fx_undef_in(cls, s, 0)) return e;
  const FxMethod *m = fx_find_method(cls, s);
  if (m && m->owner != L.object && !fx_builtin_shadows(r, m, name)) return e;
  /* (the methods of Enumerable go by the each of the program) */
  if (k == FX_VK_HASH && fx_hash_each_hooked(r)) return e;
  if (k >= FX_VK_FILE) {
    if (!fx_kept_io_name(name) || strcmp(sp_poly_class_name(r), fx_vk_class[k])) return e;
    for (int i = 0; i < argc; i++) if (fx_is_hash(argv[i])) return e;   /* (which can be keywords) */
  }
  /* the arguments that are an object of the program, or an instance of a subclass. A key of a Hash and the argument of
     equal? are not converted: they are as any other there. */
  int object = 0, sub = 0, last = 0;
  const int free = s == fx_ops.equalp || (k == FX_VK_HASH && (s == fx_ops.fetch || s == fx_ops.aref || s == fx_ops.aset ||
                                                              s == fx_ops.keyp || s == fx_ops.del));
  for (int i = 0; argc <= 3 && i < argc; i++) {   /* (for more, fx_kept_many has looked) */
    const uint64_t a = key >> (40 + 8 * i) & 0xff;
    object |= (a == FX_ARG_OBJECT) << i;
    sub |= (a & FX_ARG_SUB) != 0 && i != argc - 1;
    last = (a & FX_ARG_SUB) != 0;
  }
  FxNameInfo *info = fx_name_info(name);
  if (!info->whole && !(free ? object & ~1 : object)) e.stage = FX_SG_NEW;
  if (e.stage == FX_SG_NEW) e.how = FX_HOW_STAGE;
  e.each = blk && !strcmp(fx_rs_owner(fx_vk_class[k], name), "Enumerable");
  /* (Object#!= and Object#=== ask the == of the program) */
  if ((s == fx_ops.ne || (s == fx_ops.eqq && k >= FX_VK_NIL && k <= FX_VK_FALSE)) && fx_eq_reopened(r)) return e;
  const uint16_t first = argc ? fx_kept_arg_bit(key >> 40 & 0xff) : 0;
  for (const struct FxKeptRow *d = fx_kept_rows + info->kept; d < fx_kept_rows + sizeof fx_kept_rows / sizeof *d; d++) {
    if (strcmp(d->name, name)) break;
    if (!(d->kinds >> k & 1) || d->argc != argc || (d->blk != 2 && d->blk != (blk != NULL))) continue;
    if (argc && d->arg != FX_A_ANY && !(d->arg & first)) continue;
    const int any = d->flags & FX_KF_LAST ? object & ~(1 << (argc - 1)) : object;
    if (!(d->flags & FX_KF_ANY) && (any || sub || (last && !(d->flags & FX_KF_LAST)))) continue;
    /* (true and false are one kind in the key, and two classes) */
    if ((d->flags & FX_KF_ARG_EQ) &&
        (fx_eq_reopened(argv[0]) || (argv[0].tag == SP_TAG_BOOL && fx_eq_reopened(sp_box_bool(!argv[0].v.b))))) continue;
    if ((d->flags & FX_KF_CMP) && fx_op_reopened(r, fx_ops.cmp)) continue;
    if ((d->fn == fx_v_dup || d->fn == fx_v_time_dup) && fx_copy_hooked(cls, name)) continue;
    e.how = d->flags & FX_KF_ENTRY ? FX_HOW_FN : FX_HOW_PLAIN;
    e.flags = d->flags | (d->arg == FX_A_ANY ? FX_KF_OPEN : 0);
    e.u.fn = d->fn;
    break;
  }
  return e;
}

/* Runs the stages of fx_builtin_call_2 for a value of the kind k, in its order, and sets e->stage and e->u to the one that
   takes the call: FX_SG_NONE when a function that is no stage does. */
static int fx_stage_find(unsigned k, sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out,
                         FxKept *e) {
  const unsigned mask = fx_stage_mask(name, k);
  for (int i = 0; i < FX_SG_COUNT; i++) {
    if (!(mask >> i & 1) || (blk && i >= FX_SG_CORE)) continue;
    if (fx_stage_run(i, r, name, argc, argv, blk, out)) { e->stage = (uint8_t)i; return 1; }
  }
  e->stage = FX_SG_NONE;
  if (blk) {
    const FxMethod *m = fx_block_ignored(r, name) ? NULL : fx_prelude_find(r, name);
    if (!m) return 0;
    e->stage = FX_SG_PRELUDE;
    e->u.m = m;
    *out = fx_invoke_b(m, r, argc, argv, blk);
    return 1;
  }
  int lo, hi;
  const FxBop *b = fx_bop_match(r, name, argc, argv, &lo, &hi);
  if (b) {
    e->stage = FX_SG_ROW;
    e->u.row = b->fn;
    *out = b->fn(r, argv);
    return 1;
  }
  if (fx_enum_slice(r, name, argc, argv, NULL, out) || fx_zip_via_array(r, name, argc, argv, NULL, out) ||
      fx_enum_via_array(r, name, argc, argv, out)) return 1;
  if (!fx_object_core(r, name, argc, argv, out)) return 0;
  e->stage = FX_SG_OBJECT;
  return 1;
}

static inline size_t fx_kept_slot(uint64_t key) { return (size_t)(key * 0x9E3779B97F4A7C15ull >> 54); }

static FxKept *fx_kept_put(const FxKept *e, size_t h) {
  if (fx_kept[h].key != e->key) fx_kept[h ^ 1] = fx_kept[h];   /* (the place of the pair: two hot calls can share one) */
  fx_kept[h] = *e;
  return &fx_kept[h];
}

#ifdef FX_FAST_VERIFY
/* A build with FX_FAST_VERIFY asks the chain for the calls that fx_kept_call answers, and ends the process with status 97
   when the two differ. Its own calls go by the chain. */
static const char *fx_fast_verifying;   /* (declared in fluxpinel.h) */

static SP_NORETURN void fx_fast_differ(sp_RbVal r, const char *name, int argc, const char *what) {
  fprintf(stderr, "FX_FAST_VERIFY: %s of a value of tag %d (class id %d), argc %d: %s\n", name, r.tag, r.cls_id, argc, what);
  fflush(stderr);
  _exit(97);
}

static int fx_fast_same(sp_RbVal a, sp_RbVal b) {
  if (a.tag != b.tag) return 0;
  if (a.tag == SP_TAG_FLT) return !memcmp(&a.v.f, &b.v.f, sizeof a.v.f);   /* (NaN is NaN) */
  if (a.tag == SP_TAG_BOOL) return !a.v.b == !b.v.b;
  if (a.tag == SP_TAG_OBJ && a.v.p == b.v.p) return 1;
  return a.tag == SP_TAG_NIL || (a.cls_id == b.cls_id && sp_poly_truthy(sp_poly_eq_value(a, b, 0)));
}

/* The function fn, and the chain after it, or before it on a copy for a method that changes the receiver. */
static int fx_kept_fn(const FxKept *e, sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (!(e->flags & (FX_KF_CHECK | FX_KF_CHANGE))) return e->u.fn(r, name, argc, argv, blk, out);
  SP_GC_SAVE();
  sp_RbVal on = r;
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(on);
  if (e->flags & FX_KF_CHANGE) fx_v_dup(r, "dup", 0, NULL, NULL, &on);
  sp_RbVal args[3];   /* (s << s appends the copy to itself) */
  for (int i = 0; i < argc; i++) args[i] = argv[i].tag == SP_TAG_OBJ && argv[i].v.p == r.v.p ? on : argv[i];
  const int took = e->u.fn(r, name, argc, argv, blk, out);
  if (took != 1) return took;
  SP_GC_ROOT_RBVAL(*out);
  const void *kwh = L.kwhash;
  fx_fast_verifying = name;
  const sp_RbVal slow = fx_send_v(on, name, argc, args, blk, 1, NULL);
  fx_fast_verifying = NULL;
  L.kwhash = kwh;
  const int same = slow.tag == SP_TAG_OBJ && slow.v.p == on.v.p ? out->tag == SP_TAG_OBJ && out->v.p == r.v.p : fx_fast_same(slow, *out);
  if (!same || L.ctl != FX_CTL_NONE) fx_fast_differ(r, name, argc, "the answers differ");
  if ((e->flags & FX_KF_CHANGE) && !fx_fast_same(r, on)) fx_fast_differ(r, name, argc, "the receivers differ");
  return 1;
}
static __attribute__((destructor)) void fx_fast_verify_end(void) {
  if (!fx_fast_verifying) return;
  fprintf(stderr, "FX_FAST_VERIFY: %s: the chain raised\n", fx_fast_verifying);
  _exit(97);
}

/* The kept stage e: all the stages run, and the same one has to answer. */
static int fx_kept_stage(const FxKept *e, unsigned k, sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out) {
  FxKept x = *e;
  const int yes = fx_stage_find(k, r, name, argc, argv, blk, out, &x);
  if (!yes || x.stage != e->stage || x.u.fn != e->u.fn)
    fx_fast_differ(r, name, argc, yes ? "another stage answers" : "no stage answers");
  return 1;
}
#else
#define fx_kept_fn(e, r, name, argc, argv, blk, out) ((e)->u.fn(r, name, argc, argv, blk, out))
static inline int fx_kept_stage(const FxKept *e, unsigned k SP_UNUSED, sp_RbVal r, const char *name, int argc, sp_RbVal *argv,
                                  const FxBlock *blk, sp_RbVal *out) {
  if (e->stage == FX_SG_ROW) { *out = e->u.row(r, argv); return 1; }
  if (e->stage == FX_SG_PRELUDE) { *out = fx_invoke_b(e->u.m, r, argc, argv, blk); return 1; }
  return fx_stage_run(e->stage, r, name, argc, argv, blk, out);
}
#endif

/* fx_kept_call for a call that has an entry in the backtrace, or whose stage is not known yet. fn is set for a call that the
   function of its key can take. */
static SP_NOINLINE int fx_kept_entry(FxKept e, int fn, sp_RbVal r, sp_sym s, int argc, sp_RbVal *argv, const FxBlock *blk,
                                       int walker, sp_RbVal *out) {
  const unsigned k = e.key >> 32 & 31;
  const char *name = sp_sym_to_s(s);
  int d = -1, yes = FX_V_STAGE;
  if (SP_UNLIKELY(e.how == FX_HOW_SHADOW)) {
    if (!walker) return 0;
    e = fx_kept_make(e.key, k, r, s, name, argc, argv, blk);
    fx_kept_put(&e, fx_kept_slot(e.key));
    if (e.how == FX_HOW_CHAIN) return 0;
    if (e.how == FX_HOW_PLAIN && (yes = fx_kept_fn(&e, r, name, argc, argv, blk, out)) >= 0) return yes;
    fn = e.how == FX_HOW_FN;
  }
  if (!fn && e.stage == FX_SG_NONE) return 0;
  if (walker && !fx_bt_in_place(r, name, argc, argv)) {
    d = fx_bt_builtin_enter(fx_vk_class[k], name, 0);
    if (e.each) fx_bt_builtin_enter(fx_vk_class[k], "each", 0);
  }
  if (fn) yes = fx_kept_fn(&e, r, name, argc, argv, blk, out);
  if (yes >= 0) {
  } else if (e.stage < FX_SG_NEW) {
    yes = fx_kept_stage(&e, k, r, name, argc, argv, blk, out);
  } else if (e.stage == FX_SG_NEW) {
    FxKept x = e;
    yes = fx_stage_find(k, r, name, argc, argv, blk, out, &x);
    if (!yes) x.stage = FX_SG_NONE;
    if (e.how == FX_HOW_STAGE) {
      if (x.stage == FX_SG_NONE) x.how = FX_HOW_CHAIN;
      fx_kept_put(&x, fx_kept_slot(x.key));
    } else if (x.stage < FX_SG_COUNT || x.stage == FX_SG_OBJECT || x.stage == FX_SG_NONE) {
      /* (the function keeps its place in u, so a row is looked up again) */
      fx_kept_put(&x, fx_kept_slot(x.key));
    }
  } else {
    yes = 0;
  }
  fx_bt_builtin_exit(&d);
  return yes;
}

/* A call of the method s of the builtin value r, by the answer that is kept for its key. walker is set for a call
   of the program, which has an entry in the backtrace. Answers 0 for a call that fx_send_v has to look up. */
/* The kinds of more than three arguments for the key, which has no arguments else then, or 0: all are of one kind that no
   stage asks for a conversion, as the keys of `h.except(:a, :b, :c, :d)`. */
static SP_NOINLINE uint64_t fx_kept_many(int argc, const sp_RbVal *argv) {
  const uint64_t a = fx_kept_arg(argv[0]);
  if (argc > 255 || a == FX_ARG_OBJECT || a & FX_ARG_SUB) return 0;
  for (int i = 1; i < argc; i++) if (fx_kept_arg(argv[i]) != a) return 0;
  return a << 40 | (uint64_t)argc << 48;
}
static int fx_kept_call(sp_RbVal r, sp_sym s, int argc, sp_RbVal *argv, const FxBlock *blk, int walker, sp_RbVal *out) {
  const unsigned k = fx_kept_kind(r);
  if (!k || SP_UNLIKELY(fx_flagged_kw != NULL)) return 0;
#ifdef FX_FAST_VERIFY
  if (fx_fast_verifying) return 0;
#endif
  uint64_t key = (uint64_t)(uint32_t)s | (uint64_t)k << 32 | (uint64_t)(blk != NULL) << 39;
  if (SP_UNLIKELY(argc > 3)) {
    const uint64_t many = fx_kept_many(argc, argv);
    if (!many) return 0;
    key |= many;
  } else {
    key |= (uint64_t)argc << 37;
    for (int i = 0; i < argc; i++) key |= fx_kept_arg(argv[i]) << (40 + 8 * i);
  }
  const size_t h = fx_kept_slot(key);
  const FxKept *at = &fx_kept[h];
  if (SP_UNLIKELY(at->key != key || at->gen != fx_lookup_gen)) {
    at = &fx_kept[h ^ 1];
    if (at->key != key || at->gen != fx_lookup_gen) {
      FxKept made = fx_kept_make(key, k, r, s, sp_sym_to_s(s), argc, argv, blk);
      if (SP_UNLIKELY(fx_trace_shadow_on())) made.how = FX_HOW_SHADOW;
      at = fx_kept_put(&made, h);
    }
  }
  if (at->how == FX_HOW_CHAIN) return 0;
  int fn = at->how == FX_HOW_FN;
  if (at->how == FX_HOW_PLAIN) {
    const int yes = fx_kept_fn(at, r, sp_sym_to_s(s), argc, argv, blk, out);
    if (SP_LIKELY(yes >= 0)) return yes;
  }
  return fx_kept_entry(*at, fn, r, s, argc, argv, blk, walker, out);
}
