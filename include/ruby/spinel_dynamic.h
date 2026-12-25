/* The part of the C API that an extension has when an interpreter loads it at
 * run time (Fluxpinel, SP_CEXT_DYNAMIC). A compiled program does not have it: the
 * recorder scans an extension for the calls it can bind, and these need the
 * live class tables. fluxpinel/src/cext.c defines them. */
#ifndef SPINEL_RUBY_DYNAMIC_H
#define SPINEL_RUBY_DYNAMIC_H
#include <ruby/encoding.h>
#include <ruby/thread.h>

/* What tells a library built with these headers from one built for CRuby,
 * whose macros read CRuby's object layout: the loader opens no other. */
#define SP_CEXT_ABI_MARK "spinel-cext-abi:1"
#ifdef __cplusplus
extern "C" /* a const at namespace scope is internal in C++ otherwise */
#endif
__attribute__((weak, used, visibility("default"))) const char spinel_cext_abi[] = SP_CEXT_ABI_MARK;
#undef RUBY_FUNC_EXPORTED
#define RUBY_FUNC_EXPORTED __attribute__((visibility("default")))

#undef SYM2ID
#define SYM2ID(v) ((ID)((VALUE)(v) >> RUBY_SPECIAL_SHIFT))
#define RB_ID2SYM ID2SYM
#define RB_SYM2ID SYM2ID
#define T_SYMBOL_P SYMBOL_P

#ifdef SP_CEXT_HOST
/* (for the interpreter alone) the Proc of a C callback and its data */
struct sp_Proc *sp_cext_callback_proc(rb_block_call_func_t, VALUE);
#endif

/* DATA_PTR is an lvalue in CRuby, and extensions assign it */
void **sp_cext_data_slot(VALUE);
#undef DATA_PTR
#define DATA_PTR(v) (*sp_cext_data_slot((VALUE)(v)))
#define RTYPEDDATA_DATA(v) DATA_PTR(v)
#define RTYPEDDATA_GET_DATA(v) DATA_PTR(v)
int sp_cext_typeddata_p(VALUE);
#define RTYPEDDATA_P(v) sp_cext_typeddata_p((VALUE)(v))
int rb_typeddata_is_kind_of(VALUE, const rb_data_type_t *);
/* the untyped data object */
VALUE rb_data_object_wrap(VALUE, void *, RUBY_DATA_FUNC, RUBY_DATA_FUNC);
VALUE rb_data_object_zalloc(VALUE, size_t, RUBY_DATA_FUNC, RUBY_DATA_FUNC);
#define Data_Wrap_Struct(klass, mark, free, ptr) \
    rb_data_object_wrap((klass), (ptr), (RUBY_DATA_FUNC)(mark), (RUBY_DATA_FUNC)(free))
#define Data_Make_Struct(klass, type, mark, free, ptr) ({ \
    VALUE sp_dm_ = rb_data_object_zalloc((klass), sizeof(type), (RUBY_DATA_FUNC)(mark), (RUBY_DATA_FUNC)(free)); \
    (ptr) = (type *)DATA_PTR(sp_dm_); sp_dm_; })
#define Data_Get_Struct(object, type, ptr) ((ptr) = (type *)DATA_PTR(object))

#define ALLOCA_N(type, n) ((type *)__builtin_alloca(sizeof(type) * (size_t)(n)))
#define ALLOCV_N RB_ALLOCV_N
#define ALLOCV(handle, n) sp_cext_allocv(&(handle), 1, (size_t)(n))
#define ALLOCV_END(handle) ((void)((handle) = Qnil))
#define MEMZERO(p, type, n) memset((p), 0, sizeof(type) * (size_t)(n))
#define MEMCMP(a, b, type, n) memcmp((a), (b), sizeof(type) * (size_t)(n))
char *ruby_strdup(const char *);
void rb_gc(void);
void rb_gc_mark_maybe(VALUE);
void rb_gc_adjust_memory_usage(ssize_t);

