/* sp_transcode.h -- character set conversion.

   Spinel's Strings are UTF-8 or bytes. A String in another encoding is
   bytes that carry that encoding's name (sp_String.enc), and what converts
   between the encodings is here: one decoder and one encoder per encoding,
   through Unicode code points, as CRuby's transcoders go through UTF-8.

   The tables are CRuby's own, read off its transcoders by enumeration
   (tools/gen_transcode_tables.rb), so a conversion answers the bytes CRuby
   answers and fails where CRuby fails, with the same error bytes.

   Nothing here knows the runtime: no String, no GC, no exception. The
   callers (sp_str_encode, the IO layer, Encoding::Converter) turn an error
   into the replacement or the exception. That keeps it testable against
   CRuby on its own (tools/transcode_check.rb).

   Linking. The single-byte tables and the Unicode forms come with this
   file. The large East Asian tables are four more files, UTF8-MAC's is a fifth, and
   a program links one only when it calls that group's sp_tc_use_* (the compiler emits
   the call when the program names such an encoding, or names one it
   computes at run time; the interpreter links them all). */
#ifndef SP_TRANSCODE_H
#define SP_TRANSCODE_H
#include <stddef.h>
#include <stdint.h>

typedef struct sp_tc_enc sp_tc_enc;
typedef struct {
  uint32_t s;           /* the coder's own: a byte order, what an escape sequence chose */
  uint8_t partial;      /* more input can follow what the decoder is given */
  uint8_t hop, nb;      /* a failure past the coder's first step: the step, and the nb bytes it reads */
  uint8_t b[4];
} sp_tc_state;
typedef struct sp_tc_s sp_tc;

/* what a decoder answers when it is no count of bytes */
#define SP_TC_MORE     0    /* the bytes are the start of a character */
#define SP_TC_BAD    (-1)   /* invalid: *elen error bytes, *again bytes after them are read again */
#define SP_TC_NOMAP  (-2)   /* a character with no conversion: *elen bytes */
/* a decoder's code point for bytes that are no character (a byte order
   mark, an escape sequence) */
#define SP_TC_NONE 0xFFFFFFFFu

typedef int (*sp_tc_dec_fn)(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n,
                            uint32_t *cp, int *elen, int *again);
/* the bytes of `cp` into out (at most SP_TC_MAXOUT), 0 when the encoding
   has no such character, SP_TC_HELD when it waits for the next one */
#define SP_TC_HELD (-9)
typedef int (*sp_tc_enc_fn)(const sp_tc_enc *e, sp_tc_state *st, uint32_t cp, uint8_t *out);
/* the bytes that end the output (a stateful encoding's return to ASCII) */
typedef int (*sp_tc_fin_fn)(const sp_tc_enc *e, sp_tc_state *st, uint8_t *out);
#define SP_TC_MAXOUT 16

struct sp_tc_enc {
  const char *name;     /* CRuby's name for the encoding */
  const char *tname;    /* the name its transcoder has: what a conversion error names ("WINDOWS-1252") */
  sp_tc_dec_fn dec;
  sp_tc_enc_fn enc;
  sp_tc_fin_fn fin;
  const void *tab;
  const char *via[2];   /* the encodings CRuby converts through between this one and UTF-8, nearest first */
  const char *evia[2];  /* ...and as an error names them on the way from UTF-8, where that differs */
  int (*link)(sp_tc *t);   /* a way past UTF-8 to t->dst, when there is one: fills t */
  uint32_t (*to_unicode)(const uint8_t *p, int n);   /* the character of an error on that way */
  uint8_t ascii;        /* a byte below 0x80 is that ASCII character wherever it stands, and ASCII encodes as itself */
  uint8_t unit;         /* the bytes of the shortest character (2 and 4 for UTF-16 and UTF-32) */
};

