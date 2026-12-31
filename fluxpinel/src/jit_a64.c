/* Fluxpinel: the assembler of the compiler for ARM64 (jit.c), for the calling convention of AAPCS64.

   Each function m_* writes one operation at mc, with one instruction or a few. jit.c knows sixteen registers of each
   kind by their number, with which the functions of jit_x64.c have to do: here a number stands for the register in
   m_x or m_v. The arguments of a call are where C wants them, and the value of a C function moves from x0 and x1 to
   M_S0 and M_S2 behind the call. x16 and x17 are for the use inside of an operation, and jit.c never sees them. */

enum { RAX, RCX, RDX, RBX, RSP, RBP, RSI, RDI, R8, R9, R10, R11, R12, R13, R14, R15 };   /* (numbers, with the names that jit.c has for them) */
static const uint8_t m_x[16] = { [RAX] = 9, [RCX] = 3, [RDX] = 2, [RBX] = 19, [RSP] = 31, [RBP] = 20, [RSI] = 1, [RDI] = 0,
                                 [R8] = 4, [R9] = 5, [R10] = 10, [R11] = 11, [R12] = 21, [R13] = 22, [R14] = 23, [R15] = 24 };
static const uint8_t m_v[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 16, 17, 18, 19, 20, 21, 22, 23 };   /* (a C function keeps v8 to v15) */
enum { A_T = 16, A_U = 17, A_L = 25, A_LR = 30, A_ZR = 31, A_SP = 31 };   /* A_L has the address of L in all compiled code */

/* The fixed registers of compiled code: the locals of the frame, its temporaries, the frame, and the offset of
   its record in the frame stack (FxFrameStack.tr). */
#define M_LOC RBX
#define M_TMP R12
#define M_F R13
#define M_SP RSP
/* Free for any operation. A value of a call is in M_S0 and M_S2. */
#define M_S0 RAX
#define M_S1 RCX
#define M_S2 RDX
#define M_FAR R11
#define M_GPOOL ((1u << RSI) | (1u << RDI) | (1u << R8) | (1u << R9) | (1u << R10) | (1u << R14) | (1u << R15) | (1u << RBP))
#define M_XPOOL 0xfffcu   /* the first two are free for any operation */
static const uint8_t m_arg[6] = { RDI, RSI, RDX, RCX, R8, R9 };

/* The conditions, as the processor numbers them. */
enum { CC_EQ = 0, CC_NE = 1, CC_AE = 2, CC_B = 3, CC_S = 4, CC_O = 6, CC_NO = 7, CC_A = 8, CC_BE = 9, CC_GE = 10, CC_LT = 11, CC_GT = 12,
       CC_LE = 13 };
#define M_CC_NOT(cc) ((cc) ^ 1)
enum { CC_FA = CC_GT, CC_FAE = CC_GE, CC_MO = CC_NE };   /* after m_fcmp, and an overflow of m_mul */
/* What a call leaves on the stack once the code that it calls has started (m_in), and what that takes from there to have
   it at a multiple of 16. */
#define M_WAY 16
#define M_GAP 0
#define M_NEAR ((size_t)1 << 20)   /* as far as a conditional jump goes */
#define M_CODE_FIRST 0             /* a call goes 128 MB far, so the code is the end of its mapping that is next to the program */

static uint8_t *mc;   /* where the next instruction goes */

#define M_FITS(v) ((int64_t)(v) == (int32_t)(int64_t)(v))

/* The processor reads instructions from another cache than the one that has what was written: m_sync brings the lines
   there that have new code. */