extern VALUE rb_cEncoding, rb_cNilClass, rb_cTrueClass, rb_cFalseClass, rb_cProc, rb_cRange, rb_cRegexp;
extern VALUE rb_cStruct, rb_cThread, rb_cTime, rb_cMethod, rb_cRational, rb_cComplex;
extern VALUE rb_mKernel, rb_mComparable, rb_mEnumerable, rb_mGC, rb_mProcess;
extern VALUE rb_eIndexError, rb_eKeyError, rb_eIOError, rb_eNameError, rb_eNoMethodError, rb_eLoadError;
extern VALUE rb_eScriptError, rb_eSecurityError, rb_eInterrupt, rb_eSignal, rb_eFatal, rb_eZeroDivError;
extern VALUE rb_eFloatDomainError, rb_eThreadError, rb_eEncodingError, rb_eEncCompatError, rb_eStopIteration;
extern VALUE rb_eRegexpError, rb_eSyntaxError, rb_eLocalJumpError, rb_eSysStackError, rb_eMathDomainError;

/* definitions */
void rb_define_protected_method(VALUE, const char *, VALUE (*)(ANYARGS), int);
void rb_define_global_function(const char *, VALUE (*)(ANYARGS), int);
void rb_define_global_const(const char *, VALUE);
VALUE rb_define_class_id_under(VALUE, ID, VALUE);
VALUE rb_define_module_id_under(VALUE, ID);
VALUE rb_module_new(void);
void rb_prepend_module(VALUE, VALUE);
VALUE rb_singleton_class(VALUE);
void rb_alias(VALUE, ID, ID);
void rb_undef(VALUE, ID);
void rb_const_set(VALUE, ID, VALUE);
int rb_const_defined_at(VALUE, ID);
VALUE rb_const_get_from(VALUE, ID);
VALUE rb_cv_get(VALUE, const char *);
void rb_cv_set(VALUE, const char *, VALUE);
VALUE rb_cvar_get(VALUE, ID);
void rb_cvar_set(VALUE, ID, VALUE);
VALUE rb_cvar_defined(VALUE, ID);
VALUE rb_gv_get(const char *);
VALUE rb_gv_set(const char *, VALUE);
VALUE rb_attr_get(VALUE, ID);
VALUE rb_class_superclass(VALUE);
VALUE rb_class_name(VALUE);
VALUE rb_class_path(VALUE);
VALUE rb_mod_name(VALUE);
VALUE rb_mod_ancestors(VALUE);
VALUE rb_path_to_class(VALUE);
VALUE rb_require(const char *);

/* calls */
#undef rb_class_new_instance
VALUE rb_class_new_instance(int, const VALUE *, VALUE);
VALUE rb_class_new_instance_kw(int, const VALUE *, VALUE, int);
VALUE rb_funcallv_public(VALUE, ID, int, const VALUE *);
#define rb_funcall3 rb_funcallv_public
VALUE rb_funcallv_kw(VALUE, ID, int, const VALUE *, int);
VALUE rb_funcall_with_block(VALUE, ID, int, const VALUE *, VALUE);
VALUE rb_funcall_passing_block(VALUE, ID, int, const VALUE *);
VALUE rb_call_super(int, const VALUE *);
VALUE rb_check_funcall(VALUE, ID, int, const VALUE *);
void rb_obj_call_init(VALUE, int, const VALUE *);
void rb_obj_call_init_kw(VALUE, int, const VALUE *, int);
#define RB_NO_KEYWORDS 0
#define RB_PASS_KEYWORDS 1
#define RB_PASS_CALLED_KEYWORDS 2
int rb_keyword_given_p(void);
int rb_get_kwargs(VALUE, const ID *, int, int, VALUE *);
VALUE rb_extract_keywords(VALUE *);
VALUE rb_proc_new(rb_block_call_func_t, VALUE);
VALUE rb_proc_call(VALUE, VALUE);
VALUE rb_proc_call_kw(VALUE, VALUE, int);
VALUE rb_obj_is_proc(VALUE);
VALUE rb_obj_method(VALUE, VALUE);
VALUE rb_yield_splat(VALUE);
VALUE rb_yield_block(RB_BLOCK_CALL_FUNC_ARGLIST(yielded_arg, callback_arg));
void rb_need_block(void);
VALUE rb_each(VALUE);
#undef rb_respond_to
int rb_respond_to(VALUE, ID);
#undef rb_obj_respond_to
int rb_obj_respond_to(VALUE, ID, int);
int rb_method_boundp(VALUE, ID, int);
VALUE rb_eval_string_protect(const char *, int *);
VALUE rb_obj_instance_eval(int, const VALUE *, VALUE);
VALUE rb_enumeratorize(VALUE, VALUE, int, const VALUE *);
#define RETURN_ENUMERATOR(obj, argc, argv) \
    do { if (!rb_block_given_p()) return rb_enumeratorize((obj), Qnil, (argc), (argv)); } while (0)
