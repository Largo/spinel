/* Fluxpinel: the assembler of the compiler for x86-64 (jit.c), for the calling convention of System V.

   Each function m_* writes one operation at mc. jit.c uses nothing of the processor but these functions and
   the names M_*, so that another processor needs only another file like this one. A function that takes an
   address as a plain number reaches it relative to the code when it is near, and through M_FAR when it is not. */

enum { RAX, RCX, RDX, RBX, RSP, RBP, RSI, RDI, R8, R9, R10, R11, R12, R13, R14, R15 };

/* The fixed registers of compiled code: the locals of the frame, its temporaries, the frame, and the offset of
   its record in the frame stack (FxFrameStack.tr). */
#define M_LOC RBX
#define M_TMP R12
#define M_F R13
#define M_SP RSP
/* Free for any operation; M_FAR also holds far addresses and wide numbers. A value of a call is in M_S0 and M_S2. */
#define M_S0 RAX
#define M_S1 RCX
#define M_S2 RDX
#define M_FAR R11
#ifdef FX_JIT_FP   /* (a profile that follows the frame pointers) */
#define JIT_RBP 0
#else
#define JIT_RBP (1u << RBP)
#endif
#define M_GPOOL ((1u << RSI) | (1u << RDI) | (1u << R8) | (1u << R9) | (1u << R10) | (1u << R14) | (1u << R15) | JIT_RBP)
#define M_XPOOL 0xfffcu   /* xmm0 and xmm1 are free for any operation */
static const uint8_t m_arg[6] = { RDI, RSI, RDX, RCX, R8, R9 };

/* The conditions, as the processor numbers them. */
enum { CC_O = 0, CC_NO = 1, CC_B = 2, CC_AE = 3, CC_EQ = 4, CC_NE = 5, CC_BE = 6, CC_A = 7, CC_S = 8, CC_P = 10, CC_LT = 12, CC_GE = 13,
       CC_LE = 14, CC_GT = 15 };
#define M_CC_NOT(cc) ((cc) ^ 1)
enum { CC_FA = CC_A, CC_FAE = CC_AE, CC_MO = CC_O };   /* after m_fcmp, and an overflow of m_mul */
/* What a call leaves on the stack, and what code that is called takes from there to have it at a multiple of 16. */
#define M_WAY 8
#define M_GAP 8
#define M_NEAR ((size_t)1 << 31)   /* as far as a conditional jump goes */
#define M_CODE_FIRST 1

static uint8_t *mc;   /* where the next instruction goes */

static inline void m_1(int v) { *mc++ = (uint8_t)v; }
static inline void m_4(int64_t v) { const uint32_t u = (uint32_t)v; memcpy(mc, &u, 4); mc += 4; }
static inline void m_8(uint64_t v) { memcpy(mc, &v, 8); mc += 8; }
#define M_FITS(v) ((int64_t)(v) == (int32_t)(int64_t)(v))
#define M_FITS8(v) ((int64_t)(v) == (int8_t)(int64_t)(v))