#define A_LINE 64
static struct { uint8_t *at[512]; int n; } a_new;
static void m_sync(void) {
  if (!a_new.n) return;
  uint64_t t;
  __asm__("mrs %0, ctr_el0" : "=r"(t));
  const size_t d = (size_t)4 << (t >> 16 & 15), i = (size_t)4 << (t & 15);
  for (int k = 0; k < a_new.n; k++) for (size_t o = 0; o < A_LINE; o += d) __asm__ volatile("dc cvau, %0" : : "r"(a_new.at[k] + o) : "memory");
  __asm__ volatile("dsb ish" : : : "memory");
  for (int k = 0; k < a_new.n; k++) for (size_t o = 0; o < A_LINE; o += i) __asm__ volatile("ic ivau, %0" : : "r"(a_new.at[k] + o) : "memory");
  __asm__ volatile("dsb ish\n\tisb" : : : "memory");
  a_new.n = 0;
}
static inline void a_wrote(uint8_t *p) {
  uint8_t *line = (uint8_t *)((uintptr_t)p & ~(uintptr_t)(A_LINE - 1));
  if (a_new.n && a_new.at[a_new.n - 1] == line) return;
  if (a_new.n == 512) m_sync();
  a_new.at[a_new.n++] = line;
}
static void m_flush(uint8_t *from, uint8_t *to) { for (uint8_t *p = from; p < to; p += 4) a_wrote(p); }

static void a_e(uint32_t v) {
  a_wrote(mc);
  memcpy(mc, &v, 4);
  mc += 4;
}
#define a_rrr(op, d, n, m) a_e((uint32_t)(op) | (uint32_t)(m) << 16 | (uint32_t)(n) << 5 | (uint32_t)(d))

/* r = v, with one instruction for each 16 bits that are not those of 0, or of -1 */
static void a_num(int r, uint64_t v) {
  int zeros = 0, ones = 0, first = 1;
  for (int i = 0; i < 64; i += 16) {
    zeros += (v >> i & 0xffff) == 0;
    ones += (v >> i & 0xffff) == 0xffff;
  }
  const uint64_t rest = ones > zeros ? 0xffff : 0;
  for (int i = 0; i < 64; i += 16) {
    const uint64_t w = v >> i & 0xffff;
    if (w == rest && !(first && i == 48)) continue;
    if (first) a_e((rest ? 0x92800000u : 0xd2800000u) | (uint32_t)(i / 16) << 21 | (uint32_t)(rest ? ~w & 0xffff : w) << 5 | (uint32_t)r);
    else a_e(0xf2800000u | (uint32_t)(i / 16) << 21 | (uint32_t)w << 5 | (uint32_t)r);
    first = 0;
  }
}
/* r = the start of the page of the address, when an instruction reaches it */
static int a_page(int r, const void *addr) {
  const int64_t pages = ((int64_t)((uintptr_t)addr & ~(uintptr_t)4095) - (int64_t)((uintptr_t)mc & ~(uintptr_t)4095)) / 4096;
  if (pages < -(1 << 20) || pages >= 1 << 20) return 0;
  a_e(0x90000000u | (uint32_t)(pages & 3) << 29 | (uint32_t)(pages >> 2 & 0x7ffff) << 5 | (uint32_t)r);
  return 1;
}
#define A_LOW(addr) ((uint32_t)((uintptr_t)(addr) & 4095))

/* d = n + v, with no flags; either can be the stack pointer */
static void a_add(int d, int n, int64_t v) {
  const uint64_t u = v < 0 ? -(uint64_t)v : (uint64_t)v;
  const uint32_t op = v < 0 ? 0xd1000000u : 0x91000000u;
  if (!u && d == n) return;
  if (u >> 24) {
    a_num(A_U, (uint64_t)v);
    a_rrr(0x8b206000u, d, n, A_U);   /* (the form that takes the stack pointer) */
    return;
  }
  if (u >> 12) {
    a_e(op | 1u << 22 | (uint32_t)(u >> 12) << 10 | (uint32_t)n << 5 | (uint32_t)d);
    n = d;
  }
  if ((u & 4095) || !(u >> 12)) a_e(op | (uint32_t)(u & 4095) << 10 | (uint32_t)n << 5 | (uint32_t)d);
}

/* The loads and stores: each is the form with an offset that counts elements of 1 << size bytes. */
enum { A_LD = 0xf9400000, A_ST = 0xf9000000, A_LDW = 0xb9400000, A_STW = 0xb9000000, A_LDSW = 0xb9800000, A_LDH = 0x79400000,
       A_LDD = 0xfd400000, A_STD = 0xfd000000, A_LDQ = 0x3dc00000, A_STQ = 0x3d800000 };
