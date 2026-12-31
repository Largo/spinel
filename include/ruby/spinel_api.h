/* The API past what the bridge itself needs (ruby.h, ruby/spinel_record.h):
 * the same for a compiled program and for an extension that the interpreter
 * loads. lib/sp_cext_api.c defines the functions, most of them by the method
 * that CRuby's function is the body of. */
#ifndef SPINEL_RUBY_API_H
#define SPINEL_RUBY_API_H
#include <ruby/encoding.h>
#include <ruby/thread.h>
#include <ruby/spinel_classes.h>
#define SP_CEXT_CLASS_DECLARE(variable, name, module) extern VALUE variable;
SP_CEXT_CLASSES(SP_CEXT_CLASS_DECLARE)
#undef SP_CEXT_CLASS_DECLARE

#define RB_ID2SYM ID2SYM
#define RB_SYM2ID SYM2ID
#define T_SYMBOL_P SYMBOL_P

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
/* RDATA(object)->dmark and ->dfree, read or assigned: this object's own from
 * then on. ->data is as of the RDATA(); it is changed through DATA_PTR. (The
 * members up to dfree and data stand where rb_data_type_t has them.) */
struct RData {
    const char *sp_name;
    RUBY_DATA_FUNC dmark, dfree;
    void *sp_reserved[4];
    void *const data;
};
struct RData *sp_cext_rdata(VALUE);
#define RDATA(v) sp_cext_rdata((VALUE)(v))

#define ALLOCA_N(type, n) ((type *)__builtin_alloca(sizeof(type) * (size_t)(n)))
#define ALLOCV_N RB_ALLOCV_N
#define ALLOCV(handle, n) sp_cext_allocv(&(handle), 1, (size_t)(n))
#define ALLOCV_END(handle) ((void)((handle) = Qnil))
#define MEMZERO(p, type, n) memset((p), 0, sizeof(type) * (size_t)(n))
#define MEMCMP(a, b, type, n) memcmp((a), (b), sizeof(type) * (size_t)(n))
char *ruby_strdup(const char *);
void ruby_malloc_size_overflow(size_t, size_t) __attribute__((noreturn));
#define rb_strlen_lit(str) (sizeof(str "") - 1)
#define RUBY_EXTERN extern
/* an extension's own Init in two halves, one per VM in CRuby */
#define InitVM(ext) do { void InitVM_##ext(void); InitVM_##ext(); } while (0)
/* checked by CRuby built with RUBY_DEBUG alone */
#ifndef RUBY_ASSERT
#define RUBY_ASSERT(...) ((void)0)
#endif
void rb_gc(void);
void rb_gc_mark_maybe(VALUE);
void rb_gc_adjust_memory_usage(ssize_t);

/* definitions */
void rb_define_protected_method(VALUE, const char *, VALUE (*)(ANYARGS), int);
#define rb_define_global_function(name, fn, arity) rb_define_module_function(rb_mKernel, (name), (fn), (arity))
#define rb_define_global_const(name, value) rb_define_const(rb_cObject, (name), (value))
#define rb_define_class_id_under(outer, id, super) rb_define_class_under((outer), rb_id2name(id), (super))
#define rb_define_module_id_under(outer, id) rb_define_module_under((outer), rb_id2name(id))
VALUE rb_singleton_class(VALUE);
#define rb_alias(klass, to, from) rb_define_alias((klass), rb_id2name(to), rb_id2name(from))
#define rb_attr(klass, id, read, write, ex) ((void)(ex), rb_define_attr((klass), rb_id2name(id), (read), (write)))
#define rb_undef(klass, id) rb_undef_method((klass), rb_id2name(id))
#define rb_const_set(klass, id, value) rb_define_const((klass), rb_id2name(id), (value))
int rb_const_defined_at(VALUE, ID);
#define rb_const_defined_from rb_const_defined
#define rb_const_get_from rb_const_get
VALUE rb_cv_get(VALUE, const char *);
void rb_cv_set(VALUE, const char *, VALUE);
VALUE rb_cvar_get(VALUE, ID);
void rb_cvar_set(VALUE, ID, VALUE);
VALUE rb_cvar_defined(VALUE, ID);
VALUE rb_gv_get(const char *);
VALUE rb_gv_set(const char *, VALUE);
#define rb_attr_get rb_ivar_get
VALUE rb_class_superclass(VALUE);
VALUE rb_class_name(VALUE);
VALUE rb_class_real(VALUE);
VALUE rb_class_path(VALUE);
VALUE rb_mod_name(VALUE);
VALUE rb_mod_ancestors(VALUE);
VALUE rb_path_to_class(VALUE);
VALUE rb_require(const char *);

