/* C extension serialization. Waiting for the lock is a blocking native
 * operation: a collector must not wait for a worker sleeping on this mutex. */
#ifdef SP_CEXT
#include "sp_cext.h"
#include "sp_sched.h"
#include <ruby/thread.h>
#include <stdlib.h>
#include <string.h>
#include <poll.h>
#include <sys/select.h>
#include <errno.h>
#include <time.h>
/* The bits lie as in an fd_set, for rb_fd_ptr and select, but reach past
 * FD_SETSIZE; the FD_SET of a fortified C library refuses those. */
static size_t fd_bytes(int max) {
    size_t bytes=((size_t)max+NFDBITS-1)/NFDBITS*sizeof(fd_mask);
    return bytes<sizeof(fd_set) ? sizeof(fd_set) : bytes;
}
static fd_mask *fd_word(int fd,const rb_fdset_t *set) { return (fd_mask *)(void *)set->fdset+fd/NFDBITS; }
static fd_mask fd_bit(int fd) { return (fd_mask)(1ul<<(fd%NFDBITS)); }
static void fd_allocate(rb_fdset_t *set,size_t bytes) {
    fd_set *bits=realloc(set->fdset,bytes);
    if(!bits)rb_raise(rb_eNoMemError,"file descriptor set allocation failed");
    set->fdset=bits;
}
static void fd_resize(int max,rb_fdset_t *set) {
    size_t had=set->fdset ? fd_bytes(set->maxfd) : 0,needed=fd_bytes(max);
    if(needed>had) { fd_allocate(set,needed);memset((char *)set->fdset+had,0,needed-had); }
    if(max>set->maxfd)set->maxfd=max;
}
void rb_fd_init(rb_fdset_t *set) { set->fdset=NULL;set->maxfd=0;fd_resize(0,set); }
void rb_fd_term(rb_fdset_t *set) { free(set->fdset);set->fdset=NULL;set->maxfd=0; }
void rb_fd_zero(rb_fdset_t *set) { if(set->fdset)memset(set->fdset,0,fd_bytes(set->maxfd)); }
void rb_fd_set(int fd,rb_fdset_t *set) {
    if(fd<0)rb_raise(rb_eArgError,"negative file descriptor");
    fd_resize(fd+1,set);
    *fd_word(fd,set)|=fd_bit(fd);
}
void rb_fd_clr(int fd,rb_fdset_t *set) { if(fd>=0 && fd<set->maxfd)*fd_word(fd,set)&=~fd_bit(fd); }
int rb_fd_isset(int fd,const rb_fdset_t *set) { return fd>=0 && fd<set->maxfd && (*fd_word(fd,set)&fd_bit(fd))!=0; }
void rb_fd_copy(rb_fdset_t *to,const fd_set *from,int max) {
    fd_allocate(to,fd_bytes(max));
    memcpy(to->fdset,from,fd_bytes(max));to->maxfd=max;
}
void rb_fd_dup(rb_fdset_t *to,const rb_fdset_t *from) { rb_fd_copy(to,from->fdset,from->maxfd); }
int rb_fd_select(int max,rb_fdset_t *read,rb_fdset_t *write,rb_fdset_t *except,struct timeval *timeout) {
    if(read)fd_resize(max,read);
    if(write)fd_resize(max,write);
    if(except)fd_resize(max,except);
    return select(max,read ? read->fdset : NULL,write ? write->fdset : NULL,except ? except->fdset : NULL,timeout);
}
typedef struct { struct pollfd *fds; nfds_t count; int canceled,result,error; double deadline; } sp_cext_select;
static double select_now(void) {
    struct timespec now;clock_gettime(CLOCK_MONOTONIC,&now);
    return (double)now.tv_sec+(double)now.tv_nsec/1000000000.0;
}
static void select_unblock(void *pointer) {
    sp_cext_select *args=pointer;
    __atomic_store_n(&args->canceled,1,__ATOMIC_RELEASE);
}
static void *select_native(void *pointer) {
    sp_cext_select *args=pointer;
    for(;;) {
        if(__atomic_load_n(&args->canceled,__ATOMIC_ACQUIRE)) { args->result=-1;args->error=EINTR;break; }
        int timeout=50;
        if(args->deadline>=0) {
            double remaining=(args->deadline-select_now())*1000;
            if(remaining<=0)timeout=0;
            else if(remaining<50)timeout=(int)remaining+1;
        }
        args->result=poll(args->fds,args->count,timeout);
        if(args->result<0) { if(errno==EINTR)continue;args->error=errno;break; }
        if(args->result || (args->deadline>=0 && select_now()>=args->deadline))break;
    }
    return NULL;
}
static double select_deadline(const struct timeval *timeout) {
    if(!timeout)return -1;
    double deadline=select_now()+timeout->tv_sec+timeout->tv_usec/1000000.0;
    return deadline<0 ? 0 : deadline;
}
static void select_remaining(const sp_cext_select *args,struct timeval *timeout) {
    if(!timeout)return;
    double remaining=args->deadline-select_now();
    if(remaining<0)remaining=0;
    timeout->tv_sec=(long)remaining;timeout->tv_usec=(long)((remaining-timeout->tv_sec)*1000000);
}
int rb_thread_fd_select(int max,rb_fdset_t *read,rb_fdset_t *write,rb_fdset_t *except,struct timeval *timeout) {
    if(max<0 || (timeout && (timeout->tv_sec<0 || timeout->tv_usec<0 || timeout->tv_usec>=1000000))) { errno=EINVAL;return -1; }
    VALUE handle;
    struct pollfd *fds=sp_cext_allocv(&handle,sizeof(*fds),(size_t)max);
    sp_cext_select args={.fds=fds,.deadline=select_deadline(timeout)};
    for(int fd=0;fd<max;fd++) {
        short events=0;
        if(read && rb_fd_isset(fd,read))events|=POLLIN;
        if(write && rb_fd_isset(fd,write))events|=POLLOUT;
        if(except && rb_fd_isset(fd,except))events|=POLLPRI;
        if(events)fds[args.count++]=(struct pollfd){.fd=fd,.events=events};
    }
    rb_thread_call_without_gvl(select_native,&args,select_unblock,&args);
    if(args.result<0) { errno=args.error;return -1; }
    for(nfds_t i=0;i<args.count;i++)if(fds[i].revents&POLLNVAL) { errno=EBADF;return -1; }
    if(read)rb_fd_zero(read);
    if(write)rb_fd_zero(write);
    if(except)rb_fd_zero(except);
    int result=0;
    for(nfds_t i=0;i<args.count;i++) {
        struct pollfd entry=fds[i];
        if(read && (entry.events&POLLIN) && (entry.revents&(POLLIN|POLLHUP|POLLERR))) { rb_fd_set(entry.fd,read);result++; }
        if(write && (entry.events&POLLOUT) && (entry.revents&(POLLOUT|POLLHUP|POLLERR))) { rb_fd_set(entry.fd,write);result++; }
        if(except && (entry.revents&POLLPRI)) { rb_fd_set(entry.fd,except);result++; }
    }
    select_remaining(&args,timeout);
    return result;
}
/* The events of a descriptor that are ready, as CRuby reads poll's answer (RB_WAITFD_IN is POLLIN): an
 * error or a hangup makes it readable, and an error writable. It leaves `timeout` as it was, where
 * rb_thread_fd_select takes the time waited off it. */
