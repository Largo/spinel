/* The IO part of the C API (ruby/io.h): what C reads of an IO is taken from
 * the runtime's own handle (sp_File), and what waits for a descriptor waits
 * as the runtime's IO does (sp_cext_wait_fd, lib/sp_cext_thread.c). */
#ifdef SP_CEXT
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "sp_cext.h"
#include "sp_io.h"
#include <ruby/io.h>
#include <ruby/thread.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* The rb_io_t of each handle C has asked for, by the handle's address. C may
 * hold on to one while the IO lives, so an entry is never freed: a handle made
 * later at the same address takes it over. */
typedef struct OpenFile { sp_File *file; struct OpenFile *next; rb_io_t io; } OpenFile;
static OpenFile *open_files[256];
static OpenFile *open_file(sp_File *file) {
    OpenFile **at = &open_files[((uintptr_t)file >> 4) % 256];
    for (; *at; at = &(*at)->next) if ((*at)->file == file) return *at;
    *at = calloc(1, sizeof **at);
    if (!*at) rb_raise(rb_eNoMemError, "failed to allocate memory");
    (*at)->file = file;
    return *at;
}
static OpenFile *open_file_of(rb_io_t *io) { return (OpenFile *)((char *)io - offsetof(OpenFile, io)); }
static sp_File *io_handle(VALUE io) {
    rb_check_type(io, T_FILE);
    sp_File *file = sp_cext_rbval(io).v.p;
    if (!file || file->stat_snap) rb_raise(rb_eTypeError, "wrong argument type %s (expected File)", rb_obj_classname(io));
    return file;
}
static int handle_fd(sp_File *file) { return file->closed ? -1 : (int)sp_File_fileno(file); }
/* the mode as the descriptor and the handle tell it: FMODE_CREATE, FMODE_EXCL
 * and FMODE_TRUNC, which say how it was opened, are not kept */
static int handle_mode(sp_File *file, int fd) {
    int flags = fd < 0 ? -1 : fcntl(fd, F_GETFL), mode = 0;
    if (flags >= 0)
        mode = (flags & O_ACCMODE) == O_RDWR ? FMODE_READWRITE : (flags & O_ACCMODE) == O_WRONLY ? FMODE_WRITABLE : FMODE_READABLE;
    if (flags >= 0 && (flags & O_APPEND)) mode |= FMODE_APPEND;
    if (file->is_sock) {
        mode |= FMODE_DUPLEX | FMODE_SYNC;
        if (file->shut & 1) mode &= ~FMODE_READABLE;
        if (file->shut & 2) mode &= ~FMODE_WRITABLE;
    }
    if (file->sync_on) mode |= FMODE_SYNC;
    if (fd >= 0 && isatty(fd)) mode |= FMODE_TTY | FMODE_DUPLEX;
    if (file->bin_flag || (file->mode && strchr(file->mode, 'b'))) mode |= FMODE_BINMODE;
    return mode;
}
rb_io_t *sp_cext_open_file(VALUE value) {
    const int error = errno;   /* (a read that failed may ask for the descriptor to wait for) */
    sp_File *file = io_handle(value);
    rb_io_t *io = &open_file(file)->io;
    io->self = value;
    io->stdio_file = NULL;
    io->fd = handle_fd(file);
    io->mode = (enum rb_io_mode)handle_mode(file, io->fd);
    io->pid = file->popen_pid;
    io->lineno = (int)file->lineno;
    io->pathv = rb_io_path(value);
    io->tied_io_for_writing = 0;
    io->timeout = rb_io_timeout(value);
    errno = error;
    return io;
}
VALUE rb_io_taint_check(VALUE io) { rb_check_frozen(io); return io; }
void rb_io_check_initialized(rb_io_t *io) { if (!io) rb_raise(rb_eIOError, "uninitialized stream"); }
void rb_io_check_closed(rb_io_t *io) {
    rb_io_check_initialized(io);
    if (open_file_of(io)->file->closed) io->fd = -1;
    if (io->fd < 0) rb_raise(rb_eIOError, "closed stream");
}
void rb_io_check_char_readable(rb_io_t *io) {
    rb_io_check_closed(io);
    if (!(io->mode & FMODE_READABLE)) rb_raise(rb_eIOError, "not opened for reading");
    /* (what was written and not yet flushed goes out before a read, as in CRuby) */
    if (io->mode & FMODE_WRITABLE) sp_File_flush(open_file_of(io)->file);
}
void rb_io_check_byte_readable(rb_io_t *io) { rb_io_check_char_readable(io); }
void rb_io_check_readable(rb_io_t *io) { rb_io_check_char_readable(io); }
void rb_io_check_writable(rb_io_t *io) {
    rb_io_check_closed(io);
    if (!(io->mode & FMODE_WRITABLE)) rb_raise(rb_eIOError, "not opened for writing");
}
void rb_io_set_nonblock(rb_io_t *io) {
    int flags = fcntl(io->fd, F_GETFL);
    if (flags < 0 || (!(flags & O_NONBLOCK) && fcntl(io->fd, F_SETFL, flags | O_NONBLOCK) < 0)) rb_sys_fail(NULL);
    sp_io_nb_flags_cleared();   /* (the runtime asks for the flag again) */
}
void rb_io_synchronized(rb_io_t *io) {
    rb_io_check_initialized(io);
    sp_File_set_sync(open_file_of(io)->file, 1);
    io->mode = (enum rb_io_mode)(io->mode | FMODE_SYNC);
}
FILE *rb_io_stdio_file(rb_io_t *io) {
    rb_io_check_closed(io);
    return io->stdio_file = open_file_of(io)->file->fp;
}
VALUE rb_io_get_write_io(VALUE io) { return io; }
VALUE rb_io_closed_p(VALUE io) { return io_handle(io)->closed ? Qtrue : Qfalse; }
VALUE rb_io_path(VALUE io) {
    const char *path = io_handle(io)->path;
    return path && *path ? rb_utf8_str_new_cstr(path) : Qnil;
}
int rb_io_mode(VALUE io) {
    rb_io_t *file = sp_cext_open_file(io);
    rb_io_check_closed(file);
    return file->mode;
}
VALUE rb_io_timeout(VALUE io) { return sp_cext_value(sp_File_timeout(io_handle(io))); }