static int a_size(uint32_t op) { return op >> 24 == 0x3d ? 4 : (int)(op >> 30); }
static void a_mem(uint32_t op, int t, int n, int64_t d) {
  const int size = a_size(op);
  if (d >= 0 && !(d & ((1 << size) - 1)) && d >> size < 4096) a_e(op | (uint32_t)(d >> size) << 10 | (uint32_t)n << 5 | (uint32_t)t);
  else if (d >= -256 && d < 256) a_e((op & ~0x01000000u) | (uint32_t)(d & 0x1ff) << 12 | (uint32_t)n << 5 | (uint32_t)t);
  else {
    a_num(A_U, (uint64_t)d);
    a_rrr((op & ~0x01000000u) | 0x00206800u, t, n, A_U);
  }
}
static void a_memr(uint32_t op, int t, int b, int32_t d) { a_mem(op, t, m_x[b], d); }
/* at an address */
static void a_mema(uint32_t op, int t, const void *addr) {
  const uint32_t low = A_LOW(addr);
  const int64_t near = (int64_t)((uintptr_t)addr - (uintptr_t)&L);
  if (near >= 0 && !(near & ((1 << a_size(op)) - 1)) && near >> a_size(op) < 4096) a_mem(op, t, A_L, near);
  else if (!a_page(A_U, addr)) {
    a_num(A_U, (uintptr_t)addr);
    a_mem(op, t, A_U, 0);
  } else if (low & ((1u << a_size(op)) - 1)) {
    a_add(A_U, A_U, low);
    a_mem(op, t, A_U, 0);
  } else {
    a_mem(op, t, A_U, low);
  }
}

static void a_imm(int r, uint64_t v) {
  int n = 0;
  for (int i = 0; i < 64; i += 16) n += (v >> i & 0xffff) != 0;
  if (n > 2 && (~v >> 32) && a_page(r, (const void *)(uintptr_t)v)) a_add(r, r, A_LOW((uintptr_t)v));
  else a_num(r, v);
}
static void m_imm(int d, uint64_t v) { a_imm(m_x[d], v); }
static void m_ld(int r, int b, int32_t d) { a_memr(A_LD, m_x[r], b, d); }
static void m_ld32(int r, int b, int32_t d) { a_memr(A_LDW, m_x[r], b, d); }
static void m_lds32(int r, int b, int32_t d) { a_memr(A_LDSW, m_x[r], b, d); }
static void m_st(int b, int32_t d, int r) { a_memr(A_ST, m_x[r], b, d); }
static void m_st32(int b, int32_t d, int r) { a_memr(A_STW, m_x[r], b, d); }
/* two words in a row */
static int a_two(uint32_t op, int t, int t2, int n, int32_t d) {
  if ((d & 7) || d < -512 || d > 504) return 0;
  a_e(op | (uint32_t)(d / 8 & 0x7f) << 15 | (uint32_t)t2 << 10 | (uint32_t)n << 5 | (uint32_t)t);
  return 1;
}
static void m_ld2(int r, int r2, int b, int32_t d) {   /* r is not b */
  if (!a_two(0xa9400000u, m_x[r], m_x[r2], m_x[b], d)) { m_ld(r, b, d); m_ld(r2, b, d + 8); }
}
static void m_st2(int b, int32_t d, int r, int r2) {
  if (!a_two(0xa9000000u, m_x[r], m_x[r2], m_x[b], d)) { m_st(b, d, r); m_st(b, d + 8, r2); }
}
/* and two words from there to here */
static void m_copy(int b, int32_t d, int from, int32_t fd) {
  if (a_two(0xa9400000u, A_T, m_x[M_FAR], m_x[from], fd)) {
    if (a_two(0xa9000000u, A_T, m_x[M_FAR], m_x[b], d)) return;
    a_memr(A_ST, A_T, b, d);
  } else {
    a_memr(A_LD, A_T, from, fd);
    a_memr(A_LD, m_x[M_FAR], from, fd + 8);
    a_memr(A_ST, A_T, b, d);
  }
  a_memr(A_ST, m_x[M_FAR], b, d + 8);
}
static int a_val(uint64_t v) {   /* a register with the number to store */
  if (!v) return A_ZR;
  a_imm(A_T, v);
  return A_T;
}
static void m_sti(int b, int32_t d, uint64_t v) { a_memr(A_ST, a_val(v), b, d); }
static void m_sti32(int b, int32_t d, uint32_t v) { a_memr(A_STW, a_val(v), b, d); }
static void m_lda(int r, const void *a) { a_mema(A_LD, m_x[r], a); }
static void m_lda32(int r, const void *a) { a_mema(A_LDW, m_x[r], a); }
static void m_sta(const void *a, int r) { a_mema(A_ST, m_x[r], a); }
static void m_stai(const void *a, int32_t v) { a_mema(A_ST, a_val((uint64_t)(int64_t)v), a); }
static void m_stai32(const void *a, int32_t v) { a_mema(A_STW, a_val((uint32_t)v), a); }
static void a_mov(int d, int s) { if (d != s) a_rrr(0xaa000000u, d, A_ZR, s); }
static void m_mov(int d, int s) {
  if (d == RSP || s == RSP) { if (d != s) a_e(0x91000000u | (uint32_t)m_x[s] << 5 | m_x[d]); }
  else a_mov(m_x[d], m_x[s]);
}
static void m_lea(int r, int b, int32_t d) { if (d || r != b) a_add(m_x[r], m_x[b], d); }