int rb_wait_for_single_fd(int fd,int events,struct timeval *timeout) {
    if(fd<0) { errno=EBADF;return -1; }
    struct pollfd entry={.fd=fd,.events=(short)events};
    sp_cext_select args={.fds=&entry,.count=1,.deadline=select_deadline(timeout)};
    rb_thread_call_without_gvl(select_native,&args,select_unblock,&args);
    if(args.result<0) { errno=args.error;return -1; }
    if(entry.revents&POLLNVAL) { errno=EBADF;return -1; }
    int ready=0;
    if(entry.revents&(POLLRDNORM|POLLRDBAND|POLLIN|POLLHUP|POLLERR))ready|=POLLIN;
    if(entry.revents&(POLLWRNORM|POLLWRBAND|POLLOUT|POLLERR))ready|=POLLOUT;
    if(entry.revents&POLLPRI)ready|=POLLPRI;
    return ready;
}
int rb_thread_wait_fd(int fd) { return rb_wait_for_single_fd(fd,POLLIN,NULL); }
int rb_thread_fd_writable(int fd) { return rb_wait_for_single_fd(fd,POLLOUT,NULL); }
void rb_thread_fd_close(int fd) { (void)fd; }
#ifdef SP_THREADS
#include <pthread.h>
#include <signal.h>
static pthread_once_t io_signal_once=PTHREAD_ONCE_INIT;
static int io_signal_error;
static void io_signal_handler(int signal) { (void)signal; }
static void io_signal_init(void) {
    struct sigaction previous, action;
    memset(&action,0,sizeof(action));
    action.sa_handler=io_signal_handler;sigemptyset(&action.sa_mask);
    if(sigaction(SIGVTALRM,NULL,&previous) ||
       (previous.sa_handler!=SIG_DFL && previous.sa_handler!=SIG_IGN) ||
       sigaction(SIGVTALRM,&action,NULL))io_signal_error=1;
}
static void io_unblock(void *data) { pthread_kill(*(pthread_t *)data,SIGVTALRM); }
static pthread_once_t cxl_once = PTHREAD_ONCE_INIT;
static pthread_mutex_t cxl;
SP_TLS unsigned sp_cext_cxl_depth;   /* a checkpoint reads it (lib/sp_cext.c, sp_cext_call_enter) */
#define cxl_depth sp_cext_cxl_depth
static void cxl_init(void) {
    pthread_mutexattr_t attr;
    if (pthread_mutexattr_init(&attr) ||
        pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE) ||
        pthread_mutex_init(&cxl, &attr)) abort();
    pthread_mutexattr_destroy(&attr);
}
void sp_cext_lock(void) {
    pthread_once(&cxl_once, cxl_init);
    if (!cxl_depth) {
        sp_native_enter();
        int error = pthread_mutex_lock(&cxl);
        sp_native_leave();
        if (error) abort();
    }
    cxl_depth++;
}
void sp_cext_unlock(void) {
    if (!cxl_depth) abort();
    if (!--cxl_depth && pthread_mutex_unlock(&cxl)) abort();
}
/* The child of a fork leaves the lock that sp_sched_fork took: its one thread
 * has another id than the owner of the mutex, which an unlock would refuse, so
 * the mutex is made again. */