VALUE rb_funcallv_public(VALUE, ID, int, const VALUE *);
#define rb_funcall3 rb_funcallv_public
VALUE rb_funcallv_kw(VALUE, ID, int, const VALUE *, int);
VALUE rb_funcall_with_block(VALUE, ID, int, const VALUE *, VALUE);
VALUE rb_funcall_passing_block(VALUE, ID, int, const VALUE *);
VALUE rb_check_funcall(VALUE, ID, int, const VALUE *);
void rb_obj_call_init(VALUE, int, const VALUE *);
void rb_obj_call_init_kw(VALUE, int, const VALUE *, int);
#define RB_PASS_CALLED_KEYWORDS 2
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
/* (macros in a compiled program: ruby/spinel_record.h) */
int (rb_respond_to)(VALUE, ID);
int (rb_obj_respond_to)(VALUE, ID, int);
VALUE (rb_check_string_type)(VALUE);
VALUE (rb_obj_as_string)(VALUE);
char *sp_cext_string_value_ptr(volatile VALUE *);
int rb_method_boundp(VALUE, ID, int);
VALUE rb_obj_instance_eval(int, const VALUE *, VALUE);
ID rb_frame_this_func(void);
/* (the method's name Qnil: that of the method that runs) */
typedef VALUE rb_enumerator_size_func(VALUE obj, VALUE args, VALUE enumerator);
VALUE rb_enumeratorize(VALUE, VALUE, int, const VALUE *);
VALUE rb_enumeratorize_with_size(VALUE, VALUE, int, const VALUE *, rb_enumerator_size_func *);
#define SIZED_ENUMERATOR(obj, argc, argv, size) \
    rb_enumeratorize_with_size((obj), Qnil, (argc), (argv), (rb_enumerator_size_func *)(size))
#define RETURN_SIZED_ENUMERATOR(obj, argc, argv, size) \
    do { if (!rb_block_given_p()) return SIZED_ENUMERATOR(obj, argc, argv, size); } while (0)
#define RETURN_ENUMERATOR(obj, argc, argv) RETURN_SIZED_ENUMERATOR(obj, argc, argv, 0)

