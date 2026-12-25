#ifndef SPINEL_RUBY_IO_H
#define SPINEL_RUBY_IO_H
#include <ruby.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <sys/time.h>
#include <sys/types.h>
#define RB_WAITFD_IN POLLIN
#define RB_WAITFD_PRI POLLPRI
#define RB_WAITFD_OUT POLLOUT
#define RUBY_IO_WAIT_METHODS
#define RUBY_IO_TIMEOUT_DEFAULT Qnil
typedef enum rb_io_event {
    RUBY_IO_READABLE = RB_WAITFD_IN, RUBY_IO_WRITABLE = RB_WAITFD_OUT, RUBY_IO_PRIORITY = RB_WAITFD_PRI
} rb_io_event_t;
#define FMODE_READABLE 0x00000001
#define FMODE_WRITABLE 0x00000002
#define FMODE_READWRITE (FMODE_READABLE | FMODE_WRITABLE)
#define FMODE_BINMODE 0x00000004
#define FMODE_SYNC 0x00000008
#define FMODE_TTY 0x00000010
#define FMODE_DUPLEX 0x00000020
#define FMODE_APPEND 0x00000040
#define FMODE_CREATE 0x00000080
#define FMODE_EXCL 0x00000400
#define FMODE_TRUNC 0x00000800
#define FMODE_TEXTMODE 0x00001000
#define FMODE_EXTERNAL 0x00010000
#define FMODE_SETENC_BY_BOM 0x00100000
typedef enum rb_io_mode {
    RUBY_IO_MODE_EXTERNAL = FMODE_EXTERNAL,
    RUBY_IO_MODE_READABLE = FMODE_READABLE,
    RUBY_IO_MODE_WRITABLE = FMODE_WRITABLE,
    RUBY_IO_MODE_READABLE_WRITABLE = FMODE_READWRITE,
    RUBY_IO_MODE_BINARY = FMODE_BINMODE,
    RUBY_IO_MODE_TEXT = FMODE_TEXTMODE,
    RUBY_IO_MODE_TEXT_SET_ENCODING_FROM_BOM = FMODE_SETENC_BY_BOM,
    RUBY_IO_MODE_SYNCHRONISED = FMODE_SYNC,
    RUBY_IO_MODE_TTY = FMODE_TTY,
    RUBY_IO_MODE_DUPLEX = FMODE_DUPLEX,
    RUBY_IO_MODE_APPEND = FMODE_APPEND,
    RUBY_IO_MODE_CREATE = FMODE_CREATE,
    RUBY_IO_MODE_EXCLUSIVE = FMODE_EXCL,
    RUBY_IO_MODE_TRUNCATE = FMODE_TRUNC
} rb_io_mode_t;
/* An IO as it stood when GetOpenFile asked for it: C reads these fields, and
 * what it writes to them changes nothing. Deliberately without CRuby's read
 * and write buffers and its encoding state, which the runtime keeps its own
 * way, and without MakeOpenFile, which fills them. self, pathv, timeout and
 * tied_io_for_writing live as long as the C call. */
#define HAVE_RB_IO_T 1
struct rb_io {
    VALUE self;
    FILE *stdio_file;
    int fd;
    enum rb_io_mode mode;
    pid_t pid;
    int lineno;
    VALUE pathv;
    VALUE tied_io_for_writing;
    VALUE timeout;
};
typedef struct rb_io rb_io_t;
rb_io_t *sp_cext_open_file(VALUE);
#define FPTR_TO_FD(fptr) ((fptr)->fd)
#define RB_IO_POINTER(obj, fp) rb_io_check_closed((fp) = sp_cext_open_file(rb_io_taint_check(obj)))
#define GetOpenFile RB_IO_POINTER
VALUE rb_io_taint_check(VALUE);
void rb_io_check_initialized(rb_io_t *);
void rb_io_check_closed(rb_io_t *);
void rb_io_check_readable(rb_io_t *);
void rb_io_check_char_readable(rb_io_t *);
void rb_io_check_byte_readable(rb_io_t *);
void rb_io_check_writable(rb_io_t *);
void rb_io_set_nonblock(rb_io_t *);
void rb_io_synchronized(rb_io_t *);
FILE *rb_io_stdio_file(rb_io_t *);
VALUE rb_io_get_io(VALUE);
VALUE rb_io_check_io(VALUE);
VALUE rb_io_get_write_io(VALUE);
VALUE rb_io_closed_p(VALUE);
VALUE rb_io_path(VALUE);
int rb_io_descriptor(VALUE);
int rb_io_mode(VALUE);
VALUE rb_io_timeout(VALUE);
VALUE rb_io_set_timeout(VALUE, VALUE);
int rb_io_wait_readable(int);
int rb_io_wait_writable(int);
int rb_wait_for_single_fd(int, int, struct timeval *);
VALUE rb_io_wait(VALUE, VALUE, VALUE);
VALUE rb_io_maybe_wait(int, VALUE, VALUE, VALUE);
int rb_io_maybe_wait_readable(int, VALUE, VALUE);
int rb_io_maybe_wait_writable(int, VALUE, VALUE);
#endif