#define RETURN_SIZED_ENUMERATOR(obj, argc, argv, size) RETURN_ENUMERATOR(obj, argc, argv)

/* objects */
VALUE rb_obj_dup(VALUE);
VALUE rb_obj_clone(VALUE);
VALUE rb_obj_id(VALUE);
VALUE rb_obj_is_instance_of(VALUE, VALUE);
VALUE rb_obj_instance_variables(VALUE);
VALUE rb_obj_init_copy(VALUE, VALUE);
VALUE rb_inspect(VALUE);
VALUE rb_any_to_s(VALUE);
VALUE rb_hash(VALUE);
int rb_cmpint(VALUE, VALUE, VALUE);
VALUE rb_convert_type(VALUE, int, const char *, const char *);
void rb_check_frozen(VALUE);
void rb_error_frozen_object(VALUE) SP_CEXT_NORETURN;
void rb_check_arity(int, int, int);
#define BUILTIN_TYPE(v) rb_type((VALUE)(v))
VALUE rb_Integer(VALUE);
VALUE rb_Float(VALUE);
VALUE rb_String(VALUE);
VALUE rb_Array(VALUE);
VALUE rb_Hash(VALUE);
VALUE rb_to_int(VALUE);
VALUE rb_to_float(VALUE);
VALUE rb_to_symbol(VALUE);
ID rb_to_id(VALUE);
ID rb_sym2id(VALUE);
VALUE rb_id2sym(ID);
VALUE rb_id2str(ID);
ID rb_intern_str(VALUE);
ID rb_check_id(volatile VALUE *);
VALUE rb_uint2inum(uintptr_t);
VALUE rb_int2inum(intptr_t);
VALUE rb_int2big(intptr_t);
VALUE rb_uint2big(uintptr_t);
VALUE rb_cstr2inum(const char *, int);
VALUE rb_cstr_to_inum(const char *, int, int);
VALUE rb_str_to_inum(VALUE, int, int);
VALUE rb_dbl2big(double);
double rb_float_value(VALUE);
#define RFLOAT_VALUE(v) rb_float_value((VALUE)(v))
#define RB_FLOAT_TYPE_P(v) RB_TYPE_P((v), T_FLOAT)
#define RB_INTEGER_TYPE_P(v) (FIXNUM_P(v) || RB_TYPE_P((v), T_BIGNUM))
#define CHR2FIX(c) INT2FIX((long)(unsigned char)(c))
#define FIXABLE(n) ((n) <= RUBY_FIXNUM_MAX && (n) >= RUBY_FIXNUM_MIN)
#define POSFIXABLE(n) ((n) <= RUBY_FIXNUM_MAX)
#define FIXNUM_MAX RUBY_FIXNUM_MAX
#define FIXNUM_MIN RUBY_FIXNUM_MIN
#define OFFT2NUM(v) LL2NUM(v)
#define NUM2OFFT(v) ((off_t)NUM2LL(v))
#define PIDT2NUM(v) LONG2NUM(v)
#define NUM2PIDT(v) ((pid_t)NUM2LONG(v))
#define SSIZET2NUM(v) LONG2NUM(v)
#define NUM2SSIZET(v) ((ssize_t)NUM2LONG(v))
#define RBOOL(v) ((v) ? Qtrue : Qfalse)
#define rb_int_new rb_int2inum
#define rb_uint_new rb_uint2inum

