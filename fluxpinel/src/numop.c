/* Fluxpinel: the operators that the walker computes itself, for two numbers
   and for the elements of an Array. fx_fast_call (builtin.c) answers the
   other calls of these names. */

static SP_NOINLINE SP_COLD void fx_ops_init(void);   /* builtin.c */
static int fx_kept_call(sp_RbVal r, sp_sym s, int argc, sp_RbVal *argv, const FxBlock *blk, int walker, sp_RbVal *out);   /* kept.c */

/* The kinds of receiver of fx_fast_kinds (builtin.c), as the bits of fx_fast_off:
   a bit is set while the program answers a name of the kind in place of the
   builtin method. */
enum { FX_FAST_INT = 1, FX_FAST_FLT = 2, FX_FAST_SYM = 4, FX_FAST_ARY = 8, FX_FAST_HASH = 16, FX_FAST_KINDS = 5 };
static int fx_fast_off;

/* Whether the value v of a builtin class, on the heap, is an instance of a
   subclass: fx_of_subclass, with one test for a plain one. */
static inline int fx_builtin_sub(sp_RbVal v) {
  /* (a value of another class can have no header) */
#define FX_SUB_SCAN(fn) (((const sp_gc_hdr *)v.v.p - 1)->scan == (fn))
  switch (v.cls_id) {
  case SP_BUILTIN_STRBUF: if (FX_SUB_SCAN(fx_strsub_scan)) return 1; break;
  case SP_BUILTIN_POLY_ARRAY: if (FX_SUB_SCAN(fx_arysub_scan)) return 1; break;
  case SP_BUILTIN_POLY_POLY_HASH: if (FX_SUB_SCAN(fx_hashsub_scan)) return 1; break;
  case SP_BUILTIN_TIME: if (FX_SUB_SCAN(fx_timesub_scan)) return 1; break;
  }
#undef FX_SUB_SCAN
  return SP_UNLIKELY(fx_kernel_hooks.bsub_cls != NULL) && fx_kernel_bsub(v) >= 0;
}

/* Whether fx_fast_call answers for the Array or the Hash r, of the kind
   bit: a value with a singleton class can have its own [], << or size. */
static inline int fx_fast_obj(sp_RbVal r, int bit) {
  return !(fx_fast_off & bit) && !(SP_UNLIKELY(fx_fast_singletons) && fx_singleton_of(r, 0));
}

/* The operator of a name (FX_OP_*); it makes fx_ops ready for fx_num_op. */
static SP_NOINLINE int fx_op_code(sp_sym s) {
  if (!fx_ops.ready) fx_ops_init();
  const sp_sym names[FX_OP_OTHER] = {
    [FX_OP_ADD] = fx_ops.add, [FX_OP_SUB] = fx_ops.sub, [FX_OP_MUL] = fx_ops.mul, [FX_OP_DIV] = fx_ops.div,
    [FX_OP_MOD] = fx_ops.mod, [FX_OP_LT] = fx_ops.lt, [FX_OP_LE] = fx_ops.le, [FX_OP_GT] = fx_ops.gt,
    [FX_OP_GE] = fx_ops.ge, [FX_OP_EQ] = fx_ops.eq, [FX_OP_NE] = fx_ops.ne, [FX_OP_AND] = fx_ops.band,
    [FX_OP_OR] = fx_ops.bor, [FX_OP_XOR] = fx_ops.bxor, [FX_OP_SHL] = fx_ops.shl, [FX_OP_SHR] = fx_ops.shr,
    [FX_OP_AREF] = fx_ops.aref };
  for (int i = FX_OP_NONE + 1; i < FX_OP_OTHER; i++)
    if (names[i] == s) return i;
  return FX_OP_OTHER;
}

/* r op a for two Integers, two Floats, or one of each: the answers of
   fx_fast_call, which has the reasons. Nothing here allocates, raises or
   asks the program, so neither value needs a root. Answers 0 for any other
   call: a result past the Integer, a division by 0, a value of another kind,
   and an operator that the program answers. */