/* objects */
VALUE rb_obj_dup(VALUE);
VALUE rb_obj_clone(VALUE);
VALUE rb_obj_id(VALUE);
VALUE rb_obj_is_instance_of(VALUE, VALUE);
VALUE rb_obj_instance_variables(VALUE);
VALUE rb_obj_init_copy(VALUE, VALUE);
#define RB_OBJ_INIT_COPY(obj, orig) ((obj) != (orig) && (rb_obj_init_copy((obj), (orig)), 1))
#define OBJ_INIT_COPY(obj, orig) RB_OBJ_INIT_COPY(obj, orig)
VALUE rb_inspect(VALUE);
VALUE rb_any_to_s(VALUE);
VALUE rb_hash(VALUE);
int rb_cmpint(VALUE, VALUE, VALUE);
void rb_check_frozen(VALUE);
void rb_error_frozen_object(VALUE) SP_CEXT_NORETURN;
void rb_error_frozen(const char *) SP_CEXT_NORETURN;
void rb_check_arity(int, int, int);
#define BUILTIN_TYPE(v) rb_type((VALUE)(v))
#define RB_BUILTIN_TYPE BUILTIN_TYPE
/* (CRuby takes it from ObjectSpace, which there is none of) */
static inline VALUE rb_obj_hide(VALUE v) { return v; }
int ruby_stack_check(void);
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
VALUE rb_sym_to_s(VALUE);
int rb_is_const_id(ID);
int rb_is_global_id(ID);
int rb_is_instance_id(ID);
int rb_is_class_id(ID);
int rb_is_local_id(ID);
int rb_is_attrset_id(ID);
VALUE rb_define_class_id(ID, VALUE);
VALUE rb_mod_remove_const(VALUE, VALUE);
VALUE rb_mod_module_eval(int, const VALUE *, VALUE);
VALUE rb_call_super(int, const VALUE *);
void *rb_alloc_tmp_buffer(volatile VALUE *, long);
void *rb_alloc_tmp_buffer_with_count(volatile VALUE *, size_t, size_t);
void rb_free_tmp_buffer(volatile VALUE *);
#define Check_TypedStruct(v, t) rb_check_typeddata((VALUE)(v), (t))
ID rb_intern_str(VALUE);
ID rb_check_id(volatile VALUE *);
VALUE rb_uint2inum(uintptr_t);
VALUE rb_big_norm(VALUE);
double rb_big2dbl(VALUE);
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
static inline int RB_INTEGER_TYPE_P(VALUE v) { return FIXNUM_P(v) || RB_TYPE_P(v, T_BIGNUM); }
#define RB_INTEGER_TYPE_P RB_INTEGER_TYPE_P   /* (extensions ask with #ifdef) */
#define CHR2FIX(c) INT2FIX((long)(unsigned char)(c))
#define FIXABLE(n) ((n) <= RUBY_FIXNUM_MAX && (n) >= RUBY_FIXNUM_MIN)
#define POSFIXABLE(n) ((n) <= RUBY_FIXNUM_MAX)
#define FIXNUM_MAX RUBY_FIXNUM_MAX
#define FIXNUM_MIN RUBY_FIXNUM_MIN
#define OFFT2NUM(v) LL2NUM(v)
#define NUM2OFFT(v) ((off_t)NUM2LL(v))
#define PIDT2NUM(v) INT2NUM(v)
#define NUM2PIDT(v) ((pid_t)NUM2INT(v))
#define UIDT2NUM(v) UINT2NUM(v)
#define NUM2UIDT(v) ((uid_t)NUM2UINT(v))
#define GIDT2NUM(v) UINT2NUM(v)
#define NUM2GIDT(v) ((gid_t)NUM2UINT(v))
/* (a short where the system's mode_t is one, a signed int where its dev_t is: macOS and the BSDs) */
#define MODET2NUM(v) UINT2NUM(v)
#define NUM2MODET(v) (sizeof(mode_t) == sizeof(short) ? (mode_t)NUM2USHORT(v) : (mode_t)NUM2UINT(v))
#define DEVT2NUM(v) (sizeof(dev_t) == sizeof(int) ? INT2NUM((int)(v)) : ULONG2NUM(v))
#define NUM2DEVT(v) (sizeof(dev_t) == sizeof(int) ? (dev_t)NUM2INT(v) : (dev_t)NUM2ULONG(v))
#define TIMET2NUM(v) LONG2NUM(v)
#define NUM2TIMET(v) ((time_t)NUM2LONG(v))
#define CLOCKID2NUM(v) INT2NUM(v)
#define NUM2CLOCKID(v) ((clockid_t)NUM2INT(v))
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
VALUE rb_str_tmp_new(long);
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
int sp_cext_enc_asciicompat(rb_encoding *);
VALUE sp_cext_str_encode(VALUE, rb_encoding *, rb_encoding *);
#define rb_enc_asciicompat(enc) sp_cext_enc_asciicompat(enc)
int rb_enc_mbminlen(rb_encoding *);
VALUE rb_obj_encoding(VALUE);
VALUE rb_enc_symname_p(const char *, rb_encoding *);
ID rb_intern_enc_(const char *, long, rb_encoding *);
VALUE rb_check_array_type(VALUE);
VALUE rb_check_hash_type(VALUE);
#define SafeStringValue StringValue
#define FilePathValue(v) ((v) = rb_get_path(v))
VALUE rb_get_path(VALUE);
#define RSTRING_LENINT(v) ((int)RSTRING_LEN(v))
#define RB_ENCODING_GET ENCODING_GET
#define RB_ENCODING_SET ENCODING_SET
static inline int rb_isalpha(int c) { return ('a' <= c && c <= 'z') || ('A' <= c && c <= 'Z'); }
static inline int rb_isdigit(int c) { return '0' <= c && c <= '9'; }
static inline int rb_isalnum(int c) { return rb_isalpha(c) || rb_isdigit(c); }
static inline int rb_isxdigit(int c) { return rb_isdigit(c) || ('a' <= c && c <= 'f') || ('A' <= c && c <= 'F'); }
static inline int rb_isupper(int c) { return 'A' <= c && c <= 'Z'; }
static inline int rb_islower(int c) { return 'a' <= c && c <= 'z'; }
static inline int rb_tolower(int c) { return rb_isupper(c) ? c + 32 : c; }
static inline int rb_toupper(int c) { return rb_islower(c) ? c - 32 : c; }
#define ISSPACE(c) rb_isspace((unsigned char)(c))
#define ISALPHA(c) rb_isalpha((unsigned char)(c))
#define ISDIGIT(c) rb_isdigit((unsigned char)(c))
#define ISXDIGIT(c) rb_isxdigit((unsigned char)(c))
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
/* An Array of Spinel holds no VALUE: the pointer is to a buffer of its
 * elements, the same one each time the running call asks (lib/sp_cext.c).
 * What C writes to it is stored in the Array before Ruby code runs, and when
 * the call returns. That takes a comparison of the whole buffer, so the
 * recorder finds the uses that may write by the line in the preprocessed
 * source, and SP_CEXT_ARRAY_WRITES(line) tells them from those that read. */