/* ---- the generated tables' types ---- */
typedef struct { uint16_t cp; uint8_t n; uint8_t b[3]; } sp_tc_xtra;
typedef struct {
  const char *name, *tname;
  const uint16_t *dec;       /* [256]: the code point of a byte, 0xFFFF for none */
  const uint16_t *ecp;       /* the code points the encoder has, sorted (ASCII left out when `ascii`) */
  const uint8_t *eb;         /* and the byte of each */
  uint16_t n;
  const sp_tc_xtra *xtra;    /* code points that encode as several bytes */
  uint8_t nxtra;
  uint8_t ascii;
} sp_tc_sb;

/* a decode unit: a BMP code point, or one of these (they sit in the
   surrogates, which no table maps) */
#define SP_TC_U_INVALID 0xD800u
#define SP_TC_U_UNDEF   0xD801u
#define SP_TC_U_ROW     0xD802u   /* + a row: one more byte follows */
#define SP_TC_U_ASTRAL  0xD900u   /* + an index into `astral` */
typedef struct { uint8_t lo, hi; uint32_t off; } sp_tc_row;       /* the bytes lo..hi are units[off + b - lo] */
typedef struct { uint32_t cp; uint16_t code; } sp_tc_ast;
typedef struct { uint32_t lin, cp, n; } sp_tc_range;              /* n four-byte codes from `lin` are the code points from `cp` */
typedef struct {
  const char *name, *tname;
  const uint16_t *l1;          /* [256]: the unit of a first byte */
  const sp_tc_row *rows;
  const uint16_t *units;
  const uint32_t *astral;
  const uint16_t *pidx;        /* [256]: the page of a BMP row, 0 for none, else its number + 1 */
  const uint16_t *pages;       /* 256 codes each: 0 none, below 0x100 one byte, else two (or EUC's three) */
  const sp_tc_ast *east;       /* the encoder's characters above U+FFFF, sorted */
  uint32_t neast;
  const sp_tc_range *drun;     /* GB18030's four-byte characters, by code and by code point */
  uint32_t ndrun;
  const sp_tc_range *erun;
  uint32_t nerun;
  uint8_t euc;                 /* a code with the top bit clear is 0x8F and two bytes */
  uint8_t gb;                  /* GB18030 */
} sp_tc_mb;

/* ---- finding an encoding ---- */
/* The encoding CRuby calls `name` (its canonical name), filled into *e. 0
   when no converter is linked for it. */
int sp_tc_lookup(const char *name, sp_tc_enc *e);
/* A group of encodings a program opts into. */
typedef int (*sp_tc_family_fn)(const char *name, sp_tc_enc *e);
void sp_tc_family_add(sp_tc_family_fn fn);
void sp_tc_use_ja(void);      /* EUC-JP, Shift_JIS, Windows-31J, eucJP-ms, CP51932, EUC-JIS-2004, ISO-2022-JP, CP50220, CP50221 */
void sp_tc_use_ko(void);      /* EUC-KR, CP949 */
void sp_tc_use_zh_cn(void);   /* GB2312, GB12345, GBK, GB18030 */
void sp_tc_use_zh_tw(void);   /* Big5, Big5-HKSCS, Big5-UAO, CP950, CP951 */
void sp_tc_use_mac(void);     /* UTF8-MAC */
void sp_tc_use_all(void);
/* the group an encoding's tables are in: 0 none (it is always linked or has
   no converter), else 1 ja, 2 ko, 3 zh_cn, 4 zh_tw, 5 mac */
int sp_tc_group_of(const char *name);
/* shared by the table files */
int sp_tc_dec_utf8(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n, uint32_t *cp, int *elen, int *again);
int sp_tc_mb_lookup(const sp_tc_mb *tabs, int n, const char *name, sp_tc_enc *e);
int sp_tc_dec_mb(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n, uint32_t *cp, int *elen, int *again);
int sp_tc_enc_mb(const sp_tc_enc *e, sp_tc_state *st, uint32_t cp, uint8_t *out);

/* ---- a conversion ---- */
typedef struct { uint8_t *p; size_t len, cap; } sp_tc_buf;
void sp_tc_buf_put(sp_tc_buf *b, const uint8_t *p, size_t n);
void sp_tc_buf_free(sp_tc_buf *b);