/* The form of a number that the logical instructions take: a run of ones, turned, in each part of 2, 4 ... 64 bits.
   Answers its bits in the instruction, or 0. */
static uint32_t a_mask(uint64_t v, int w) {
  int n = 64;
  if (!w) v = (v & 0xffffffffu) | v << 32;
  if (!v || !~v) return 0;
  while (n > 2 && (v & ((1ull << n / 2) - 1)) == (v >> n / 2 & ((1ull << n / 2) - 1))) n /= 2;
  const uint64_t all = n == 64 ? ~0ull : (1ull << n) - 1, part = v & all;
  for (int turn = 0; turn < n; turn++) {
    const uint64_t x = turn ? (part >> turn | part << (n - turn)) & all : part;   /* the ones start at bit 0 */
    if (x & (x + 1)) continue;
    const int ones = __builtin_popcountll(x), back = (n - turn) % n;
    return (uint32_t)(n == 64) << 22 | (uint32_t)back << 16 | (uint32_t)((~(2 * n - 1) & 63) | (ones - 1)) << 10;
  }
  return 0;
}

/* d = d op s; the flags of the result */
enum { M_ADD = 0, M_OR = 1, M_AND = 4, M_SUB = 5, M_XOR = 6, M_CMP = 7 };
static const uint32_t a_ops[8] = { [M_ADD] = 0xab000000u, [M_OR] = 0xaa000000u, [M_AND] = 0xea000000u, [M_SUB] = 0xeb000000u,
                                   [M_XOR] = 0xca000000u, [M_CMP] = 0xeb000000u };
