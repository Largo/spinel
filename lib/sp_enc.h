/* sp_enc.h -- what the runtime's conversion callers share: String#encode
   (lib/sp_cold.c), the IO layer (lib/sp_io_enc.c) and Encoding::Converter. */
#ifndef SP_ENC_H
#define SP_ENC_H
#include "sp_types.h"
#include "sp_transcode.h"

/* The encoding a name or an alias names, by its canonical name; NULL for none */
const char *sp_encoding_canon_name(const char *n);
/* the String mode (SP_STR_*) of an encoding by name */
int sp_encoding_mode_of_name(const char *name);
/* Encoding.default_external and default_internal (NULL for nil) */
extern const char *sp_enc_default_ext, *sp_enc_default_int;
int sp_enc_ascii_compat(const char *n);
int sp_enc_no_converter(const char *n);   /* CRuby has none for it either */
int sp_enc_repl_fffd(const char *dn);
int sp_enc_kw_replace(sp_RbVal v);        /* invalid: / undef: is :replace */
void sp_enc_opt_check(sp_RbVal v, const char *what);
int sp_enc_xml_mode(sp_RbVal v);
const char *sp_enc_str_arg(sp_RbVal v);
uint32_t *sp_enc_cps(const char *r, size_t *n);   /* a String's characters (malloc'd), NULL when one is none */
SP_NORETURN void sp_tc_raise(const sp_tc *t, const sp_tc_err *err);
SP_NORETURN void sp_tc_raise_step(const char *hs, const char *hd, const char *all, const sp_tc_err *err);

/* What reads a String in the encoding `en`: its structure, and the
   converter where one is linked (`conv`) */
typedef struct { sp_tc_enc e; int shape, conv, unicode; } sp_enc_rd;
int sp_enc_reader(const char *en, sp_enc_rd *r);
/* The length of the character the n bytes at p begin, 0 where they end
   inside one, or minus the number of bytes that are no character */
int sp_enc_char_len(const sp_enc_rd *r, sp_tc_state *st, const uint8_t *p, size_t n);
int sp_enc_dummy_wide(const char *en);
int sp_enc_plain(const char *n);   /* 1 UTF-8, 2 ASCII-8BIT, 3 US-ASCII, -1 another (sp_File.ext_enc) */
const char *sp_int_chr_foreign(sp_int n, const char *en);
#endif