enum { SP_TC_DONE = 0, SP_TC_INVALID = 1, SP_TC_INCOMPLETE = 2, SP_TC_UNDEF = 3, SP_TC_FULL = 4 };
enum { SP_TC_NL_UNIVERSAL = 1, SP_TC_NL_CRLF = 2, SP_TC_NL_CR = 3, SP_TC_NL_LF = 4 };
/* xml: :text, and xml: :attr, which is two: the escapes and the quotes around */
enum { SP_TC_XML_TEXT = 1, SP_TC_XML_ATTR_CONTENT = 2, SP_TC_XML_ATTR_QUOTE = 4, SP_TC_XML_ATTR = 6 };

typedef struct {
  int kind;               /* SP_TC_INVALID, SP_TC_INCOMPLETE or SP_TC_UNDEF */
  int hop;                /* the step of the path that failed: path[hop] to path[hop + 1] */
  uint8_t bytes[8];       /* the error bytes, in the encoding the step reads */
  int nbytes;
  uint8_t again[4];       /* the bytes read again */
  int nagain;
  uint32_t cp;            /* the undefined character, 0 when it is none of Unicode's */
  size_t skip;            /* the source bytes the error stands for */
} sp_tc_err;

struct sp_tc_s {
  sp_tc_enc src, dst;
  sp_tc_state ss, ds;
  const char *path[8];    /* the transcoders' names from source to destination */
  int npath;
  int src_hops;           /* the steps before UTF-8 */
  int hub;                /* the step a failure past the encoder's first is at (sp_tc_state.hop) */
  int nl, xml;
  int started;            /* something was written (the opening quote of xml: :attr) */
  int cr;                 /* universal newline: the last character was a CR */
  int hold_cr;            /* ...and is written when the next one is known, as Encoding::Converter does */
  size_t lim;             /* the output's length to stop at (0 for none) */
};

/* Opens the conversion from `src` to `dst` (canonical names). 0 when CRuby
   has no converter between them, or its tables are not linked. */
int sp_tc_open(sp_tc *t, const char *src, const char *dst);
/* Converts [*pp, end) onto `out`. Answers SP_TC_DONE at the end of the
   input, or stops at an error with *pp at its first byte and *err filled:
   the caller writes what stands for it (sp_tc_put), steps over err->skip
   bytes and calls again. SP_TC_FULL: the output has t->lim bytes or more, and
   *pp is at the next character. With `partial` a character cut short by the end is
   left unread (*pp stops before it) rather than answered as incomplete. */
int sp_tc_run(sp_tc *t, const uint8_t **pp, const uint8_t *end, sp_tc_buf *out, int partial, sp_tc_err *err);
/* One code point through the destination's encoder, with no decorator. 0
   when the destination does not have it. */
int sp_tc_put(sp_tc *t, sp_tc_buf *out, uint32_t cp);
/* ...and bytes that are the destination's already */
void sp_tc_put_bytes(sp_tc *t, sp_tc_buf *out, const uint8_t *p, size_t n);
const char *sp_tc_step_from(const char *n);
/* What a conversion has written, to take back what it writes after it */
typedef struct {
  sp_tc_state ds;
  size_t len;
  int started, cr;
} sp_tc_mark;
sp_tc_mark sp_tc_marked(const sp_tc *t, const sp_tc_buf *out);
void sp_tc_back_to(sp_tc *t, sp_tc_buf *out, const sp_tc_mark *m);
/* the line feed of a CR held back (hold_cr), before what stands for an error */
void sp_tc_flush_cr(sp_tc *t, sp_tc_buf *out);
/* What ends the output. */
void sp_tc_finish(sp_tc *t, sp_tc_buf *out);

/* ---- one character at a time, for the String methods ---- */
/* The length in bytes of the character at p in `e` (n bytes left): above 0
   a character, 0 when it is cut short, below 0 when the first -result bytes
   are no character. `st` as for a decoder (zeroed at the start). */
int sp_tc_char_len(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n);
/* 1 when [p, p + n) is all characters of `e`. */
int sp_tc_valid(const sp_tc_enc *e, const uint8_t *p, size_t n);

int sp_tc_utf8_put(uint32_t cp, uint8_t *out);
#endif