/* ---- waiting ---- */

VALUE rb_io_wait(VALUE io, VALUE events, VALUE timeout) {
    rb_io_t *file = sp_cext_open_file(io);
    rb_io_check_closed(file);
    if (NIL_P(timeout)) timeout = file->timeout;
    struct timeval limit, *tv = NULL;
    if (!NIL_P(timeout)) { limit = rb_time_interval(timeout); tv = &limit; }
    int ready = sp_cext_wait_fd(file->fd, NUM2INT(events), tv, &open_file_of(file)->file->closed);
    if (ready < 0) rb_sys_fail(NULL);
    return ready ? INT2NUM(ready) : Qfalse;
}
VALUE rb_io_maybe_wait(int error, VALUE io, VALUE events, VALUE timeout) {
    switch (error) {
    case EINTR: rb_thread_check_ints(); return events;
#if EWOULDBLOCK != EAGAIN
    case EWOULDBLOCK:
#endif
    case EAGAIN: return rb_io_wait(io, events, timeout);
    default: return Qnil;
    }
}
static int maybe_wait_for(int error, VALUE io, int event, VALUE timeout) {
    VALUE ready = rb_io_maybe_wait(error, io, INT2NUM(event), timeout);
    if (ready == Qfalse)
        rb_raise(rb_eIOTimeoutError, "Timed out waiting for IO to become %s!", event == RUBY_IO_READABLE ? "readable" : "writable");
    return RTEST(ready) ? NUM2INT(ready) : 0;
}
int rb_io_maybe_wait_readable(int error, VALUE io, VALUE timeout) { return maybe_wait_for(error, io, RUBY_IO_READABLE, timeout); }
int rb_io_maybe_wait_writable(int error, VALUE io, VALUE timeout) { return maybe_wait_for(error, io, RUBY_IO_WRITABLE, timeout); }
/* after a read or a write that failed: errno says whether to wait */
static int wait_after(int fd, int event) {
    int error = errno;
    if (fd < 0) rb_raise(rb_eIOError, "closed stream");
    if (error == EINTR) { rb_thread_check_ints(); return 1; }
    if (error != EAGAIN && error != EWOULDBLOCK) return 0;
    rb_wait_for_single_fd(fd, event, NULL);
    return 1;
}
int rb_io_wait_readable(int fd) { return wait_after(fd, RB_WAITFD_IN); }
int rb_io_wait_writable(int fd) { return wait_after(fd, RB_WAITFD_OUT); }

/* ---- descriptors ---- */

void rb_update_max_fd(int fd) { (void)fd; }
void rb_fd_fix_cloexec(int fd) {
    int flags = fcntl(fd, F_GETFD);
    if (flags < 0) rb_bug("rb_fd_fix_cloexec: fcntl(%d, F_GETFD) failed: %s", fd, strerror(errno));
    /* (the standard streams stay open in a child) */
    int want = fd <= 2 ? flags & ~FD_CLOEXEC : flags | FD_CLOEXEC;
    if (want != flags && fcntl(fd, F_SETFD, want) < 0) rb_bug("rb_fd_fix_cloexec: fcntl(%d, F_SETFD) failed: %s", fd, strerror(errno));
}
int rb_cloexec_open(const char *path, int flags, mode_t mode) {
    int fd = open(path, flags | O_CLOEXEC, mode);
    if (fd >= 0 && fd <= 2) rb_fd_fix_cloexec(fd);
    return fd;
}
int rb_cloexec_fcntl_dupfd(int fd, int least) { return fcntl(fd, F_DUPFD_CLOEXEC, least); }
int rb_cloexec_dup(int fd) { return rb_cloexec_fcntl_dupfd(fd, 3); }
int rb_cloexec_dup2(int from, int to) {
    if (from == to) return to;
    int fd = dup2(from, to);
    if (fd >= 0) rb_fd_fix_cloexec(fd);
    return fd;
}
int rb_cloexec_pipe(int fds[2]) {
    int made = pipe(fds);
    if (!made) { rb_fd_fix_cloexec(fds[0]); rb_fd_fix_cloexec(fds[1]); }
    return made;
}
int rb_pipe(int *fds) { return rb_cloexec_pipe(fds); }
int rb_reserved_fd_p(int fd) { (void)fd; return 0; }
#endif
