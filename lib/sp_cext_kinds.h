/* What the C of an extension asks the compiled program for: the first
 * argument of sp_cext_dispatch_fn, and of the `__cext_stub(kind, name, argc)`
 * declarations that name the stubs which answer (tools/cext-record.rb,
 * src/analyze_cext.c). The runtime asks with the kinds up to CEXT_ALLOCATE,
 * CEXT_CODE, CEXT_IVAR_DEFINED and CEXT_CONST_DEFINED; the rest name stubs that answer them for a
 * name or a count no stub of its own holds. */
#ifndef SP_CEXT_KINDS_H
#define SP_CEXT_KINDS_H
enum {
  CEXT_SEND = 0,        /* a method by a literal name, with this many arguments */
  CEXT_IVAR_GET = 1,
  CEXT_IVAR_SET = 2,
  CEXT_CONST_GET = 3,
  CEXT_EVAL = 4,        /* rb_eval_string: the key is the code */
  CEXT_SEND_ID = 5,     /* a method by a name C computes */
  CEXT_SPREAD = 6,      /* a literal name with the arguments of one Array */
  CEXT_SPREAD_ID = 7,
  CEXT_SEND_KW = 8,     /* a literal name, the last argument the keywords; declared for 0 arguments, it takes any
                           number, in one Array, and the keywords */
  CEXT_ALLOCATE = 9,
  CEXT_CODE = 10,       /* the key is Ruby code over the receiver r and the arguments a0... */
  CEXT_IVAR_GET_ID = 11,
  CEXT_IVAR_SET_ID = 12,
  CEXT_CONST_GET_ID = 13,
  CEXT_IVAR_DEFINED = 14,
  CEXT_CONST_DEFINED = 15,  /* the argument: whether the ancestors count */
  CEXT_BLOCK = 16       /* in a declaration, beside one of the four sends: with a block */
};
/* does the stub take the name as an argument? */
static inline int cext_stub_named(int kind) {
  return kind == CEXT_SEND_ID || kind == CEXT_SPREAD_ID || (kind >= CEXT_IVAR_GET_ID && kind <= CEXT_CONST_DEFINED);
}
/* the number of arguments of a stub whose kind has only one, else -1 */
static inline int cext_stub_argc(int kind) {
  switch (kind) {
  case CEXT_SPREAD: case CEXT_SPREAD_ID: case CEXT_IVAR_SET: case CEXT_IVAR_SET_ID: case CEXT_CONST_DEFINED: return 1;
  case CEXT_IVAR_GET: case CEXT_CONST_GET: case CEXT_EVAL: case CEXT_ALLOCATE:
  case CEXT_IVAR_GET_ID: case CEXT_CONST_GET_ID: case CEXT_IVAR_DEFINED: return 0;
  default: return -1;
  }
}
/* the allocator slot of a class whose instances Ruby allocates, and C may wrap data in (rb_data_typed_object_wrap) */
#define CEXT_PLAIN_ALLOCATOR (-2)
#endif