/* Strings */
VALUE rb_sprintf(const char *, ...);
VALUE rb_vsprintf(const char *, va_list);
VALUE rb_str_catf(VALUE, const char *, ...);
VALUE rb_str_vcatf(VALUE, const char *, va_list);
VALUE rb_str_format(int, const VALUE *, VALUE);
VALUE rb_str_append(VALUE, VALUE);
VALUE rb_str_buf_append(VALUE, VALUE);
VALUE rb_str_concat(VALUE, VALUE);
VALUE rb_str_split(VALUE, const char *);
VALUE rb_str_times(VALUE, VALUE);
VALUE rb_str_length(VALUE);
long rb_str_strlen(VALUE);
long rb_str_offset(VALUE, long);
VALUE rb_str_subseq(VALUE, long, long);
VALUE rb_str_new_shared(VALUE);
VALUE rb_str_new_static(const char *, long);
VALUE rb_str_inspect(VALUE);
VALUE rb_str_dump(VALUE);
VALUE rb_str_equal(VALUE, VALUE);
int rb_str_cmp(VALUE, VALUE);
VALUE rb_str_unlocktmp(VALUE);
VALUE rb_str_locktmp(VALUE);
VALUE rb_str_export(VALUE);
VALUE rb_str_export_locale(VALUE);
VALUE rb_str_scrub(VALUE, VALUE);
VALUE rb_str_to_str(VALUE);
VALUE rb_str_to_interned_str(VALUE);
VALUE rb_interned_str(const char *, long);
VALUE rb_interned_str_cstr(const char *);
VALUE rb_usascii_str_new(const char *, long);
VALUE rb_usascii_str_new_cstr(const char *);
#define rb_usascii_str_new2 rb_usascii_str_new_cstr
#define rb_usascii_str_new_static rb_usascii_str_new
VALUE rb_external_str_new(const char *, long);
VALUE rb_external_str_new_cstr(const char *);
VALUE rb_external_str_new_with_enc(const char *, long, rb_encoding *);
VALUE rb_locale_str_new(const char *, long);
VALUE rb_locale_str_new_cstr(const char *);
VALUE rb_filesystem_str_new(const char *, long);
VALUE rb_filesystem_str_new_cstr(const char *);
VALUE rb_str_conv_enc(VALUE, rb_encoding *, rb_encoding *);
VALUE rb_enc_str_new_cstr(const char *, rb_encoding *);
#define rb_enc_str_new_static rb_enc_str_new
VALUE rb_enc_str_buf_cat(VALUE, const char *, long, rb_encoding *);
VALUE rb_enc_sprintf(rb_encoding *, const char *, ...);
void rb_enc_raise(rb_encoding *, VALUE, const char *, ...) SP_CEXT_NORETURN;
rb_encoding *rb_enc_find(const char *);
rb_encoding *rb_to_encoding(VALUE);
int rb_to_encoding_index(VALUE);
VALUE rb_enc_default_external(void);
VALUE rb_enc_default_internal(void);
rb_encoding *rb_default_external_encoding(void);
rb_encoding *rb_locale_encoding(void);
rb_encoding *rb_filesystem_encoding(void);
rb_encoding *rb_enc_compatible(VALUE, VALUE);
rb_encoding *rb_enc_check(VALUE, VALUE);
void rb_enc_copy(VALUE, VALUE);
int rb_enc_str_asciionly_p(VALUE);
int rb_enc_str_asciicompat_p(VALUE);
#define rb_enc_asciicompat(enc) (rb_enc_mbminlen(enc) == 1)
int rb_enc_mbminlen(rb_encoding *);
VALUE rb_obj_encoding(VALUE);
VALUE rb_enc_symname_p(const char *, rb_encoding *);
ID rb_intern_enc_(const char *, long, rb_encoding *);
#undef rb_intern3
#define rb_intern3(name, len, enc) rb_intern_enc_((name), (len), (enc))
#undef rb_check_string_type
#undef rb_check_convert_type
VALUE rb_check_convert_type(VALUE, int, const char *, const char *);
VALUE rb_check_string_type(VALUE);
VALUE rb_check_array_type(VALUE);
VALUE rb_check_hash_type(VALUE);
#undef rb_obj_as_string
VALUE rb_obj_as_string(VALUE);
#undef StringValue
VALUE sp_cext_string_value(VALUE *);
#define StringValue(v) sp_cext_string_value(&(v))
#undef StringValuePtr
#undef StringValueCStr
char *sp_cext_string_value_ptr(VALUE *);
char *sp_cext_string_value_cstr(VALUE *);
#define StringValuePtr(v) sp_cext_string_value_ptr(&(v))
#define StringValueCStr(v) sp_cext_string_value_cstr(&(v))
#define SafeStringValue StringValue
#define FilePathValue(v) ((v) = rb_get_path(v))
VALUE rb_get_path(VALUE);
#define RSTRING_LENINT(v) ((int)RSTRING_LEN(v))
#define RB_ENCODING_GET ENCODING_GET
#define RB_ENCODING_SET ENCODING_SET
static inline int rb_isalpha(int c) { return ('a' <= c && c <= 'z') || ('A' <= c && c <= 'Z'); }
static inline int rb_isdigit(int c) { return '0' <= c && c <= '9'; }
static inline int rb_isalnum(int c) { return rb_isalpha(c) || rb_isdigit(c); }
static inline int rb_isupper(int c) { return 'A' <= c && c <= 'Z'; }
static inline int rb_islower(int c) { return 'a' <= c && c <= 'z'; }
static inline int rb_tolower(int c) { return rb_isupper(c) ? c + 32 : c; }
static inline int rb_toupper(int c) { return rb_islower(c) ? c - 32 : c; }
#define ISSPACE(c) rb_isspace((unsigned char)(c))
#define ISALPHA(c) rb_isalpha((unsigned char)(c))
#define ISDIGIT(c) rb_isdigit((unsigned char)(c))
#define ISALNUM(c) rb_isalnum((unsigned char)(c))
#define ISUPPER(c) rb_isupper((unsigned char)(c))
#define ISLOWER(c) rb_islower((unsigned char)(c))
#define TOLOWER(c) rb_tolower((unsigned char)(c))
#define TOUPPER(c) rb_toupper((unsigned char)(c))
#define STRCASECMP strcasecmp
#define STRNCASECMP strncasecmp