/* prefix, REX and opcode: reg and rm are registers of either kind, w a 64-bit operand */
static void m_op(int pre, int w, int op, int reg, int rm) {
  if (pre) m_1(pre);
  const int rex = 0x40 | w << 3 | (reg >> 3 & 1) << 2 | (rm >> 3 & 1);
  if (rex != 0x40) m_1(rex);
  if (op > 0xff) m_1(op >> 8);
  m_1(op);
}
static void m_rr(int pre, int w, int op, int reg, int rm) {
  m_op(pre, w, op, reg, rm);
  m_1(0xc0 | (reg & 7) << 3 | (rm & 7));
}
static void m_rm(int pre, int w, int op, int reg, int base, int32_t d) {
  m_op(pre, w, op, reg, base);
  const int mod = !d && (base & 7) != RBP ? 0 : M_FITS8(d) ? 1 : 2;
  m_1(mod << 6 | (reg & 7) << 3 | (base & 7));
  if ((base & 7) == RSP) m_1(0x24);
  if (mod == 1) m_1(d);
  else if (mod == 2) m_4(d);
}
static void m_imm(int d, uint64_t v) {
  if (v == (uint32_t)v) { m_op(0, 0, 0xb8 | (d & 7), 0, d); m_4((int64_t)v); }
  else if (M_FITS(v)) { m_rr(0, 1, 0xc7, 0, d); m_4((int64_t)v); }
  else { m_op(0, 1, 0xb8 | (d & 7), 0, d); m_8(v); }
}
/* a memory operand at an address; tail: the bytes of the instruction after it */
static void m_ra(int pre, int w, int op, int reg, const void *addr, int tail) {
  const int64_t rel = (int64_t)((uintptr_t)addr - (uintptr_t)mc);
  if (rel > INT32_MIN + 64 && rel < INT32_MAX - 64) {
    m_op(pre, w, op, reg, 0);
    m_1((reg & 7) << 3 | 5);
    m_4((int64_t)((uintptr_t)addr - (uintptr_t)(mc + 4 + tail)));
  } else {
    m_imm(M_FAR, (uintptr_t)addr);
    m_rm(pre, w, op, reg, M_FAR, 0);
  }
}

static void m_ld(int r, int b, int32_t d) { m_rm(0, 1, 0x8b, r, b, d); }
static void m_ld32(int r, int b, int32_t d) { m_rm(0, 0, 0x8b, r, b, d); }
static void m_lds32(int r, int b, int32_t d) { m_rm(0, 1, 0x63, r, b, d); }
static void m_st(int b, int32_t d, int r) { m_rm(0, 1, 0x89, r, b, d); }
static void m_st32(int b, int32_t d, int r) { m_rm(0, 0, 0x89, r, b, d); }
/* two registers from or to two words in a row, and two words from there to here, with M_FAR */
static void m_ld2(int r, int r2, int b, int32_t d) { m_ld(r, b, d); m_ld(r2, b, d + 8); }   /* r is not b */
static void m_st2(int b, int32_t d, int r, int r2) { m_st(b, d, r); m_st(b, d + 8, r2); }
static void m_copy(int b, int32_t d, int from, int32_t fd) {
  m_ld(M_FAR, from, fd);
  m_st(b, d, M_FAR);
  m_ld(M_FAR, from, fd + 8);
  m_st(b, d + 8, M_FAR);
}
static void m_sti(int b, int32_t d, uint64_t v) {
  if (M_FITS(v)) { m_rm(0, 1, 0xc7, 0, b, d); m_4((int64_t)v); }
  else { m_imm(M_FAR, v); m_st(b, d, M_FAR); }
}
static void m_sti32(int b, int32_t d, uint32_t v) { m_rm(0, 0, 0xc7, 0, b, d); m_4(v); }
static void m_lda(int r, const void *a) { m_ra(0, 1, 0x8b, r, a, 0); }
static void m_lda32(int r, const void *a) { m_ra(0, 0, 0x8b, r, a, 0); }
static void m_sta(const void *a, int r) { m_ra(0, 1, 0x89, r, a, 0); }
static void m_stai(const void *a, int32_t v) { m_ra(0, 1, 0xc7, 0, a, 4); m_4(v); }
static void m_stai32(const void *a, int32_t v) { m_ra(0, 0, 0xc7, 0, a, 4); m_4(v); }
static void m_mov(int d, int s) { if (d != s) m_rr(0, 1, 0x89, s, d); }
static void m_lea(int r, int b, int32_t d) { m_rm(0, 1, 0x8d, r, b, d); }

