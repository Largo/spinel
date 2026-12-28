/* Direct values, and the accessors an optimized extension object inlines.
 *
 * Where a VALUE is 64 bits wide and little-endian, a VALUE that is not an
 * immediate is the address of the Spinel object itself, and the object's GC
 * header names its tag and class in a stamp (lib/sp_cext.h). The first half
 * of this file is that encoding, which the runtime and an extension object
 * share as one definition. The second half is what an extension object
 * compiled for shipping (-DSP_CEXT_INLINE, tools/cext-record.rb) reads for
 * itself instead of calling the bridge: the few layout facts below, as plain
 * constants and small structs. lib/sp_cext.c asserts each of them against the
 * runtime's own types, so a change of layout there fails the runtime's build,
 * not an extension that was compiled against the old one.
 *
 * An inline accessor takes the common representation where it stands and
 * otherwise calls the function it replaces (lib/sp_cext_bridge.c), so what it
 * answers, raises and keeps alive is that function's for every input. None
 * of them reads thread-local state: one extension object serves the plain and
 * the threaded runtime alike. */
#ifndef SPINEL_DIRECT_H
#define SPINEL_DIRECT_H

#if !defined(SP_CEXT_NO_DIRECT) && INTPTR_MAX == INT64_MAX && \
    defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define SP_CEXT_DIRECT_VALUES 1

/* ---- the encoding (shared with the runtime) ---- */
#define SP_CEXT_HANDLE_BIT ((VALUE)1 << 63)
#define SP_CEXT_CLASS_FLAG ((VALUE)0x1c)   /* a class by its id: (id << 8) | 0x1c */
#define SP_CEXT_STAMP_MASK 0xffffffu
#define SP_CEXT_STAMP_OBJ 1u
#define SP_CEXT_STAMP_BIGINT 2u
#define SP_CEXT_FLONUM_ZERO ((VALUE)0x8000000000000002)
/* tag and class of an sp_RbVal the header can name: kind in bits 0..3, the
 * class id (20 bits, signed) above it */
#define SP_CEXT_STAMP_OF(kind, cls_id) ((uint32_t)(kind) | (((uint32_t)(cls_id) & 0xfffffu) << 4))
static inline uint32_t sp_cext_stamp_of(uint32_t kind, int cls_id) { return SP_CEXT_STAMP_OF(kind, cls_id); }
static inline int sp_cext_stamp_cls(uint32_t stamp) { return (int32_t)(stamp << 8) >> 12; }
/* a VALUE that is an object's address */
static inline int sp_cext_direct_value_p(VALUE v) { return (v & 7) == 0 && (intptr_t)v > (intptr_t)Qnil; }
/* CRuby's flonum: the doubles whose exponent's top three bits are 011 or 100,
 * rotated so the low bits read 10, and +0.0 */
static inline int sp_cext_flonum_of(double d, VALUE *out) {
    union { double d; VALUE v; } t; t.d = d;
    int bits = (int)((t.v >> 60) & 0x7);
    if (t.v != (VALUE)0x3000000000000000 && !((bits - 3) & ~0x01)) {
        t.v = (t.v << 3) | (t.v >> 61);
        *out = (t.v & ~(VALUE)0x01) | 0x02; return 1;
    }
    if (t.v == 0) { *out = SP_CEXT_FLONUM_ZERO; return 1; }
    return 0;
}
static inline double sp_cext_flonum_value(VALUE v) {
    if (v == SP_CEXT_FLONUM_ZERO) return 0.0;
    union { double d; VALUE v; } t;
    VALUE x = (2 - (v >> 63)) | (v & ~(VALUE)0x03);
    t.v = (x >> 3) | (x << 61);
    return t.d;
}

/* ---- the layout an optimized extension object reads (asserted in
 * lib/sp_cext.c; a change here takes a new SP_CEXT_DIRECT_ABI) ---- */
/* The runtime defines this symbol when its layout is the one below; an
 * object with inline accessors names it, so the two cannot be linked when
 * they disagree (a runtime without direct values defines none). */
#define SP_CEXT_DIRECT_ABI 1
#define SP_CEXT_DIRECT_ABI_SYMBOL sp_cext_direct_abi_1
extern const int SP_CEXT_DIRECT_ABI_SYMBOL;
/* the stamp: the 32-bit word that ends the header in front of the object
 * (sp_gc_hdr.guard); its top byte is the collector's */
