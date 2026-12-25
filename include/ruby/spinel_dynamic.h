/* The part of the C API that only an extension has which an interpreter loads
 * at run time (Fluxpinel, SP_CEXT_DYNAMIC). A compiled program does not have it:
 * these need the live class tables, or are macros there that the recorder's
 * scan reads (ruby/spinel_record.h) and functions here.
 * fluxpinel/src/cext_api.c defines them. */
#ifndef SPINEL_RUBY_DYNAMIC_H
#define SPINEL_RUBY_DYNAMIC_H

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
#ifdef SP_CEXT_HOST
/* (for the interpreter alone) the Proc of a C callback and its data */
struct sp_Proc *sp_cext_callback_proc(rb_block_call_func_t, VALUE);
#endif

/* calls */
#undef rb_class_new_instance
VALUE rb_class_new_instance(int, const VALUE *, VALUE);
#undef rb_respond_to
#undef rb_obj_respond_to
#undef rb_intern3
#define rb_intern3(name, len, enc) rb_intern_enc_((name), (len), (enc))
#undef rb_check_string_type
#undef rb_check_convert_type
VALUE rb_check_convert_type(VALUE, int, const char *, const char *);
#undef rb_convert_type
VALUE rb_convert_type(VALUE, int, const char *, const char *);
#undef rb_obj_as_string
#undef StringValue
#define StringValue(v) sp_cext_string_value(&(v))
#undef StringValuePtr
#undef StringValueCStr
#define StringValuePtr(v) sp_cext_string_value_ptr(&(v))
#define StringValueCStr(v) sp_cext_string_value_cstr(&(v))
VALUE rb_module_new(void);
void rb_prepend_module(VALUE, VALUE);
VALUE rb_eval_string_protect(const char *, int *);
VALUE rb_call_super(int, const VALUE *);
int rb_keyword_given_p(void);
#undef RSTRUCT_GET
#define RSTRUCT_GET(s, i) rb_struct_aref((VALUE)(s), INT2FIX(i))
/* a copy, as RARRAY_CONST_PTR: a write to it reaches no Array */
#undef RARRAY_PTR
#define RARRAY_PTR(v) ((VALUE *)sp_cext_array_const_ptr((VALUE)(v)))
extern VALUE rb_stdout, rb_stderr, rb_stdin;
#endif