/* d = d op s; the flags of the result */
enum { M_ADD = 0, M_OR = 1, M_AND = 4, M_SUB = 5, M_XOR = 6, M_CMP = 7 };
static void m_alu(int op, int d, int s) { m_rr(0, 1, op << 3 | 1, s, d); }
static void m_alui(int op, int d, int64_t v) {
  if (M_FITS8(v)) { m_rr(0, 1, 0x83, op, d); m_1((int)v); }
  else if (M_FITS(v)) { m_rr(0, 1, 0x81, op, d); m_4(v); }
  else { m_imm(M_FAR, (uint64_t)v); m_alu(op, d, M_FAR); }
}
static void m_alum(int op, int d, int b, int32_t disp) { m_rm(0, 1, op << 3 | 3, d, b, disp); }
static void m_cmpm32i(int b, int32_t d, int32_t v) {
  if (M_FITS8(v)) { m_rm(0, 0, 0x83, M_CMP, b, d); m_1(v); }
  else { m_rm(0, 0, 0x81, M_CMP, b, d); m_4(v); }
}
static void m_cmpmi(int b, int32_t d, int32_t v) {
  if (M_FITS8(v)) { m_rm(0, 1, 0x83, M_CMP, b, d); m_1(v); }
  else { m_rm(0, 1, 0x81, M_CMP, b, d); m_4(v); }
}
static void m_cmpa32i(const void *a, int32_t v) {
  if (M_FITS8(v)) { m_ra(0, 0, 0x83, M_CMP, a, 1); m_1(v); }
  else { m_ra(0, 0, 0x81, M_CMP, a, 4); m_4(v); }
}
static void m_cmpai(const void *a, int32_t v) {
  if (M_FITS8(v)) { m_ra(0, 1, 0x83, M_CMP, a, 1); m_1(v); }
  else { m_ra(0, 1, 0x81, M_CMP, a, 4); m_4(v); }
}
static void m_cmpm32(int r, int b, int32_t d) { m_rm(0, 0, 0x3b, r, b, d); }
static void m_cmpa(int r, const void *a) { m_ra(0, 1, 0x3b, r, a, 0); }
static void m_cmpa32(int r, const void *a) { m_ra(0, 0, 0x3b, r, a, 0); }
static void m_test(int a, int b) { m_rr(0, 1, 0x85, b, a); }
static void m_test32(int a, int b) { m_rr(0, 0, 0x85, b, a); }
/* the word of 32 bits less 1, and the flags of it */
static void m_decm32(int b, int32_t d) { m_rm(0, 0, 0x83, M_SUB, b, d); m_1(1); }
static void m_cmpm16i(int b, int32_t d, int v) {   /* v is below 65536 */
  m_rm(0x66, 0, 0x81, 7, b, d);
  m_1(v);
  m_1(v >> 8);
}
static void m_testm32i(int b, int32_t d, uint32_t v) { m_rm(0, 0, 0xf7, 0, b, d); m_4(v); }
static void m_mul(int d, int s) { m_rr(0, 1, 0x0faf, d, s); }
/* the value of r goes to the word i of the array at b */
static void m_stx(int b, int i, int r) {
  m_1(0x48 | (r >> 3 & 1) << 2 | (i >> 3 & 1) << 1 | (b >> 3 & 1));
  m_1(0x89);
  if ((b & 7) == RBP) { m_1(0x44 | (r & 7) << 3); m_1(0xc0 | (i & 7) << 3 | (b & 7)); m_1(0); }
  else { m_1(4 | (r & 7) << 3); m_1(0xc0 | (i & 7) << 3 | (b & 7)); }
}
/* r = b[i], of 8 bytes */
static void m_ldx(int r, int b, int i) {
  m_1(0x48 | (r >> 3 & 1) << 2 | (i >> 3 & 1) << 1 | (b >> 3 & 1));
  m_1(0x8b);
  if ((b & 7) == RBP) { m_1(0x44 | (r & 7) << 3); m_1(0xc0 | (i & 7) << 3 | (b & 7)); m_1(0); }
  else { m_1(4 | (r & 7) << 3); m_1(0xc0 | (i & 7) << 3 | (b & 7)); }
}
/* r = b[i], of one byte */
static void m_ldbx(int r, int b, int i) {
  m_1(0x40 | (r >> 3 & 1) << 2 | (i >> 3 & 1) << 1 | (b >> 3 & 1));
  m_1(0x0f);
  m_1(0xb6);
  if ((b & 7) == RBP) { m_1(0x44 | (r & 7) << 3); m_1((i & 7) << 3 | (b & 7)); m_1(0); }
  else { m_1(4 | (r & 7) << 3); m_1((i & 7) << 3 | (b & 7)); }
}
static void m_neg(int d) { m_rr(0, 1, 0xf7, 3, d); }
static void m_shli(int d, int n) { m_rr(0, 1, 0xc1, 4, d); m_1(n); }
static void m_muli(int d, int s, int32_t v) {
  if (v & (v - 1)) { m_rr(0, 1, 0x69, d, s); m_4(v); return; }
  if (d != s) m_mov(d, s);
  m_shli(d, __builtin_ctz((unsigned)v));
}
static void m_shri(int d, int n) { m_rr(0, 1, 0xc1, 5, d); m_1(n); }   /* (and the flags of the result) */
static void m_sari(int d, int n) { m_rr(0, 1, 0xc1, 7, d); m_1(n); }
/* the quotient of M_S0 by r goes to M_S0 and the rest to M_S2, both towards 0 */
static void m_div(int r) { m_1(0x48); m_1(0x99); m_rr(0, 1, 0xf7, 7, r); }
/* the same for two values of 32 bits that are not below 0 */
static void m_divu32(int r) { m_rr(0, 0, 0x31, M_S2, M_S2); m_rr(0, 0, 0xf7, 6, r); }
/* d shifted by the count in M_S1 */
enum { M_SHL = 4, M_SAR = 7 };
static void m_shift(int op, int d) { m_rr(0, 1, 0xd3, op, d); }
/* d = the condition, 0 or 1; d is one of the first four registers */
static void m_set(int cc, int d) {
  m_op(0, 0, 0x0f90 | cc, 0, d);
  m_1(0xc0 | (d & 7));
  m_rr(0, 0, 0x0fb6, d, d);
}