#define SP_CEXT_STAMP_AT(v) (((const uint32_t *)(uintptr_t)(v))[-1])
/* sp_RbVal, an Array's element */
struct sp_cext_rbval_layout { int tag; int cls_id; union { int64_t i; double f; void *p; } v; };
enum { SP_CEXT_TAG_INT = 0, SP_CEXT_TAG_FLT = 2, SP_CEXT_TAG_BOOL = 3, SP_CEXT_TAG_NIL = 4,
       SP_CEXT_TAG_OBJ = 5, SP_CEXT_TAG_SYM = 6 };
/* the class ids of the three builtin objects C reads in place: a String
 * (the shared handle, sp_String), an Array of any values (sp_PolyArray)
 * and a Hash of any keys and values */
#define SP_CEXT_CLS_STRING (-40)
#define SP_CEXT_CLS_ARRAY (-12)
#define SP_CEXT_CLS_HASH (-20)
#define SP_CEXT_STAMP_STRING SP_CEXT_STAMP_OF(SP_CEXT_STAMP_OBJ, SP_CEXT_CLS_STRING)
#define SP_CEXT_STAMP_ARRAY SP_CEXT_STAMP_OF(SP_CEXT_STAMP_OBJ, SP_CEXT_CLS_ARRAY)
#define SP_CEXT_STAMP_HASH SP_CEXT_STAMP_OF(SP_CEXT_STAMP_OBJ, SP_CEXT_CLS_HASH)
/* the head of sp_String and of sp_PolyArray */
struct sp_cext_string_layout { char *data; int64_t len; };
struct sp_cext_array_layout { struct sp_cext_rbval_layout *data; int64_t len; };
/* a String's bytes: [sp_str_hdr][marker byte][bytes]. The marker says whether
 * the header is there, and the header's `len` is the byte length unless it
 * reads SP_CEXT_STR_LEN_UNSET. */
#define SP_CEXT_STR_LEN_AT(data) (*(const uint32_t *)(const void *)((const char *)(data) - 13))
#define SP_CEXT_STR_LEN_UNSET 0xFFFFFFFFu
static inline int sp_cext_str_marker_has_hdr(unsigned char m) {
    return m == 0xfe || m == 0xfd || m == 0xf1 || m == 0xfb || m == 0xfa || m == 0xf9;
}
/* what every object of an extension's data class starts with (sp_cext_data) */
struct rb_data_type_struct;
struct sp_cext_data_layout { int64_t cls_id; void *cext_data; const struct rb_data_type_struct *cext_type; };
/* The class ids the bridge has found to be data classes, each kept as id + 1
 * in the slot its low bits name (lib/sp_cext_bridge.c): an id found here has
 * the prefix above. A slot is written under the extension lock. */
#define SP_CEXT_DATA_CLASS_SLOTS 64
extern uint32_t sp_cext_data_classes[SP_CEXT_DATA_CLASS_SLOTS];
/* What rb_obj_class answered for a Fixnum, a flonum and a Symbol, once it has
 * been asked (Qfalse until then): the class of each is one value for the
 * whole run. */
enum { SP_CEXT_IMMEDIATE_FIXNUM, SP_CEXT_IMMEDIATE_FLONUM, SP_CEXT_IMMEDIATE_SYMBOL, SP_CEXT_IMMEDIATE_KINDS };
extern VALUE sp_cext_immediate_class[SP_CEXT_IMMEDIATE_KINDS];

/* ---- the accessors an optimized extension object inlines ---- */
#if defined(SP_CEXT_INLINE) && (defined(__GNUC__) || defined(__clang__))
#define SP_CEXT_INLINE_ACCESSORS 1
/* (read by a constructor: programs link with --gc-sections, which drops a
 * pointer nothing reads together with the symbol it needs) */
__attribute__((constructor)) static void sp_cext_direct_abi_needed(void) {
    (void)*(const volatile int *)&SP_CEXT_DIRECT_ABI_SYMBOL;
}

/* an object's address whose header carries exactly this stamp */
static inline int sp_cext_stamped_p(VALUE v, uint32_t stamp) {
    return sp_cext_direct_value_p(v) && (SP_CEXT_STAMP_AT(v) & SP_CEXT_STAMP_MASK) == stamp;
}