static void a_alu(int op, int d, int s) {
  a_rrr(a_ops[op], op == M_CMP ? A_ZR : d, d, s);
  if (op == M_OR || op == M_XOR) a_rrr(0xea000000u, A_ZR, d, d);
}
static void m_alu(int op, int d, int s) {
  if (s == RSP) { a_add(A_T, A_SP, 0); a_alu(op, m_x[d], A_T); }
  else a_alu(op, m_x[d], m_x[s]);
}
/* the flags of n - v, with the difference in d */
static void a_cmpi(int w, int d, int n, int64_t v) {
  const uint32_t op = (w ? 0x80000000u : 0) | 0x31000000u, r = (uint32_t)n << 5 | (uint32_t)d;   /* add, and with bit 30 subtract */
  if (v >= 0 && v < 4096) a_e(op | 1u << 30 | (uint32_t)v << 10 | r);
  else if (v < 0 && v > -4096) a_e(op | (uint32_t)-v << 10 | r);
  else if (v > 0 && !(v & 4095) && v >> 24 == 0) a_e(op | 1u << 30 | 1u << 22 | (uint32_t)(v >> 12) << 10 | r);
  else {
    a_num(A_U, w ? (uint64_t)v : (uint32_t)v);
    a_rrr((w ? 0x80000000u : 0) | 0x6b000000u, d, n, A_U);
  }
}
static void m_alui(int op, int d, int64_t v) {
  const int x = m_x[d];
  if (d == RSP) { a_add(A_SP, A_SP, op == M_SUB ? -v : v); return; }
  if (op == M_CMP) { a_cmpi(1, A_ZR, x, v); return; }
  if (op == M_SUB) { a_cmpi(1, x, x, v); return; }
  if (op == M_ADD) {
    if (v > -4096 && v < 4096 && v) a_cmpi(1, x, x, -v);
    else { a_num(A_U, (uint64_t)v); a_alu(op, x, A_U); }
    return;
  }
  const uint32_t mask = a_mask((uint64_t)v, 1);
  if (!mask) { a_num(A_U, (uint64_t)v); a_alu(op, x, A_U); return; }
  a_e((op == M_AND ? 0xf2000000u : op == M_OR ? 0xb2000000u : 0xd2000000u) | mask | (uint32_t)x << 5 | (uint32_t)x);
  if (op != M_AND) a_rrr(0xea000000u, A_ZR, x, x);
}
static void m_alum(int op, int d, int b, int32_t disp) {
  a_memr(A_LD, A_T, b, disp);
  a_alu(op, m_x[d], A_T);
}
static void m_cmpm32i(int b, int32_t d, int32_t v) { a_memr(A_LDW, A_T, b, d); a_cmpi(0, A_ZR, A_T, v); }
static void m_cmpmi(int b, int32_t d, int32_t v) { a_memr(A_LD, A_T, b, d); a_cmpi(1, A_ZR, A_T, v); }
static void m_cmpa32i(const void *a, int32_t v) { a_mema(A_LDW, A_T, a); a_cmpi(0, A_ZR, A_T, v); }
static void m_cmpai(const void *a, int32_t v) { a_mema(A_LD, A_T, a); a_cmpi(1, A_ZR, A_T, v); }
static void m_cmpm32(int r, int b, int32_t d) { a_memr(A_LDW, A_T, b, d); a_rrr(0x6b000000u, A_ZR, m_x[r], A_T); }
static void m_cmpa(int r, const void *a) { a_mema(A_LD, A_T, a); a_rrr(0xeb000000u, A_ZR, m_x[r], A_T); }
static void m_cmpa32(int r, const void *a) { a_mema(A_LDW, A_T, a); a_rrr(0x6b000000u, A_ZR, m_x[r], A_T); }
static void m_test(int a, int b) { a_rrr(0xea000000u, A_ZR, m_x[a], m_x[b]); }
static void m_test32(int a, int b) { a_rrr(0x6a000000u, A_ZR, m_x[a], m_x[b]); }
/* the word of 32 bits less 1, and the flags of it */
static void m_decm32(int b, int32_t d) {
  a_memr(A_LDW, A_T, b, d);
  a_cmpi(0, A_T, A_T, 1);
  a_memr(A_STW, A_T, b, d);
}
static void m_cmpm16i(int b, int32_t d, int v) { a_memr(A_LDH, A_T, b, d); a_cmpi(0, A_ZR, A_T, v); }   /* v is below 65536 */
static void m_testm32i(int b, int32_t d, uint32_t v) {
  const uint32_t mask = a_mask(v, 0);
  a_memr(A_LDW, A_T, b, d);
  if (mask) a_e(0x72000000u | mask | A_T << 5 | A_ZR);
  else { a_num(A_U, v); a_rrr(0x6a000000u, A_ZR, A_T, A_U); }
}
/* the upper half of the product tells an overflow: it is not the sign of the lower one (CC_MO) */
static void m_mul(int d, int s) {
  a_rrr(0x9b407c00u, A_T, m_x[d], m_x[s]);
  a_rrr(0x9b007c00u, m_x[d], m_x[d], m_x[s]);
  a_e(0xeb800000u | (uint32_t)m_x[d] << 16 | 63u << 10 | A_T << 5 | A_ZR);
}
/* the value of r goes to the word i of the array at b */
static void m_stx(int b, int i, int r) { a_rrr(0xf8207800u, m_x[r], m_x[b], m_x[i]); }
/* r = b[i], of 8 bytes */
static void m_ldx(int r, int b, int i) { a_rrr(0xf8607800u, m_x[r], m_x[b], m_x[i]); }
/* r = b[i], of one byte */
static void m_ldbx(int r, int b, int i) { a_rrr(0x38606800u, m_x[r], m_x[b], m_x[i]); }
static void m_neg(int d) { a_rrr(0xeb000000u, m_x[d], A_ZR, m_x[d]); }
static void a_shli(int d, int s, int n) { a_e(0xd3400000u | (uint32_t)((64 - n) & 63) << 16 | (uint32_t)(63 - n) << 10 | (uint32_t)s << 5 | (uint32_t)d); }
static void m_shli(int d, int n) { a_shli(m_x[d], m_x[d], n); }
static void m_muli(int d, int s, int32_t v) {
  if (v & (v - 1)) { a_num(A_U, (uint64_t)(int64_t)v); a_rrr(0x9b007c00u, m_x[d], m_x[s], A_U); }
  else a_shli(m_x[d], m_x[s], __builtin_ctz((unsigned)v));
}
static void m_shri(int d, int n) {   /* (and the flags of the result) */
  a_e(0xd340fc00u | (uint32_t)n << 16 | (uint32_t)m_x[d] << 5 | m_x[d]);
  m_test(d, d);
}
static void m_sari(int d, int n) { a_e(0x9340fc00u | (uint32_t)n << 16 | (uint32_t)m_x[d] << 5 | m_x[d]); }
/* the quotient of M_S0 by r goes to M_S0 and the rest to M_S2, both towards 0 */
static void m_div(int r) {
  a_mov(A_T, m_x[M_S0]);
  a_rrr(0x9ac00c00u, m_x[M_S0], A_T, m_x[r]);
  a_rrr(0x9b008000u | (uint32_t)A_T << 10, m_x[M_S2], m_x[M_S0], m_x[r]);
}
/* the same for two values of 32 bits that are not below 0 */
static void m_divu32(int r) {
  a_mov(A_T, m_x[M_S0]);
  a_rrr(0x1ac00800u, m_x[M_S0], A_T, m_x[r]);
  a_rrr(0x1b008000u | (uint32_t)A_T << 10, m_x[M_S2], m_x[M_S0], m_x[r]);
}
/* d shifted by the count in M_S1 */
enum { M_SHL = 0, M_SAR = 2 };
static void m_shift(int op, int d) { a_rrr(0x9ac02000u | (uint32_t)op << 10, m_x[d], m_x[d], m_x[M_S1]); }
/* d = the condition, 0 or 1 */
static void m_set(int cc, int d) { a_e(0x9a9f07e0u | (uint32_t)(cc ^ 1) << 12 | m_x[d]); }