/* Arrays, Hashes and Ranges */
#define rb_ary_new_with_capa rb_ary_new_capa
#define RARRAY_LENINT(v) ((int)RARRAY_LEN(v))
/* a copy that lives as long as the running call: an Array of Spinel holds no
 * VALUE. It is const, as writes to it reach no Array. */
const VALUE *sp_cext_array_const_ptr(VALUE);
#define RARRAY_CONST_PTR(v) sp_cext_array_const_ptr((VALUE)(v))
#define RARRAY_ASET(v, i, x) rb_ary_store((v), (i), (x))
VALUE rb_assoc_new(VALUE, VALUE);
VALUE rb_ary_cat(VALUE, const VALUE *, long);
VALUE rb_ary_clear(VALUE);
VALUE rb_ary_concat(VALUE, VALUE);
VALUE rb_ary_plus(VALUE, VALUE);
VALUE rb_ary_delete_at(VALUE, long);
VALUE rb_ary_dup(VALUE);
VALUE rb_ary_each(VALUE);
VALUE rb_ary_freeze(VALUE);
VALUE rb_ary_includes(VALUE, VALUE);
VALUE rb_ary_join(VALUE, VALUE);
VALUE rb_ary_reverse(VALUE);
VALUE rb_ary_shift(VALUE);
VALUE rb_ary_unshift(VALUE, VALUE);
VALUE rb_ary_sort(VALUE);
VALUE rb_ary_sort_bang(VALUE);
VALUE rb_ary_to_ary(VALUE);
VALUE rb_ary_to_s(VALUE);
VALUE rb_ary_replace(VALUE, VALUE);
VALUE rb_ary_resize(VALUE, long);
VALUE rb_hash_delete(VALUE, VALUE);
VALUE rb_hash_delete_if(VALUE);
VALUE rb_hash_fetch(VALUE, VALUE);
VALUE rb_hash_has_key(VALUE, VALUE);
VALUE rb_hash_keys(VALUE);
VALUE rb_hash_values(VALUE);
VALUE rb_hash_size(VALUE);
size_t rb_hash_size_num(VALUE);
VALUE rb_hash_update_by(VALUE, VALUE, void *);
VALUE rb_hash_set_ifnone(VALUE, VALUE);
VALUE rb_ident_hash_new(void);
#define RHASH_EMPTY_P(h) (RHASH_SIZE(h) == 0)
VALUE rb_range_new(VALUE, VALUE, int);
int rb_range_values(VALUE, VALUE *, VALUE *, int *);
VALUE rb_range_beg_len(VALUE, long *, long *, long, int);
VALUE rb_struct_aref(VALUE, VALUE);
VALUE rb_struct_aset(VALUE, VALUE, VALUE);
VALUE rb_struct_getmember(VALUE, ID);
VALUE rb_reg_new_str(VALUE, int);
VALUE rb_reg_regcomp(VALUE);
VALUE rb_reg_match(VALUE, VALUE);
VALUE rb_reg_nth_match(int, VALUE);
VALUE rb_time_new(time_t, long);
VALUE rb_time_nano_new(time_t, long);
VALUE rb_time_num_new(VALUE, VALUE);
struct timeval rb_time_timeval(VALUE);
struct timespec rb_time_timespec(VALUE);
VALUE rb_Rational(VALUE, VALUE);
#define rb_rational_new rb_Rational
#define rb_rational_new2(a, b) rb_Rational((a), (b))
VALUE rb_rational_num(VALUE);
VALUE rb_rational_den(VALUE);

