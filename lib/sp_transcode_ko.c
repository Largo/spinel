/* sp_transcode_ko.c -- the conversion tables of one group of East Asian
   encodings (sp_transcode.h). A program links this file when it calls
   sp_tc_use_ko. */
#include <string.h>
#include "sp_transcode.h"
#include "sp_transcode_mb_ko.h"

static int sp_tc_family_ko(const char *name, sp_tc_enc *e) {
  return sp_tc_mb_lookup(sp_tc_mb_ko_tabs, SP_TC_MB_KO_COUNT, name, e);
}
void sp_tc_use_ko(void) { sp_tc_family_add(sp_tc_family_ko); }
