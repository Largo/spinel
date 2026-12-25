/* sp_transcode_all.c -- every group of conversion tables
   (sp_transcode.h). It is its own file so that a program that calls no
   sp_tc_use_* at all pulls none of the table files out of the archive. */
#include "sp_transcode.h"

void sp_tc_use_all(void) {
  sp_tc_use_ja(); sp_tc_use_ko(); sp_tc_use_zh_cn(); sp_tc_use_zh_tw(); sp_tc_use_mac();
}