/* exceptions, threads and output */
#undef rb_exc_new3
VALUE rb_exc_new_str(VALUE, VALUE);
#define rb_exc_new3 rb_exc_new_str
void rb_memerror(void) SP_CEXT_NORETURN;
void rb_notimplement(void) SP_CEXT_NORETURN;
VALUE rb_f_notimplement(int, const VALUE *, VALUE, VALUE);
void rb_name_error(ID, const char *, ...) SP_CEXT_NORETURN;
void rb_loaderror(const char *, ...) SP_CEXT_NORETURN;
void rb_syserr_fail(int, const char *) SP_CEXT_NORETURN;
void rb_exit(int) SP_CEXT_NORETURN;
VALUE rb_make_exception(int, const VALUE *);
VALUE rb_make_backtrace(void);
typedef enum {
    RB_WARN_CATEGORY_NONE, RB_WARN_CATEGORY_DEPRECATED, RB_WARN_CATEGORY_EXPERIMENTAL, RB_WARN_CATEGORY_PERFORMANCE
} rb_warning_category_t;
void rb_category_warn(rb_warning_category_t, const char *, ...);
#define rb_category_warning rb_category_warn
int rb_warning_category_enabled_p(rb_warning_category_t);
VALUE rb_thread_current(void);
VALUE rb_thread_local_aref(VALUE, ID);
VALUE rb_thread_local_aset(VALUE, ID, VALUE);
VALUE rb_thread_create(VALUE (*)(void *), void *);
void rb_thread_check_ints(void);
void rb_thread_schedule(void);
int rb_during_gc(void);
VALUE rb_mutex_new(void);
VALUE rb_mutex_lock(VALUE);
VALUE rb_mutex_unlock(VALUE);
VALUE rb_mutex_synchronize(VALUE, VALUE (*)(VALUE), VALUE);
VALUE rb_io_write(VALUE, VALUE);
VALUE rb_io_puts(int, const VALUE *, VALUE);
VALUE rb_io_flush(VALUE);
void rb_p(VALUE);
void rb_set_end_proc(void (*)(VALUE), VALUE);
#define rb_cObject_check(v) (v)
VALUE rb_marshal_dump(VALUE, VALUE);
VALUE rb_marshal_load(VALUE);
extern VALUE rb_stdout, rb_stderr, rb_stdin;

