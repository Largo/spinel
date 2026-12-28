#ifndef SPINEL_RUBY_THREAD_H
#define SPINEL_RUBY_THREAD_H
#include <ruby.h>
typedef void rb_unblock_function_t(void *);
#define RUBY_UBF_IO ((rb_unblock_function_t *)(intptr_t)-1)
#define RUBY_UBF_PROCESS RUBY_UBF_IO
/* a pending interrupt is no reason not to call the function: there is none here */
#define rb_thread_call_without_gvl2 rb_thread_call_without_gvl
void *rb_thread_call_without_gvl(void *(*)(void *), void *, rb_unblock_function_t *, void *);
#endif