/* NUM2LONG and its kin: a Fixnum is its value where the C type holds it
 * (a long of 32 bits, on Windows, does not hold every Fixnum) */
static inline int sp_cext_fixnum_in(VALUE v, SIGNED_VALUE min, SIGNED_VALUE max) {
    return RB_LIKELY(FIXNUM_P(v)) && RB_LIKELY(FIX2LONG(v) >= min && FIX2LONG(v) <= max);
}
static inline long sp_cext_fast_num2long(VALUE v) {
    return sp_cext_fixnum_in(v, LONG_MIN, LONG_MAX) ? (long)FIX2LONG(v) : rb_num2long(v);
}
static inline int sp_cext_fast_num2int(VALUE v) {
    return sp_cext_fixnum_in(v, INT_MIN, INT_MAX) ? (int)FIX2LONG(v) : rb_num2int(v);
}
static inline unsigned int sp_cext_fast_num2uint(VALUE v) {
    return sp_cext_fixnum_in(v, INT_MIN, (SIGNED_VALUE)UINT_MAX) ? (unsigned int)FIX2LONG(v) : rb_num2uint(v);
}
static inline long long sp_cext_fast_num2ll(VALUE v) {
    return RB_LIKELY(FIXNUM_P(v)) ? (long long)FIX2LONG(v) : rb_num2ll(v);
}
static inline unsigned long sp_cext_fast_num2ulong(VALUE v) {
    return sp_cext_fixnum_in(v, LONG_MIN, LONG_MAX) ? (unsigned long)FIX2LONG(v) : rb_num2ulong(v);
}
static inline unsigned long long sp_cext_fast_num2ull(VALUE v) {
    return RB_LIKELY(FIXNUM_P(v)) ? (unsigned long long)FIX2LONG(v) : rb_num2ull(v);
}
#undef NUM2LONG
#undef NUM2INT
#undef NUM2UINT
#undef FIX2UINT
#undef NUM2LL
#undef NUM2ULONG
#undef NUM2ULL
#undef NUM2SIZET
#define NUM2LONG(v) sp_cext_fast_num2long((VALUE)(v))
#define NUM2INT(v) sp_cext_fast_num2int((VALUE)(v))
#define NUM2UINT(v) sp_cext_fast_num2uint((VALUE)(v))
#define FIX2UINT(v) sp_cext_fast_num2uint((VALUE)(v))
#define NUM2LL(v) sp_cext_fast_num2ll((VALUE)(v))
#define NUM2ULONG(v) sp_cext_fast_num2ulong((VALUE)(v))
#define NUM2ULL(v) sp_cext_fast_num2ull((VALUE)(v))
#define NUM2SIZET(v) ((size_t)sp_cext_fast_num2ull((VALUE)(v)))

/* LONG2NUM and its kin: an Integer in the Fixnum range is the immediate */
static inline VALUE sp_cext_fast_ll2inum(long long n) {
    return RB_LIKELY(n >= RUBY_FIXNUM_MIN && n <= RUBY_FIXNUM_MAX) ? LONG2FIX(n) : rb_ll2inum(n);
}
static inline VALUE sp_cext_fast_ull2inum(unsigned long long n) {
    return RB_LIKELY(n <= (unsigned long long)RUBY_FIXNUM_MAX) ? LONG2FIX(n) : rb_ull2inum(n);
}
#undef LL2NUM
#undef ULL2NUM
#define LL2NUM(v) sp_cext_fast_ll2inum((long long)(v))
#define ULL2NUM(v) sp_cext_fast_ull2inum((unsigned long long)(v))

/* NUM2DBL of a flonum or a Fixnum; DBL2NUM of a Float a flonum holds */
static inline double sp_cext_fast_num2dbl(VALUE v) {
    if (RB_LIKELY(sp_cext_flonum_p(v))) return sp_cext_flonum_value(v);
    if (FIXNUM_P(v)) return (double)FIX2LONG(v);
    return rb_num2dbl(v);
}
static inline VALUE sp_cext_fast_float_new(double d) {
    VALUE f;
    if (RB_LIKELY(sp_cext_flonum_of(d, &f))) return f;
    return rb_float_new(d);
}
#undef NUM2DBL
#define NUM2DBL(v) sp_cext_fast_num2dbl((VALUE)(v))
#define rb_float_new sp_cext_fast_float_new

/* RSTRING_PTR, RSTRING_LEN: the bytes of the shared String and the length
 * their header records (sp_str_byte_len, which the function reads too) */