/* names of CRuby 3 that the older ones stand for, and what oj and its kin read */
#include <math.h>
#define RB_ALLOC_N ALLOC_N
#define RB_ALLOC ALLOC
#define RB_ZALLOC_N ZALLOC_N
#define RB_ZALLOC ZALLOC
#define RB_REALLOC_N REALLOC_N
#define RB_INT2NUM INT2NUM
#define RB_UINT2NUM UINT2NUM
#define RB_LONG2NUM LONG2NUM
#define RB_NUM2LONG NUM2LONG
#define RB_NUM2INT NUM2INT
#define RUBY_T_NONE T_NONE
#define RUBY_T_OBJECT T_OBJECT
#define RUBY_T_CLASS T_CLASS
#define RUBY_T_MODULE T_MODULE
#define RUBY_T_FLOAT T_FLOAT
#define RUBY_T_STRING T_STRING
#define RUBY_T_REGEXP T_REGEXP
#define RUBY_T_ARRAY T_ARRAY
#define RUBY_T_HASH T_HASH
#define RUBY_T_STRUCT T_STRUCT
#define RUBY_T_BIGNUM T_BIGNUM
#define RUBY_T_FILE T_FILE
#define RUBY_T_DATA T_DATA
#define RUBY_T_MATCH T_MATCH
#define RUBY_T_COMPLEX T_COMPLEX
#define RUBY_T_RATIONAL T_RATIONAL
#define RUBY_T_NIL T_NIL
#define RUBY_T_TRUE T_TRUE
#define RUBY_T_FALSE T_FALSE
#define RUBY_T_SYMBOL T_SYMBOL
#define RUBY_T_FIXNUM T_FIXNUM
#define RUBY_T_UNDEF T_UNDEF
#define RBASIC_CLASS(v) rb_obj_class((VALUE)(v))
#define OBJ_FREEZE(v) rb_obj_freeze((VALUE)(v))
#define RB_OBJ_FREEZE OBJ_FREEZE
#define rb_array_len(v) RARRAY_LEN(v)
#undef RSTRUCT_GET
#define RSTRUCT_GET(s, i) rb_struct_aref((VALUE)(s), INT2FIX(i))
#define RSTRUCT_SET(s, i, v) rb_struct_aset((VALUE)(s), INT2FIX(i), (v))
#define RSTRUCT_LEN(s) NUM2LONG(rb_struct_size((VALUE)(s)))
extern VALUE rb_cFile, rb_cRandom, rb_cDir, rb_cBinding, rb_mMath;
int rb_obj_method_arity(VALUE, ID);
int rb_mod_method_arity(VALUE, ID);
VALUE rb_struct_s_members(VALUE);
VALUE rb_struct_members(VALUE);
VALUE rb_struct_size(VALUE);
VALUE rb_proc_call_with_block(VALUE, int, const VALUE *, VALUE);
void rb_ivar_foreach(VALUE, int (*)(ID, VALUE, st_data_t), st_data_t);
st_index_t rb_ivar_count(VALUE);
void rb_hash_bulk_insert(long, const VALUE *, VALUE);
VALUE rb_time_timespec_new(const struct timespec *, int);
VALUE rb_gc_enable(void);
VALUE rb_gc_disable(void);
VALUE rb_check_symbol_cstr(const char *, long, rb_encoding *);
VALUE rb_big2str(VALUE, int);
st_index_t rb_memhash(const void *, long);
double rb_cstr_to_dbl(const char *, int);
VALUE rb_complex_new(VALUE, VALUE);
VALUE rb_complex_real(VALUE);
VALUE rb_complex_imag(VALUE);