/* A jump and a call answer the place that m_patch takes. */
static uint8_t *m_jcc(int cc) { a_e(0x54000000u | (uint32_t)cc); return mc - 4; }
static uint8_t *m_jmp(void) { a_e(0x14000000u); return mc - 4; }
static int m_reach(const uint8_t *at, const uint8_t *to) {
  uint32_t v;
  memcpy(&v, at, 4);
  return v >> 24 != 0x54 || (to - at < 1 << 20 && at - to <= 1 << 20);
}
static void m_patch(uint8_t *at, const uint8_t *to) {
  const uint32_t rel = (uint32_t)((to - at) / 4);
  uint32_t v;
  memcpy(&v, at, 4);
  if (!m_reach(at, to)) { fprintf(stderr, "fluxpinel: a jump of compiled code is too far\n"); abort(); }
  if (v >> 24 == 0x54) v = (v & 0xff00001fu) | (rel & 0x7ffff) << 5;
  else v = 0x14000000u | (rel & 0x3ffffff);
  memcpy(at, &v, 4);
  a_wrote(at);
}
#define M_JMP_LEN 4
/* n bytes that do nothing */
static void m_pad(int n) { for (; n > 0; n -= 4) a_e(0xd503201fu); }
static uint8_t *m_jmp_at(uint8_t *patch) { return patch; }   /* the start of the jump of m_jmp */
static void m_jmpr(int r) { a_e(0xd61f0000u | (uint32_t)m_x[r] << 5); }
static void m_callr(int r) { a_e(0xd63f0000u | (uint32_t)m_x[r] << 5); }
static void m_calls(const void *code) {   /* compiled code: its value is in M_S0 and M_S2 */
  const int64_t rel = (int64_t)((uintptr_t)code - (uintptr_t)mc) / 4;
  if (rel >= -(1 << 25) && rel < 1 << 25) { a_e(0x94000000u | (uint32_t)(rel & 0x3ffffff)); return; }
  a_imm(A_T, (uintptr_t)code);
  a_e(0xd63f0000u | A_T << 5);
}
static void m_call(const void *fn) {
  m_calls(fn);
  a_mov(m_x[M_S0], 0);
  a_mov(m_x[M_S2], 1);
}
static void m_calla(const void *at) { a_mema(A_LD, A_T, at); a_e(0xd63f0000u | A_T << 5); }   /* the code whose address is there */
static void m_callm(int b, int32_t d) { a_memr(A_LD, A_T, b, d); a_e(0xd63f0000u | A_T << 5); }
static void a_push(int x) { a_e(0xf81f0fe0u | (uint32_t)x); }
static void a_pop(int x) { a_e(0xf84107e0u | (uint32_t)x); }
static void m_push(int r) { a_push(m_x[r]); }
static void m_pop(int r) { a_pop(m_x[r]); }
static void m_in(void) { a_push(A_LR); }   /* where a call comes in */
static void m_open(void) {                 /* and one from C */
  a_push(A_L);
  a_imm(A_L, (uintptr_t)&L);
}
static void m_shut(void) { a_pop(A_L); }
static void m_ret(void) { a_pop(A_LR); a_e(0xd65f03c0u); }
static void m_retc(void) {                  /* back to C, with the value from M_S0 and M_S2 */
  a_mov(0, m_x[M_S0]);
  a_mov(1, m_x[M_S2]);
  m_ret();
}
/* A routine keeps the way back in r, in place of m_in, and goes there. */
static void m_from(int r) { a_mov(m_x[r], A_LR); }
static void m_back(int r) { a_e(0xd65f0000u | (uint32_t)m_x[r] << 5); }