/* A jump and a call answer the place that m_patch takes. */
static uint8_t *m_jcc(int cc) { m_1(0x0f); m_1(0x80 | cc); m_4(0); return mc - 4; }
static uint8_t *m_jmp(void) { m_1(0xe9); m_4(0); return mc - 4; }
static void m_patch(uint8_t *at, const uint8_t *to) {
  const int32_t rel = (int32_t)(to - (at + 4));
  memcpy(at, &rel, 4);
}
static int m_reach(const uint8_t *at, const uint8_t *to) { (void)at; (void)to; return 1; }
#define M_JMP_LEN 5
/* n bytes that do nothing */
static void m_pad(int n) {
  static const uint8_t nops[6][5] = { { 0 }, { 0x90 }, { 0x66, 0x90 }, { 0x0f, 0x1f, 0 }, { 0x0f, 0x1f, 0x40, 0 }, { 0x0f, 0x1f, 0x44, 0, 0 } };
  for (; n > 0; n -= 5) for (int i = 0; i < (n < 5 ? n : 5); i++) m_1(nops[n < 5 ? n : 5][i]);
}
static uint8_t *m_jmp_at(uint8_t *patch) { return patch - 1; }   /* the start of the jump of m_jmp */
static void m_jmpr(int r) { m_rr(0, 0, 0xff, 4, r); }
static void m_call(const void *fn) {
  const int64_t rel = (int64_t)((uintptr_t)fn - (uintptr_t)(mc + 5));
  if (M_FITS(rel)) { m_1(0xe8); m_4(rel); }
  else { m_imm(M_FAR, (uintptr_t)fn); m_rr(0, 0, 0xff, 2, M_FAR); }
}
static void m_callr(int r) { m_rr(0, 0, 0xff, 2, r); }
static void m_calla(const void *at) { m_ra(0, 0, 0xff, 2, at, 0); }   /* the function whose address is there */
static void m_callm(int b, int32_t d) { m_rm(0, 0, 0xff, 2, b, d); }
static void m_ret(void) { m_1(0xc3); }
static void m_calls(const void *code) { m_call(code); }   /* compiled code: its value is in M_S0 and M_S2 */
static void m_retc(void) { m_ret(); }                     /* back to C, with the value from there */
static void m_in(void) { }                                /* where a call comes in */
static void m_open(void) { }                              /* and one from C, with what compiled code has in further registers */
static void m_shut(void) { }
static void m_push(int r) { m_op(0, 0, 0x50 | (r & 7), 0, r); }
static void m_pop(int r) { m_op(0, 0, 0x58 | (r & 7), 0, r); }
/* A routine keeps the way back in r, in place of m_in, and goes there. */
static void m_from(int r) { m_pop(r); }
static void m_back(int r) { m_push(r); m_ret(); }

