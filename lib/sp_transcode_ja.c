/* sp_transcode_ja.c -- the conversion tables of one group of East Asian
   encodings (sp_transcode.h). A program links this file when it calls
   sp_tc_use_ja. */
#include <string.h>
#include "sp_transcode.h"
#include "sp_transcode_mb_ja.h"

static int sp_tc_family_ja(const char *name, sp_tc_enc *e) {
  return sp_tc_mb_lookup(sp_tc_mb_ja_tabs, SP_TC_MB_JA_COUNT, name, e);
}
void sp_tc_use_ja(void) { sp_tc_family_add(sp_tc_family_ja); }