const VALUE *sp_cext_array_const_ptr(VALUE);
#define RARRAY_CONST_PTR(v) sp_cext_array_const_ptr((VALUE)(v))
VALUE *sp_cext_array_ptr(VALUE, int writes);
#ifdef SP_CEXT_ARRAY_WRITES
#define RARRAY_PTR(v) sp_cext_array_ptr((VALUE)(v), SP_CEXT_ARRAY_WRITES(__LINE__))
#else
#define RARRAY_PTR(v) sp_cext_array_ptr((VALUE)(v), 0 * __LINE__)
#endif
#define RARRAY_ASET(v, i, x) rb_ary_store((v), (i), (x))
VALUE rb_assoc_new(VALUE, VALUE);
VALUE rb_ary_cat(VALUE, const VALUE *, long);
VALUE rb_ary_clear(VALUE);
VALUE rb_ary_concat(VALUE, VALUE);
VALUE rb_ary_plus(VALUE, VALUE);
VALUE rb_ary_delete_at(VALUE, long);
VALUE rb_ary_aref(int, const VALUE *, VALUE);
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
typedef struct { VALUE begin, end, step; int exclude_end; } rb_arithmetic_sequence_components_t;
int rb_arithmetic_sequence_extract(VALUE, rb_arithmetic_sequence_components_t *);
VALUE rb_range_beg_len(VALUE, long *, long *, long, int);
VALUE rb_struct_aref(VALUE, VALUE);
VALUE rb_struct_aset(VALUE, VALUE, VALUE);
VALUE rb_struct_getmember(VALUE, ID);
VALUE rb_reg_new_str(VALUE, int);
VALUE rb_reg_regcomp(VALUE);
VALUE rb_reg_match(VALUE, VALUE);
VALUE rb_reg_nth_match(int, VALUE);
VALUE rb_reg_last_match(VALUE);
VALUE rb_reg_match_pre(VALUE);
VALUE rb_reg_match_post(VALUE);
VALUE rb_reg_match_last(VALUE);
VALUE rb_reg_quote(VALUE);
int rb_reg_options(VALUE);
VALUE rb_time_new(time_t, long);
VALUE rb_time_nano_new(time_t, long);
VALUE rb_time_num_new(VALUE, VALUE);
struct timeval rb_time_timeval(VALUE);
struct timespec rb_time_timespec(VALUE);
struct timespec rb_time_timespec_interval(VALUE);
struct timeval rb_time_interval(VALUE);
VALUE rb_time_utc_offset(VALUE);
void rb_timespec_now(struct timespec *);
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
void rb_syserr_fail_str(int, VALUE) SP_CEXT_NORETURN;
void rb_sys_fail_str(VALUE) SP_CEXT_NORETURN;
VALUE rb_syserr_new(int, const char *);
VALUE rb_syserr_new_str(int, VALUE);
void rb_eof_error(void) SP_CEXT_NORETURN;
void rb_exit(int) SP_CEXT_NORETURN;
VALUE rb_make_exception(int, const VALUE *);
VALUE rb_make_backtrace(void);
typedef enum {
    RB_WARN_CATEGORY_NONE, RB_WARN_CATEGORY_DEPRECATED, RB_WARN_CATEGORY_EXPERIMENTAL, RB_WARN_CATEGORY_PERFORMANCE
} rb_warning_category_t;
void rb_category_warn(rb_warning_category_t, const char *, ...);
#define rb_category_warning rb_category_warn
int rb_warning_category_enabled_p(rb_warning_category_t);
/* $stdout, $stderr and $stdin as they are when C names them */
VALUE sp_cext_stdio(int);
#if !defined(SP_CEXT_HOST) && !defined(SP_CEXT_DYNAMIC)
#define rb_stdin sp_cext_stdio(0)
#define rb_stdout sp_cext_stdio(1)
#define rb_stderr sp_cext_stdio(2)
#endif
/* A set of file descriptors of any size: maxfd is one past the highest. */
typedef struct { int maxfd; fd_set *fdset; } rb_fdset_t;
void rb_fd_init(rb_fdset_t *);
void rb_fd_term(rb_fdset_t *);
void rb_fd_zero(rb_fdset_t *);
void rb_fd_set(int, rb_fdset_t *);
void rb_fd_clr(int, rb_fdset_t *);
int rb_fd_isset(int, const rb_fdset_t *);
void rb_fd_copy(rb_fdset_t *, const fd_set *, int);
void rb_fd_dup(rb_fdset_t *, const rb_fdset_t *);
int rb_fd_select(int, rb_fdset_t *, rb_fdset_t *, rb_fdset_t *, struct timeval *);
int rb_thread_fd_select(int, rb_fdset_t *, rb_fdset_t *, rb_fdset_t *, struct timeval *);
static inline fd_set *rb_fd_ptr(const rb_fdset_t *f) { return f->fdset; }
static inline int rb_fd_max(const rb_fdset_t *f) { return f->maxfd; }
#define rb_fd_ptr rb_fd_ptr
#define rb_fd_max rb_fd_max
int rb_wait_for_single_fd(int, int, struct timeval *);
int rb_thread_wait_fd(int);
int rb_thread_fd_writable(int);
VALUE rb_thread_current(void);
VALUE rb_thread_local_aref(VALUE, ID);
VALUE rb_thread_local_aset(VALUE, ID, VALUE);
VALUE rb_thread_create(VALUE (*)(void *), void *);
void rb_thread_check_ints(void);
void rb_thread_schedule(void);
int rb_during_gc(void);
VALUE rb_mutex_new(void);
VALUE rb_mutex_locked_p(VALUE);
VALUE rb_mutex_trylock(VALUE);
VALUE rb_mutex_sleep(VALUE, VALUE);
VALUE rb_mutex_lock(VALUE);
VALUE rb_mutex_unlock(VALUE);
VALUE rb_mutex_synchronize(VALUE, VALUE (*)(VALUE), VALUE);
VALUE rb_io_write(VALUE, VALUE);
VALUE rb_io_puts(int, const VALUE *, VALUE);
VALUE rb_io_addstr(VALUE, VALUE);
VALUE rb_io_print(int, const VALUE *, VALUE);
VALUE rb_io_printf(int, const VALUE *, VALUE);
VALUE rb_io_flush(VALUE);
VALUE rb_io_close(VALUE);
VALUE rb_io_gets(VALUE);
VALUE rb_io_getbyte(VALUE);
VALUE rb_io_ungetc(VALUE, VALUE);
VALUE rb_io_ungetbyte(VALUE, VALUE);
VALUE rb_io_eof(VALUE);
VALUE rb_io_binmode(VALUE);
VALUE rb_io_ascii8bit_binmode(VALUE);
VALUE rb_file_open(const char *, const char *);
VALUE rb_file_open_str(VALUE, const char *);
void rb_update_max_fd(int);
void rb_fd_fix_cloexec(int);
int rb_cloexec_open(const char *, int, mode_t);
int rb_cloexec_dup(int);
int rb_cloexec_dup2(int, int);
int rb_cloexec_fcntl_dupfd(int, int);
int rb_cloexec_pipe(int *);
int rb_pipe(int *);
int rb_reserved_fd_p(int);
void rb_thread_fd_close(int);
void rb_p(VALUE);
void rb_set_end_proc(void (*)(VALUE), VALUE);
VALUE rb_marshal_dump(VALUE, VALUE);
VALUE rb_marshal_load(VALUE);