/* Floats. */
static void m_fld(int x, int b, int32_t d) { m_rm(0xf2, 0, 0x0f10, x, b, d); }
static void m_fst(int b, int32_t d, int x) { m_rm(0xf2, 0, 0x0f11, x, b, d); }
static void m_flda(int x, const void *a) { m_ra(0xf2, 0, 0x0f10, x, a, 0); }
static void m_fmov(int d, int s) { if (d != s) m_rr(0x66, 0, 0x0f28, d, s); }
enum { M_FADD = 0x0f58, M_FMUL = 0x0f59, M_FSUB = 0x0f5c, M_FDIV = 0x0f5e };
static void m_fop(int op, int d, int s) { m_rr(0xf2, 0, op, d, s); }
static void m_fcmp(int a, int b) { m_rr(0x66, 0, 0x0f2e, a, b); }
static void m_i2f(int x, int r) { m_rr(0x66, 0, 0x0fef, x, x); m_rr(0xf2, 1, 0x0f2a, x, r); }
static void m_g2x(int x, int r) { m_rr(0x66, 1, 0x0f6e, x, r); }
static void m_x2g(int r, int x) { m_rr(0x66, 1, 0x0f7e, x, r); }
static void m_zero16(int x) { m_rr(0, 0, 0x0f57, x, x); }
static void m_ld16(int x, int b, int32_t d) { m_rm(0, 0, 0x0f10, x, b, d); }
static void m_ld16a(int x, const void *a) { m_ra(0, 0, 0x0f10, x, a, 0); }
static void m_st16(int b, int32_t d, int x) { m_rm(0, 0, 0x0f11, x, b, d); }

/* A variable of the thread, at the offset off from its thread pointer. */
static void m_tls(int op, int reg, int32_t off) { m_1(0x64); m_op(0, 0, op, reg, 0); m_1((reg & 7) << 3 | 4); m_1(0x25); m_4(off); }
static void m_ldt32(int r, int32_t off) { m_tls(0x8b, r, off); }
static void m_stt32(int32_t off, int r) { m_tls(0x89, r, off); }
/* the pointer r goes to entry i of the array at off */
static void m_sttx(int32_t off, int i, int r) {
  m_1(0x64);
  m_1(0x48 | (r >> 3 & 1) << 2 | (i >> 3 & 1) << 1);
  m_1(0x89);
  m_1((r & 7) << 3 | 4);
  m_1(0xc0 | (i & 7) << 3 | 5);
  m_4(off);
}
static uintptr_t m_thread(void) { uintptr_t p; __asm__("mov %%fs:0, %0" : "=r"(p)); return p; }
static void m_flush(uint8_t *from, uint8_t *to) { (void)from; (void)to; }
static void m_sync(void) { }