void sp_cext_unlock_fork_child(void) {
    if (!cxl_depth) abort();
    cxl_init();
    if (--cxl_depth && pthread_mutex_lock(&cxl)) abort();
}
unsigned sp_cext_lock_depth(void) { return cxl_depth; }
unsigned sp_cext_lock_suspend(void) {
    sp_cext_views_sync();
    unsigned depth = cxl_depth;
    if (depth) {
        cxl_depth = 0;
        if (pthread_mutex_unlock(&cxl)) abort();
    }
    return depth;
}
void sp_cext_lock_resume(unsigned depth) {
    if (!depth) return;
    if (cxl_depth) abort();
    sp_cext_lock(); cxl_depth = depth;
}
#else
void sp_cext_lock(void) {}
void sp_cext_unlock(void) {}
void sp_cext_unlock_fork_child(void) {}
unsigned sp_cext_lock_depth(void) { return 0; }
unsigned sp_cext_lock_suspend(void) { sp_cext_views_sync(); return 0; }
void sp_cext_lock_resume(unsigned depth) { (void)depth; }
#endif

/* The lock depth that the innermost rb_thread_call_without_gvl of this
 * thread gave up, for a call back into Ruby from its function. */
static SP_TLS unsigned nogvl_depth;
static SP_TLS int nogvl_running;
void *rb_thread_call_with_gvl(void *(*function)(void *), void *data) {
    if (!nogvl_running) return function(data);
    unsigned depth = nogvl_depth;
    nogvl_running = 0;
    sp_native_leave();
    sp_cext_lock_resume(depth);
    void *result = function(data);
    nogvl_depth = sp_cext_lock_suspend();
    sp_native_enter();
    nogvl_running = 1;
    return result;
}
void *rb_thread_call_without_gvl(void *(*function)(void *), void *data,
                                  rb_unblock_function_t *unblock, void *unblock_data) {
    void *result = NULL;
#ifdef SP_THREADS
    int repeat=unblock==RUBY_UBF_IO;
    pthread_t native_thread=pthread_self();
    sigset_t previous_mask;
    if(repeat) {
        pthread_once(&io_signal_once,io_signal_init);
        if(io_signal_error)rb_raise(rb_eRuntimeError,"C extension I/O interrupt signal is unavailable");
        sigset_t signals;sigemptyset(&signals);sigaddset(&signals,SIGVTALRM);
        pthread_sigmask(SIG_UNBLOCK,&signals,&previous_mask);
        unblock=io_unblock;unblock_data=&native_thread;
    }
#endif
    unsigned depth = sp_cext_lock_suspend();
#ifdef SP_THREADS
    int run = sp_cext_native_register(unblock, unblock_data,repeat);
#else
    int run = 1;
    (void)unblock; (void)unblock_data;
#endif
    if (run) {
        unsigned outer_depth = nogvl_depth;
        int outer_running = nogvl_running;
        nogvl_depth = depth; nogvl_running = 1;
        sp_native_enter();
        result = function(data);
        sp_native_leave();
        nogvl_depth = outer_depth; nogvl_running = outer_running;
#ifdef SP_THREADS
        sp_cext_native_unregister();
#endif
    }
#ifdef SP_THREADS
    if(repeat)pthread_sigmask(SIG_SETMASK,&previous_mask,NULL);
#endif
    sp_cext_lock_resume(depth);
    sp_fiber_fire_inject_if_pending();
    return result;
}
#endif
