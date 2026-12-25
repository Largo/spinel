/* sp_transcode_mac.c -- UTF8-MAC, in which macOS wrote file names
   (sp_transcode.h): UTF-8 whose accented letters, voiced kana and Hangul are
   taken apart. Reading puts them together again, two characters at a time as
   CRuby does. A program links this file when it calls sp_tc_use_mac. */
#include <string.h>
#include "sp_transcode.h"
#include "sp_transcode_mac.h"

#define HS 0xAC00u
#define HL 0x1100u
#define HV 0x1161u
#define HT 0x11A7u
static const uint16_t *mac_find(const uint16_t (*t)[3], int n, uint32_t a, uint32_t b) {
  int lo = 0, hi = n - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    const uint16_t *r = t[mid];
    if (r[0] == a && (r[1] == b || b == ~0u)) return r;
    if (r[0] < a || (r[0] == a && r[1] < b)) lo = mid + 1; else hi = mid - 1;
  }
  return NULL;
}
/* the character a and b join in, 0 for none */
static uint32_t mac_join(uint32_t a, uint32_t b) {
  if (a - HL < 19 && b - HV < 21) return HS + ((a - HL) * 21 + (b - HV)) * 28;
  if (a - HS < 11172 && (a - HS) % 28 == 0 && b - HT - 1 < 27) return a + (b - HT);
  const uint16_t *r = mac_find(sp_tc_mac_join, (int)(sizeof sp_tc_mac_join / sizeof sp_tc_mac_join[0]), a, b);
  return r ? r[2] : 0;
}
static int mac_dec(const sp_tc_enc *e, sp_tc_state *st, const uint8_t *p, size_t n, uint32_t *cp, int *elen, int *again) {
  int k = sp_tc_dec_utf8(e, st, p, n, cp, elen, again);
  if (k <= 0) return k;
  for (;;) {
    uint32_t next, one;
    int el, ag, m = (size_t)k < n ? sp_tc_dec_utf8(e, st, p + k, n - (size_t)k, &next, &el, &ag) : SP_TC_MORE;
    if (m == SP_TC_MORE && st->partial) return SP_TC_MORE;   /* what comes may join */
    if (m <= 0 || !(one = mac_join(*cp, next))) return k;
    *cp = one;
    k += m;
  }
}
static int mac_enc(const sp_tc_enc *e, sp_tc_state *st, uint32_t cp, uint8_t *out) {
  uint32_t rest[4];
  int nr = 0, o = 0;
  if (cp - HS < 11172) {
    uint32_t i = cp - HS;
    if (i % 28) rest[nr++] = HT + i % 28;
    rest[nr++] = HV + i / 28 % 21;
    cp = HL + i / 588;
  }
  else if (cp >= 0x80 && cp < 0x10000) {
    const uint16_t *r;
    while (nr < 4 && (r = mac_find(sp_tc_mac_apart, (int)(sizeof sp_tc_mac_apart / sizeof sp_tc_mac_apart[0]), cp, ~0u))) {
      cp = r[1];
      if (r[2]) rest[nr++] = r[2];
    }
  }
  (void)e; (void)st;
  o = sp_tc_utf8_put(cp, out);
  while (nr) o += sp_tc_utf8_put(rest[--nr], out + o);
  return o;
}
static int sp_tc_family_mac(const char *name, sp_tc_enc *e) {
  if (strcmp(name, "UTF8-MAC")) return 0;
  memset(e, 0, sizeof *e);
  e->name = e->tname = "UTF8-MAC";
  e->dec = mac_dec; e->enc = mac_enc;
  e->unit = 1;
  return 1;
}
void sp_tc_use_mac(void) { sp_tc_family_add(sp_tc_family_mac); }