static inline char *sp_cext_fast_string_ptr(VALUE v) {
    if (RB_LIKELY(sp_cext_stamped_p(v, SP_CEXT_STAMP_STRING)))
        return ((const struct sp_cext_string_layout *)(uintptr_t)v)->data;
    return sp_cext_string_ptr(v);
}
static inline long sp_cext_fast_string_len(VALUE v) {
    if (RB_LIKELY(sp_cext_stamped_p(v, SP_CEXT_STAMP_STRING))) {
        const char *data = ((const struct sp_cext_string_layout *)(uintptr_t)v)->data;
        if (RB_LIKELY(data && sp_cext_str_marker_has_hdr(((const unsigned char *)data)[-1]))) {
            uint32_t len = SP_CEXT_STR_LEN_AT(data);
            if (RB_LIKELY(len != SP_CEXT_STR_LEN_UNSET)) return (long)len;
        }
    }
    return sp_cext_string_len(v);
}
#undef RSTRING_PTR
#undef RSTRING_LEN
#define RSTRING_PTR(v) sp_cext_fast_string_ptr((VALUE)(v))
#define RSTRING_LEN(v) sp_cext_fast_string_len((VALUE)(v))

/* RARRAY_LEN, and rb_ary_entry of an element that is an immediate. An
 * element that is an object goes to the function: C may take the element
 * out of the Array and go on using it, so the VALUE has to be held for the
 * rest of the call as sp_cext_value holds it, and the arena that holds it
 * belongs to the thread. */
static inline long sp_cext_fast_array_len(VALUE v) {
    if (RB_LIKELY(sp_cext_stamped_p(v, SP_CEXT_STAMP_ARRAY)))
        return (long)((const struct sp_cext_array_layout *)(uintptr_t)v)->len;
    return sp_cext_array_len(v);
}
static inline VALUE sp_cext_fast_ary_entry(VALUE v, long i) {
    if (RB_LIKELY(sp_cext_stamped_p(v, SP_CEXT_STAMP_ARRAY))) {
        const struct sp_cext_array_layout *a = (const struct sp_cext_array_layout *)(uintptr_t)v;
        long at = i;
        if (at < 0) at += a->len;
        if (at < 0 || at >= a->len) return Qnil;
        const struct sp_cext_rbval_layout *e = &a->data[at];
        switch (e->tag) {
        case SP_CEXT_TAG_NIL: return Qnil;
        case SP_CEXT_TAG_BOOL: return e->v.i ? Qtrue : Qfalse;
        case SP_CEXT_TAG_INT:
            if (RB_LIKELY(e->v.i >= RUBY_FIXNUM_MIN && e->v.i <= RUBY_FIXNUM_MAX)) return LONG2FIX(e->v.i);
            break;
        case SP_CEXT_TAG_SYM: return ID2SYM(e->v.i);
        case SP_CEXT_TAG_FLT: { VALUE f; if (RB_LIKELY(sp_cext_flonum_of(e->v.f, &f))) return f; break; }
        default: break;
        }
    }
    return rb_ary_entry(v, i);
}
#undef RARRAY_LEN
#define RARRAY_LEN(v) sp_cext_fast_array_len((VALUE)(v))
#ifndef SP_CEXT_ARRAY_WRITES   /* (the function first stores what C wrote through RARRAY_PTR) */
#define rb_ary_entry sp_cext_fast_ary_entry
#endif

/* rb_type of an immediate, of a shared String, a general Array or Hash, and
 * of a Bignum; -1 where the function has to say. Check_Type passes a value
 * whose type is known here to be the one asked for. */