/* names of CRuby 3 that the older ones stand for, and what oj and its kin read */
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
#define RB_OBJ_FREEZE OBJ_FREEZE
#define rb_array_len(v) RARRAY_LEN(v)
#define RSTRUCT_SET(s, i, v) rb_struct_aset((VALUE)(s), INT2FIX(i), (v))
#define RSTRUCT_LEN(s) NUM2LONG(rb_struct_size((VALUE)(s)))
int rb_obj_method_arity(VALUE, ID);
int rb_mod_method_arity(VALUE, ID);
VALUE rb_struct_s_members(VALUE);
VALUE rb_struct_members(VALUE);
VALUE rb_struct_size(VALUE);
VALUE rb_struct_alloc(VALUE, VALUE);
#define rb_struct_alloc_noinit rb_obj_alloc
VALUE rb_proc_call_with_block(VALUE, int, const VALUE *, VALUE);
void rb_ivar_foreach(VALUE, int (*)(ID, VALUE, st_data_t), st_data_t);
st_index_t rb_ivar_count(VALUE);
void rb_hash_bulk_insert(long, const VALUE *, VALUE);
VALUE rb_time_timespec_new(const struct timespec *, int);
VALUE rb_gc_enable(void);
VALUE rb_gc_disable(void);
VALUE rb_check_symbol_cstr(const char *, long, rb_encoding *);
VALUE rb_big2str(VALUE, int);
VALUE rb_big_cmp(VALUE, VALUE);
void rb_cmperr(VALUE, VALUE) SP_CEXT_NORETURN;
VALUE rb_check_to_int(VALUE);
VALUE rb_check_to_float(VALUE);
st_index_t rb_memhash(const void *, long);
double rb_cstr_to_dbl(const char *, int);
VALUE rb_complex_new(VALUE, VALUE);
VALUE rb_complex_real(VALUE);
VALUE rb_complex_imag(VALUE);

/* what mini_racer and its kin read */
#ifndef LONG_LONG
#define LONG_LONG long long
#endif
#define ENC_CODERANGE_SET(v, cr) ((void)(v), (void)(cr))
#define ENC_CODERANGE_CLEAR(v) ((void)(v))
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
int st_strcasecmp(const char *, const char *);
int st_strncasecmp(const char *, const char *, size_t);
#define st_locale_insensitive_strcasecmp st_strcasecmp
#define st_locale_insensitive_strncasecmp st_strncasecmp
st_table *st_copy(st_table *);
int st_numcmp(st_data_t, st_data_t);
st_index_t st_numhash(st_data_t);
#endif
