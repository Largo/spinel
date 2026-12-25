/* sp_transcode_zh_tw.c -- the conversion tables of one group of East Asian
   encodings (sp_transcode.h). A program links this file when it calls
   sp_tc_use_zh_tw. */
#include <string.h>
#include "sp_transcode.h"
#include "sp_transcode_mb_zh_tw.h"

static int sp_tc_family_zh_tw(const char *name, sp_tc_enc *e) {
  return sp_tc_mb_lookup(sp_tc_mb_zh_tw_tabs, SP_TC_MB_ZH_TW_COUNT, name, e);
}
void sp_tc_use_zh_tw(void) { sp_tc_family_add(sp_tc_family_zh_tw); }