static inline int sp_cext_known_type(VALUE v) {
    if (FIXNUM_P(v)) return T_FIXNUM;
    if (sp_cext_direct_value_p(v)) {
        uint32_t stamp = SP_CEXT_STAMP_AT(v) & SP_CEXT_STAMP_MASK;
        if (stamp == SP_CEXT_STAMP_STRING) return T_STRING;
        if (stamp == SP_CEXT_STAMP_ARRAY) return T_ARRAY;
        if (stamp == SP_CEXT_STAMP_HASH) return T_HASH;
        if ((stamp & 15) == SP_CEXT_STAMP_BIGINT) return T_BIGNUM;
        return -1;
    }
    if (sp_cext_flonum_p(v)) return T_FLOAT;
    if (v == Qnil) return T_NIL;
    if (v == Qtrue) return T_TRUE;
    if (v == Qfalse) return T_FALSE;
    if (SYMBOL_P(v)) return T_SYMBOL;
    return -1;
}
static inline int sp_cext_fast_type(VALUE v) {
    int type = sp_cext_known_type(v);
    return RB_LIKELY(type >= 0) ? type : rb_type(v);
}
static inline void sp_cext_fast_check_type(VALUE v, int type) {
    if (RB_UNLIKELY(sp_cext_known_type(v) != type)) rb_check_type(v, type);
}
#undef Check_Type
#define Check_Type(value,type) sp_cext_fast_check_type((VALUE)(value),(type))
#define rb_type sp_cext_fast_type

/* An interpreter's classes are numbered while it runs, and it decides object
 * by object which carry data, so the bridge finds nothing out for the two
 * tables below there: its extensions call the functions. */
#ifndef SP_CEXT_DYNAMIC
/* rb_obj_class of a Fixnum, a flonum or a Symbol:
 * what the function answered the last time it was asked */
static inline VALUE sp_cext_fast_obj_class(VALUE v) {
    VALUE klass = Qfalse;
    if (FIXNUM_P(v)) klass = sp_cext_immediate_class[SP_CEXT_IMMEDIATE_FIXNUM];
    else if (sp_cext_flonum_p(v)) klass = sp_cext_immediate_class[SP_CEXT_IMMEDIATE_FLONUM];
    else if (SYMBOL_P(v)) klass = sp_cext_immediate_class[SP_CEXT_IMMEDIATE_SYMBOL];
    return RB_LIKELY(klass != Qfalse) ? klass : rb_obj_class(v);
}
#define rb_obj_class sp_cext_fast_obj_class
static inline VALUE sp_cext_fast_class_of(VALUE v) {
    return RB_UNLIKELY((v & 0xff) == SP_CEXT_CLASS_FLAG) ? sp_cext_class_of(v) : rb_obj_class(v);
}
#define sp_cext_class_of sp_cext_fast_class_of

/* DATA_PTR, RTYPEDDATA_TYPE and TypedData_Get_Struct of an object whose class
 * the bridge has found to be a data class; the type check passes here when
 * the object's type is the one asked for, and its parents are the function's */
static inline struct sp_cext_data_layout *sp_cext_known_data(VALUE v) {
    if (RB_LIKELY(sp_cext_direct_value_p(v))) {
        uint32_t stamp = SP_CEXT_STAMP_AT(v) & SP_CEXT_STAMP_MASK;
        uint32_t cls = (uint32_t)sp_cext_stamp_cls(stamp);
        if (RB_LIKELY((stamp & 15) == SP_CEXT_STAMP_OBJ && (int32_t)cls >= 0 &&
                      sp_cext_data_classes[cls % SP_CEXT_DATA_CLASS_SLOTS] == cls + 1))
            return (struct sp_cext_data_layout *)(uintptr_t)v;
    }
    return NULL;
}
static inline void **sp_cext_fast_data_slot(VALUE v) {
    struct sp_cext_data_layout *o = sp_cext_known_data(v);
    return RB_LIKELY(o != NULL) ? &o->cext_data : sp_cext_data_slot(v);
}
static inline const rb_data_type_t *sp_cext_fast_data_type(VALUE v) {
    const struct sp_cext_data_layout *o = sp_cext_known_data(v);
    return RB_LIKELY(o != NULL) ? o->cext_type : sp_cext_data_type(v);
}
static inline void *sp_cext_fast_check_typeddata(VALUE v, const rb_data_type_t *type) {
    const struct sp_cext_data_layout *o = sp_cext_known_data(v);
    if (RB_LIKELY(o != NULL && type != NULL && o->cext_type == type)) return o->cext_data;
    return rb_check_typeddata(v, type);
}
#undef DATA_PTR
#undef RTYPEDDATA_TYPE
#define DATA_PTR(v) (*sp_cext_fast_data_slot((VALUE)(v)))
#define RTYPEDDATA_TYPE(v) sp_cext_fast_data_type((VALUE)(v))
#define rb_check_typeddata sp_cext_fast_check_typeddata
#endif /* !SP_CEXT_DYNAMIC */
#endif /* the inline accessors */

#endif /* direct values */
#endif
