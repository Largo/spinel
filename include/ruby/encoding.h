#ifndef SPINEL_RUBY_ENCODING_H
#define SPINEL_RUBY_ENCODING_H
#include <ruby.h>
/* Encoding operations arrive with the runtime API; no CRuby layout leaks. */
typedef struct sp_cext_encoding rb_encoding;
/* an encoding by its fields, as CRuby's OnigEncodingType starts with its name
 * elsewhere: here only the name is for an extension to read */
struct sp_cext_encoding { int binary; int index; const char *name; };
enum { ENC_CODERANGE_UNKNOWN = 0, ENC_CODERANGE_7BIT = 1,
       ENC_CODERANGE_VALID = 2, ENC_CODERANGE_BROKEN = 3 };
#define RUBY_ENC_CODERANGE_UNKNOWN ENC_CODERANGE_UNKNOWN
#define RUBY_ENC_CODERANGE_7BIT ENC_CODERANGE_7BIT
#define RUBY_ENC_CODERANGE_VALID ENC_CODERANGE_VALID
#define RUBY_ENC_CODERANGE_BROKEN ENC_CODERANGE_BROKEN
rb_encoding *rb_ascii8bit_encoding(void);
rb_encoding *rb_utf8_encoding(void);
rb_encoding *rb_usascii_encoding(void);
/* CRuby's indexes of the three encodings a Spinel String can carry: a String
 * is ASCII-8BIT or UTF-8; US-ASCII is an encoding no String answers with */
int rb_ascii8bit_encindex(void);
int rb_utf8_encindex(void);
int rb_usascii_encindex(void);
int rb_enc_get_index(VALUE);
rb_encoding *rb_enc_get(VALUE);
int rb_enc_find_index(const char *);
rb_encoding *rb_enc_from_index(int);
int rb_enc_to_index(rb_encoding *);
VALUE rb_enc_from_encoding(rb_encoding *);
VALUE rb_enc_associate(VALUE, rb_encoding *);
VALUE rb_enc_associate_index(VALUE, int);
int rb_enc_str_coderange(VALUE);
VALUE rb_utf8_str_new(const char *, long);
VALUE rb_utf8_str_new_cstr(const char *);
/* the bytes are copied, where CRuby points at them */
#define rb_utf8_str_new_static rb_utf8_str_new
VALUE rb_enc_interned_str(const char *, long, rb_encoding *);
VALUE rb_enc_interned_str_cstr(const char *, rb_encoding *);
VALUE rb_str_encode(VALUE, VALUE, int, VALUE);
VALUE rb_str_export_to_enc(VALUE, rb_encoding *);
rb_encoding *rb_default_internal_encoding(void);
#define ENCODING_GET(v) rb_enc_get_index((VALUE)(v))
#define ENCODING_GET_INLINED(v) ENCODING_GET(v)
#define RB_ENCODING_GET_INLINED ENCODING_GET_INLINED
#define ENCODING_SET(v, index) ((void)rb_enc_associate_index((VALUE)(v), (index)))
/* the coderange already known of a String, as CRuby's macro reads its cached
 * bits: ENC_CODERANGE_7BIT where the runtime has marked the bytes 7-bit,
 * ENC_CODERANGE_UNKNOWN otherwise; it never scans */
int sp_cext_enc_coderange(VALUE);
#define ENC_CODERANGE(v) sp_cext_enc_coderange((VALUE)(v))
#define RB_ENC_CODERANGE ENC_CODERANGE
#define ENC_CODERANGE_CLEAN_P(cr) ((cr) == ENC_CODERANGE_7BIT || (cr) == ENC_CODERANGE_VALID)
#define ENC_CODERANGE_ASCIIONLY(v) (ENC_CODERANGE(v) == ENC_CODERANGE_7BIT)
VALUE rb_enc_str_new(const char *, long, rb_encoding *);
const char *rb_enc_name(rb_encoding *);
/* UTF-8 and UTF-16 take up to 4 bytes a character; ASCII-8BIT and US-ASCII one */
int rb_enc_mbmaxlen(rb_encoding *);
/* the character at p before e and its byte length, raising ArgumentError on an
 * empty or invalid sequence as CRuby does */
unsigned int rb_enc_codepoint_len(const char *, const char *, int *, rb_encoding *);
typedef unsigned int OnigCodePoint;
/* the bytes of a character, written at the pointer: how many they are */
int rb_enc_mbcput(unsigned int, void *, rb_encoding *);
long rb_enc_strlen(const char *, const char *, rb_encoding *);
/* the options rb_reg_new_str takes, by Onigmo's names (macros there too) */
#define ONIG_OPTION_NONE 0U
#define ONIG_OPTION_IGNORECASE 1U
#define ONIG_OPTION_EXTEND 2U
#define ONIG_OPTION_MULTILINE 4U
#endif
