#include "sp_cext.h"
#include "sp_sched.h"
#include <pthread.h>
#include <assert.h>
#include <ruby.h>
#include <stdlib.h>
/* This unit tests CXL without booting the scheduler. Scheduler/GC integration
 * is exercised separately by compiled Ruby extension tests. */
void sp_native_enter(void) {}
void sp_native_leave(void) {}
int sp_cext_native_register(void (*f)(void *), void *p, int repeat) { (void)f; (void)p; (void)repeat; return 1; }
/* I/O and Ruby error paths belong to the integration fixture. */
VALUE rb_eArgError, rb_eNoMemError, rb_eRuntimeError;
void rb_raise(VALUE klass, const char *format, ...) { (void)klass; (void)format; abort(); }
void *sp_cext_allocv(VALUE *handle, size_t size, size_t count) {
    (void)handle; (void)size; (void)count; abort();
}
void sp_cext_native_unregister(void) {}
void sp_fiber_fire_inject_if_pending(void) {}
/* (no RARRAY_PTR here) */
SP_TLS struct sp_cext_views *sp_cext_views;
void sp_cext_views_turn(void) { abort(); }
/* So do the waits, which park in the scheduler. */
volatile int sp_sig_pending_flag, sp_safepoint_flag;
void sp_sig_after_wait(void) {}
void sp_safepoint(void) { abort(); }
void sp_cext_unlocked(void (*f)(void *), void *p) { (void)f; (void)p; abort(); }
void sp_sched_sleep(double seconds) { (void)seconds; abort(); }
void sp_sched_sleep_forever(void) { abort(); }
int sp_sched_wait_io_set(struct pollfd *set, int n, double seconds) { (void)set; (void)n; (void)seconds; abort(); }
int sp_sched_wait_io_timeout_unless(int fd, short events, double seconds, const unsigned char *cancel) {
    (void)fd; (void)events; (void)seconds; (void)cancel; abort();
}
void sp_raise_cls(const char *cls, const char *message) { (void)cls; (void)message; abort(); }
void sp_stack_ask(size_t frames) { (void)frames; }
static int total;
static void *run(void *unused) {
    (void)unused;
    for (int i = 0; i < 10000; i++) {
        sp_cext_lock(); sp_cext_lock();
        assert(sp_cext_lock_depth() == 2);
        total++;
        unsigned depth = sp_cext_lock_suspend();
        assert(depth == 2 && sp_cext_lock_depth() == 0);
        sp_cext_lock_resume(depth);
        assert(sp_cext_lock_depth() == 2);
        sp_cext_unlock(); sp_cext_unlock();
    }
    return NULL;
}
int main(void) {
    pthread_t workers[4];
    for (int i = 0; i < 4; i++) assert(!pthread_create(&workers[i], NULL, run, NULL));
    for (int i = 0; i < 4; i++) assert(!pthread_join(workers[i], NULL));
    assert(total == 40000);
    assert(sp_cext_lock_depth() == 0);
}