/* Floats. */
static void m_fld(int x, int b, int32_t d) { a_memr(A_LDD, m_v[x], b, d); }
static void m_fst(int b, int32_t d, int x) { a_memr(A_STD, m_v[x], b, d); }
static void m_flda(int x, const void *a) { a_mema(A_LDD, m_v[x], a); }
static void m_fmov(int d, int s) { if (d != s) a_rrr(0x1e604000u, m_v[d], m_v[s], 0); }
enum { M_FADD = 0x1e602800, M_FMUL = 0x1e600800, M_FSUB = 0x1e603800, M_FDIV = 0x1e601800 };
static void m_fop(int op, int d, int s) { a_rrr(op, m_v[d], m_v[d], m_v[s]); }
static void m_fcmp(int a, int b) { a_rrr(0x1e602000u, 0, m_v[a], m_v[b]); }
static void m_i2f(int x, int r) { a_rrr(0x9e620000u, m_v[x], m_x[r], 0); }
static void m_g2x(int x, int r) { a_rrr(0x9e670000u, m_v[x], m_x[r], 0); }
static void m_x2g(int r, int x) { a_rrr(0x9e660000u, m_x[r], m_v[x], 0); }
static void m_zero16(int x) { a_e(0x6f00e400u | (uint32_t)m_v[x]); }
static void m_ld16(int x, int b, int32_t d) { a_memr(A_LDQ, m_v[x], b, d); }
static void m_ld16a(int x, const void *a) { a_mema(A_LDQ, m_v[x], a); }
static void m_st16(int b, int32_t d, int x) { a_memr(A_STQ, m_v[x], b, d); }

/* A variable of the thread, at the offset off from its thread pointer. */
static void a_tp(void) { a_e(0xd53bd040u | A_T); }
static void m_ldt32(int r, int32_t off) { a_tp(); a_mem(A_LDW, m_x[r], A_T, off); }
static void m_stt32(int32_t off, int r) { a_tp(); a_mem(A_STW, m_x[r], A_T, off); }
/* the pointer r goes to entry i of the array at off */
static void m_sttx(int32_t off, int i, int r) {
  a_tp();
  a_add(A_T, A_T, off);
  a_rrr(0xf8207800u, m_x[r], A_T, m_x[i]);
}
static uintptr_t m_thread(void) { uintptr_t p; __asm__("mrs %0, tpidr_el0" : "=r"(p)); return p; }