static SP_INLINE int fx_num_op(int op, sp_RbVal r, sp_RbVal a, sp_RbVal *out) {
  sp_float x, y;
  if (r.tag == SP_TAG_INT && a.tag == SP_TAG_INT) {
    if (SP_UNLIKELY(fx_fast_dirty || (fx_fast_off & FX_FAST_INT))) return 0;
    const sp_int i = r.v.i, j = a.v.i;
    sp_int v;
    switch (op) {
    case FX_OP_ADD: if (__builtin_add_overflow(i, j, &v)) return 0; *out = sp_box_int(v); return 1;
    case FX_OP_SUB: if (__builtin_sub_overflow(i, j, &v)) return 0; *out = sp_box_int(v); return 1;
    case FX_OP_MUL: if (__builtin_mul_overflow(i, j, &v)) return 0; *out = sp_box_int(v); return 1;
    case FX_OP_DIV: if (j == 0 || j == -1) return 0; *out = sp_box_int(sp_idiv(i, j)); return 1;
    case FX_OP_MOD: if (j == 0) return 0; *out = sp_box_int(sp_imod(i, j)); return 1;
    case FX_OP_LT: *out = sp_box_bool(i < j); return 1;
    case FX_OP_LE: *out = sp_box_bool(i <= j); return 1;
    case FX_OP_GT: *out = sp_box_bool(i > j); return 1;
    case FX_OP_GE: *out = sp_box_bool(i >= j); return 1;
    case FX_OP_EQ: *out = sp_box_bool(i == j); return 1;
    case FX_OP_NE: *out = sp_box_bool(i != j); return 1;
    case FX_OP_AND: *out = sp_box_int(i & j); return 1;
    case FX_OP_OR: *out = sp_box_int(i | j); return 1;
    case FX_OP_XOR: *out = sp_box_int(i ^ j); return 1;
    default: return 0;
    }
  }
  if (r.tag == SP_TAG_FLT && a.tag == SP_TAG_FLT) {
    if (SP_UNLIKELY(fx_fast_dirty || (fx_fast_off & FX_FAST_FLT))) return 0;
    x = r.v.f, y = a.v.f;
    switch (op) {
    case FX_OP_LT: *out = sp_box_bool(x < y); return 1;
    case FX_OP_LE: *out = sp_box_bool(x <= y); return 1;
    case FX_OP_GT: *out = sp_box_bool(x > y); return 1;
    case FX_OP_GE: *out = sp_box_bool(x >= y); return 1;
    default: break;
    }
  } else if ((r.tag == SP_TAG_FLT && a.tag == SP_TAG_INT) || (r.tag == SP_TAG_INT && a.tag == SP_TAG_FLT)) {
    if (SP_UNLIKELY(fx_fast_dirty || (fx_fast_off & (FX_FAST_INT | FX_FAST_FLT)))) return 0;
    x = r.tag == SP_TAG_FLT ? r.v.f : (sp_float)r.v.i;
    y = a.tag == SP_TAG_FLT ? a.v.f : (sp_float)a.v.i;
  } else {
    return 0;
  }
  switch (op) {
  case FX_OP_ADD: *out = sp_box_float(x + y); return 1;
  case FX_OP_SUB: *out = sp_box_float(x - y); return 1;
  case FX_OP_MUL: *out = sp_box_float(x * y); return 1;
  case FX_OP_DIV: *out = sp_box_float(x / y); return 1;
  default: return 0;
  }
}

/* Whether r is an Array that x[i] and x[i] = v can take the elements of
   directly: its own [] and []= are the builtin ones. */
static inline int fx_plain_array(sp_RbVal r) {
  return r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_POLY_ARRAY && r.v.p && !fx_fast_dirty &&
         fx_fast_obj(r, FX_FAST_ARY) && !fx_of_subclass(r);
}
