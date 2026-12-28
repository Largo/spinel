/* The functions of the API that take a function of the extension, for C++
 * sources: there VALUE (*)(ANYARGS) is VALUE (*)(...), to which no function
 * converts by itself, so each has a template beside it that takes any
 * function, as CRuby's ruby/backward/cxxanyargs.hpp has. A lambda that
 * captures nothing is a function too. */
#ifndef SPINEL_RUBY_CXX_H
#define SPINEL_RUBY_CXX_H
#if defined(__cplusplus) && __cplusplus >= 201103L
extern "C++" {
template <typename To, typename F> static inline To sp_cext_function(F f) {
    return reinterpret_cast<To>(reinterpret_cast<void (*)(void)>(+f));
}
typedef VALUE (*sp_cext_method_t)(...);
#define SP_CEXT_DEFINES_METHOD(name)                                                             \
    template <typename F> static inline auto name(VALUE to, const char *method, F f, int arity)  \
        -> decltype((void)+f) { name(to, method, sp_cext_function<sp_cext_method_t>(f), arity); }
#if defined(SP_CEXT_RECORDER) || defined(SP_CEXT)
SP_CEXT_DEFINES_METHOD(rb_define_method)
SP_CEXT_DEFINES_METHOD(rb_define_private_method)
SP_CEXT_DEFINES_METHOD(rb_define_protected_method)
SP_CEXT_DEFINES_METHOD(rb_define_singleton_method)
SP_CEXT_DEFINES_METHOD(rb_define_module_function)
template <typename F> static inline auto rb_block_call(VALUE on, ID id, int argc, const VALUE *argv, F f, VALUE data)
    -> decltype((void)+f, VALUE()) {
    return rb_block_call(on, id, argc, argv, sp_cext_function<rb_block_call_func_t>(f), data);
}
template <typename F> static inline auto rb_catch(const char *tag, F f, VALUE data) -> decltype((void)+f, VALUE()) {
    return rb_catch(tag, sp_cext_function<rb_block_call_func_t>(f), data);
}
template <typename F> static inline auto rb_proc_new(F f, VALUE data) -> decltype((void)+f, VALUE()) {
    return rb_proc_new(sp_cext_function<rb_block_call_func_t>(f), data);
}
template <typename F, typename A> static inline auto rb_thread_create(F f, A *data) -> decltype((void)+f, VALUE()) {
    return rb_thread_create(sp_cext_function<VALUE (*)(void *)>(f), (void *)data);
}
template <typename F> static inline auto rb_ivar_foreach(VALUE of, F f, st_data_t data) -> decltype((void)+f) {
    rb_ivar_foreach(of, sp_cext_function<int (*)(ID, VALUE, st_data_t)>(f), data);
}
template <typename F> static inline auto st_foreach(st_table *table, F f, st_data_t data) -> decltype((void)+f, int()) {
    return st_foreach(table, sp_cext_function<st_foreach_callback_func *>(f), data);
}
#endif
#undef SP_CEXT_DEFINES_METHOD
template <typename F> static inline auto rb_protect(F f, VALUE data, int *state) -> decltype((void)+f, VALUE()) {
    return rb_protect(sp_cext_function<VALUE (*)(VALUE)>(f), data, state);
}
template <typename F, typename E> static inline auto rb_ensure(F f, VALUE data, E ensure, VALUE data2)
    -> decltype((void)+f, (void)+ensure, VALUE()) {
    return rb_ensure(sp_cext_function<VALUE (*)(VALUE)>(f), data, sp_cext_function<VALUE (*)(VALUE)>(ensure), data2);
}
template <typename F, typename R> static inline auto rb_rescue(F f, VALUE data, R rescue, VALUE data2)
    -> decltype((void)+f, (void)+rescue, VALUE()) {
    return rb_rescue(sp_cext_function<VALUE (*)(VALUE)>(f), data, sp_cext_function<VALUE (*)(VALUE, VALUE)>(rescue), data2);
}
template <typename F, typename R, typename... C> static inline auto rb_rescue2(F f, VALUE data, R rescue, VALUE data2, C... classes)
    -> decltype((void)+f, (void)+rescue, VALUE()) {
    /* (the C function by its type: a call would find this template again, whose classes match better than its ...) */
    VALUE (*call)(VALUE (*)(VALUE), VALUE, VALUE (*)(VALUE, VALUE), VALUE, ...) = rb_rescue2;
    return call(sp_cext_function<VALUE (*)(VALUE)>(f), data, sp_cext_function<VALUE (*)(VALUE, VALUE)>(rescue), data2, classes...);
}
template <typename F> static inline auto rb_hash_foreach(VALUE hash, F f, VALUE data) -> decltype((void)+f) {
    rb_hash_foreach(hash, sp_cext_function<int (*)(VALUE, VALUE, VALUE)>(f), data);
}
}
#endif
#endif