/* what mini_racer and its kin read */
#include <assert.h>
#include <stdbool.h>
#ifndef LONG_LONG
#define LONG_LONG long long
#endif
/* an encoding by its fields, as CRuby's OnigEncodingType starts with its name
 * elsewhere: here only the name is for an extension to read */
struct sp_cext_encoding { int binary; int index; const char *name; };
#define ENC_CODERANGE_SET(v, cr) ((void)(v), (void)(cr))
#define ENC_CODERANGE_CLEAR(v) ((void)(v))
/* a copy, as RARRAY_CONST_PTR: a write to it reaches no Array */
#define RARRAY_PTR(v) ((VALUE *)sp_cext_array_const_ptr((VALUE)(v)))
#define INTEGER_PACK_LITTLE_ENDIAN (INTEGER_PACK_LSWORD_FIRST | INTEGER_PACK_LSBYTE_FIRST)
#define INTEGER_PACK_BIG_ENDIAN (INTEGER_PACK_MSWORD_FIRST | INTEGER_PACK_MSBYTE_FIRST)
#define INTEGER_PACK_FORCE_BIGNUM 0x100
#define INTEGER_PACK_NEGATIVE 0x200
VALUE rb_integer_unpack(const void *, size_t, size_t, size_t, int);
size_t rb_absint_numwords(VALUE, size_t, size_t *);
#define RB_NOGVL_INTR_FAIL 0x1
#define RB_NOGVL_UBF_ASYNC_SAFE 0x2
#define RB_NOGVL_OFFLOAD_SAFE 0x4
void *rb_nogvl(void *(*)(void *), void *, rb_unblock_function_t *, void *, int);
void *rb_thread_call_with_gvl(void *(*)(void *), void *);
bool rb_thread_lock_native_thread(void);
int ruby_native_thread_p(void);
VALUE rb_str_encode_ospath(VALUE);

/* st tables. A table compares its keys through its type; the numeric and the
 * String table are the two CRuby makes by name. */
struct st_hash_type { int (*compare)(st_data_t, st_data_t); st_index_t (*hash)(st_data_t); };
typedef struct st_table st_table;
struct st_table {
    const struct st_hash_type *type;
    st_index_t num_entries;
    st_index_t used, capacity;            /* entries in insertion order, the deleted ones too */
    struct sp_st_entry *entries;
    st_index_t bucket_mask;
    st_index_t *buckets;                  /* entry + 1; 0 for an empty slot */
};
st_table *st_init_table(const struct st_hash_type *);
st_table *st_init_table_with_size(const struct st_hash_type *, st_index_t);
st_table *st_init_numtable(void);
st_table *st_init_numtable_with_size(st_index_t);
st_table *st_init_strtable(void);
st_table *st_init_strtable_with_size(st_index_t);
int st_insert(st_table *, st_data_t, st_data_t);
void st_add_direct(st_table *, st_data_t, st_data_t);
int st_lookup(st_table *, st_data_t, st_data_t *);
#define st_is_member(table, key) st_lookup((table), (key), (st_data_t *)0)
int st_delete(st_table *, st_data_t *, st_data_t *);
typedef int st_foreach_callback_func(st_data_t, st_data_t, st_data_t);
int st_foreach(st_table *, st_foreach_callback_func *, st_data_t);
int st_foreach_safe(st_table *, st_foreach_callback_func *, st_data_t);
void st_clear(st_table *);
void st_free_table(st_table *);
size_t st_memsize(const st_table *);
st_table *st_copy(st_table *);
int st_numcmp(st_data_t, st_data_t);
st_index_t st_numhash(st_data_t);
#endif
