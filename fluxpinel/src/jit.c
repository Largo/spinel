/* Fluxpinel: machine code for the bytecode that runs often (bc.c), on Linux with an x86-64 or an ARM64 processor.

   The compiler works on the pieces of a body between two jumps, each compiled when it is first reached, for the
   types that the values have at that moment (lazy basic block versioning). A piece that is reached with other
   types is compiled again for them, up to JV_MAX times, and then once for any type. So a loop over Integers or
   Floats keeps them in registers, and code that never runs costs nothing.

   What is compiled runs in the frames of the interpreter: the same FxFrame, locals, temporaries, GC roots and
   frame stack. A call into C finds every value in its slot, so eval, a binding, a backtrace and the collector see
   what they see under the interpreter, and the interpreter can take over at any instruction (fx_bc_run with a
   start). It does so when a program redefines an operator that compiled code computes itself (jm.gen).

   docs/development.md has the design and the environment variables. */

#if (defined(__x86_64__) || defined(__aarch64__)) && defined(__linux__) && !defined(SP_TLS_GROUP) && !defined(SP_GC_NONE) && !defined(FX_NO_JIT)
#define FX_JIT 1
#include <sys/mman.h>
#ifdef __aarch64__
#include "jit_a64.c"
#else
#include "jit_x64.c"
#endif

#define JS 48        /* the locals and temporaries of a body whose types are followed */
#define JV_MAX 4     /* the versions of one piece for one kind of start */
#define JC_ANY 7     /* the chain of an instruction that takes any type */
#define JC_LAST 3    /* the last chain that looks at the types */
#define JC_AGAIN 4   /* the first of the chains for an instruction whose code counted on methods that have changed */

/* What is known of a value. */
enum { J_ANY, J_INT, J_FLT, J_BOOL, J_NIL, J_SYM, J_ARY, J_TYPES };
static const int j_tag[J_TYPES] = { -1, SP_TAG_INT, SP_TAG_FLT, SP_TAG_BOOL, SP_TAG_NIL, SP_TAG_SYM, SP_TAG_OBJ };

/* Where it is: in its slot, or also in a register, 1..16 general and 17..32 for Floats. */
#define JR_REG 0x3f
#define JR_HEAD 0x40    /* the tag in the slot is right */
#define JR_DIRTY 0x80   /* the slot does not have the value yet */

typedef struct {
  int self_cls;     /* the class id of self, an object of the program, or 0 */
  uint8_t esc;      /* a Proc can have the locals: they are on the heap, and any call can write them */
  uint8_t ups;      /* bit d - 1: the frame d scopes up has the names that it had at the compile */
  uint8_t t[JS], r[JS];
} JCtx;

/* A compiled piece: the code for one state at one instruction. tr has the types, then the places. */
typedef struct {
  uint32_t next;
  uint32_t code;    /* its offset in the memory of the code */
  int self_cls;
  uint8_t esc, ups, chain, tr[];
} JBlk;

/* A jump to a piece that is not compiled yet. Its code is a jump to jm.stub with the offset of this record. */
typedef struct {
  const FxCode *k;
  uint32_t site, at;   /* the jump, or 0 when several come here, and the code of the stub */
  int self_cls;
  uint16_t pc;
  uint8_t chain, esc, ups, tr[];
} JStub;

/* The kind of value that a call serves: what the code looks at, and the class whose methods the call finds (j_recv). */
typedef struct {
  int tag, cls;
  int sub;             /* the class id of an instance of a subclass of String, Array or Hash, or 0 */
  int32_t sub_at;      /* where the object has it, or 0 for a class whose values have none */
  int single;          /* values of the kind have singleton classes, so each is asked */
  const void *scan;    /* what tells such an instance from a value of the class itself */
  FxClass *k;
} JRecv;

/* What a constant or a call keeps between two runs. A call: the kind w of its receiver, the method m that it finds, and
   the code of m, or NULL for a method that runs in the interpreter (jh_site_ok). */
enum { JS_CALL, JS_NEW, JS_SUPER, JS_FREE, JS_ISA, JS_ALIAS, JS_LOOP };
typedef struct {
  union {
    struct { FxKept e; const char *name; unsigned miss, ready; sp_sym as; uint8_t fixed; const FxClass *of; } b;
    /* (b: a method of a builtin class, for jh_core. ready: the fx_lookup_gen that jh_kept calls e.u.fn for; as: the name of
       the method, for an alias of it, or FX_NO_SYM; fixed: the code has looked at the arguments that e.u.fn does not look at
       itself, so that no other function can take its place; of: the class, for jh_sub_aref.) */
    struct { uint64_t gens; const FxNest *nest; const FxClass *cref; sp_RbVal v; } k;
    struct {
      uint32_t next, sw;        /* the next site of a name (jm.names), and the switch (JSwitch) */
      uint8_t kind, re, argc, hash, yes, off;
      uint8_t to;               /* a call: 0 with no receiver, 1 on self, 2 on another value */
      sp_sym sym;
      JRecv w;
      const FxInsn *in;
      const FxMethod *m, *from;
      const FxEntry *at, *from_at;
      const FxClass *of;
      const void *target;
    } c;
  };
} JSite;
/* The answer of respond_to?(name) for the class of the receiver, while fx_lookup_gen is gen. */
typedef struct { unsigned gen; int yes; sp_sym name; } JResp;

/* The place in the code where a site starts. While what the site counts on is not so, a jump to the stub is there and
   other has the bytes of the code (js_flip); else the other way around. */
typedef struct {
  uint32_t at, stub;
  uint16_t off;        /* how many of its sites are off */
  uint8_t made, other[M_JMP_LEN];
} JSwitch;

typedef struct { uint32_t blk, site, live; } JPc;   /* offsets in the data; bit 0 of site: a jump comes here */

/* The way in from C to the code that calls a body (jm_out): as the method m that a super found at from, or as the block
   m (a node). code is 0 when compiled code cannot call it so. */
typedef struct {
  const void *m, *from;
  uint32_t way, epoch, code;
} JOut;

/* The same for the last loop of a builtin method over the block: a loop kind and one of its names (fx_jit_loop). */
typedef struct {
  uint32_t code;
  uint8_t kind, alias;
} JLoopIn;

typedef struct FxJit {
  uint32_t gen, entry[2];   /* entry: the code that starts the body, by JCtx.esc */
  uint32_t event;           /* and the way of this body to jm.event */
  uint32_t entries;         /* the code that calls it as a method (JEntry) */
  int nl, nt;               /* the locals and the temporaries that are followed */
  JOut out;
  JLoopIn loop;
  JPc pc[];
} FxJit;

typedef struct { uint64_t g[16]; double x[16]; } JRegs;

/* The memory: one mapping for the data and the code. The code is in parts of JM_PART bytes, as far as a conditional
   jump reaches, with the usual paths first in each and then the rare ones. */
#define JM_CODE ((size_t)32 << 20)
#define JM_PART (M_NEAR < JM_CODE ? M_NEAR : JM_CODE)
#define JM_DATA ((size_t)64 << 20)
static struct {
  int on, stat, full;
  uint8_t *base, *code, *hot, *hot_end, *cold, *cold_end, *data, *data_end;   /* (cold_end is the end of the part) */
  unsigned gen;       /* the number of the state that the code was made for (L.ops), from 1 */
  int off, single, loud;   /* the kinds of values whose operators the program answers, whether an Array has a singleton class, and fx_re_loud */
  uint32_t free_stub[2 * JS + 1];
  const uint8_t *enter, *enter_piece, *out, *stub, *event, *leave, *callb, *save, *polls, *grow, *roots, *often;   /* the routines (jm_routines) */
  const uint8_t *frame[4][2][2], *ready[4][2], *close[4][2];   /* and those of a frame, by JF_* and whether it has registers of $~ (jf_routines) */
  uint32_t opens;     /* the code that makes room for one (JOpen) */
  uint32_t names[256];   /* the sites, by the name that they count on (js_key) */
  uint32_t sw;           /* the last JSwitch */
  FxClass **roots_of;    /* the classes whose lookups sites have (js_root) */
  int nroots, roots_cap;
  size_t blocks, codes, stubs, entries, page;
  FILE *map;
} jm = { .on = 1 };

#define JD(type, off) ((type *)(jm.base + (off)))
#define JOFF(p) ((uint32_t)((const uint8_t *)(p) - jm.base))

static void *jd_alloc(size_t n) {
  n = (n + 7) & ~(size_t)7;
  if ((size_t)(jm.data_end - jm.data) < n) { fprintf(stderr, "fluxpinel: no room for the data of compiled code\n"); abort(); }
  void *p = jm.data;
  jm.data += n;
  return p;
}

/* ---- the state of a compile ---- */

static struct {
  const FxCode *k;
  FxJit *j;
  FxFrame *f;           /* the frame that runs now, with its values */
  sp_RbVal *temps;
  JRegs *regs;          /* and its registers */
  int late;             /* the piece is not made now (J_LATE) */
  JCtx c, c0;           /* the state, and the one that the compile started with */
  uint8_t h[JS];        /* a type that a value had at the start of the compile, or that it will likely have */
  uint8_t gs[16], xs[16];   /* the slot of each register, plus 1 */
  uint32_t pin, xpin;   /* the registers of the instruction */
  int rr, xr;
  int spare;   /* the first of the temporaries that the call of an operator takes, or -1 */
  int asks;    /* the value of the call is the condition of the jump that is compiled */
  int pc, chain, first, wait;   /* first: the values of the frame are those of this instruction; wait: a type is not known */
  uint8_t *cold;
  int away;             /* mc is among the rare paths, where a stub follows the code */
  uint8_t *exit;        /* the stub of the guards of the instruction */
  int exit_chain;
  uint8_t *again;       /* and that of its switches (j_site) */
} J;

/* The pages of the code can be written or run, never both. The windows that are open have no page in common. */
static struct { uint8_t *lo, *hi; } jw_open[8];
static int jw_n;
static int jw_has(int i, const uint8_t *p) { return p >= jw_open[i].lo && p < jw_open[i].hi; }
static void jw_drop(int i) { jw_open[i] = jw_open[--jw_n]; }
static void jw_run(int i) {
  if (!mprotect(jw_open[i].lo, (size_t)(jw_open[i].hi - jw_open[i].lo), PROT_READ | PROT_EXEC)) return;
  perror("fluxpinel: mprotect");
  abort();
}
static void jw(uint8_t *p, size_t len) {
  const uintptr_t in = jm.page - 1;
  uint8_t *lo = (uint8_t *)((uintptr_t)p & ~in), *hi = (uint8_t *)(((uintptr_t)p + len + in) & ~in);
  for (int i = 0; i < jw_n; i++) if (lo >= jw_open[i].lo && hi <= jw_open[i].hi) return;
  if (mprotect(lo, (size_t)(hi - lo), PROT_READ | PROT_WRITE)) {
    /* a process can have only so many mappings, and each window takes two more: all the code in one takes none */
    lo = jm.code;
    hi = jm.code + JM_CODE;
    if (mprotect(lo, (size_t)(hi - lo), PROT_READ | PROT_WRITE)) { perror("fluxpinel: mprotect"); abort(); }
  }
  for (int i = 0; i < jw_n;) {   /* (one that it touches becomes a part of it) */
    if (lo > jw_open[i].hi || hi < jw_open[i].lo) { i++; continue; }
    if (jw_open[i].lo < lo) lo = jw_open[i].lo;
    if (jw_open[i].hi > hi) hi = jw_open[i].hi;
    jw_drop(i);
    i = 0;
  }
  if (jw_n == 8) {   /* (one where no code is written now closes) */
    int i = 0;
    while (jw_has(i, mc) || jw_has(i, J.cold) || jw_has(i, jm.cold)) i++;
    jw_run(i);
    jw_drop(i);
  }
  jw_open[jw_n].lo = lo;
  jw_open[jw_n++].hi = hi;
}
static void jw_close(void) {
  fx_jit_busy = 0;
  while (jw_n) {
    jw_n--;
    jw_run(jw_n);
  }
  m_sync();
}

#define OFF(t, f) ((int32_t)offsetof(t, f))
#define JHDR(f) (OFF(sp_gc_hdr, f) - (int32_t)sizeof(sp_gc_hdr))

/* The bits of a GC header that the write barrier and a store look at, in the word that has them. */
static uint32_t jh_old, jh_dirty, jh_frozen;
static uint32_t jh_lambda;   /* FxBlock.lambda in the word after depth */
static int32_t jh_off;
static void jh_init(void) {
  sp_gc_hdr h;
  uint32_t w[sizeof h / 4];
#define BITS(set, out) do { memset(&h, 0, sizeof h); set; memcpy(w, &h, sizeof h);                     \
    for (size_t i = 0; i < sizeof h / 4; i++) if (w[i]) { out = w[i]; jh_off = (int32_t)(i * 4) - (int32_t)sizeof h; } } while (0)
  BITS(h.old = 1, jh_old);
  BITS(h.dirty = 1, jh_dirty);
  BITS(h.frozen = 1, jh_frozen);
#undef BITS
  FxBlock b;
  memset(&b, 0, sizeof b);
  b.lambda = 1;
  memcpy(&jh_lambda, (const char *)&b + offsetof(FxBlock, depth) + 4, 4);
}

static int js(int op) {
  const int i = op >> 2;
  if ((op & 3) == 0) return i < J.j->nl ? i : -1;
  if ((op & 3) == 1) return i < J.j->nt ? J.j->nl + i : -1;
  return -1;
}
static int j_const(int op) { return (op & 3) == 2; }
static int j_base(int op) { return op & 3 ? M_TMP : M_LOC; }
static int32_t j_disp(int op) { return (op >> 2) * (int32_t)sizeof(sp_RbVal); }
static int j_op_of(int s) { return s < J.j->nl ? BC_LOCAL(s) : BC_TEMP(s - J.j->nl); }
static const sp_RbVal *j_slot(int op) {
  return op & 2 ? &J.k->consts[op >> 2] : op & 1 ? &J.temps[op >> 2] : &J.f->locals[op >> 2];
}

/* Whether x[i] of the Array v is the element (fx_plain_array). */
static int j_plain(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_ARRAY && v.v.p && !fx_arysub_of(v) && !jm.single &&
         !(jm.off & FX_FAST_ARY) && !fx_kernel_hooks.bsub_cls;
}
static int j_type(sp_RbVal v) {
  switch (v.tag) {
  case SP_TAG_INT: return J_INT;
  case SP_TAG_FLT: return J_FLT;
  case SP_TAG_BOOL: return J_BOOL;
  case SP_TAG_NIL: return J_NIL;
  case SP_TAG_SYM: return J_SYM;
  default: return j_plain(v) ? J_ARY : J_ANY;
  }
}

/* The value of op as the program has it now: only for the first instruction of a compile. */
static sp_RbVal j_now(int op) {
  const int s = js(op), r = s < 0 ? 0 : J.c0.r[s] & JR_REG;
  sp_RbVal v = *j_slot(op);
  if (!r) return v;
  v.tag = j_tag[J.c0.t[s]];
  if (J.c0.t[s] != J_ARY) v.cls_id = 0;
  if (r <= 16) v.v.i = (sp_int)J.regs->g[r - 1];
  else v.v.f = J.regs->x[r - 17];
  return v;
}

/* ---- registers ---- */

static void j_unmap(int s) {
  const int r = J.c.r[s] & JR_REG;
  if (r > 16) J.xs[r - 17] = 0;
  else if (r) J.gs[r - 1] = 0;
  J.c.r[s] = 0;
}
static void j_map(int s, int r, int flags) {
  if (r >= 16) J.xs[r - 16] = (uint8_t)(s + 1);
  else J.gs[r] = (uint8_t)(s + 1);
  J.c.r[s] = (uint8_t)(r + 1) | (uint8_t)flags;
}
static void j_spill(int s) {
  const int r = J.c.r[s], op = j_op_of(s), b = j_base(op);
  if (!(r & JR_DIRTY)) return;
  const int32_t d = j_disp(op);
  if (!(r & JR_HEAD)) m_sti(b, d, (uint64_t)j_tag[J.c.t[s]]);
  if ((r & JR_REG) > 16) m_fst(b, d + 8, (r & JR_REG) - 17);
  else m_st(b, d + 8, (r & JR_REG) - 1);
  J.c.r[s] = r & JR_REG;
}
static void j_flush(void) { for (int s = 0; s < J.j->nl + J.j->nt; s++) j_spill(s); }
static void j_drop(void) {
  memset(J.c.r, 0, sizeof J.c.r);
  memset(J.gs, 0, sizeof J.gs);
  memset(J.xs, 0, sizeof J.xs);
}

/* A free register for the rest of the instruction. */
static int j_alloc(void) {
  for (int r = 0; r < 16; r++)
    if ((M_GPOOL >> r & 1) && !J.gs[r] && !(J.pin >> r & 1)) { J.pin |= 1u << r; return r; }
  for (;;) {
    const int r = J.rr = (J.rr + 1) & 15;
    if (!(M_GPOOL >> r & 1) || (J.pin >> r & 1)) continue;
    j_spill(J.gs[r] - 1);
    j_unmap(J.gs[r] - 1);
    J.exit = J.again = NULL;   /* (its record names the register) */
    J.pin |= 1u << r;
    return r;
  }
}
static int j_xalloc(void) {
  for (int r = 0; r < 16; r++)
    if ((M_XPOOL >> r & 1) && !J.xs[r] && !(J.xpin >> r & 1)) { J.xpin |= 1u << r; return r; }
  for (;;) {
    const int r = J.xr = (J.xr + 1) & 15;
    if (!(M_XPOOL >> r & 1) || (J.xpin >> r & 1)) continue;
    j_spill(J.xs[r] - 1);
    j_unmap(J.xs[r] - 1);
    J.exit = J.again = NULL;
    J.xpin |= 1u << r;
    return r;
  }
}

/* The register with the 64 bits of op, whose type is known and is no Float. */
static int j_g(int op) {
  if (j_const(op)) {
    const int r = j_alloc();
    m_imm(r, (uint64_t)J.k->consts[op >> 2].v.i);
    return r;
  }
  const int s = js(op);
  if (s >= 0 && (J.c.r[s] & JR_REG)) {
    const int r = (J.c.r[s] & JR_REG) - 1;
    J.pin |= 1u << r;
    return r;
  }
  const int r = j_alloc();
  m_ld(r, j_base(op), j_disp(op) + 8);
  if (s >= 0) j_map(s, r, 0);
  return r;
}
/* The same for a Float. */
static int j_x(int op) {
  if (j_const(op)) {
    const int x = j_xalloc();
    m_flda(x, &J.k->consts[op >> 2].v.f);
    return x;
  }
  const int s = js(op);
  if (s >= 0 && (J.c.r[s] & JR_REG)) {
    const int x = (J.c.r[s] & JR_REG) - 17;
    J.xpin |= 1u << x;
    return x;
  }
  const int x = j_xalloc();
  m_fld(x, j_base(op), j_disp(op) + 8);
  if (s >= 0) j_map(s, x + 16, 0);
  return x;
}

/* op gets the value of type t in the register r, a general one or 16 + one for Floats, which nothing else has. */
static void j_def(int op, int t, int r) {
  const int s = js(op);
  if (s < 0) {
    m_sti(j_base(op), j_disp(op), (uint64_t)j_tag[t]);
    if (r >= 16) m_fst(j_base(op), j_disp(op) + 8, r - 16);
    else m_st(j_base(op), j_disp(op) + 8, r);
    return;
  }
  const int head = J.c.t[s] == t && (!(J.c.r[s] & JR_DIRTY) || (J.c.r[s] & JR_HEAD));
  if (J.c.r[s]) j_unmap(s);
  J.c.t[s] = (uint8_t)t;
  J.h[s] = 0;
  j_map(s, r, JR_DIRTY | (head ? JR_HEAD : 0));
  if (J.c.esc && !(op & 3)) j_spill(s);
}
/* The slot of op has a value of type t now. */
static void j_stored(int op, int t, int hint) {
  const int s = js(op);
  if (s < 0) return;
  j_unmap(s);
  J.c.t[s] = (uint8_t)t;
  J.h[s] = (uint8_t)hint;
}

/* ---- stubs and pieces ---- */

static int jns(void) { return J.j->nl + J.j->nt; }

static void j_dead(int pc) {
  const uint32_t live = J.j->pc[pc].live;
  for (int i = 0; i < J.j->nt; i++)
    if (i < 32 && !(live >> i & 1)) {
      const int s = J.j->nl + i;
      j_unmap(s);
      J.c.t[s] = J_ANY;
      J.h[s] = 0;
    }
}

/* Writes the stub of the instruction pc for the state now at J.cold, and answers its code. site: its only jump, or NULL. */
static uint8_t *j_stub(int pc, int chain, uint8_t *site) {
  const int ns = jns();
  const size_t n = sizeof(JStub) + 2 * (size_t)ns;
  JStub *s;
  if (jm.free_stub[ns]) {
    s = JD(JStub, jm.free_stub[ns]);
    memcpy(&jm.free_stub[ns], s, 4);
  } else {
    s = jd_alloc(n);   /* (j_room has looked) */
  }
  uint8_t *hot = mc, *at = mc = J.cold;
  s->k = J.k;
  s->site = site ? JOFF(site) : 0;
  s->at = JOFF(at);
  s->self_cls = J.c.self_cls;
  s->pc = (uint16_t)pc;
  s->chain = (uint8_t)chain;
  s->esc = J.c.esc;
  s->ups = J.c.ups;
  memcpy(s->tr, J.c.t, (size_t)ns);
  memcpy(s->tr + ns, J.c.r, (size_t)ns);
  m_imm(M_S0, JOFF(s));
  m_patch(m_jmp(), jm.stub);
  J.cold = mc;
  mc = hot;
  jm.stubs++;
  return at;
}

/* The jump at to a compile of the instruction for the state now: with other types, or for any. */
static void j_else(uint8_t *at, int chain) {
  if (!J.exit || J.exit_chain != chain) {
    J.exit = j_stub(J.pc, chain, NULL);
    J.exit_chain = chain;
  }
  m_patch(at, J.exit);
}
static void j_not(int cc) { j_else(m_jcc(cc), J.chain == JC_LAST ? JC_ANY : J.chain + 1); }
static void j_any(int cc) { j_else(m_jcc(cc), JC_ANY); }

/* The best of the pieces at pc for the state now, or NULL when a new one is better. n: the pieces that there are. */
static const JBlk *j_pick(int pc, int chain, int *n) {
  const int ns = jns();
  const JBlk *best = NULL;
  int score = -1, same = 0, lost_best = 0;
  *n = 0;
  for (uint32_t o = J.j->pc[pc].blk; o; o = JD(JBlk, o)->next) {
    const JBlk *b = JD(JBlk, o);
    if (b->chain != chain || b->esc != J.c.esc) continue;
    ++*n;
    if ((b->self_cls && b->self_cls != J.c.self_cls) || (b->ups & ~J.c.ups)) continue;
    int sc = b->self_cls == J.c.self_cls && b->ups == J.c.ups ? 1 : 0, exact = sc, lost = 0;
    for (int s = 0; s < ns; s++) {
      const int t = b->tr[s];
      if (t == J.c.t[s]) sc += 2;
      else if (t == J_ANY) exact = 0;
      else { sc = -1; break; }
      if ((J.c.r[s] & JR_DIRTY) && !(b->tr[ns + s] & JR_REG)) lost++;
    }
    if (sc < 0) continue;
    if (exact) same++;
    if (exact) sc += 1000 - lost;
    if (sc > score) { score = sc; best = b; lost_best = lost; }
  }
  if (best && score < 900 && *n < JV_MAX) return NULL;
  if (best && lost_best && same < 2 && *n < JV_MAX) return NULL;
  return best;
}

/* Brings the registers and the slots to where the piece b wants them. */
static void j_convert(const JBlk *b) {
  const int ns = jns();
  const uint8_t *to = b->tr + ns;
  int moves = 0;
  for (int s = 0; s < ns; s++) {
    const int r = J.c.r[s] & JR_REG, w = to[s] & JR_REG;
    if ((J.c.r[s] & JR_DIRTY) && (!(to[s] & JR_DIRTY) || ((to[s] & JR_HEAD) && !(J.c.r[s] & JR_HEAD)))) j_spill(s);
    if (!w && r) j_unmap(s);
    if (w && r && w != r) moves++;
  }
  while (moves) {
    int done = 0;
    for (int s = 0; s < ns; s++) {
      const int r = J.c.r[s] & JR_REG, w = to[s] & JR_REG;
      if (!w || !r || w == r) continue;
      if (w > 16 ? J.xs[w - 17] : J.gs[w - 1]) continue;   /* (another value is there still) */
      const int flags = J.c.r[s] & ~JR_REG;
      if (w > 16) m_fmov(w - 17, r - 17);
      else m_mov(w - 1, r - 1);
      j_unmap(s);
      j_map(s, w - 1, flags);
      moves--;
      done = 1;
    }
    if (done) continue;
    /* a ring: one value goes to its slot and comes back below */
    for (int s = 0; s < ns; s++) {
      const int r = J.c.r[s] & JR_REG, w = to[s] & JR_REG;
      if (!w || !r || w == r) continue;
      j_spill(s);
      j_unmap(s);
      moves--;
      break;
    }
  }
  for (int s = 0; s < ns; s++) {
    const int w = to[s] & JR_REG;
    if (!w || (J.c.r[s] & JR_REG)) continue;
    const int op = j_op_of(s);
    if (w > 16) m_fld(w - 17, j_base(op), j_disp(op) + 8);
    else m_ld(w - 1, j_base(op), j_disp(op) + 8);
    j_map(s, w - 1, 0);
  }
}

/* Forgets all that the state knows. */
static void j_forget(void) {
  j_flush();
  j_drop();
  memset(J.c.t, 0, sizeof J.c.t);
  J.c.self_cls = 0;
  J.c.ups = 0;
}

/* Goes on at pc with the state now: ends the code at mc. */
static void j_goto(int pc) {
  int n;
  j_dead(pc);
  const JBlk *b = j_pick(pc, 0, &n);
  if (!b && n >= JV_MAX) {
    j_forget();
    b = j_pick(pc, 0, &n);
  }
  if (b) j_convert(b);
  uint8_t *at = m_jmp();
  if (J.away) J.cold = mc;
  m_patch(at, b ? jm.base + b->code : j_stub(pc, 0, at));
  if (J.away) mc = J.cold;
}

typedef struct { JCtx c; uint8_t h[JS], gs[16], xs[16]; uint8_t *mc; } JSave;
static void j_push(JSave *v) {
  v->c = J.c;
  memcpy(v->h, J.h, sizeof J.h);
  memcpy(v->gs, J.gs, sizeof J.gs);
  memcpy(v->xs, J.xs, sizeof J.xs);
  v->mc = mc;
}
static void j_pop(const JSave *v) {
  J.c = v->c;
  memcpy(J.h, v->h, sizeof J.h);
  memcpy(J.gs, v->gs, sizeof J.gs);
  memcpy(J.xs, v->xs, sizeof J.xs);
}
/* Code for a rare path, between j_away and j_back. Its code ends with a jump. */
static void j_away(JSave *v) { j_push(v); mc = J.cold; J.away = 1; }
static void j_back(const JSave *v) { J.cold = mc; J.away = 0; mc = v->mc; j_pop(v); }

/* Goes on at pc when cc holds. */
static void j_goto_if(int cc, int pc) {
  JSave v;
  int n;
  uint8_t *at = m_jcc(cc);
  j_push(&v);
  j_dead(pc);
  const JBlk *b = j_pick(pc, 0, &n);
  if (!b && n < JV_MAX) {
    m_patch(at, j_stub(pc, 0, at));
    j_pop(&v);
    return;
  }
  mc = J.cold;
  if (!b) {
    j_forget();
    b = j_pick(pc, 0, &n);
  }
  if (b) j_convert(b);
  if (b && mc == J.cold && m_reach(at, jm.base + b->code)) {   /* nothing to bring */
    m_patch(at, jm.base + b->code);
  } else {
    m_patch(at, J.cold);
    uint8_t *to = m_jmp();
    J.cold = mc;
    m_patch(to, b ? jm.base + b->code : j_stub(pc, 0, to));
  }
  mc = v.mc;
  j_pop(&v);
}

/* The same for both sides of a rare path. */
static void j_goto_both(int cc, int yes, int no) {
  JSave v;
  uint8_t *a = m_jcc(cc), *b = m_jmp();
  J.cold = mc;
  j_push(&v);
  j_dead(yes);
  m_patch(a, j_stub(yes, 0, a));
  j_pop(&v);
  j_dead(no);
  m_patch(b, j_stub(no, 0, b));
  mc = J.cold;
}

/* Goes on at yes when cc holds and at no when not: answers the instruction whose code follows, or -1. taken: whether
   it holds now, or -1. */
static int j_branch(int cc, int yes, int no, int taken) {
  if (yes < J.pc) {   /* the end of a loop */
    j_goto_if(cc, yes);
    j_goto(no);
    return -1;
  }
  if (taken > 0) {
    const int t = yes;
    yes = no;
    no = t;
    cc = M_CC_NOT(cc);
  }
  j_goto_if(cc, yes);
  return no;
}

/* ---- calls into C ---- */

/* The state that every run of program code can change. A jump out of the statement is under way (L.ctl), or an
   operator has a new method: answers 1 for a jump, 2 when the interpreter takes over, 0 for neither. */
static void fx_jit_look(void);
static int fx_jit_event(unsigned gen) {
  if (L.ctl != FX_CTL_NONE) return 1;
  if (!L.ops) fx_jit_look();
  return L.ops == gen ? 0 : 2;
}

/* The rest of a body in the interpreter, from the instruction pc, or after it with its value v. */
static sp_RbVal fx_jit_leave(FxFrame *f, const FxCode *k, sp_RbVal *temps, int pc) { return fx_bc_run(f, k, temps, pc); }
#define J_ASKS 0x10000   /* with the number of a jump: v is a value, and its truth tells */
static sp_RbVal fx_jit_finish(FxFrame *f, const FxCode *k, sp_RbVal *temps, int pc, sp_RbVal v) {
  const FxInsn *in = &k->in[pc & (J_ASKS - 1)];
  if (pc & J_ASKS) {
    pc &= J_ASKS - 1;
    return fx_bc_run(f, k, temps, sp_poly_truthy(v) == in->x ? in->j : pc + 1);
  }
  switch (in->op) {
  case BC_JT: case BC_JF: case BC_JLT: case BC_JLE: case BC_JGT: case BC_JGE: case BC_JEQ: case BC_JNE: case BC_WHEN:
    return fx_bc_run(f, k, temps, v.tag ? in->j : pc + 1);   /* (what the helper of the jump answered) */
  case BC_IVSET: case BC_SETUP: case BC_ASET: case BC_LOOP: case BC_SPREAD: case BC_UNPACK: case BC_HADD: break;
  default:
    if (in->a & 1) temps[in->a >> 2] = v;
    else { fx_frame_wb(f); f->locals[in->a >> 2] = v; }
  }
  return fx_bc_run(f, k, temps, pc + 1);
}

#define J_CTL_OK 1   /* the call can neither run program code nor raise */
#define J_NO_ENV 2   /* no Proc can take the locals of the frame in it */
#define J_LOCALS 4   /* it can set the locals of the frame: a block, or the walker */

/* The look at the state after a call. The value is in M_S0 and M_S2, and stays there. */
static void j_state(void) {
  JSave v;
  m_cmpai(&L.ops, (int32_t)jm.gen);   /* (L.ctl, the upper half, is 0) */
  uint8_t *at = m_jcc(CC_NE), *back = mc;
  j_away(&v);
  m_patch(at, mc);
  m_imm(M_S1, (uint64_t)(J.pc | (J.asks ? J_ASKS : 0)));
  m_calls(jm.base + J.j->event);
  m_patch(m_jmp(), back);
  j_back(&v);
}

/* The write barrier of the locals on the heap, after a store of a value that can be on the heap. */
static void j_env_wb(void) {
  if (!sp_gc_minor_on) return;
  m_ld32(M_S1, M_LOC, jh_off - OFF(FxEnv, slots));
  m_alui(M_AND, M_S1, jh_old | jh_dirty);
  m_alui(M_CMP, M_S1, jh_old);
  uint8_t *at = m_jcc(CC_NE);
  m_lea(M_FAR, M_LOC, -OFF(FxEnv, slots));
  m_calls(jm.save);
  m_patch(at, mc);
}

/* The value at from + fd goes to b + d. Uses M_FAR. In two halves, as most values are written: one load of 16 bytes
   after two stores waits until the cache has both. */
static void j_copy(int b, int32_t d, int from, int32_t fd) {
  m_copy(b, d, from, fd);
}

/* The constant v, a value that no collection moves or frees, goes to op. */
static void j_env_wb(void);
static void j_value(int op, sp_RbVal v) {
  uint64_t w[2];
  memcpy(w, &v, sizeof w);
  m_sti(j_base(op), j_disp(op), w[0]);
  m_sti(j_base(op), j_disp(op) + 8, w[1]);
  if (J.c.esc && !(op & 3) && (v.tag == SP_TAG_OBJ || v.tag == SP_TAG_BIGINT)) j_env_wb();
  j_stored(op, j_type(v) == J_ARY ? J_ANY : j_type(v), 0);
}

/* The value of a call goes to op. */
static void j_put_value(int op) {
  m_st2(j_base(op), j_disp(op), M_S0, M_S2);
  if (J.c.esc && !(op & 3)) j_env_wb();
  j_stored(op, J_ANY, 0);
}

static int jh_truth(sp_RbVal v) { return sp_poly_truthy(v); }
/* A Proc has the locals after a call: the frame goes on with them on the heap. dst: where the value of the call
   goes, -1 for none, or -2 for the outcome of a jump. */
static void j_escaped(int dst, int yes) {
  JSave v;
  m_cmpmi(M_F, OFF(FxFrame, env), 0);
  uint8_t *at = m_jcc(CC_NE);
  j_away(&v);
  m_patch(at, mc);
  m_ld(M_LOC, M_F, OFF(FxFrame, locals));
  J.c.esc = 1;
  memset(J.c.t, 0, (size_t)J.j->nl);
  memset(J.h, 0, (size_t)J.j->nl);
  if (J.asks) {
    const FxInsn *in = &J.k->in[J.pc];
    m_mov(m_arg[1], M_S2);
    m_mov(m_arg[0], M_S0);
    m_call(jh_truth);
    m_test32(M_S0, M_S0);
    j_goto_both(in->x ? CC_NE : CC_EQ, in->j, J.pc + 1);
  } else if (dst == -2) {
    m_test32(M_S0, M_S0);
    j_goto_both(CC_NE, yes, J.pc + 1);
  } else {
    if (dst >= 0) j_put_value(dst);
    j_goto(J.pc + 1);
  }
  j_back(&v);
}

/* Everything a call can read is in its slot, and no register has a value. The receiver and the arguments of a call of
   the program belong to who takes it: C code can write other values there. */
static void j_settle(void) {
  const FxInsn *in = &J.k->in[J.pc];
  j_flush();
  j_drop();
  J.exit = J.again = NULL;   /* (its record names registers, which a C function writes) */
  const int from = in->op == BC_CALL || in->op == BC_CALLB || in->op == BC_YIELD || in->op == BC_SUPER || in->op == BC_CALLV ? in->b : J.spare;
  if (from >= 0) for (int s = J.j->nl + from; s < J.j->nl + J.j->nt; s++) J.c.t[s] = J_ANY, J.h[s] = 0;
}
/* What a call that ran program code can have changed. */
static void j_unsure(int flags) {
  if (!J.c.esc && !(flags & J_LOCALS)) return;
  for (int s = 0; s < J.j->nl; s++) J.c.t[s] = J_ANY, J.h[s] = 0;
}

/* Calls fn(f, in, temps, x), with the values in their slots. */
static void j_c(const void *fn, const FxInsn *in, const void *x) {
  j_settle();
  m_mov(m_arg[0], M_F);
  m_imm(m_arg[1], (uintptr_t)in);
  m_mov(m_arg[2], M_TMP);
  if (x) m_imm(m_arg[3], (uintptr_t)x);
  m_call(fn);
}
/* The same for an instruction with a value for dst (or -1): answers the next instruction. */
static int j_helper(const void *fn, const FxInsn *in, const void *x, int dst, int flags) {
  j_c(fn, in, x);
  if (!(flags & J_CTL_OK)) {
    j_state();
    if (!J.c.esc && !(flags & J_NO_ENV)) j_escaped(dst, 0);
    j_unsure(flags);
  }
  if (dst >= 0) j_put_value(dst);
  return J.pc + 1;
}
/* A helper that answers whether the instruction jumps. */
static int j_helper_jump(const void *fn, const FxInsn *in, const void *x) {
  j_c(fn, in, x);
  j_state();
  if (!J.c.esc) j_escaped(-2, in->j);
  j_unsure(0);
  m_test32(M_S0, M_S0);
  return j_branch(CC_NE, in->j, J.pc + 1, -1);
}


static int j_call_op(const FxInsn *in, int at, int to);
static int j_is_call(const FxInsn *in);
static int j_same(const FxInsn *in, int lt, int op);
static int ji_truth(const FxInsn *in, int want);

#define JH_R(x) (*((x) & 2 ? &k->consts[(x) >> 2] : (x) & 1 ? &temps[(x) >> 2] : &f->locals[(x) >> 2]))
/* A Hash that is no instance of a subclass, whose [] and []= are the builtin ones. */
static inline int jh_hash(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_POLY_HASH && v.v.p && !fx_fast_dirty && fx_fast_obj(v, FX_FAST_HASH) &&
         !fx_builtin_sub(v);
}
static sp_RbVal jh_aref(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const FxCode *k) {
  const sp_RbVal l = JH_R(in->b), r = JH_R(in->c);
  if (jh_hash(l)) {
    f->at = in->n;   /* (a default Proc, or hash and eql? of the program, can run) */
    return fx_hash_at((sp_PolyPolyHash *)l.v.p, r);
  }
  if (r.tag == SP_TAG_INT && fx_plain_array(l)) return sp_PolyArray_get((sp_PolyArray *)l.v.p, r.v.i);
  return fx_bc_slow_op(f, in, l, r);
}
static sp_RbVal jh_binary(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const FxCode *k) {
  const sp_RbVal l = JH_R(in->b), r = JH_R(in->c);
  sp_RbVal v;
  if (fx_num_op(FX_OP_ADD + (in->op - BC_ADD), l, r, &v)) return v;
  return fx_bc_slow_op(f, in, l, r);
}
static int jh_compare(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const FxCode *k) {
  const sp_RbVal l = JH_R(in->b), r = JH_R(in->c);
  int yes;
  if (!fx_bc_cmp(FX_OP_LT + (in->op - BC_JLT), l, r, &yes)) {
    const sp_RbVal v = fx_bc_slow_op(f, in, l, r);
    if (L.ctl != FX_CTL_NONE) return 0;
    yes = sp_poly_truthy(v);
  }
  return yes == in->x;
}
static int jh_when(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const FxCode *k) {
  f->at = in->n;
  const int hit = fx_when_hit(JH_R(in->b), &JH_R(in->a));
  return L.ctl == FX_CTL_NONE && hit;
}
static void jh_aset(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const FxCode *k) {
  const sp_RbVal r = JH_R(in->a), i = JH_R(in->b), x = JH_R(in->c);
  if (i.tag == SP_TAG_INT && fx_plain_array(r)) {
    sp_PolyArray *a = (sp_PolyArray *)r.v.p;
    if (i.v.i >= 0 && i.v.i < a->len && !a->frozen && !sp_gc_is_frozen(a)) { sp_PolyArray_set(a, i.v.i, x); return; }
  }
  if (jh_hash(r) && !sp_gc_is_frozen(r.v.p)) {
    f->at = in->n;
    sp_PolyPolyHash_set((sp_PolyPolyHash *)r.v.p, i, x);
    return;
  }
  fx_bc_slow_aset(f, in, r, i, x);
}
static sp_RbVal jh_getup(FxFrame *f, const FxInsn *in) { return *fx_local(f, in->n, in->name, in->x); }
static void jh_setup(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const FxCode *k) {
  const sp_RbVal v = JH_R(in->b);
  *fx_local(f, in->n, in->name, in->x) = v;   /* (with the write barrier) */
}
static sp_RbVal jh_ivget(FxFrame *f, const FxInsn *in) { return fx_ivar_get_c(f->self, fx_sym(in->name), &fx_side(in->n)->ivar); }
static void jh_ivset(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const FxCode *k) {
  f->at = in->n;
  fx_ivar_set_c(f->self, fx_sym(in->name), JH_R(in->b), &fx_side(in->n)->ivar);
}
static sp_RbVal jh_defiv(FxFrame *f, const FxInsn *in) { return fx_bc_defiv(f, in); }
static void jh_loop(FxFrame *f, const FxInsn *in) {
  f->at = in->n;   /* (an exception from another thread comes here) */
  fx_poll();
}
/* The kept value of the constant n or of the path A::B, or NULL when it, or a part of the path, is not kept for the scopes
   of the frame. (The constant keeps it for the time of the two counts.) */
static const sp_RbVal *jh_const_kept(const FxFrame *f, const pm_node_t *n) {
  const FxConstSeen *s = fx_const_slot(n);
  if (PM_NODE_TYPE_P(n, PM_CONSTANT_READ_NODE)) return fx_const_hit(s, n, f->nest, f->cref) ? &s->v : NULL;
  if (!PM_NODE_TYPE_P(n, PM_CONSTANT_PATH_NODE)) return NULL;
  const pm_node_t *up = ((const pm_constant_path_node_t *)n)->parent;
  const sp_RbVal *in = up ? jh_const_kept(f, up) : NULL;
  if (up && !in) return NULL;
  return fx_const_hit(s, n, NULL, up ? fx_class_value(*in) : L.object) ? &s->v : NULL;
}
static sp_RbVal jh_constant(FxFrame *f, const FxInsn *in, sp_RbVal *temps, JSite *site) {
  (void)temps;
  f->at = in->n;
  const sp_RbVal v = in->op == BC_CPATH ? fx_const_read_path(f, in->n) : fx_const_read_name(f, in->n);
  const sp_RbVal *kept = L.ctl == FX_CTL_NONE ? jh_const_kept(f, in->n) : NULL;
  if (kept) {
    site->k.gens = (uint64_t)fx_lookup_gen << 32 | fx_consts_gen;
    site->k.nest = f->nest;
    site->k.cref = f->cref;
    site->k.v = *kept;
  }
  return v;
}
static sp_RbVal jh_array(FxFrame *f, const FxInsn *in, sp_RbVal *temps) { (void)f; return fx_bc_array(in->x, &temps[in->b]); }
static void jh_spread(FxFrame *f, const FxInsn *in, sp_RbVal *temps) {
  f->at = in->n;
  fx_bc_spread(temps[in->a >> 2], temps[in->b >> 2], in->x);
}
static void jh_unpack(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const FxCode *k) {
  f->at = in->n;
  fx_bc_unpack(JH_R(in->b), in->x, &temps[in->a >> 2]);
}
static sp_RbVal jh_regexp(FxFrame *f, const FxInsn *in) { return fx_re_literal(f, in->n); }
static sp_RbVal jh_eval(FxFrame *f, const FxInsn *in) {
  f->at = in->n;
  return fx_eval(f, in->n);
}
/* fx_rescue for a begin whose statements have the machine code at `at`: with what fx_run_part does on its way there.
   (A retry starts over in the usual way.) */
static SP_NOINLINE sp_RbVal jh_rescue(FxFrame *f, const pm_begin_node_t *b, const FxCode *k, uint32_t at) {
  SP_GC_SAVE();
  const int depth = fx_fs()->depth;
  sp_RbVal buf[k->ntemps + 1], *t = &buf[1];
  sp_gc_frame_hdr *hdr = (sp_gc_frame_hdr *)((char *)t - sizeof(sp_gc_frame_hdr));
  hdr->nv = k->ntemps;
  hdr->np = 0;
  for (int i = 0; i < k->ntemps; i++) t[i] = sp_box_nil();
  SP_GC_ROOT_FRAME(*hdr);
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    const sp_RbVal v = ((sp_RbVal (*)(FxFrame *, sp_RbVal *, const void *))jm.enter)(f, t, jm.base + at);
    sp_exc_top--;
    return L.ctl == FX_CTL_NONE && b->else_clause ? fx_eval(f, (const pm_node_t *)b->else_clause) : v;
  }
  FX_TRY_LANDED(depth);
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  const FxCaught c = fx_caught();
  int again = 0;
  const sp_RbVal v = fx_rescue_run(f, b->rescue_clause, c, &again);
  return again ? fx_rescue(f, b) : v;
}

static sp_RbVal jh_begin(FxFrame *f, const FxInsn *in) {
  const pm_begin_node_t *b = (const pm_begin_node_t *)in->n;
  f->at = in->n;
  if (b->rescue_clause && !b->ensure_clause && b->statements && !(fx_tp_on || L.nusing || fx_fill)) {
    const FxCode *k = fx_side((const pm_node_t *)b->statements)->bc.code;
    if (k && k->jit && k->names == f->names && L.ops && k->jit->gen == jm.gen) {
      const uint32_t at = k->jit->entry[f->heap || f->env];
      if (at) return jh_rescue(f, b, k, at);
    }
  }
  return fx_begin(f, b);
}
static sp_RbVal jh_cvar(FxFrame *f, const FxInsn *in) {
  f->at = in->n;
  return fx_cvar_get(fx_cvar_base(f), fx_sym(((const pm_class_variable_read_node_t *)in->n)->name));
}
static sp_RbVal jh_hash_lit(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const FxCode *k) {
  f->at = in->n;
  return fx_bc_hash(in, k, &temps[in->b]);
}
static void jh_hash_add(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const FxCode *k) {
  f->at = in->n;
  fx_bc_hash_add(temps[in->a >> 2], in, JH_R(in->b), JH_R(in->c));
}
static sp_RbVal jh_to_s(FxFrame *f, const FxInsn *in, sp_RbVal *temps) {
  f->at = in->n;
  sp_RbVal v = temps[in->a >> 2];
  if (!in->x) {
    fx_bc_to_s(&v);
    return v;
  }
  fx_bc_spread_now(in, &temps[in->a >> 2]);
  return temps[in->a >> 2];
}
static sp_RbVal jh_strcat(FxFrame *f, const FxInsn *in, sp_RbVal *temps) {
  f->at = in->n;
  return fx_bc_strcat(in->n, &temps[in->b]);
}
static sp_RbVal jh_call_gather(FxFrame *f, const FxInsn *in, sp_RbVal *temps) { return fx_bc_call_gather(f, in, &temps[in->b]); }
static sp_RbVal jh_call(FxFrame *f, const FxInsn *in, sp_RbVal *temps) {
  return fx_bc_call(f, in->n, in->x, &temps[in->b]); }
static sp_RbVal jh_call_block(FxFrame *f, const FxInsn *in, sp_RbVal *temps) {
  return fx_bc_call_block(f, (const pm_call_node_t *)in->n, in->x, &temps[in->b]);
}
/* h.fetch(k) { }, for a Hash with the fetch of the class. */
static sp_RbVal jh_fetch(FxFrame *f, const FxInsn *in, sp_RbVal *temps) {
  sp_RbVal *s = &temps[in->b], v;
  f->at = in->n;
  L.kwhash = NULL;
  const sp_int i = fx_hash_slot((const sp_PolyPolyHash *)s[0].v.p, s[1]);
  if (i >= 0) return ((const sp_PolyPolyHash *)s[0].v.p)->vals[i];
  if (i == SP_PPH_ASK) return jh_call_block(f, in, temps);
  FxBlock lit;
  sp_RbVal holder = sp_box_nil();
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(holder);
  const uint64_t outer = f->call;
  const FxBlock *blk = fx_make_block(f, ((const pm_call_node_t *)in->n)->block, &lit, &holder);
  fx_flagged_kw = NULL;
  {
    int d __attribute__((cleanup(fx_bt_builtin_exit))) = fx_bt_builtin_enter("Hash", "fetch", 0);
    v = fx_y1(blk, s[1]);
  }
  return fx_catch_break(f, outer, &lit, v);
}
static sp_RbVal jh_super(FxFrame *f, const FxInsn *in, sp_RbVal *temps);
static sp_RbVal jh_yield(FxFrame *f, const FxInsn *in, sp_RbVal *temps) {
  f->at = in->n;
  return fx_bc_yield(f, in->n, in->x, &temps[in->b]);
}

/* ---- types ---- */

/* The type of op as far as the code can count on it. A type that is likely gets a test here, once. J.wait is set
   when the value comes from the instructions before in the same piece: a new piece starts then. */
static int j_type_of(int op) {
  if (j_const(op)) return j_type(J.k->consts[op >> 2]);
  const int s = js(op);
  if (s >= 0 && J.c.t[s] != J_ANY) return J.c.t[s];
  int h = s >= 0 ? J.h[s] : J_ANY;
  if (J.chain == JC_ANY) return J_ANY;
  if (h == J_ANY && J.first) h = j_type(*j_slot(op));
  if (h == J_ANY) {
    if (!J.first) J.wait = 1;
    return J_ANY;
  }
  const int b = j_base(op);
  const int32_t d = j_disp(op);
  m_cmpm32i(b, d, j_tag[h]);
  j_not(CC_NE);
  int r = -1;
  if (h == J_ARY) {
    m_cmpm32i(b, d + 4, SP_BUILTIN_POLY_ARRAY);
    j_not(CC_NE);
    r = j_alloc();
    m_ld(r, b, d + 8);
    m_test(r, r);
    j_not(CC_EQ);
    m_imm(M_S0, (uintptr_t)fx_arysub_scan);
    m_alum(M_CMP, M_S0, r, JHDR(scan));
    j_not(CC_EQ);
  }
  if (s >= 0) {
    J.c.t[s] = (uint8_t)h;
    if (r >= 0) j_map(s, r, 0);
  }
  return h;
}

/* The value at b + d goes to op. now: the value there now, or NULL when it is not known: a number gets a test and
   a register. gone: it can be the mark of a removed instance variable. */
static void j_load(int b, int32_t d, int op, const sp_RbVal *now, int gone) {
  int t = J_ANY;
  if (now && J.chain != JC_ANY) t = j_type(*now);
  if (t == J_INT || t == J_FLT) {
    m_cmpm32i(b, d, j_tag[t]);
    j_not(CC_NE);
    if (t == J_INT) {
      const int r = j_alloc();
      m_ld(r, b, d + 8);
      j_def(op, t, r);
    } else {
      const int x = j_xalloc();
      m_fld(x, b, d + 8);
      j_def(op, t, x + 16);
    }
    return;
  }
  if (gone) {
    m_ld(M_S1, b, d);
    m_ld(M_S2, b, d + 8);
    m_imm(M_FAR, (uint64_t)FX_IVAR_GONE << 32 | SP_TAG_NIL);
    m_alu(M_CMP, M_S1, M_FAR);
    uint8_t *at = m_jcc(CC_NE);
    m_imm(M_S1, SP_TAG_NIL);
    m_patch(at, mc);
    m_st(j_base(op), j_disp(op), M_S1);
    m_st(j_base(op), j_disp(op) + 8, M_S2);
  } else {
    j_copy(j_base(op), j_disp(op), b, d);
  }
  if (J.c.esc && !(op & 3)) j_env_wb();
  j_stored(op, J_ANY, t);
}

/* Writes the value of op to b + d. Uses M_FAR. */
static void j_store(int b, int32_t d, int op) {
  const int s = js(op), t = j_const(op) ? j_type(J.k->consts[op >> 2]) : s >= 0 ? J.c.t[s] : J_ANY;
  if (j_const(op)) {
    m_sti(b, d, (uint64_t)j_tag[t]);
    m_sti(b, d + 8, (uint64_t)J.k->consts[op >> 2].v.i);
  } else if (s >= 0 && (J.c.r[s] & JR_REG) && t != J_ARY) {
    m_sti(b, d, (uint64_t)j_tag[t]);
    if (t == J_FLT) m_fst(b, d + 8, j_x(op));
    else m_st(b, d + 8, j_g(op));
  } else {
    j_copy(b, d, j_base(op), j_disp(op));
  }
}
/* Whether the value of op can be on the heap. */
static int j_heap(int op) {
  const int s = js(op);
  return !j_const(op) && (s < 0 || J.c.t[s] == J_ANY || J.c.t[s] == J_ARY);
}

/* ---- instructions ---- */

/* Each function writes the code of one instruction and answers the one whose code follows, -1 when none does, or
   J_WAIT when the instruction has to start a piece of its own, to see the values that it gets. */
#define J_STOP (-1)
#define J_WAIT (-2)
#define J_LATE (-3)   /* not now: the interpreter goes on here, and the next run that comes compiles it */

static int j_generic(const FxInsn *in);

/* Whether op has the value of the last use of a temporary, in a register that the result can take. (The operands of an
   operator that becomes a call stay: its guards can start the instruction again.) */
static int j_last(int op) {
  const int i = op >> 2;
  return (op & 3) == 1 && i < J.j->nt && i < 32 && J.spare < 0 && !(J.j->pc[J.pc + 1].live >> i & 1);
}

static int ji_move(const FxInsn *in) {
  const int from = in->b, to = in->a;
  if (j_const(from)) {
    const sp_RbVal v = J.k->consts[from >> 2];
    if (v.tag == SP_TAG_INT) j_def(to, J_INT, j_g(from));
    else if (v.tag == SP_TAG_FLT) j_def(to, J_FLT, j_x(from) + 16);
    else {
      j_store(j_base(to), j_disp(to), from);
      j_stored(to, j_type(v), 0);
    }
    return J.pc + 1;
  }
  const int s = js(from), t = s >= 0 ? J.c.t[s] : J_ANY;
  if (t == J_INT || t == J_BOOL || t == J_SYM) {
    int r = j_g(from);
    if (j_last(from) && s >= 0) {
      j_unmap(s);
      J.c.t[s] = J_ANY;
    } else {
      const int n = j_alloc();
      m_mov(n, r);
      r = n;
    }
    j_def(to, t, r);
  } else if (t == J_FLT) {
    int x = j_x(from);
    if (j_last(from) && s >= 0) {
      j_unmap(s);
      J.c.t[s] = J_ANY;
    } else {
      const int n = j_xalloc();
      m_fmov(n, x);
      x = n;
    }
    j_def(to, t, x + 16);
  } else {
    const int h = s >= 0 ? J.h[s] : 0;
    j_copy(j_base(to), j_disp(to), j_base(from), j_disp(from));
    if (J.c.esc && !(to & 3)) j_env_wb();
    j_stored(to, t, h);
  }
  return J.pc + 1;
}

#define JF_HEAP (OFF(FxFrame, singleton_defs) + 4)   /* the 32 bits that begin with the byte that has heap */
/* M_S0 gets the frame that is in->x scopes up, when its names are the ones of the compile: answers it, or NULL. */
static FxFrame *j_scope(const FxInsn *in) {
  FxFrame *g = J.f;
  for (int d = in->x; d && g; d--) g = g->parent;
  if (J.chain == JC_ANY || !g || in->x > 8 || in->c >= g->names->size || g->names->ids[in->c] != in->name) return NULL;
  m_ld(M_S0, M_F, OFF(FxFrame, parent));
  for (int d = in->x - 1; d; d--) m_ld(M_S0, M_S0, OFF(FxFrame, parent));
  const uint8_t bit = (uint8_t)(1u << (in->x - 1));
  if (!(J.c.ups & bit)) {
    m_imm(M_S1, (uintptr_t)g->names);
    m_alum(M_CMP, M_S1, M_S0, OFF(FxFrame, names));
    j_any(CC_NE);
    J.c.ups |= bit;
  }
  return g;
}

static int ji_getup(const FxInsn *in) {
  const FxFrame *g = j_scope(in);
  if (!g) return j_helper(jh_getup, in, NULL, in->a, 0);
  m_ld(M_S0, M_S0, OFF(FxFrame, locals));
  j_load(M_S0, in->c * (int32_t)sizeof(sp_RbVal), in->a, &g->locals[in->c], 0);
  return J.pc + 1;
}

static int ji_setup(const FxInsn *in) {
  if (!j_scope(in)) return j_helper(jh_setup, in, J.k, -1, 0);
  if (j_heap(in->b)) {   /* (the locals on the heap need the write barrier) */
    m_cmpmi(M_S0, OFF(FxFrame, env), 0);
    j_any(CC_NE);
    m_testm32i(M_S0, JF_HEAP, 1);
    j_any(CC_NE);
  }
  m_ld(M_S0, M_S0, OFF(FxFrame, locals));
  j_store(M_S0, in->c * (int32_t)sizeof(sp_RbVal), in->b);
  return J.pc + 1;
}

/* Whether self is an object of the program whose instance variables are in slots, of the class of the self now:
   the code after this counts on the class. */
static int j_self(void) {
  const sp_RbVal v = J.f->self;
  if (!fx_is_fx_object(v) || fx_is_native_obj(v)) return 0;
  if (J.c.self_cls) return J.c.self_cls == v.cls_id;
  if (J.chain == JC_ANY) return 0;
  m_cmpm32i(M_F, OFF(FxFrame, self), SP_TAG_OBJ);
  j_not(CC_NE);
  m_cmpm32i(M_F, OFF(FxFrame, self) + 4, v.cls_id);
  j_not(CC_NE);
  J.c.self_cls = v.cls_id;
  return 1;
}

/* The slot i of the instance variables of the object at M_S0, at j_iv(i) from it. It lies in the object itself, or the
   instruction goes on for any type. */
_Static_assert(offsetof(FxObject, more) == offsetof(FxObject, cap) + 2, "one look takes both");
static void j_ivars(int i) {
  m_cmpm16i(M_S0, OFF(FxObject, cap), i);
  j_any(CC_BE);
}
static int32_t j_iv(int i) { return (int32_t)(sizeof(FxObject) + sizeof(sp_RbVal) * (size_t)i); }
/* The value that it has now, or NULL. */
static const sp_RbVal *j_ivar_now(sp_RbVal v, int i) {
  const FxObject *o = (const FxObject *)v.v.p;
  return i >= 0 && i < o->cap ? fx_iv(o) + i : NULL;
}

/* The same for a read, where the slot can be in the second block. */
static const sp_RbVal *j_ivar_place(sp_RbVal v, int i) { return i >= 0 ? fx_iv_ref((const FxObject *)v.v.p, (uint32_t)i) : NULL; }
/* The slot i of the object at M_S0, which is one like o: answers its place from M_S0. */
static int32_t j_ivar_look(const FxObject *o, int i) {
  const int cap = o->cap;
  if (i < cap) {
    j_ivars(i);
    return j_iv(i);
  }
  m_cmpm32i(M_S0, OFF(FxObject, cap), 1 << 16 | cap);   /* (and .more) */
  j_not(CC_NE);
  m_ld(M_S0, M_S0, j_iv(cap));
  m_cmpm32i(M_S0, OFF(FxIvMore, cap), i - cap);
  j_any(CC_BE);
  return (int32_t)(sizeof(FxIvMore) + (size_t)(i - cap) * sizeof(sp_RbVal));
}
static void j_ivar_load(const FxObject *o, int i, int op, const sp_RbVal *now) { j_load(M_S0, j_ivar_look(o, i), op, now, 1); }
/* The object that has the instance variables of the class value v, or nil. */
static sp_RbVal j_class_ivars(sp_RbVal v) {
  if (v.tag != SP_TAG_CLASS || v.cls_id < FX_CLS_BASE || v.cls_id >= FX_CLS_BASE + L.nclasses) return sp_box_nil();
  const FxClass *k = L.classes[v.cls_id - FX_CLS_BASE];
  return k->singleton ? sp_box_nil() : k->ivar_obj;   /* (that of a class stays: jh_ivget makes the first one) */
}
/* The object with the instance variables of self goes to M_S0, and to *o as it is now. Answers 0 for a self that the code
   can not look at. */
static int j_ivar_self(sp_RbVal *o) {
  const sp_RbVal self = J.f->self;
  if (self.tag == SP_TAG_CLASS && J.chain != JC_ANY) {
    *o = j_class_ivars(self);
    if (o->tag != SP_TAG_OBJ) return 0;
    m_cmpm32i(M_F, OFF(FxFrame, self), SP_TAG_CLASS);
    j_not(CC_NE);
    m_cmpm32i(M_F, OFF(FxFrame, self) + 4, self.cls_id);
    j_not(CC_NE);
    m_imm(M_S0, (uintptr_t)o->v.p);
    return 1;
  }
  if (!j_self()) return 0;
  *o = self;
  m_ld(M_S0, M_F, OFF(FxFrame, self) + 8);
  return 1;
}
static int j_ivar_index(sp_RbVal o, const FxInsn *in) { return fx_ivar_slot(fx_class_by_id(o.cls_id), fx_sym(in->name), 0); }
static int ji_ivget(const FxInsn *in) {
  sp_RbVal o;
  if (J.chain == JC_ANY || !j_ivar_self(&o)) return j_helper(jh_ivget, in, NULL, in->a, J_NO_ENV);
  const int i = j_ivar_index(o, in);
  const sp_RbVal *now = j_ivar_place(o, i);
  if (!now) return j_helper(jh_ivget, in, NULL, in->a, J_NO_ENV);
  j_ivar_load((const FxObject *)o.v.p, i, in->a, now);
  return J.pc + 1;
}
/* defined?(@x) */
static int ji_defiv(const FxInsn *in) {
  sp_RbVal o;
  if (J.chain == JC_ANY || !j_ivar_self(&o)) return j_helper(jh_defiv, in, NULL, in->a, J_NO_ENV);
  const int i = j_ivar_index(o, in);
  const sp_RbVal *now = j_ivar_place(o, i);
  if (!now) return j_helper(jh_defiv, in, NULL, in->a, J_NO_ENV);
  const int gone = fx_ivar_gone(*now);
  const int32_t d = j_ivar_look((const FxObject *)o.v.p, i);
  m_cmpm32i(M_S0, d + 4, FX_IVAR_GONE);
  j_not(gone ? CC_NE : CC_EQ);
  j_value(in->a, gone ? sp_box_nil() : L.ivar_word);
  return J.pc + 1;
}

/* After this M_S0 is what it was, and a store of a value on the heap into it is known to the collector. */
static void j_array_wb(int r) {
  if (!sp_gc_minor_on) return;
  m_ld32(M_S1, r, jh_off);
  m_alui(M_AND, M_S1, jh_old | jh_dirty);
  m_alui(M_CMP, M_S1, jh_old);
  uint8_t *at = m_jcc(CC_NE);
  m_mov(M_FAR, r);
  m_calls(jm.save);
  m_patch(at, mc);
}

/* The value of op goes to the slot i of the instance variables of the object at M_S0. now: the value there now. An
   object that has none there gets it as its last one (fx_ivar_set_c), when the object of now has none too. */
static void j_ivar_put(int i, int op, const sp_RbVal *now) {
  m_testm32i(M_S0, jh_off, jh_frozen);
  j_any(CC_NE);
  j_ivars(i);
  m_cmpm32i(M_S0, j_iv(i) + 4, FX_IVAR_GONE);
  if (fx_ivar_gone(*now)) {
    uint8_t *has = m_jcc(CC_NE);
    m_cmpm32i(M_S0, OFF(FxObject, len), i);
    j_any(CC_A);
    m_cmpm16i(M_S0, OFF(FxObject, more), 0);
    j_any(CC_NE);
    m_sti32(M_S0, OFF(FxObject, len), (uint32_t)i + 1);
    m_patch(has, mc);
  } else {
    j_any(CC_EQ);
  }
  if (j_heap(op)) j_array_wb(M_S0);
  j_store(M_S0, j_iv(i), op);
}

static int ji_ivset(const FxInsn *in) {
  if (!j_self()) return j_helper(jh_ivset, in, J.k, -1, 0);
  const int i = fx_ivar_slot(fx_class_by_id(J.f->self.cls_id), fx_sym(in->name), 0);
  const sp_RbVal *now = j_ivar_now(J.f->self, i);
  if (!now || J.chain == JC_ANY) return j_helper(jh_ivset, in, J.k, -1, 0);
  m_ld(M_S0, M_F, OFF(FxFrame, self) + 8);
  j_ivar_put(i, in->b, now);
  return J.pc + 1;
}

/* ---- numbers ---- */

static int j_int_const(int op, sp_int *v) {
  if (!j_const(op)) return 0;
  *v = J.k->consts[op >> 2].v.i;
  return 1;
}

/* a = b op c for Integers, for the operators that can leave the range of an Integer. */
static void j_int_sum(const FxInsn *in, int op) {
  sp_int k = 0;
  const int kc = j_int_const(in->c, &k) && M_FITS(k), sa = js(in->a);
  const int l = j_g(in->b), r = kc ? -1 : j_g(in->c);
  /* x = x + y in its register: the sum that left the range is undone on the way out */
  if (sa >= 0 && sa == js(in->b) && l != r) {
    if (kc) m_alui(op, l, k);
    else m_alu(op, l, r);
    JSave v;
    uint8_t *at = m_jcc(CC_O);
    j_away(&v);
    m_patch(at, mc);
    if (kc) m_alui(op == M_ADD ? M_SUB : M_ADD, l, k);
    else m_alu(op == M_ADD ? M_SUB : M_ADD, l, r);
    J.cold = mc;
    j_stub(J.pc, JC_ANY, NULL);
    mc = J.cold;
    j_back(&v);
    j_def(in->a, J_INT, l);
    return;
  }
  const int n = j_alloc();
  m_mov(n, l);
  if (kc) m_alui(op, n, k);
  else m_alu(op, n, r);
  j_any(CC_O);
  j_def(in->a, J_INT, n);
}

/* The quotient or the rest, rounded down. */
static void j_int_div(const FxInsn *in, int mod) {
  sp_int k = 0;
  const int kc = j_int_const(in->c, &k);
  const int l = j_g(in->b);
  if (kc && k > 0 && !(k & (k - 1))) {
    const int n = j_alloc();
    m_mov(n, l);
    if (mod) m_alui(M_AND, n, k - 1);
    else if (k > 1) m_sari(n, __builtin_ctzll((unsigned long long)k));
    j_def(in->a, J_INT, n);
    return;
  }
  const int r = j_g(in->c);
  if (!kc) {
    m_test(r, r);
    j_any(CC_EQ);
    m_alui(M_CMP, r, -1);
    j_any(CC_EQ);
  }
  uint8_t *wide = NULL, *done = NULL, *exact, *same;
  /* two values of 32 bits, neither below 0: a division of 32 bits is much shorter */
  m_mov(M_S0, l);
  m_alu(M_OR, M_S0, r);
  m_shri(M_S0, 32);
  m_mov(M_S0, l);
  wide = m_jcc(CC_NE);
  m_divu32(r);
  done = m_jmp();
  m_patch(wide, mc);
  m_div(r);
  m_test(M_S2, M_S2);
  exact = m_jcc(CC_EQ);
  m_mov(M_FAR, M_S2);
  m_alu(M_XOR, M_FAR, r);
  same = m_jcc(M_CC_NOT(CC_S));
  if (mod) m_alu(M_ADD, M_S2, r);
  else m_alui(M_SUB, M_S0, 1);
  m_patch(exact, mc);
  m_patch(same, mc);
  m_patch(done, mc);
  const int n = j_alloc();
  m_mov(n, mod ? M_S2 : M_S0);
  j_def(in->a, J_INT, n);
}

static int j_int_shift(const FxInsn *in, int right) {
  sp_int k = 0;
  if (j_int_const(in->c, &k)) {
    if (k < 0 || k > 62) return 0;
    const int l = j_g(in->b), n = j_alloc();
    m_mov(n, l);
    if (right) m_sari(n, (int)k);
    else {
      m_shli(n, (int)k);
      m_mov(M_S0, n);
      m_sari(M_S0, (int)k);
      m_alu(M_CMP, M_S0, l);
      j_any(CC_NE);
    }
    j_def(in->a, J_INT, n);
    return 1;
  }
  const int l = j_g(in->b), r = j_g(in->c), n = j_alloc();
  m_alui(M_CMP, r, 62);
  j_any(CC_A);
  m_mov(M_S1, r);
  m_mov(n, l);
  if (right) m_shift(M_SAR, n);
  else {
    m_shift(M_SHL, n);
    m_mov(M_S0, n);
    m_shift(M_SAR, M_S0);
    m_alu(M_CMP, M_S0, l);
    j_any(CC_NE);
  }
  j_def(in->a, J_INT, n);
  return 1;
}

/* A Float register with the number op of type t: scratch when it has to come from an Integer. */
static int j_as_float(int op, int t, int scratch) {
  if (t == J_FLT) return j_x(op);
  m_i2f(scratch, j_g(op));
  return scratch;
}

static const uint8_t j_cc[6] = { CC_LT, CC_LE, CC_GT, CC_GE, CC_EQ, CC_NE };   /* from FX_OP_LT */

/* Compares two Integers: the condition of op. */
static int j_int_cmp(int op, int l, int r) {
  sp_int k;
  const int a = j_g(l);
  if (j_int_const(r, &k)) m_alui(M_CMP, a, k);
  else m_alu(M_CMP, a, j_g(r));
  return j_cc[op - FX_OP_LT];
}
/* Two Floats, for <, <=, > and >=: the condition holds for no NaN. */
static int j_float_cmp(int op, int l, int r) {
  const int a = j_x(l), b = j_x(r);
  if (op == FX_OP_LT || op == FX_OP_LE) m_fcmp(b, a);
  else m_fcmp(a, b);
  return op == FX_OP_LT || op == FX_OP_GT ? CC_FA : CC_FAE;
}

static int ji_binary(const FxInsn *in) {
  const int op = FX_OP_ADD + (in->op - BC_ADD);
  const int lt = j_type_of(in->b), rt = lt == J_ANY ? J_ANY : j_type_of(in->c);
  if (J.wait) return J_WAIT;
  if (lt == J_INT && rt == J_INT && !(jm.off & FX_FAST_INT)) {
    switch (op) {
    case FX_OP_ADD: j_int_sum(in, M_ADD); return J.pc + 1;
    case FX_OP_SUB: j_int_sum(in, M_SUB); return J.pc + 1;
    case FX_OP_MUL: {
      const int l = j_g(in->b), r = j_g(in->c), n = j_alloc();
      m_mov(n, l);
      m_mul(n, r);
      j_any(CC_MO);
      j_def(in->a, J_INT, n);
      return J.pc + 1;
    }
    case FX_OP_DIV: case FX_OP_MOD: {
      sp_int k;
      if (j_int_const(in->c, &k) && (k == 0 || k == -1)) break;
      j_int_div(in, op == FX_OP_MOD);
      return J.pc + 1;
    }
    case FX_OP_AND: case FX_OP_OR: case FX_OP_XOR: {
      sp_int k;
      const int l = j_g(in->b), kc = j_int_const(in->c, &k) && M_FITS(k), r = kc ? -1 : j_g(in->c), n = j_alloc();
      const int m = op == FX_OP_AND ? M_AND : op == FX_OP_OR ? M_OR : M_XOR;
      m_mov(n, l);
      if (kc) m_alui(m, n, k);
      else m_alu(m, n, r);
      j_def(in->a, J_INT, n);
      return J.pc + 1;
    }
    case FX_OP_SHL: case FX_OP_SHR:
      if (j_int_shift(in, op == FX_OP_SHR)) return J.pc + 1;
      break;
    default: {
      const int cc = j_int_cmp(op, in->b, in->c), n = j_alloc();
      m_set(cc, M_S0);
      m_mov(n, M_S0);
      j_def(in->a, J_BOOL, n);
      return J.pc + 1;
    }
    }
  } else if ((lt == J_FLT || lt == J_INT) && (rt == J_FLT || rt == J_INT) && !(jm.off & (FX_FAST_INT | FX_FAST_FLT))) {
    if (op <= FX_OP_DIV) {
      const int l = j_as_float(in->b, lt, 0), r = j_as_float(in->c, rt, 1);
      const int same = lt == J_FLT && js(in->a) >= 0 && js(in->a) == js(in->b), n = same ? l : j_xalloc();
      m_fmov(n, l);
      m_fop(op == FX_OP_ADD ? M_FADD : op == FX_OP_SUB ? M_FSUB : op == FX_OP_MUL ? M_FMUL : M_FDIV, n, r);
      j_def(in->a, J_FLT, n + 16);
      return J.pc + 1;
    }
    if (op >= FX_OP_LT && op <= FX_OP_GE && lt == J_FLT && rt == J_FLT) {
      const int cc = j_float_cmp(op, in->b, in->c), n = j_alloc();
      m_set(cc, M_S0);
      m_mov(n, M_S0);
      j_def(in->a, J_BOOL, n);
      return J.pc + 1;
    }
  } else if (J.chain != JC_ANY) {
    const int cc = j_same(in, lt, op), next = cc < 0 && lt == J_ANY && j_is_call(in) ? j_call_op(in, in->x, in->a) : 0;
    if (next) return next;
    if (cc >= 0) {
      const int n = j_alloc();
      m_set(cc, M_S0);
      m_mov(n, M_S0);
      j_def(in->a, J_BOOL, n);
      return J.pc + 1;
    }
  }
  return j_generic(in);
}

/* A comparison and its jump. */
static int ji_compare(const FxInsn *in) {
  const int op = FX_OP_LT + (in->op - BC_JLT);
  const int lt = j_type_of(in->b), rt = lt == J_ANY ? J_ANY : j_type_of(in->c);
  if (J.wait) return J_WAIT;
  const int ints = lt == J_INT && rt == J_INT && !(jm.off & FX_FAST_INT);
  if (!ints && !(lt == J_FLT && rt == J_FLT && op <= FX_OP_GE && !(jm.off & FX_FAST_FLT))) {
    if (J.chain == JC_ANY) return j_generic(in);
    const int same = j_same(in, lt, op);
    if (same >= 0) {
      const int cc = in->x ? same : M_CC_NOT(same);
      if (!J.first) return j_branch(cc, in->j, J.pc + 1, -1);
      const sp_RbVal l = j_now(in->b), r = j_now(in->c);
      return j_branch(cc, in->j, J.pc + 1, (l.tag == r.tag && (l.tag == SP_TAG_NIL || l.v.i == r.v.i)) == (in->x == (op == FX_OP_EQ)));
    }
    if (lt == J_ANY && in->a && j_is_call(in)) {
      J.asks = 1;
      const int v = BC_TEMP(in->a - 1), next = j_call_op(in, in->a, v);
      J.asks = 0;
      if (next > 0 && next == J.pc + 1) return ji_truth(&(FxInsn){ .b = (uint16_t)v, .j = in->j }, in->x);
      if (next) return next;
    }
    return j_generic(in);
  }
  int taken = -1;
  if (J.first) {
    int yes;
    taken = fx_bc_cmp(op, j_now(in->b), j_now(in->c), &yes) ? yes == in->x : -1;
  }
  const int cc = ints ? j_int_cmp(op, in->b, in->c) : j_float_cmp(op, in->b, in->c);
  return j_branch(in->x ? cc : M_CC_NOT(cc), in->j, J.pc + 1, taken);
}

/* A jump by the truth of a value. */
static int ji_truth(const FxInsn *in, int want) {
  const int s = js(in->b), t = j_const(in->b) ? j_type(J.k->consts[in->b >> 2]) : s >= 0 ? J.c.t[s] : J_ANY;
  if (j_const(in->b)) return sp_poly_truthy(J.k->consts[in->b >> 2]) == want ? in->j : J.pc + 1;
  if (t == J_BOOL) {
    const int taken = J.first ? sp_poly_truthy(j_now(in->b)) == want : -1, r = j_g(in->b);
    m_test(r, r);
    return j_branch(want ? CC_NE : CC_EQ, in->j, J.pc + 1, taken);
  }
  if (t != J_ANY) return (t != J_NIL) == want ? in->j : J.pc + 1;
  const int taken = J.first ? sp_poly_truthy(*j_slot(in->b)) == want : -1;
  /* nil and false are the only values that are false: the tags 4, and 3 with 0 */
  const int b = j_base(in->b);
  const int32_t d = j_disp(in->b);
  _Static_assert(SP_TAG_NIL == SP_TAG_BOOL + 1, "one comparison finds the two tags");
  m_ld32(M_S0, b, d);
  m_imm(M_S1, 1);
  m_alui(M_SUB, M_S0, SP_TAG_BOOL);
  m_alui(M_CMP, M_S0, 1);
  uint8_t *other = m_jcc(CC_A);       /* another tag: M_S1 is 1 */
  m_ld32(M_S1, b, d + 8);
  uint8_t *bool_ = m_jcc(CC_NE);
  m_imm(M_S1, 0);
  m_patch(other, mc);
  m_patch(bool_, mc);
  m_test32(M_S1, M_S1);
  return j_branch(want ? CC_NE : CC_EQ, in->j, J.pc + 1, taken);
}

static int ji_jnil(const FxInsn *in) {
  const int s = js(in->b), t = s >= 0 ? J.c.t[s] : J_ANY;
  if (t != J_ANY) return t == J_NIL ? in->j : J.pc + 1;
  m_cmpm32i(j_base(in->b), j_disp(in->b), SP_TAG_NIL);
  return j_branch(CC_EQ, in->j, J.pc + 1, J.first ? j_slot(in->b)->tag == SP_TAG_NIL : -1);
}

static int ji_ret(const FxInsn *in) {
  const int op = in->b;
  if (j_const(op)) {
    const sp_RbVal v = J.k->consts[op >> 2];
    uint64_t w[2];
    memcpy(w, &v, sizeof w);
    m_imm(M_S0, w[0]);
    m_imm(M_S2, w[1]);
  } else {
    const int s = js(op), r = s >= 0 ? J.c.r[s] & JR_REG : 0;
    if (r > 16) {
      m_imm(M_S0, SP_TAG_FLT);
      m_x2g(M_S2, r - 17);
    } else if (r && J.c.t[s] != J_ARY) {
      m_imm(M_S0, (uint64_t)j_tag[J.c.t[s]]);
      m_mov(M_S2, r - 1);
    } else {
      m_ld2(M_S0, M_S2, j_base(op), j_disp(op));
    }
  }
  /* (the frame of a loop, or of a part of a body, goes on in the walker, and a Proc keeps the locals on the heap) */
  if (J.c.esc || J.k->kind == FX_BC_WHILE || J.k->kind == FX_BC_PART)
    for (int i = 0; i < J.j->nl; i++) j_spill(i);
  m_alui(M_ADD, M_SP, M_GAP);
  m_ret();
  return J_STOP;
}

/* ---- arrays ---- */

/* The register with the index op, an Integer that is inside of the Array a, or the instruction goes on for any type.
   M_S0 gets the address of the element. */
static void j_element(int a, int op) {
  sp_int k;
  if (j_int_const(op, &k) && k >= 0 && k < (sp_int)1 << 26) {
    m_cmpmi(a, OFF(sp_PolyArray, len), (int32_t)k);
    j_any(CC_LE);
    m_ld(M_S0, a, OFF(sp_PolyArray, data));
    if (k) m_alui(M_ADD, M_S0, k * (sp_int)sizeof(sp_RbVal));
    return;
  }
  const int i = j_g(op);
  m_alum(M_CMP, i, a, OFF(sp_PolyArray, len));
  j_any(CC_AE);   /* (and an index below 0, which counts from the end) */
  m_mov(M_S0, i);
  m_shli(M_S0, 4);
  m_alum(M_ADD, M_S0, a, OFF(sp_PolyArray, data));
}

/* a, b = v */
/* A next, break or return that leaves the block or the part of a body by L.ctl. */
static sp_RbVal jh_leave(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const FxCode *k) {
  f->at = in->n;
  return fx_jump_with(f, (FxCtl)in->x, JH_R(in->b));
}
static int ji_leave(const FxInsn *in) {
  j_c(jh_leave, in, J.k);
  m_alui(M_ADD, M_SP, M_GAP);
  m_ret();
  return J_STOP;
}
static int ji_unpack(const FxInsn *in) {
  const int n = in->x, at = j_type_of(in->b);
  if (J.wait) return J_WAIT;
  const sp_RbVal av = *j_slot(in->b);
  const sp_PolyArray *p = j_plain(av) ? (const sp_PolyArray *)av.v.p : NULL;
  if (at != J_ARY || J.chain == JC_ANY || (p && J.first && p->len < n)) {
    const int next = j_helper(jh_unpack, in, J.k, -1, 0);
    for (int i = 0; i < n; i++) j_stored(in->a + 4 * i, J_ANY, 0);
    return next;
  }
  const int r = j_g(in->b);
  m_cmpmi(r, OFF(sp_PolyArray, len), n - 1);
  j_any(CC_LE);
  m_ld(M_S0, r, OFF(sp_PolyArray, data));
  /* (with no look at the types: v can be in the first of the places, and is gone then) */
  for (int i = 0; i < n; i++) {
    m_ld16(0, M_S0, i * (int32_t)sizeof(sp_RbVal));
    m_st16(j_base(in->a), j_disp(in->a) + i * (int32_t)sizeof(sp_RbVal), 0);
  }
  for (int i = 0; i < n; i++) j_stored(in->a + 4 * i, J_ANY, p && i < p->len ? j_type(p->data[i]) : 0);
  return J.pc + 1;
}
/* h[k] of a Hash with the [] of the class, which the code has looked at. at: where the last Hash had this Symbol. */
static sp_RbVal jh_at_sym(sp_PolyPolyHash *h, sp_int sym, uint32_t *at) {
  sp_int i = *at;
  if (SP_LIKELY(i < SP_HOLEN(h) && h->keys[i].v.i == sym && h->keys[i].tag == SP_TAG_SYM)) return h->vals[i];
  const sp_RbVal k = sp_box_sym((sp_sym)sym);
  i = fx_hash_slot(h, k);
  if (i >= 0) {
    *at = (uint32_t)i;
    return h->vals[i];
  }
  return i == SP_PPH_ASK ? sp_PolyPolyHash_get(h, k) : h->dproc ? sp_PolyPolyHash_miss(h, k) : h->default_v;
}
static sp_RbVal jh_at_key(sp_PolyPolyHash *h, sp_RbVal k) { return fx_hash_at(h, k); }

static int j_recv(sp_RbVal r, JRecv *w);
static void j_guard(const JRecv *w, int b, int32_t d, int op, int t);
static int j_free_of(const JRecv *w, sp_sym sym, const FxInsn *in);
static int j_unmade(const FxClass *k, sp_sym sym);
static void j_at(const pm_node_t *n);
/* Answers 0 when the receiver is no such Hash now. */
static int j_hash_aref(const FxInsn *in) {
  JRecv w;
  if (!J.first || J.chain == JC_ANY || fx_tp_on || L.nusing || j_const(in->b)) return 0;
  const sp_RbVal h = j_now(in->b);
  if (!jh_hash(h) || !j_recv(h, &w) || w.sub || w.single || !j_unmade(w.k, fx_ops.aref)) return 0;
  j_guard(&w, j_base(in->b), j_disp(in->b), in->b, J_ANY);
  const int sym = j_const(in->c) && J.k->consts[in->c >> 2].tag == SP_TAG_SYM;
  j_settle();
  j_free_of(&w, fx_ops.aref, in);
  j_at(in->n);
  m_ld(m_arg[0], j_base(in->b), j_disp(in->b) + 8);
  if (sym) {
    uint32_t *at = jd_alloc(sizeof *at);
    *at = 0;
    m_imm(m_arg[1], (uint64_t)J.k->consts[in->c >> 2].v.i);
    m_imm(m_arg[2], (uintptr_t)at);
    m_call(jh_at_sym);
  } else {
    uint64_t v[2];
    if (j_const(in->c)) {
      memcpy(v, &J.k->consts[in->c >> 2], sizeof v);
      m_imm(m_arg[1], v[0]);
      m_imm(m_arg[2], v[1]);
    } else {
      m_ld2(m_arg[1], m_arg[2], j_base(in->c), j_disp(in->c));
    }
    m_call(jh_at_key);
  }
  j_state();
  if (!J.c.esc) j_escaped(in->a, 0);
  j_unsure(0);
  j_put_value(in->a);
  return J.pc + 1;
}

static int ji_aref(const FxInsn *in) {
  const int at = j_type_of(in->b), it = at == J_ARY ? j_type_of(in->c) : J_ANY;
  if (J.wait) return J_WAIT;
  if (at != J_ARY || it != J_INT) {
    const int next = at != J_ANY ? 0 : j_is_call(in) ? j_call_op(in, in->x, in->a) : j_hash_aref(in);
    return next ? next : j_generic(in);
  }
  /* the element that is read now, or a likely one */
  const sp_RbVal *now = NULL;
  const sp_RbVal av = *j_slot(in->b);
  if (j_plain(av)) {
    const sp_PolyArray *p = (const sp_PolyArray *)av.v.p;
    const sp_int i = J.first || j_const(in->c) ? j_now(in->c).v.i : 0;
    if (i >= 0 && i < p->len) now = &p->data[i];
    else if (J.first) return j_generic(in);
  }
  j_element(j_g(in->b), in->c);
  j_load(M_S0, 0, in->a, now, 0);
  return J.pc + 1;
}

static int ji_aset(const FxInsn *in) {
  const int at = j_type_of(in->a), it = at == J_ARY ? j_type_of(in->b) : J_ANY;
  if (J.wait) return J_WAIT;
  if (at != J_ARY || it != J_INT) return j_generic(in);
  if (J.first) {
    const sp_PolyArray *p = (const sp_PolyArray *)j_now(in->a).v.p;
    const sp_int i = j_now(in->b).v.i;
    if (i < 0 || i >= p->len) return j_generic(in);
  }
  const int a = j_g(in->a);
  m_cmpm32i(a, OFF(sp_PolyArray, frozen), 0);
  j_any(CC_NE);
  m_testm32i(a, jh_off, jh_frozen);
  j_any(CC_NE);
  j_element(a, in->b);
  if (j_heap(in->c)) j_array_wb(a);
  j_store(M_S0, 0, in->c);
  return J.pc + 1;
}

/* ---- calls ---- */

/* How a method is called. The arguments are in a row: argc ones, then the values of ka->n keywords that no Hash holds. */
typedef struct {
  const FxEntry *entry;   /* where a super found it, or NULL */
  const FxKwArgs *ka;     /* the keywords, with their places in the parameters (fx_kw_map), or NULL */
  uint8_t argc, gap;      /* gap: free places between the arguments and the values of the keywords */
  uint8_t single;         /* self is a class */
  uint8_t hash;           /* the last argument is the Hash of the keywords, which is in L.kwhash too */
  uint8_t block;          /* there can be a block */
} JHow;
static const uint8_t *jm_method(const FxMethod *m, const FxCode *k, const JHow *how);

/* The loops that compiled code runs itself: the block has one frame for all runs, as in fx_loop_yield. */
enum { JL_TIMES, JL_UPTO, JL_DOWNTO, JL_RANGE, JL_EACH, JL_INDEX, JL_MAP, JL_SELECT, JL_REJECT, JL_ANY, JL_ALL, JL_NONE, JL_FIND, JL_COUNT,
       JL_SUM, JL_NEW, JL_KINDS };
static const struct { const char *cls, *names[3]; int argc; } jl_kinds[JL_KINDS] = {
  { "Integer", { "times" }, 0 }, { "Integer", { "upto" }, 1 }, { "Integer", { "downto" }, 1 }, { "Range", { "each" }, 0 },
  { "Array", { "each" }, 0 }, { "Array", { "each_with_index" }, 0 }, { "Array", { "map", "collect" }, 0 },
  { "Array", { "select", "filter" }, 0 }, { "Array", { "reject" }, 0 }, { "Array", { "any?" }, 0 }, { "Array", { "all?" }, 0 },
  { "Array", { "none?" }, 0 }, { "Array", { "find", "detect" }, 0 }, { "Array", { "count" }, 0 }, { "Array", { "sum" }, 0 },
  { "Class", { "new" }, 1 },   /* (Array.new(n), which has no entry in a backtrace) */
};
/* Whether the block gets Integers, and whether a run has one value that can go to several parameters. */
#define JL_INTS(kind) ((kind) <= JL_RANGE || (kind) == JL_NEW)
#define JL_ONE(kind) ((kind) >= JL_EACH && (kind) != JL_INDEX && (kind) != JL_NEW)

/* The default e of the parameter in slot: 1 for a constant, 2 for one that fx_eval gives and that can make no Proc
   or Binding of the frame, 0 for any other. */
static int j_default(const pm_node_t *e, const pm_constant_id_list_t *names, uint32_t slot) {
  switch (PM_NODE_TYPE(e)) {
  case PM_NIL_NODE: case PM_TRUE_NODE: case PM_FALSE_NODE: case PM_SYMBOL_NODE: case PM_FLOAT_NODE: return 1;
  case PM_INTEGER_NODE: return ((const pm_integer_node_t *)e)->value.values ? 2 : 1;
  case PM_SELF_NODE: case PM_STRING_NODE: case PM_CONSTANT_READ_NODE: case PM_INSTANCE_VARIABLE_READ_NODE: return 2;
  case PM_CONSTANT_PATH_NODE: {
    const pm_node_t *p = ((const pm_constant_path_node_t *)e)->parent;
    return !p || j_default(p, names, slot) == 2 ? 2 : 0;
  }
  case PM_ARRAY_NODE: return ((const pm_array_node_t *)e)->elements.size ? 0 : 2;
  case PM_HASH_NODE: return ((const pm_hash_node_t *)e)->elements.size ? 0 : 2;
  case PM_LOCAL_VARIABLE_READ_NODE: {   /* (a parameter after this one is nil still) */
    const pm_local_variable_read_node_t *l = (const pm_local_variable_read_node_t *)e;
    return !l->depth && fx_shape_slot(names, l->name) < slot ? 2 : 0;
  }
  default: return 0;
  }
}

/* The way to bind the arguments to the parameters of m, in the code that starts it (jm_method): 1 when that code puts
   each into its slot, 2 by fx_bind_list, 0 when the call is an error or C has to do it. */
#define JB_ASK 32   /* the most parameters with a default that the code binds */
static int j_binds(const FxMethod *m, const JHow *how) {
  const pm_def_node_t *d = fx_def_node(m->def);
  const pm_parameters_node_t *ps = d->parameters;
  const pm_constant_id_list_t *names = &d->locals;
  if (!m->plain_params) ((FxMethod *)m)->plain_params = fx_plain_params(ps, names) ? 1 : 2;
  if (m->plain_params == 1) return !how->ka && how->argc == (ps ? ps->requireds.size : 0);
  const FxShape *sh = fx_shape_of(ps, names);
  const uint32_t argc = how->argc, need = sh->npre + sh->npost;
  if (how->hash && (sh->haskw || sh->nokw)) return 2;
  if (argc < need || (!sh->any && argc > need + sh->nopt)) return 0;
  if ((sh->any && sh->rest == FX_NO_SLOT) || sh->nopt + sh->nkw > JB_ASK) return 2;
  for (uint32_t i = 0; i < need + sh->nopt; i++) {
    const FxParam *p = &sh->p[i];
    if (p->slot == FX_NO_SLOT) return 2;
    if (i >= sh->npre && i < sh->npre + sh->nopt && i - sh->npre >= argc - need && !j_default(p->node, names, p->slot)) return 2;
  }
  for (uint32_t i = 0; sh->haskw && i < sh->nkw; i++) {
    const FxParam *p = &fx_shape_kw(sh)[i];
    int given = 0;
    for (int j = 0; how->ka && j < how->ka->n; j++) given |= how->ka->map[j] == i;
    if (!given && (!p->node || !j_default(p->node, names, p->slot))) return 2;
  }
  return 1;
}

/* The bytecode of the method m when compiled code can call it so, made now when there is none yet, or NULL. */
static const FxCode *j_code_of(const FxMethod *m, const JHow *how) {
  const pm_def_node_t *d = fx_def_node(m->def);
  if (!fx_bc_on || m->def->r2k || !j_binds(m, how)) return NULL;
  const pm_node_t *body = d->body;
  if (!fx_is_body(body)) return NULL;
  (void)fx_re_matches(m);
  FxSide *s = fx_side(body);
  if (!s->bc.code && !s->bc.no) {
    FxFrame f = { .names = &d->locals, .self = sp_box_nil(), .method = m };
    FxCode *k = fx_bc_make(&f, body, FX_BC_DEF);
    s = fx_side(body);
    if (!k) s->bc.no = 1;
    s->bc.code = k;
  }
  return s->bc.code && s->bc.code->names == &d->locals ? s->bc.code : NULL;
}

/* The kind of r. Answers 0 for a value that takes the usual way. */
static int j_recv(sp_RbVal r, JRecv *w) {
  *w = (JRecv){ .tag = r.tag, .cls = r.cls_id };
  switch (r.tag) {
  case SP_TAG_CLASS:
    w->k = fx_class_value(r);
    return w->k && !(w->k->singleton && !w->k->attached) && (w->k->cls_id < 0 || w->k->cls_id >= FX_CLS_BASE);
  case SP_TAG_INT: case SP_TAG_FLT: case SP_TAG_SYM: case SP_TAG_NIL: case SP_TAG_BOOL:
    w->cls = r.tag == SP_TAG_BOOL && r.v.b;
    w->k = fx_class_of(r);
    return w->k != NULL;
  case SP_TAG_OBJ: break;
  default: return 0;
  }
  if (!r.v.p || r.v.p == fx_env.v.p || r.v.p == fx_lp.key || r.v.p == fx_own_block) return 0;
  if (fx_is_fx_object(r)) {
    if (fx_bsub_unview(r).cls_id != r.cls_id) return 0;
    w->k = fx_class_by_id(r.cls_id);
  } else {
    if (fx_kernel_hooks.bsub_cls || fx_kernel_bsub(r) >= 0) return 0;
    switch (r.cls_id) {
    case SP_BUILTIN_STRBUF: w->sub_at = OFF(FxStrSub, t); break;
    case SP_BUILTIN_POLY_ARRAY: w->sub_at = OFF(FxArraySub, t); break;
    case SP_BUILTIN_POLY_POLY_HASH: w->sub_at = OFF(FxHashSub, t); break;
    case SP_BUILTIN_TIME: w->sub_at = OFF(FxTimeSub, t); break;
    case SP_BUILTIN_REGEX: case SP_BUILTIN_MATCHDATA: case SP_BUILTIN_PROC: case SP_BUILTIN_FIBER: case SP_BUILTIN_THREAD:
    case SP_BCLS_ENCODING: case SP_BCLS_BASIC_OBJECT: break;
    default: return 0;
    }
    if (w->sub_at) {
      const FxSubTail *t = fx_bsub_tail(r);
      if (t) w->sub = (int)t->inst_id;
      w->scan = (const void *)((const sp_gc_hdr *)r.v.p - 1)->scan;
      w->sub_at += OFF(FxSubTail, inst_id);
    }
    w->k = fx_class_of(r);
  }
  if (!w->k) return 0;
  w->single = (*fx_singleton_word(w->cls) & fx_singleton_bit(w->cls)) != 0;
  return !w->single || !fx_singleton_of(r, 0);
}
static int jh_no_singleton(sp_RbVal v) { return !fx_singleton_of(v, 0); }

/* The code that looks whether the value at b + d is of the kind w. t is what is known of its type, and op its operand. */
static void j_guard(const JRecv *w, int b, int32_t d, int op, int t) {
  if (t == J_BOOL) {
    const int r = j_g(op);
    m_test32(r, r);
    j_not(w->cls ? CC_EQ : CC_NE);
  }
  if (t != J_ANY) return;   /* (an Array is a plain one then, and none has a singleton class: jm.single) */
  m_cmpm32i(b, d, w->tag);
  j_not(CC_NE);
  if (w->tag == SP_TAG_BOOL) {
    m_cmpm32i(b, d + 8, 0);
    j_not(w->cls ? CC_EQ : CC_NE);
  }
  if (w->tag != SP_TAG_OBJ && w->tag != SP_TAG_CLASS) return;
  m_cmpm32i(b, d + 4, w->cls);
  j_not(CC_NE);
  if (w->sub_at) {
    m_ld(M_S1, b, d + 8);
    m_test(M_S1, M_S1);
    j_not(CC_EQ);
    m_imm(M_S0, (uintptr_t)w->scan);
    m_alum(M_CMP, M_S0, M_S1, JHDR(scan));
    j_not(CC_NE);
    if (w->sub) {
      m_cmpm32i(M_S1, w->sub_at, w->sub);
      j_not(CC_NE);
    }
  }
}
/* The same after j_settle, for a kind with singleton classes. */
static void j_guard_single(const JRecv *w, int b, int32_t d) {
  if (!w->single) return;
  m_ld(m_arg[1], b, d + 8);
  m_ld(m_arg[0], b, d);
  m_call(jh_no_singleton);
  m_test32(M_S0, M_S0);
  j_any(CC_EQ);
}

/* The method that a call finds for a receiver of the kind w: one of the program, or a row of direct.c. r is the receiver, for a class. NULL when there is none, or when the call takes the usual way (*usual). */
static int j_to(const pm_call_node_t *c) { return !c->receiver ? 0 : PM_NODE_TYPE_P(c->receiver, PM_SELF_NODE) ? 1 : 2; }
static const FxMethod *j_find(sp_sym sym, int to, const JRecv *w, int *usual) {
  const FxMethod *m;
  const int bare = !to;
  *usual = 1;
  if (fx_tp_on || L.nusing) return NULL;
  if (w->tag == SP_TAG_CLASS) {
    if (bare && w->k->cls_id < 0) return NULL;
    m = fx_find_smethod(w->k, sym);
    if (m && bare && m->owner == fx_builtin("Module")) return NULL;
    if (!m) m = fx_direct_on_class(w->k, fx_class_box(w->k), sym, bare);
  } else {
    m = fx_find_method(w->k, sym);
    if (!m && w->cls >= FX_CLS_BASE) m = fx_direct_on_object(w->k, sym, bare);
    else if (!m && w->tag == SP_TAG_OBJ && !bare && !fx_undef_in(w->k, sym, 0)) m = fx_direct_find(FX_DW_VALUE, w->k, sym, 0);
  }
  if (!m) { *usual = 0; return NULL; }
  if (m->kind == FX_M_BUILTIN || (to == 2 && m->vis != FX_VIS_PUBLIC)) return NULL;
  /* (the thread of Process.detach has a pid of its own, and is of the same kind as any other: fx_builtin_shadows) */
  if (w->tag == SP_TAG_OBJ && w->cls == SP_BUILTIN_THREAD && sym == sp_sym_intern("pid")) return NULL;
  *usual = 0;
  return m;
}
/* The method that is found for r, a value of a builtin class, after j_find found m (fx_cache_on_value). */
static const FxMethod *j_reached(sp_RbVal r, const FxMethod *m, sp_sym sym) {
  if (m && m->kind != FX_M_DIRECT && (m->owner == L.object ? !fx_object_fallback_ok(r, sp_sym_to_s(sym)) : fx_builtin_shadows(r, m, sp_sym_to_s(sym)))) return NULL;
  return m;
}
/* What that depends on, besides the names: the place of a module in the class. */
static int j_reach(const JRecv *w, const FxMethod *m) { return m && m->owner && m->owner->is_module ? fx_method_before(w->k, m) : 0; }
/* Whether the program has no method and no undef of the name for the builtin class c. */
static int j_unmade(const FxClass *c, sp_sym sym) {
  return !fx_tp_on && !L.nusing && c && !fx_find_method(c, sym) && !fx_undef_in(c, sym, 0);
}
/* Whether the program has a method of the name for the values of type t. */
static const char *const j_classes[J_TYPES] = { NULL, "Integer", "Float", "TrueClass", "NilClass", "Symbol", "Array" };
static int j_made(int t, sp_sym sym) {
  return fx_find_method(fx_builtin(j_classes[t]), sym) || (t == J_BOOL && fx_find_method(fx_builtin("FalseClass"), sym));
}

/* Whether a value of the kind w is a k, as fx_is_a answers it. */
static int j_is_a(const JRecv *w, const FxClass *k) {
  const FxClass *of = w->tag == SP_TAG_CLASS ? fx_meta_find(w->k) : w->k;
  for (const FxEntry *e = of->chain; e; e = fx_entry_up(e)) if (e->mod == k && !e->bare) return 1;
  return 0;
}

/* Whether what the site s counts on is so after a change of methods (js_look). It does not read the nodes of the call: those
   of a file that ran are gone. */
static int j_loop_free(int kind, sp_sym sym);
static const FxMethod *j_super_of(const JRecv *w, const FxMethod *m, const FxEntry *entry, unsigned gen, const FxEntry **at);
/* Whether the method of the site is still one that is called in the way of its code: ruby2_keywords, or a new name of $~. */
static int j_same_way(const JSite *s) {
  const FxMethod *m = s->c.m;
  if (m->kind != FX_M_DEF) return 1;
  /* (a def that is its text again would have to be parsed, and nothing may raise here) */
  if (m->def->tree == FX_DEF_RESTS && m->def->gvar_gen != (fx_gvar_alias_gen & FX_GVAR_GEN_MASK)) return 0;
  return fx_re_matches(m) == s->c.re && !(s->c.target && m->def->r2k);
}
static int js_ok(const JSite *s) {
  const JRecv *w = &s->c.w;
  if (w->tag == SP_TAG_OBJ && !w->single && (*fx_singleton_word(w->cls) & fx_singleton_bit(w->cls))) return 0;
  switch (s->c.kind) {
  case JS_CALL: {
    int usual;
    if (j_find(s->c.sym, s->c.to, w, &usual) != s->c.m || usual || j_reach(w, s->c.m) != s->c.yes) return 0;
    if (s->c.m && s->c.m->kind == FX_M_DEF && !j_same_way(s)) return 0;
    break;
  }
  case JS_NEW: {
    if (fx_tp_on || L.nusing || !fx_new_ready(w->k, s->c.argc) || w->k->new_init != s->c.m || (s->c.m && !j_same_way(s))) return 0;
    break;
  }
  case JS_SUPER: {
    const FxEntry *at;
    if (fx_tp_on || L.nusing || j_super_of(w, s->c.from, s->c.from_at, fx_methods_gen, &at) != s->c.m || at != s->c.at ||
        (s->c.m && !j_same_way(s))) return 0;
    break;
  }
  case JS_FREE:
    if (!j_unmade(w->k, s->c.sym)) return 0;
    break;
  case JS_ALIAS:
    if (fx_tp_on || L.nusing || fx_find_method(w->k, s->c.sym) != s->c.m || s->c.m->vis != FX_VIS_PUBLIC) return 0;
    break;
  case JS_ISA:   /* (with no sym, a when: Module#=== is asked) */
    if (s->c.sym ? !j_unmade(w->k, s->c.sym) : !fx_eqq_ready((FxClass *)s->c.of)) return 0;
    if (j_is_a(w, s->c.of) != s->c.yes) return 0;
    break;
  default:
    if (!j_loop_free(s->c.kind - JS_LOOP, s->c.sym)) return 0;
  }
  return 1;
}

/* Compiled code does not ask whether methods changed: a change is noted (fx_jit_note, object.c) and makes L.ops 0, so the
   next look of any code comes here before it goes on (fx_jit_look). The sites that count on the name are asked again, and
   the start of one that is wrong now becomes a jump to a compile of the call, until it is right again. */

/* The code of a switch and what it stands for change places. */
static void js_flip(JSwitch *w) {
  uint8_t *at = jm.base + w->at, now[M_JMP_LEN];
  jw(at, M_JMP_LEN);
  memcpy(now, at, M_JMP_LEN);
  if (w->made) {
    memcpy(at, w->other, M_JMP_LEN);
  } else {
    uint8_t *end = mc;
    mc = at;
    m_patch(m_jmp(), jm.base + w->stub);
    mc = end;
    w->made = 1;
  }
  memcpy(w->other, now, M_JMP_LEN);
  m_flush(at, at + M_JMP_LEN);
}
/* The entry of jm.names for the sites of name. (A new also counts on initialize.) */
static int js_key(sp_sym name) {
  static sp_sym init = FX_NO_SYM;
  if (init == FX_NO_SYM) init = sp_sym_intern("initialize");
  return (int)((uint32_t)(name == init ? fx_ops.newm : name) & 255);
}
static void js_look_at(uint32_t site) {
  for (JSite *s; site; site = s->c.next) {
    s = JD(JSite, site);
    const int off = !js_ok(s);
    if (off == s->c.off) continue;
    s->c.off = (uint8_t)off;
    JSwitch *w = JD(JSwitch, s->c.sw);
    const int was = w->off != 0;
    w->off = (uint16_t)(off ? w->off + 1 : w->off - 1);
    if (was != (w->off != 0)) js_flip(w);
  }
}
/* The classes and modules that the lookups of k go through: a change of any other matters to no site. */
static void js_mark_chain(const FxClass *k) {
  for (const FxEntry *e = k->chain; e; e = fx_entry_up(e)) e->mod->sites |= 1;
}
static void js_mark(FxClass *k) {
  js_mark_chain(k);
  for (; k; k = k->super) if (k->meta) js_mark_chain(k->meta);
}
static void js_root(FxClass *k) {
  if (!k || k->sites & 2) return;
  if (jm.nroots == jm.roots_cap) {
    jm.roots_cap = jm.roots_cap ? jm.roots_cap * 2 : 64;
    jm.roots_of = realloc(jm.roots_of, sizeof *jm.roots_of * (size_t)jm.roots_cap);
    if (!jm.roots_of) sp_oom_die();
  }
  jm.roots_of[jm.nroots++] = k;
  k->sites |= 3;
  js_mark(k);
  if (jm.nroots == 1) js_root(fx_builtin("Class"));   /* (the methods of any class) */
}
static void js_look(void) {
  for (int i = 0; i < fx_jit_changes.n; i++) if (fx_jit_changes.name[i] == fx_ops.each) fx_jit_changes.all = 1;   /* (for each loop) */
  if (fx_jit_changes.all) {
    for (int i = 0; i < jm.nroots; i++) js_mark(jm.roots_of[i]);   /* (a module can be new in the ancestors) */
    for (int i = 0; i < 256; i++) js_look_at(jm.names[i]);
  } else {
    for (int i = 0; i < fx_jit_changes.n; i++) js_look_at(jm.names[js_key(fx_jit_changes.name[i])]);
  }
  fx_jit_changes.all = fx_jit_changes.n = 0;
  jw_close();
}

/* The site s starts here. */
static void j_site(JSite *s) {
  JSwitch *w = jm.sw ? JD(JSwitch, jm.sw) : NULL;
  if (!w || w->at != JOFF(mc)) {
    if (w && mc > jm.base + w->at && mc < jm.base + w->at + M_JMP_LEN) m_pad((int)(jm.base + w->at + M_JMP_LEN - mc));
    if (!J.again) J.again = j_stub(J.pc, J.chain < JC_AGAIN ? JC_AGAIN : J.chain + 1, NULL);
    w = jd_alloc(sizeof *w);
    *w = (JSwitch){ .at = JOFF(mc), .stub = JOFF(J.again) };
    jm.sw = JOFF(w);
  }
  const int key = js_key(s->c.sym ? s->c.sym : fx_ops.eqq);
  s->c.sw = jm.sw;
  s->c.next = jm.names[key];
  jm.names[key] = JOFF(s);
  js_root(s->c.w.k);
  js_root((FxClass *)s->c.of);
}
/* A piece of its own can not start in the place of a switch. */
static void j_site_end(void) {
  if (!jm.sw) return;
  uint8_t *end = jm.base + JD(JSwitch, jm.sw)->at + M_JMP_LEN;
  if (mc < end && end - mc <= M_JMP_LEN) m_pad((int)(end - mc));
}
/* The same for the name sym of a value of the kind w, which the program must not have a method for. Answers 0 when it
   has. */
static int j_free_of(const JRecv *w, sp_sym sym, const FxInsn *in) {
  if (!j_unmade(w->k, sym)) return 0;
  JSite *s = jd_alloc(sizeof *s);
  *s = (JSite){ .c = { .kind = JS_FREE, .sym = sym, .w = *w } };
  j_site(s);
  return 1;
}

static int j_free(FxClass *k, sp_sym sym, const FxInsn *in) { return j_free_of(&(JRecv){ .k = k }, sym, in); }

/* The call node n is what the frame evaluates: for a backtrace. */
static void j_at(const pm_node_t *n) {
  m_sti(M_F, OFF(FxFrame, at), (uintptr_t)n);
}

/* A call of a method that has no code: s has the method. */
static sp_RbVal jh_invoke(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const JSite *s) {
  const pm_call_node_t *c = (const pm_call_node_t *)in->n;
  sp_RbVal *v = &temps[in->b];
  L.kwhash = NULL;
  f->at = in->n;
  if (!c->receiver) v[0] = sp_box_nil();
  const sp_RbVal r = fx_invoke_b(s->c.m, c->receiver ? v[0] : f->self, in->x, v + 1, NULL);
  L.kwhash = NULL;
  return r;
}
/* A call of a C function that the program declared (ffi_func), with as many arguments as it takes. */
static sp_RbVal jh_ffi(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const JSite *s) {
  FxFfi *x = (FxFfi *)s->c.m->ffi;
  f->at = in->n;
  L.kwhash = NULL;
  if (x->quick && x->fn && !fx_ffi_out) return fx_ffi_quick(x, &temps[in->b + 1]);
  return fx_ffi_call(x, in->x, &temps[in->b + 1]);
}
/* A call of a row of direct.c. */
static sp_RbVal jh_direct(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const JSite *s) {
  const pm_call_node_t *c = (const pm_call_node_t *)in->n;
  sp_RbVal *v = &temps[in->b], out;
  L.kwhash = NULL;
  f->at = in->n;
  if (fx_direct_run(s->c.m, f, c->receiver ? v[0] : f->self, in->x, v + 1, NULL, c->receiver != NULL, &out)) return out;
  return fx_bc_call(f, in->n, in->x, v);
}
static sp_RbVal jh_new(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const JSite *s) {
  L.kwhash = NULL;
  f->at = in->n;
  const sp_RbVal r = fx_new_plain(s->c.w.k, in->x, &temps[in->b + 1], NULL);
  L.kwhash = NULL;
  return r;
}
static sp_RbVal jh_allocate(FxFrame *f, const FxInsn *in, sp_RbVal *temps, const JSite *s) {
  f->at = in->n;
  return temps[in->b] = fx_new_alloc(s->c.w.k);
}
/* A call on a value that is no object and no class of the program, and whose class has no method of the program for it. The
   site keeps the answer of fx_kept_call for the kinds of the receiver and of the arguments. */
static sp_RbVal jh_core_slow(FxFrame *f, const FxInsn *in, sp_RbVal *v) {
  const pm_call_node_t *c = (const pm_call_node_t *)in->n;
  if (!c->receiver) v[0] = sp_box_nil();
  return fx_bc_call_slow(f, c, &fx_side(in->n)->call, in->x, v);
}
static SP_NOINLINE sp_RbVal jh_core_look(FxFrame *f, const FxInsn *in, sp_RbVal *temps, JSite *s) {
  const pm_call_node_t *c = (const pm_call_node_t *)in->n;
  const sp_sym sym = s->b.as != FX_NO_SYM ? s->b.as : fx_sym(c->name);
  sp_RbVal *v = &temps[in->b], out;
  uint64_t key = 0;
  unsigned k;
  if ((s->b.miss < 16 || s->b.fixed) && in->x <= 3 && (k = fx_kept_kind(v[0]))) {
    key = (uint64_t)(uint32_t)sym | (uint64_t)k << 32 | (uint64_t)in->x << 37;
    for (int i = 0; i < in->x; i++) key |= fx_kept_arg(v[1 + i]) << (40 + 8 * i);
  }
  if (!SP_LIKELY(!fx_tp_on && !L.nusing) || !fx_fast_call(v[0], sym, in->x, v + 1, &out))
    return jh_core_slow(f, in, v);
  if (key) {
    const FxKept *at = &fx_kept[fx_kept_slot(key)];
    if (at->key != key) at = &fx_kept[fx_kept_slot(key) ^ 1];
    if (at->key == key && at->gen == fx_lookup_gen && at->how != FX_HOW_CHAIN && at->how != FX_HOW_SHADOW &&
        (at->how == FX_HOW_PLAIN || at->stage != FX_SG_NEW) &&
        (!s->b.fixed || (s->b.e.key == key && s->b.e.how == at->how && (at->how == FX_HOW_STAGE || s->b.e.u.fn == at->u.fn)))) {
      if (s->b.e.key != key) s->b.miss++;
      s->b.e = *at;
      s->b.name = sp_sym_to_s(sym);
    }
  }
  return out;
}
static sp_RbVal jh_core(FxFrame *f, const FxInsn *in, sp_RbVal *temps, JSite *s) {
  sp_RbVal *v = &temps[in->b], out;
  const FxKept *e = &s->b.e;
  L.kwhash = NULL;
  f->at = in->n;
#ifdef FX_FAST_VERIFY
  if (fx_fast_verifying) return jh_core_look(f, in, temps, s);
#endif
  if (SP_UNLIKELY(e->gen != fx_lookup_gen || fx_tp_on || L.nusing || fx_flagged_kw || fx_kept_kind(v[0]) != (e->key >> 32 & 31)))
    return jh_core_look(f, in, temps, s);
  for (int i = 0; i < in->x; i++) if (SP_UNLIKELY(fx_kept_arg(v[1 + i]) != (e->key >> (40 + 8 * i) & 0xff))) return jh_core_look(f, in, temps, s);
  if (e->how == FX_HOW_PLAIN) {
    const int yes = fx_kept_fn(e, v[0], s->b.name, in->x, v + 1, NULL, &out);
    if (SP_LIKELY(yes > 0)) return out;
    if (!yes) return jh_core_slow(f, in, v);
  }
  if (fx_kept_entry(*e, e->how == FX_HOW_FN, v[0], (sp_sym)(uint32_t)e->key, in->x, v + 1, NULL, 1, &out)) return out;
  return jh_core_slow(f, in, v);
}
/* The same for a receiver and arguments that the code has looked at: they are of the kinds in the key. */
/* Whether a site can go straight to what e says: by jh_kept, or by jh_entry when the call has an entry in the backtrace. */
static int j_kept_ready(const FxKept *e) {
  return e->how == FX_HOW_PLAIN || e->how == FX_HOW_FN || (e->how == FX_HOW_STAGE && e->stage < FX_SG_NEW);
}
static SP_NOINLINE sp_RbVal jh_kept_look(FxFrame *f, const FxInsn *in, sp_RbVal *temps, JSite *s) {
  if (s->b.e.gen == fx_lookup_gen && j_kept_ready(&s->b.e)) s->b.ready = fx_lookup_gen;
  return jh_core(f, in, temps, s);
}
static sp_RbVal jh_kept(FxFrame *f, const FxInsn *in, sp_RbVal *temps, JSite *s) {
  sp_RbVal *v = &temps[in->b], out;
#ifdef FX_FAST_VERIFY
  return jh_core(f, in, temps, s);
#endif
  if (SP_UNLIKELY(s->b.ready != fx_lookup_gen || fx_flagged_kw || fx_tp_on || L.nusing)) return jh_kept_look(f, in, temps, s);
  L.kwhash = NULL;
  f->at = in->n;
  return SP_LIKELY(s->b.e.u.fn(v[0], s->b.name, in->x, v + 1, NULL, &out) > 0) ? out : jh_core(f, in, temps, s);
}
static sp_RbVal jh_entry(FxFrame *f, const FxInsn *in, sp_RbVal *temps, JSite *s) {
  sp_RbVal *v = &temps[in->b], out;
  const FxKept *e = &s->b.e;
#ifdef FX_FAST_VERIFY
  return jh_core(f, in, temps, s);
#endif
  if (SP_UNLIKELY(s->b.ready != fx_lookup_gen || fx_flagged_kw || fx_tp_on || L.nusing)) return jh_kept_look(f, in, temps, s);
  L.kwhash = NULL;
  f->at = in->n;
  const unsigned k = e->key >> 32 & 31;
  if (k >= FX_VK_RANGE && fx_kept_kind(v[0]) != k) return jh_core(f, in, temps, s);   /* (such as an open Range) */
  int d = fx_bt_in_place(v[0], s->b.name, in->x, v + 1) ? -1 : fx_bt_builtin_enter(fx_vk_class[k], s->b.name, 0), yes = FX_V_STAGE;
  if (e->how == FX_HOW_FN) yes = e->u.fn(v[0], s->b.name, in->x, v + 1, NULL, &out);
  if (yes < 0 && (e->flags & (FX_KF_LAST | FX_KF_ANY)) && in->x) {   /* (the stage is for the kinds in the key) */
    fx_bt_builtin_exit(&d);
    return jh_core(f, in, temps, s);
  }
  if (yes < 0) yes = e->stage < FX_SG_NEW && fx_kept_stage(e, k, v[0], s->b.name, in->x, v + 1, NULL, &out);
  fx_bt_builtin_exit(&d);
  return SP_LIKELY(yes) ? out : jh_core_slow(f, in, v);
}
/* A call that compiled code has no more versions for. */
static sp_RbVal jh_any(FxFrame *f, const FxInsn *in, sp_RbVal *temps, JSite *s) {
  const sp_RbVal r = temps[in->b];
  return r.tag == SP_TAG_CLASS || fx_is_fx_object(r) ? jh_call(f, in, temps) : jh_core(f, in, temps, s);
}
static int j_core_by(const void *fn, const FxInsn *in, const FxKept *e, const FxMethod *as) {
  JSite *s = jd_alloc(sizeof *s);
  memset(s, 0, sizeof *s);
  s->b.as = as ? as->builtin : FX_NO_SYM;
  if (e) {
    s->b.e = *e;
    s->b.name = sp_sym_to_s((sp_sym)(uint32_t)e->key);
    s->b.ready = j_kept_ready(e) ? fx_lookup_gen : 0;
    s->b.fixed = 1;
  }
  return j_helper(fn, in, s, in->a, 0);
}

/* The kind of v as a receiver or an argument that j_guard can look at, for a value of the type t. */
static int j_kept_value(sp_RbVal v, int t, JRecv *w) {
  return j_recv(v, w) && !w->sub && !(t == J_ANY && v.tag == SP_TAG_OBJ && fx_kept_arg(v) == FX_ARG_OBJECT);
}
/* Compares the value of b, which is of the type lt (none of a Float or an Array), with that of c: CC_EQ when they are the
   same object. */
static void j_same_one(int b, int lt, int c) {
  const int s = js(c), rt = j_const(c) ? j_type(J.k->consts[c >> 2]) : s >= 0 ? J.c.t[s] : J_ANY;
  if (rt == lt && lt != J_NIL) {
    const int l = j_g(b), r = j_g(c);
    m_alu(M_CMP, l, r);
  } else if (rt != J_ANY) {
    m_imm(M_S0, rt != lt);
    m_test32(M_S0, M_S0);
  } else {
    /* the same tag, and the same number behind it */
    m_ld32(M_S0, j_base(c), j_disp(c));
    m_alui(M_XOR, M_S0, j_tag[lt]);
    if (lt != J_NIL) {
      const int l = j_g(b);
      if (lt == J_BOOL) m_ld32(M_S1, j_base(c), j_disp(c) + 8);
      else m_ld(M_S1, j_base(c), j_disp(c) + 8);
      m_alu(M_XOR, M_S1, l);
      m_alu(M_OR, M_S0, M_S1);
    }
    m_test(M_S0, M_S0);
  }
}
/* The answer to the condition cc goes to op. */
static void j_put_flag(int cc, int op) {
  m_set(cc, M_S0);
  const int n = j_alloc();
  m_mov(n, M_S0);
  j_def(op, J_BOOL, n);
}
/* A row of fx_kept_rows whose answer is a field of the receiver r, or a comparison: compiled code has it with no call. r is
   of the kind w and of the type t, in the first temporary of the call, and the program has no method of the name sym for
   it. Answers 0 for any other row. */
static int j_row(const FxInsn *in, FxKeptFn fn, const JRecv *w, sp_sym sym, int t, sp_RbVal r, const sp_RbVal *argv) {
  const int op = BC_TEMP(in->b), a = op + 4, sa = js(a), at = sa >= 0 ? J.c.t[sa] : J_ANY;
  const int32_t p = j_disp(op) + 8;
  int size = -1, zero = -1;   /* the field that is the answer, or whether it is 0 */
  if (fn == fx_v_str_empty) zero = OFF(sp_String, len);
  else if (fn == fx_v_hash_empty) zero = OFF(sp_PolyPolyHash, len);
  else if (fn == fx_v_str_bytesize) size = OFF(sp_String, len);
  else if (fn == fx_v_hash_size) size = OFF(sp_PolyPolyHash, len);
  if (size >= 0 || zero >= 0) {
    if (t != J_ANY || !j_free_of(w, sym, in)) return 0;
    const int n = size >= 0 ? j_alloc() : 0;
    m_ld(M_S1, M_TMP, p);
    if (size >= 0) {
      m_ld(n, M_S1, size);
      j_def(in->a, J_INT, n);
    } else {
      m_cmpmi(M_S1, zero, 0);
      j_put_flag(CC_EQ, in->a);
    }
    return 1;
  }
  if (fn == fx_v_str_getbyte) {
    if (at != J_INT || !j_free_of(w, sym, in)) return 0;
    const int i = j_g(a), n = j_alloc();
    m_ld(M_S1, M_TMP, p);
    m_mov(M_S0, i);
    if (argv[0].v.i < 0) m_alum(M_ADD, M_S0, M_S1, OFF(sp_String, len));   /* (an index of the other sign is outside then) */
    m_alum(M_CMP, M_S0, M_S1, OFF(sp_String, len));
    j_any(CC_AE);
    m_ld(M_S1, M_S1, OFF(sp_String, data));
    m_ldbx(n, M_S1, M_S0);
    j_def(in->a, J_INT, n);
    return 1;
  }
  if (fn == fx_v_freeze) {   /* (of a value that is frozen already) */
    if (r.tag == SP_TAG_OBJ && (!sp_poly_frozen(r) || (!FX_V_IS_STR(r) && t != J_ARY))) return 0;
    if (!j_free_of(w, sym, in)) return 0;
    if (t == J_ARY) {
      m_cmpm32i(j_g(op), OFF(sp_PolyArray, frozen), 0);
      j_not(CC_EQ);
    } else if (r.tag == SP_TAG_OBJ) {
      m_ld(M_S1, M_TMP, p);
      m_testm32i(M_S1, jh_off, jh_frozen);
      j_not(CC_EQ);
    }
    ji_move(&(FxInsn){ .op = BC_MOVE, .a = in->a, .b = (uint16_t)op });
    return 1;
  }
  if (fn == fx_v_equal) {
    if (t == J_FLT || t == J_ARY || (t == J_ANY && at != J_ANY) || !j_free_of(w, sym, in)) return 0;
    if (t != J_ANY) {
      j_same_one(op, t, a);
    } else {
      m_ld(M_S0, M_TMP, p - 8);
      m_alum(M_XOR, M_S0, M_TMP, j_disp(a));
      m_ld(M_S1, M_TMP, p);
      m_alum(M_XOR, M_S1, M_TMP, j_disp(a) + 8);
      m_alu(M_OR, M_S0, M_S1);
    }
    j_put_flag(CC_EQ, in->a);
    return 1;
  }
  if (fn == fx_v_ary_first || fn == fx_v_ary_last) {
    const sp_PolyArray *v = FX_V_ARY(r);
    if (t != J_ARY || !v->len || !j_free_of(w, sym, in)) return 0;
    const int b = j_g(op), last = fn == fx_v_ary_last;
    if (last) {
      m_ld(M_S0, b, OFF(sp_PolyArray, len));
      m_test(M_S0, M_S0);
      j_not(CC_EQ);
      m_shli(M_S0, 4);
      m_alum(M_ADD, M_S0, b, OFF(sp_PolyArray, data));
    } else {
      m_cmpmi(b, OFF(sp_PolyArray, len), 0);
      j_not(CC_EQ);
      m_ld(M_S0, b, OFF(sp_PolyArray, data));
    }
    j_load(M_S0, last ? -(int32_t)sizeof(sp_RbVal) : 0, in->a, &v->data[last ? v->len - 1 : 0], 0);
    return 1;
  }
  return 0;
}
/* Whether r has a method of the name for respond_to?. It is so for each value of its class, as in fx_responds_kept: 2 when
   respond_to_missing? has the word, or the class has methods from the tables of an FFI library. */
static int jh_responds_own(sp_RbVal r, sp_sym name) {
  static sp_sym ffi = -1;
  if (ffi < 0) ffi = sp_sym_intern("__ffi_call");
  if (r.tag == SP_TAG_CLASS && fx_find_smethod(fx_class_value(r), ffi)) return 2;
  const int yes = fx_responds_own(r, name, 0, 1);
  return yes == 2 && !fx_responds_hook(r) ? 0 : yes;
}
static void jh_responds(sp_RbVal r, JResp *a) {
  a->yes = jh_responds_own(r, a->name);
  a->gen = fx_lookup_gen;
}
/* respond_to?(:name) of the receiver r at b + d, which the code has looked at: the site is in place. */
static void j_responds(const FxInsn *in, sp_sym name, int yes, int b, int32_t d) {
  JSave v;
  JResp *a = jd_alloc(sizeof *a);
  *a = (JResp){ .gen = fx_lookup_gen, .yes = yes, .name = name };
  j_settle();
  m_lda32(M_S0, &fx_lookup_gen);
  m_cmpa32(M_S0, &a->gen);
  uint8_t *at = m_jcc(CC_NE), *back = mc;
  j_away(&v);
  m_patch(at, mc);
  m_ld2(m_arg[0], m_arg[1], b, d);
  m_imm(m_arg[2], (uintptr_t)a);
  m_call(jh_responds);
  m_patch(m_jmp(), back);
  j_back(&v);
  const int n = j_alloc();
  m_lda32(n, &a->yes);
  m_alui(M_CMP, n, 1);
  j_any(CC_A);
  j_def(in->a, J_BOOL, n);
}
/* The name in respond_to?(:name), or FX_NO_SYM for any other call. */
static sp_sym j_responds_name(const FxInsn *in) {
  const pm_call_node_t *c = (const pm_call_node_t *)in->n;
  if (in->x != 1 || !PM_NODE_TYPE_P(c->arguments->arguments.nodes[0], PM_SYMBOL_NODE)) return FX_NO_SYM;
  return (sp_sym)fx_eval(J.f, c->arguments->arguments.nodes[0]).v.i;
}
/* The calls of fx_fast_hash_sub, and fetch, on a Hash whose class is one of the program under Hash. */
static sp_RbVal jh_sub_row(FxFrame *f, const FxInsn *in, sp_RbVal *temps, JSite *s) {
  sp_RbVal *v = &temps[in->b], out;
  L.kwhash = NULL;
  f->at = in->n;
  return (!in->x || fx_hash_plain_key(v[1])) && s->b.e.u.fn(v[0], s->b.name, in->x, v + 1, NULL, &out) > 0 ? out : jh_core_slow(f, in, v);
}
static sp_RbVal jh_sub_aref(FxFrame *f, const FxInsn *in, sp_RbVal *temps, JSite *s) {
  sp_RbVal *v = &temps[in->b], out;
  L.kwhash = NULL;
  f->at = in->n;
  return fx_hash_plain_key(v[1]) && fx_hash_sub_at((sp_PolyPolyHash *)v[0].v.p, s->b.of, v[1], &out) ? out : jh_core_slow(f, in, v);
}
static int j_sub_row(const FxInsn *in, sp_RbVal r, sp_sym sym) {
  const int op = BC_TEMP(in->b);
  JRecv w;
  if (r.tag != SP_TAG_OBJ || r.cls_id != SP_BUILTIN_POLY_POLY_HASH || !j_recv(r, &w) || !w.sub || w.single || !fx_hashsub_of(r) ||
      !j_unmade(w.k, sym)) return 0;
  const FxKeptFn fn = !in->x && sym == fx_ops.emptyp ? fx_v_hash_empty
                      : !in->x && (sym == fx_ops.size || sym == fx_ops.length) ? fx_v_hash_size
                      : in->x == 1 && (sym == fx_ops.keyp || sym == fx_ops.has_keyp || sym == fx_ops.includep || sym == fx_ops.memberp) ? fx_v_hash_key_p
                      : in->x && sym == fx_ops.fetch ? fx_v_hash_fetch : NULL;
  if (!fn && !(in->x == 1 && sym == fx_ops.aref)) return 0;
  j_guard(&w, M_TMP, j_disp(op), op, J_ANY);
  if (j_row(in, fn, &w, sym, J_ANY, r, NULL)) return J.pc + 1;
  j_settle();
  j_free_of(&w, sym, in);
  JSite *s = jd_alloc(sizeof *s);
  memset(s, 0, sizeof *s);
  s->b.name = sp_sym_to_s(sym);
  s->b.e.u.fn = fn;
  s->b.of = w.k;
  return j_helper(fn ? (const void *)jh_sub_row : (const void *)jh_sub_aref, in, s, in->a, 0);
}

/* A call on r, a value of the type t in the first temporary of the call, whose class has no method of the program for it.
   arg: the argument of an operator, or NULL when the temporaries have the arguments now. */
static int j_core(const FxInsn *in, sp_RbVal r, int t, const sp_RbVal *arg, const FxMethod *as) {
  const sp_sym sym = as ? as->builtin : fx_sym(((const pm_call_node_t *)in->n)->name);
  const int op = BC_TEMP(in->b), argc = in->x;
  JRecv w, wa[3];
  sp_RbVal argv[3];
  const unsigned k = fx_kept_kind(r);
  int ok = k && argc <= 3 && !fx_trace_shadow_on() && j_kept_value(r, t, &w) && !w.single, closed = 0;
  uint64_t key = (uint64_t)(uint32_t)sym | (uint64_t)k << 32 | (uint64_t)argc << 37;
  for (int i = 0; ok && i < argc; i++) {
    const int s = js(op + 4 * (1 + i));
    argv[i] = arg ? *arg : j_now(op + 4 * (1 + i));
    if (!j_kept_value(argv[i], s >= 0 ? J.c.t[s] : J_ANY, &wa[i])) closed |= 1 << i;   /* (no guard can tell its kind) */
    key |= fx_kept_arg(argv[i]) << (40 + 8 * i);
  }
  if (!ok) {
    const int next = !k && t == J_ANY && !as && argc <= 2 ? j_sub_row(in, r, sym) : 0;
    if (next) return next;
    if (t == J_ANY && r.tag != SP_TAG_BOOL) {   /* (an object of the program that comes here later has a call of its own) */
      w = (JRecv){ .tag = r.tag, .cls = r.cls_id };
      j_guard(&w, M_TMP, j_disp(op), op, t);
    }
    return j_core_by(jh_core, in, NULL, as);
  }
  if (sym == fx_ops.respondp && argc == 1 && !as) {
    const sp_sym name = j_responds_name(in);
    const int yes = name != FX_NO_SYM && j_unmade(w.k, sym) ? jh_responds_own(r, name) : 2;
    if (yes < 2) {
      j_guard(&w, M_TMP, j_disp(op), op, t);
      j_free_of(&w, sym, in);
      j_responds(in, name, yes, M_TMP, j_disp(op));
      return J.pc + 1;
    }
  }
  const FxKept *at = &fx_kept[fx_kept_slot(key)];
  if (at->key != key || at->gen != fx_lookup_gen) at = &fx_kept[fx_kept_slot(key) ^ 1];
  const FxKept e = at->key == key && at->gen == fx_lookup_gen ? *at : fx_kept_make(key, k, r, sym, sp_sym_to_s(sym), argc, argv, NULL);
  j_guard(&w, M_TMP, j_disp(op), op, t);
  if (as) {
    JSite *s = jd_alloc(sizeof *s);
    *s = (JSite){ .c = { .kind = JS_ALIAS, .sym = fx_sym(((const pm_call_node_t *)in->n)->name), .w = w, .m = as } };
    j_settle();
    j_site(s);
  }
  /* the arguments whose kind the function does not ask for */
  int open = 0;
  if (e.how == FX_HOW_PLAIN || e.how == FX_HOW_FN) {
    if ((e.flags & FX_KF_LAST) && argc) open |= 1 << (argc - 1);
    if (e.flags & FX_KF_ANY) open |= e.flags & FX_KF_OPEN ? 7 : 6;
  }
  if (!j_kept_ready(&e) || (closed & ~open)) return j_core_by(jh_core, in, NULL, as);
  if (k == FX_VK_ARY) {   /* ($LOAD_PATH, whose Array the runtime can change) */
    m_ld(M_S0, M_TMP, j_disp(op) + 8);
    m_cmpa(M_S0, &fx_lp.key);
    j_any(CC_EQ);
  }
  if (e.how == FX_HOW_PLAIN) {
    if (!closed && j_row(in, e.u.fn, &w, sym, t, r, argv)) return J.pc + 1;
    if (e.u.fn == fx_v_self && r.tag != SP_TAG_BOOL && j_free_of(&w, sym, in))
      return ji_move(&(FxInsn){ .op = BC_MOVE, .a = in->a, .b = BC_TEMP(in->b) });
  }
  for (int i = 0; i < argc; i++) {
    const int a = op + 4 * (1 + i), s = js(a);
    if ((open >> i & 1) || (s >= 0 && J.c.t[s] != J_ANY)) continue;
    if (argv[i].tag == SP_TAG_OBJ) {
      j_guard(&wa[i], M_TMP, j_disp(a), a, J_ANY);
    } else {
      m_cmpm32i(M_TMP, j_disp(a), argv[i].tag);
      j_not(CC_NE);
    }
  }
  /* (these do not ask for a singleton class: the first one that a value of the class gets ends the site) */
  if (!as && w.tag == SP_TAG_OBJ) {
    j_settle();
    if (!j_free_of(&w, sym, in)) return j_core_by(jh_core, in, NULL, as);
  }
  return j_core_by(e.how == FX_HOW_PLAIN ? jh_kept : jh_entry, in, &e, as);
}

/* The block of the call at the site s, into *lit when the call has to make one (fx_make_block). *outer: the call that
   the frame ran with a block of its own before. */
static const FxBlock *jh_block(FxBlock *lit, FxFrame *f, const JSite *s, sp_RbVal *temps, uint64_t *outer) {
  const FxInsn *in = s->c.in;
  const pm_node_t *n = ((const pm_call_node_t *)in->n)->block;
  sp_RbVal *v = &temps[in->b + in->x];   /* the last argument, then the value of `&expr` or the holder of a literal */
  *outer = f->call;
  if (PM_NODE_TYPE_P(n, PM_BLOCK_NODE)) {
    v[1] = sp_box_nil();
    *lit = (FxBlock){ .node = n, .home = f, .serial = f->serial, .fs = f->fs, .depth = f->depth, .re_home = sp_re_home(), .site = lit,
                      .call = ++L.serial, .ctx = &v[1] };
    f->call = lit->call;
    return lit;
  }
  const FxBlock *b = bc_block_value(n) ? fx_block_of(f, n, v[1], lit, &v[1]) : f->block;
  if (s->c.hash && L.ctl == FX_CTL_NONE) {   /* (a to_proc of the program ran) */
    L.kwhash = v->v.p;
    fx_flagged_kw = NULL;
  }
  return b;
}

/* Calls the target of the site s: self is in M_S0 and M_S2, and the arguments are in the temporaries from first. With
   block M_FAR tells after it whether a break in the block ended the call. */
static void j_run(JSite *s, int first, int block) {
  m_lea(m_arg[1], M_TMP, first * (int32_t)sizeof(sp_RbVal));
  if (block) {
    m_imm(M_FAR, (uintptr_t)s);
    m_calls(jm.callb);
  } else {
    m_imm(M_FAR, 0);
    m_calla(&s->c.target);
  }
}

/* The value of one bytecode that is all of a body, for a method that needs no frame: @x, or a constant. */
static const FxInsn *j_small(const FxCode *k) {
  if (!k) return NULL;
  if (k->in[0].op == BC_IVGET && k->in[1].op == BC_RET && k->in[1].b == k->in[0].a) return &k->in[0];
  return k->in[0].op == BC_RET && j_const(k->in[0].b) ? &k->in[0] : NULL;
}

static int j_isa(const FxInsn *in, const JRecv *w, FxClass *k, sp_sym sym, int op);
enum { JK_REGS = 1, JK_PAIR = 2 };
static const FxCode *j_block_code(const pm_node_t *n, FxFrame *home, int how);
static const uint8_t *jm_yield(const pm_node_t *n, const FxCode *k, int argc, int lambda, const FxMethod *m, const FxEntry *from);

/* A row of direct.c whose answer is in the kind of the receiver, or in the frame. Answers 0 for any other. */
static int j_direct_inline(const FxInsn *in, JSite *s, sp_sym sym, sp_RbVal r, int b, int32_t d) {
  const FxDirect *row = (const FxDirect *)s->c.m->cfn;
  const JRecv *w = &s->c.w;
  if (in->x < row->min || (in->x > row->max && row->max >= 0)) return 0;
  if (row->fn == fx_d_block_given) {
    j_site(s);
    const int n = j_alloc();
    m_cmpmi(M_F, OFF(FxFrame, block), 0);
    m_set(CC_NE, M_S0);
    m_mov(n, M_S0);
    j_def(in->a, J_BOOL, n);
    return 1;
  }
  if (row->fn == fx_d_false || (row->fn == fx_d_class && w->tag == SP_TAG_OBJ && !w->single)) {
    j_site(s);
    j_value(in->a, row->fn == fx_d_false ? sp_box_bool(0) : fx_class_box(w->k));
    return 1;
  }
  if (row->fn == fx_d_is_a && !row->op && !w->single) {
    FxClass *k = J.first ? fx_class_value(j_now(BC_TEMP(in->b + 1))) : NULL;
    if (!k) return 0;
    j_site(s);
    j_value(in->a, sp_box_bool(j_isa(in, w, k, sym, BC_TEMP(in->b + 1))));
    return 1;
  }
  if ((row->fn == fx_d_same || row->fn == fx_d_basic_same) && w->tag == SP_TAG_OBJ) {   /* (== of Object: the same object) */
    const int o = BC_TEMP(in->b + 1), n = j_alloc();
    if (js(o) < 0 || J.c.t[js(o)] != J_ANY) return 0;
    j_site(s);
    m_ld(M_S0, b, d);
    m_alum(M_XOR, M_S0, M_TMP, j_disp(o));
    m_ld(M_S1, b, d + 8);
    m_alum(M_XOR, M_S1, M_TMP, j_disp(o) + 8);
    m_alu(M_OR, M_S0, M_S1);
    m_set(CC_EQ, M_S0);
    m_mov(n, M_S0);
    j_def(in->a, J_BOOL, n);
    return 1;
  }
  if (row->fn == fx_d_respond_to && !w->single) {
    const sp_sym name = j_responds_name(in);
    const int yes = name != FX_NO_SYM ? jh_responds_own(r, name) : 2;
    if (yes == 2) return 0;
    j_site(s);
    j_responds(in, name, yes, b, d);
    return 1;
  }
  if (row->fn == fx_d_itself) {
    j_site(s);
    j_copy(j_base(in->a), j_disp(in->a), b, d);
    if (J.c.esc && !(in->a & 3)) j_env_wb();
    j_stored(in->a, J_ANY, 0);
    return 1;
  }
  return 0;
}

/* Whether a value of the kind w, which the code has looked at, is a k: a constant while the methods stay. op has the
   class k, and gets a look. sym: the name of the call on the value, or 0 for a when. */
static int j_isa(const FxInsn *in, const JRecv *w, FxClass *k, sp_sym sym, int op) {
  m_cmpm32i(j_base(op), j_disp(op), SP_TAG_CLASS);
  j_not(CC_NE);
  m_cmpm32i(j_base(op), j_disp(op) + 4, (int32_t)fx_class_box(k).cls_id);
  j_not(CC_NE);
  JSite *s = jd_alloc(sizeof *s);
  *s = (JSite){ .c = { .kind = JS_ISA, .w = *w, .sym = sym, .of = k, .yes = j_is_a(w, k) } };
  j_site(s);
  return s->c.yes;
}
/* A call of nil?, ! or is_a? on r, whose class has no method of the program for it. Answers 0 for any other. */
static int j_call_asks(const FxInsn *in, sp_RbVal r, const JRecv *w, sp_sym sym, int t) {
  const int op = BC_TEMP(in->b);
  const int asks = in->x == 1 && (sym == fx_ops.isap || sym == fx_ops.kindp);
  if (!asks && (in->x || (sym != fx_ops.nilp && sym != fx_ops.bang))) return 0;
  FxClass *k = asks ? fx_class_value(j_now(BC_TEMP(in->b + 1))) : NULL;
  if ((asks && !k) || w->single || fx_is_fx_object(r) || r.tag == SP_TAG_CLASS || !j_unmade(w->k, sym)) return 0;
  j_guard(w, M_TMP, j_disp(op), op, t);
  if (asks) {
    j_value(in->a, sp_box_bool(j_isa(in, w, k, sym, BC_TEMP(in->b + 1))));
  } else {
    j_free_of(w, sym, in);
    j_value(in->a, sp_box_bool(sym == fx_ops.nilp ? r.tag == SP_TAG_NIL : !sp_poly_truthy(r)));
  }
  return J.pc + 1;
}

/* The bytecode of the body of the method m of define_method when compiled code can call it with argc arguments, or NULL. */
static const FxCode *j_code_of_proc(const FxMethod *m, const FxEntry *at, int argc) {
  const FxBlock *b = &((const FxProc *)m->proc)->b;
  if (b->cfn || !b->node || !b->home->heap || fx_singleton_own(m->owner) || (at && fx_singleton_own(at->holder))) return NULL;
  const FxCode *k = j_block_code(b->node, b->home, 0);
  return k && argc == fx_side(b->node)->want ? k : NULL;
}

/* What a call names: the method, what j_to answers for it, and whether its name is the first argument (of send). */
typedef struct { sp_sym sym; uint8_t to, sent; } JNamed;

/* A call on a receiver of the kind w, as r is one now, that finds the method m, or m is the initialize of a plain `new`
   (made). */
static int j_call_method(const FxInsn *in, sp_RbVal r, const JRecv *w, const FxMethod *m, int made, JNamed nm) {
  const pm_call_node_t *c = (const pm_call_node_t *)in->n;
  const FxCallCache *cc = &fx_side(in->n)->call;
  const int argc = in->x - nm.sent, own = c->receiver != NULL, slot = BC_TEMP(in->b), base = own ? M_TMP : M_F, block = c->block != NULL;
  const int32_t d = own ? j_disp(slot) : OFF(FxFrame, self);
  const pm_node_t *last = in->x ? c->arguments->arguments.nodes[c->arguments->arguments.size - 1] : NULL;
  const int hash = in->op == BC_CALLB && last && !cc->kwf && PM_NODE_TYPE_P(last, PM_KEYWORD_HASH_NODE);
  const int def = m && m->kind == FX_M_DEF;
  /* the parse of the def can need more stack than there is, and a raise from here would leave half of a piece */
  if (def && fx_def_short(m->def)) return J.first ? J_LATE : J_WAIT;
  JHow how = { .argc = (uint8_t)argc, .single = w->tag == SP_TAG_CLASS && !made, .hash = (uint8_t)hash, .block = (uint8_t)block };
  FxKwArgs ka;
  if (in->op == BC_CALLB && cc->kwf) {
    ka = (FxKwArgs){ .lit = (const pm_keyword_hash_node_t *)last, .rec = fx_kw_rec(last) };
    ka.n = (int)ka.lit->elements.size;
    how.argc = (uint8_t)(argc - ka.n);
    const FxShape *sh = def ? fx_method_shape(m) : NULL;
    ka.map = sh ? fx_kw_map(&ka, sh) : NULL;
    if (!ka.map) return j_generic(in);
    how.ka = &ka;
  }
  const int proc = m && m->kind == FX_M_PROC && !made;
  const FxCode *k = def ? j_code_of(m, &how) : proc && in->op != BC_CALLB ? j_code_of_proc(m, NULL, argc) : NULL;
  if (in->op == BC_CALLB && (block || hash || how.ka) && !k) return j_generic(in);
  /* (the kind of the receiver) */
  const int s_ = own ? js(slot) : -1, t = s_ >= 0 ? J.c.t[s_] : J_ANY;
  if (own || w->tag != SP_TAG_OBJ || w->cls < FX_CLS_BASE || J.c.self_cls != w->cls) {
    j_guard(w, base, d, slot, t);
    if (!own && w->tag == SP_TAG_OBJ && w->cls >= FX_CLS_BASE) J.c.self_cls = w->cls;
  }
  JSite *s = jd_alloc(sizeof *s);
  *s = (JSite){ .c = { .kind = made ? JS_NEW : JS_CALL, .in = in, .sym = nm.sym, .to = nm.to, .m = m, .w = *w, .hash = (uint8_t)hash } };
  s->c.argc = how.ka ? how.argc + 1 : argc;   /* (with keywords, fx_new_plain gets their Hash) */
  s->c.yes = made ? 0 : j_reach(w, m);
  if (def) s->c.re = fx_re_matches(m);
  if (w->single) {
    j_settle();
    j_guard_single(w, base, d);
  }
  if (made) {
    j_settle();
    j_site(s);
    const uint8_t *to = k ? jm_method(m, k, &how) : NULL;
    if (!to) return block || hash || how.ka ? j_generic(in) : j_helper(jh_new, in, s, in->a, J_NO_ENV);
    s->c.target = to;
    j_c(jh_allocate, in, s);
    j_state();
    if (hash) {
      m_ld(M_S1, M_TMP, (in->b + in->x) * (int32_t)sizeof(sp_RbVal) + 8);
      m_sta(&L.kwhash, M_S1);
      m_stai(&fx_flagged_kw, 0);
    }
    j_run(s, in->b + 1, block);
    uint8_t *broke = NULL;
    if (block) {   /* (a break in the block gives the value of the call) */
      m_test(M_FAR, M_FAR);
      broke = m_jcc(CC_NE);
    }
    m_ld2(M_S0, M_S2, M_TMP, j_disp(slot));
    if (broke) m_patch(broke, mc);
    j_state();
    if (block && !J.c.esc) j_escaped(in->a, 0);
    j_unsure(block ? J_LOCALS : 0);
    j_put_value(in->a);
    return J.pc + 1;
  }
  /* (a default can raise) */
  const FxInsn *small = def && !block && !how.ka && !hash && j_binds(m, &how) == 1 && m->plain_params == 1 ? j_small(k) : NULL;
  const sp_RbVal o = w->tag == SP_TAG_CLASS ? j_class_ivars(r) : w->cls >= FX_CLS_BASE && !fx_is_native_obj(r) ? r : sp_box_nil();
  if (o.tag == SP_TAG_OBJ && ((m->kind == FX_M_READER && !argc) || (small && small->op == BC_IVGET))) {
    const int i = fx_ivar_slot(fx_class_by_id(o.cls_id), small ? fx_sym(small->name) : m->ivar, 0);
    const sp_RbVal *now = j_ivar_place(o, i);
    if (now) {
      j_site(s);
      if (w->tag == SP_TAG_CLASS) m_imm(M_S0, (uintptr_t)o.v.p);
      else m_ld(M_S0, base, d + 8);
      j_ivar_load((const FxObject *)o.v.p, i, in->a, now);
      return J.pc + 1;
    }
  }
  if (small && small->op == BC_RET) {
    j_site(s);
    j_value(in->a, k->consts[small->b >> 2]);
    return J.pc + 1;
  }
  if (m->kind == FX_M_WRITER && argc == 1 && w->tag == SP_TAG_OBJ && w->cls >= FX_CLS_BASE && !fx_is_native_obj(r) &&
      PM_NODE_FLAG_P(in->n, PM_CALL_NODE_FLAGS_ATTRIBUTE_WRITE)) {   /* (whose value is not read) */
    const int i = fx_ivar_slot(w->k, m->ivar, 0);
    const sp_RbVal *now = j_ivar_now(r, i);
    if (now) {
      j_site(s);
      m_ld(M_S0, base, d + 8);
      j_ivar_put(i, BC_TEMP(in->b + 1), now);
      return J.pc + 1;
    }
  }
  if (nm.sent && m->kind != FX_M_DEF && m->kind != FX_M_PROC) return j_generic(in);
  if (m->kind == FX_M_DIRECT) {
    if (j_direct_inline(in, s, fx_sym(c->name), r, base, d)) return J.pc + 1;
    j_settle();
    j_site(s);
    return j_helper(jh_direct, in, s, in->a, 0);
  }
  if (m->kind == FX_M_FFI && m->ffi->kind == FX_FFI_FUNC && in->x == m->ffi->nargs && !block && !hash && !how.ka) {
    j_settle();
    j_site(s);
    return j_helper(jh_ffi, in, s, in->a, J_NO_ENV);
  }
  j_settle();
  j_site(s);
  const uint8_t *to = !k ? NULL : proc ? jm_yield(((const FxProc *)m->proc)->b.node, k, argc, 1, m, NULL) : jm_method(m, k, &how);
  if (!to) return block || hash || how.ka || nm.sent ? j_generic(in) : j_helper(jh_invoke, in, s, in->a, J_NO_ENV);
  s->c.target = to;
  j_at(in->n);
  if (hash) {
    m_ld(M_S1, M_TMP, (in->b + in->x) * (int32_t)sizeof(sp_RbVal) + 8);
    m_sta(&L.kwhash, M_S1);
    m_stai(&fx_flagged_kw, 0);
  }
  m_ld2(M_S0, M_S2, base, d);
  j_run(s, in->b + 1 + nm.sent, block);
  j_state();
  if (block && !J.c.esc) j_escaped(in->a, 0);
  j_unsure(block ? J_LOCALS : 0);
  j_put_value(in->a);
  return J.pc + 1;
}

/* A call on r, a value that the call finds a method of the program or a row of direct.c for. Answers 0 for any other. */
static int j_call_found(const FxInsn *in, sp_RbVal r) {
  const pm_call_node_t *c = (const pm_call_node_t *)in->n;
  const sp_sym sym = fx_sym(c->name);
  JRecv w;
  int usual = 1;
  if (!j_recv(r, &w)) return in->op == BC_CALL && c->receiver ? j_core_by(jh_any, in, NULL, NULL) : j_generic(in);
  const FxMethod *m = fx_side((const pm_node_t *)c)->call.special ? NULL : j_find(fx_sym(c->name), j_to(c), &w, &usual);
  if (usual) {   /* (an alias of a builtin method goes to that) */
    const FxMethod *as = in->op == BC_CALL && c->receiver && in->x <= 3 && !w.sub && !w.single && fx_kept_kind(r) ? fx_find_method(w.k, sym) : NULL;
    if (as && as->kind == FX_M_BUILTIN && as->builtin != FX_NO_SYM && as->owner == w.k && as->vis == FX_VIS_PUBLIC && !as->bound_mod &&
        !fx_trace_shadow_on() && !fx_tp_on && !L.nusing) {
      const int s = js(BC_TEMP(in->b));
      return j_core(in, r, s >= 0 ? J.c.t[s] : J_ANY, NULL, as);
    }
    return j_generic(in);
  }
  if (r.tag != SP_TAG_CLASS && !fx_is_fx_object(r)) m = j_reached(r, m, sym);
  if (m) return j_call_method(in, r, &w, m, 0, (JNamed){ .sym = sym, .to = (uint8_t)j_to(c) });
  if (c->receiver && !c->block) {
    const int s = js(BC_TEMP(in->b)), next = j_call_asks(in, r, &w, sym, s >= 0 ? J.c.t[s] : J_ANY);
    if (next) return next;
  }
  if (r.tag == SP_TAG_CLASS && c->receiver && sym == fx_ops.newm && r.cls_id >= FX_CLS_BASE) {
    const int argc = (int)(c->arguments ? c->arguments->arguments.size : 0);
    if (fx_new_ready(w.k, argc)) return j_call_method(in, r, &w, w.k->new_init, 1, (JNamed){ .sym = sym, .to = (uint8_t)j_to(c) });
  }
  return 0;
}

/* Whether the program has no method and no undef of the name for the values of type t, and the look at that. */
static int j_plain_free(int t, sp_sym sym) {
  return j_unmade(fx_builtin(j_classes[t]), sym) && (t != J_BOOL || j_unmade(fx_builtin("FalseClass"), sym));
}
static void j_plain_site(const FxInsn *in, int t, sp_sym sym) {
  j_free(fx_builtin(j_classes[t]), sym, in);
  if (t == J_BOOL) j_free(fx_builtin("FalseClass"), sym, in);
}

/* A call with no argument on a value of type t that compiled code answers itself, or 0. */
static int j_call_plain(const FxInsn *in, sp_sym sym, int t) {
  const int op = BC_TEMP(in->b);
  const int nilp = sym == fx_ops.nilp, bang = sym == fx_ops.bang;
  int yes = nilp || bang;
  if (in->x) return 0;
  if (t == J_INT) yes |= sym == fx_ops.evenp || sym == fx_ops.oddp || sym == fx_ops.zerop || sym == fx_ops.succ || sym == fx_ops.pred ||
                         sym == fx_ops.neg || sym == fx_ops.to_i || sym == fx_ops.pos || sym == fx_ops.to_f;
  else if (t == J_FLT) yes |= sym == fx_ops.neg || sym == fx_ops.to_f || sym == fx_ops.pos;
  else if (t == J_ARY) yes |= sym == fx_ops.size || sym == fx_ops.length || sym == fx_ops.emptyp;
  if (!yes || !j_plain_free(t, sym)) return 0;
  j_plain_site(in, t, sym);
  if (nilp || (bang && t != J_BOOL)) {
    const int n = j_alloc();
    m_imm(n, t == J_NIL);
    j_def(in->a, J_BOOL, n);
    return J.pc + 1;
  }
  if (bang) {
    const int b = j_g(op), n = j_alloc();
    m_mov(n, b);
    m_alui(M_XOR, n, 1);
    j_def(in->a, J_BOOL, n);
    return J.pc + 1;
  }
  if (t == J_INT) {
    if (sym == fx_ops.evenp || sym == fx_ops.oddp) {
      const int r = j_g(op), n = j_alloc();
      m_mov(n, r);
      m_alui(M_AND, n, 1);
      if (sym == fx_ops.evenp) m_alui(M_XOR, n, 1);
      j_def(in->a, J_BOOL, n);
      return J.pc + 1;
    }
    if (sym == fx_ops.zerop) {
      const int r = j_g(op), n = j_alloc();
      m_test(r, r);
      m_set(CC_EQ, M_S0);
      m_mov(n, M_S0);
      j_def(in->a, J_BOOL, n);
      return J.pc + 1;
    }
    if (sym == fx_ops.succ || sym == fx_ops.pred || sym == fx_ops.neg) {
      const int r = j_g(op), n = j_alloc();
      if (sym == fx_ops.neg) {
        m_mov(n, r);
        m_neg(n);
      } else {
        m_mov(n, r);
        m_alui(sym == fx_ops.succ ? M_ADD : M_SUB, n, 1);
      }
      j_any(CC_O);
      j_def(in->a, J_INT, n);
      return J.pc + 1;
    }
    if (sym == fx_ops.to_i || sym == fx_ops.pos) {
      const int r = j_g(op), n = j_alloc();
      m_mov(n, r);
      j_def(in->a, J_INT, n);
      return J.pc + 1;
    }
    if (sym == fx_ops.to_f) {
      const int r = j_g(op), x = j_xalloc();
      m_i2f(x, r);
      j_def(in->a, J_FLT, x + 16);
      return J.pc + 1;
    }
  }
  if (t == J_FLT) {
    if (sym == fx_ops.neg) {
      const int x = j_x(op), n = j_xalloc();
      m_x2g(M_S0, x);
      m_imm(M_S1, (uint64_t)1 << 63);
      m_alu(M_XOR, M_S0, M_S1);
      m_g2x(n, M_S0);
      j_def(in->a, J_FLT, n + 16);
      return J.pc + 1;
    }
    if (sym == fx_ops.to_f || sym == fx_ops.pos) {
      const int x = j_x(op), n = j_xalloc();
      m_fmov(n, x);
      j_def(in->a, J_FLT, n + 16);
      return J.pc + 1;
    }
  }
  if (t == J_ARY) {
    if (sym == fx_ops.size || sym == fx_ops.length) {
      const int r = j_g(op), n = j_alloc();
      m_ld(n, r, OFF(sp_PolyArray, len));
      j_def(in->a, J_INT, n);
      return J.pc + 1;
    }
    if (sym == fx_ops.emptyp) {
      const int r = j_g(op), n = j_alloc();
      m_cmpmi(r, OFF(sp_PolyArray, len), 0);
      m_set(CC_EQ, M_S0);
      m_mov(n, M_S0);
      j_def(in->a, J_BOOL, n);
      return J.pc + 1;
    }
  }
  return 0;
}

/* k === x for the class k that r is. */
static int j_call_isa(const FxInsn *in, sp_RbVal r) {
  const int x = BC_TEMP(in->b + 1);
  FxClass *k = fx_class_value(r);
  JRecv w;
  if (!k || !j_recv(j_now(x), &w) || w.single || !fx_eqq_ready(k)) return j_generic(in);
  const int s = js(x);
  j_guard(&w, j_base(x), j_disp(x), x, s >= 0 ? J.c.t[s] : J_ANY);
  j_value(in->a, sp_box_bool(j_isa(in, &w, k, 0, BC_TEMP(in->b))));
  return J.pc + 1;
}
static int ji_call(const FxInsn *in) {
  const pm_call_node_t *c = (const pm_call_node_t *)in->n;
  if (J.chain == JC_ANY && c->receiver && !fx_tp_on && !L.nusing) return j_core_by(jh_any, in, NULL, NULL);
  if (J.chain == JC_ANY || fx_tp_on || L.nusing) return j_generic(in);
  if (!c->receiver) {
    const sp_RbVal self = J.f->self;
    const int next = j_call_found(in, self);
    if (next) return next;
    if (!fx_bc_own(c, &fx_side(in->n)->call, self) || !fx_kept_kind(self)) return j_generic(in);
    if (!J.first) return J_WAIT;
    /* (a call in a method of a builtin value: self goes where a call has its receiver) */
    j_copy(M_TMP, j_disp(BC_TEMP(in->b)), M_F, OFF(FxFrame, self));
    j_stored(BC_TEMP(in->b), J_ANY, 0);
    return j_core(in, self, J_ANY, NULL, NULL);
  }
  const int op = BC_TEMP(in->b), t = j_type_of(op);
  if (J.wait) return J_WAIT;
  if (t != J_ANY && !j_made(t, fx_sym(c->name))) {
    int next = j_call_plain(in, fx_sym(c->name), t);
    if (next) return next;
    if (!J.first) return J_WAIT;
    const sp_RbVal r = j_now(op);
    JRecv w;
    if (j_recv(r, &w) && (next = j_call_asks(in, r, &w, fx_sym(c->name), t))) return next;
    return j_core(in, r, t, NULL, NULL);
  }
  if (!J.first) return J_WAIT;
  const sp_RbVal r = j_now(op);
  const int next = j_call_found(in, r);
  if (next) return next;
  if (r.tag == SP_TAG_CLASS && in->x == 1 && fx_sym(c->name) == fx_ops.eqq) return j_call_isa(in, r);
  if (fx_is_fx_object(r) || r.tag == SP_TAG_CLASS) return j_generic(in);
  return j_core(in, r, t, NULL, NULL);
}

/* The operator in as a call, from the temporaries that are free for it (bc_spare). Answers 0 for one that has none. */
static int j_call_op(const FxInsn *in, int at, int to) {
  if (!at || !J.first || J.chain == JC_ANY || fx_tp_on || L.nusing || !PM_NODE_TYPE_P(in->n, PM_CALL_NODE)) return 0;
  const sp_RbVal r = j_now(in->b);
  FxInsn *c = jd_alloc(sizeof *c);
  *c = (FxInsn){ .op = BC_CALL, .x = 1, .a = (uint16_t)to, .b = (uint16_t)(at - 1), .n = in->n };
  J.spare = at - 1;
  ji_move(&(FxInsn){ .op = BC_MOVE, .a = BC_TEMP(at - 1), .b = in->b });
  ji_move(&(FxInsn){ .op = BC_MOVE, .a = BC_TEMP(at), .b = in->c });
  const sp_RbVal arg = j_now(in->c);
  const int next = j_call_found(c, r), s = js(BC_TEMP(at - 1));
  return next ? next : fx_is_fx_object(r) || r.tag == SP_TAG_CLASS ? j_generic(c) : j_core(c, r, s >= 0 ? J.c.t[s] : J_ANY, &arg, NULL);
}
/* Whether the operator in is a call: its operands are no numbers, and no fast path knows them. */
static int j_is_call(const FxInsn *in) {
  const sp_RbVal r = J.first ? j_now(in->b) : sp_box_nil();
  return r.tag == SP_TAG_CLASS || (r.tag == SP_TAG_OBJ && !(in->op == BC_AREF && jh_hash(r)));
}
/* == or != with a Symbol, nil, true or false on the left, which no method of the program answers: the condition, or -1. */
static int j_same(const FxInsn *in, int lt, int op) {
  if ((op != FX_OP_EQ && op != FX_OP_NE) || (lt != J_SYM && lt != J_NIL && lt != J_BOOL) || !j_plain_free(lt, fx_ops.eq) ||
      (op == FX_OP_NE && !j_plain_free(lt, fx_ops.ne))) return -1;
  j_plain_site(in, lt, fx_ops.eq);
  if (op == FX_OP_NE) j_plain_site(in, lt, fx_ops.ne);
  j_same_one(in->b, lt, in->c);
  return op == FX_OP_EQ ? CC_EQ : CC_NE;
}

/* `when` of a case. */
static int ji_when(const FxInsn *in) {
  const int v = in->a, p = in->b;
  if (J.chain == JC_ANY || fx_tp_on || L.nusing) return j_generic(in);
  if (j_const(p)) {
    const sp_RbVal c = J.k->consts[p >> 2];
    if ((c.tag != SP_TAG_SYM && c.tag != SP_TAG_INT && c.tag != SP_TAG_NIL && c.tag != SP_TAG_BOOL) || c.v.i != (int32_t)c.v.i) return j_generic(in);
    const int t = j_type(c), of = js(v) >= 0 && J.c.t[js(v)] != J_ANY ? J.c.t[js(v)] : J_ANY;
    if (c.tag == SP_TAG_INT) {   /* (a Float can be equal) */
      if ((jm.off & FX_FAST_INT) || j_type_of(v) != J_INT) return J.wait ? J_WAIT : j_generic(in);
    } else if (!j_plain_free(t, fx_ops.eqq) || (c.tag != SP_TAG_SYM && !j_plain_free(t, fx_ops.eq))) {
      return j_generic(in);
    } else {
      j_plain_site(in, t, fx_ops.eqq);
      if (c.tag != SP_TAG_SYM) j_plain_site(in, t, fx_ops.eq);
      if (of != J_ANY && of != t) return J.pc + 1;
      if (of == J_ANY) {
        const sp_RbVal now = J.first ? j_now(v) : sp_box_nil();
        m_ld32(M_S0, j_base(v), j_disp(v));
        m_alui(M_XOR, M_S0, c.tag);
        if (t != J_NIL) {
          m_ld(M_S1, j_base(v), j_disp(v) + 8);
          m_alui(M_XOR, M_S1, (int32_t)c.v.i);
          m_alu(M_OR, M_S0, M_S1);
        } else {
          m_test(M_S0, M_S0);
        }
        return j_branch(CC_EQ, in->j, J.pc + 1, J.first ? now.tag == c.tag && (t == J_NIL || now.v.i == c.v.i) : -1);
      }
      if (t == J_NIL) return in->j;
    }
    const int taken = J.first ? j_now(v).v.i == c.v.i : -1, r = j_g(v);
    m_alui(M_CMP, r, (int32_t)c.v.i);
    return j_branch(CC_EQ, in->j, J.pc + 1, taken);
  }
  if (!J.first) return J_WAIT;
  FxClass *k = fx_class_value(j_now(p));
  const sp_RbVal r = j_now(v);
  JRecv w;
  if (!k || !j_recv(r, &w) || w.single || !fx_eqq_ready(k)) return j_generic(in);
  const int s = js(v);
  j_guard(&w, j_base(v), j_disp(v), v, s >= 0 ? J.c.t[s] : J_ANY);
  return j_isa(in, &w, k, 0, p) ? in->j : J.pc + 1;
}

/* ---- super ---- */

/* What super finds from the method m in the frame of a value of the kind w (fx_super_to). */
static const FxMethod *j_super_of(const JRecv *w, const FxMethod *m, const FxEntry *entry, unsigned gen, const FxEntry **at) {
  *at = NULL;
  return fx_find_super(w->tag == SP_TAG_CLASS ? fx_meta_find(w->k) : w->k, m, entry, gen, at);
}
static sp_RbVal jh_super(FxFrame *f, const FxInsn *in, sp_RbVal *temps) {
  f->at = in->n;
  return fx_bc_super(f, in->n, in->x, in->c, &temps[in->b]);
}
/* Whether the initialize of Object is what the program sees above the class of v: it does nothing. */
static int j_plain_init(sp_RbVal v) {
  FxClass *k = fx_class_of(v);
  return v.tag == SP_TAG_OBJ && fx_is_fx_object(v) && !fx_is_native_obj(v) && !fx_is_exc(v) && !fx_bsub_tail(v) && !fx_record_of(k) &&
         fx_queue_kind(k) == 1 && fx_is_a(v, L.object) && fx_bsub_unview(v).cls_id == v.cls_id;
}

/* ---- super with no method of the program above: the builtin one, past the search of fx_super_builtin ---- */

static sp_RbVal jh_super_init(FxFrame *f, const FxInsn *in, sp_RbVal *temps) {
  f->at = in->n;
  L.kwhash = NULL;
  fx_flagged_kw = NULL;
  return fx_builtin_initialize(f->self, in->x, &temps[in->b], f->block);
}
static sp_RbVal jh_super_responds(FxFrame *f, const FxInsn *in, sp_RbVal *temps) {
  const sp_RbVal *v = &temps[in->b];
  if (v[0].tag != SP_TAG_SYM || f->block) return jh_super(f, in, temps);
  f->at = in->n;
  L.kwhash = NULL;
  return sp_box_bool(fx_responds_kept(fx_lookup_class(f->self), 0, f->self, (sp_sym)v[0].v.i, in->x == 2 && sp_poly_truthy(v[1])));
}
static sp_RbVal jh_super_eqq(FxFrame *f, const FxInsn *in, sp_RbVal *temps) {
  return sp_box_bool(fx_is_a(temps[in->b], fx_class_value(f->self)));
}
/* (a key that is not there is left to the search: default can be a method of the program) */
static sp_RbVal jh_super_aref(FxFrame *f, const FxInsn *in, sp_RbVal *temps) {
  sp_RbVal v;
  if (!fx_hash_plain_key(temps[in->b])) return jh_super(f, in, temps);
  f->at = in->n;
  return fx_hash_sub_at((sp_PolyPolyHash *)f->self.v.p, fx_lookup_class(f->self), temps[in->b], &v) ? v : jh_super(f, in, temps);
}
static sp_RbVal jh_super_aset(FxFrame *f, const FxInsn *in, sp_RbVal *temps) {
  const sp_RbVal *v = &temps[in->b];
  if (sp_gc_is_frozen(f->self.v.p) || sp_hash_iter_active(f->self.v.p) || !fx_hash_plain_key(v[0])) return jh_super(f, in, temps);
  f->at = in->n;
  sp_PolyPolyHash_set((sp_PolyPolyHash *)f->self.v.p, v[0], v[1]);
  return v[1];
}
static sp_RbVal jh_super_key(FxFrame *f, const FxInsn *in, sp_RbVal *temps) {
  if (!fx_hash_plain_key(temps[in->b])) return jh_super(f, in, temps);
  f->at = in->n;
  return sp_box_bool(fx_hash_has((sp_PolyPolyHash *)f->self.v.p, temps[in->b]));
}
/* The one of them for the method m that calls super on r with argc arguments, or NULL. */
static const void *j_super_builtin(const FxMethod *m, sp_RbVal r, int argc) {
  const char *name = sp_sym_to_s(m->orig != FX_NO_SYM ? m->orig : m->name);
  if (fx_is_fx_object(r) && !fx_is_a(r, L.object)) return NULL;
  if (!strcmp(name, "initialize")) return jh_super_init;
  if (r.tag == SP_TAG_CLASS) {
    const FxClass *k = fx_class_value(r);
    return argc == 1 && !strcmp(name, "===") && k && !k->attached && !k->singleton && (m->single || m->owner->is_module) ? jh_super_eqq : NULL;
  }
  if (m->single || (!m->owner->is_module && m->owner->cls_id < FX_CLS_BASE)) return NULL;
  if (fx_is_fx_object(r))
    return (argc == 1 || argc == 2) && !strcmp(name, "respond_to?") && fx_direct_where(fx_lookup_class(r)) == FX_DW_OBJ ? jh_super_responds : NULL;
  if (!fx_is_hash(r) || !fx_hashsub_of(r)) return NULL;
  if (argc == 2 && !strcmp(name, "[]=")) return jh_super_aset;
  if (argc != 1) return NULL;
  if (!strcmp(name, "[]")) return jh_super_aref;
  return !strcmp(name, "key?") || !strcmp(name, "has_key?") || !strcmp(name, "include?") || !strcmp(name, "member?") ? jh_super_key : NULL;
}

static int ji_super(const FxInsn *in) {
  const FxFrame *f = J.f;
  const sp_RbVal r = f->self;
  const FxMethod *m = f->method;
  const int argc = in->x, nkw = in->c;
  const pm_arguments_node_t *a = PM_NODE_TYPE_P(in->n, PM_SUPER_NODE) ? ((const pm_super_node_t *)in->n)->arguments : NULL;
  const int hash = !nkw && a && argc && PM_NODE_TYPE_P(a->arguments.nodes[argc - 1], PM_KEYWORD_HASH_NODE);
  JRecv w;
  if (J.chain == JC_ANY || fx_tp_on || L.nusing || !m || f->gen != fx_methods_gen || !j_recv(r, &w) || w.single) return j_generic(in);
  if (!J.first) return J_WAIT;
  const FxEntry *at;
  const FxMethod *up = j_super_of(&w, m, f->entry, f->gen, &at);
  if (up && up->kind == FX_M_DEF && fx_def_short(up->def)) return J_LATE;   /* (as in j_call_method) */
  JHow how = { .entry = at, .argc = (uint8_t)argc, .gap = nkw != 0, .single = r.tag == SP_TAG_CLASS, .hash = (uint8_t)hash, .block = 1 };
  FxKwArgs ka;
  const FxShape *sh = nkw && up && up->kind == FX_M_DEF ? fx_method_shape(up) : NULL;
  if (sh) {
    ka = fx_bc_super_kw(f, in->n, nkw, NULL);
    ka.map = fx_kw_map(&ka, sh);
    if (ka.map) how.ka = &ka;
  }
  const FxCode *k = up && up->kind == FX_M_DEF && (!nkw || how.ka) ? j_code_of(up, &how) : NULL;
  const int none = !up && !at && !argc && !nkw && j_plain_init(r) &&
                   !strcmp(sp_sym_to_s(m->orig != FX_NO_SYM ? m->orig : m->name), "initialize");
  const void *const row = !up && !at && !none && !nkw && !hash ? j_super_builtin(m, r, argc) : NULL;
  if (!k && !none && !row) return j_generic(in);
  if (w.tag != SP_TAG_OBJ || w.cls < FX_CLS_BASE || J.c.self_cls != w.cls) {
    j_guard(&w, M_F, OFF(FxFrame, self), -1, J_ANY);
    if (w.tag == SP_TAG_OBJ && w.cls >= FX_CLS_BASE) J.c.self_cls = w.cls;
  }
  m_imm(M_S0, (uintptr_t)m);
  m_alum(M_CMP, M_S0, M_F, OFF(FxFrame, method));
  j_not(CC_NE);
  m_imm(M_S0, (uintptr_t)f->entry);
  m_alum(M_CMP, M_S0, M_F, OFF(FxFrame, entry));
  j_not(CC_NE);
  m_lda32(M_S0, &fx_methods_gen);
  m_cmpm32(M_S0, M_F, OFF(FxFrame, gen));
  j_any(CC_NE);
  JSite *s = jd_alloc(sizeof *s);
  *s = (JSite){ .c = { .w = w, .kind = JS_SUPER, .in = in, .m = up, .at = at, .from = m, .from_at = f->entry,
                         .sym = m->orig != FX_NO_SYM ? m->orig : m->name } };
  if (none) {
    j_site(s);
    j_value(in->a, sp_box_nil());
    return J.pc + 1;
  }
  if (row) {
    j_site(s);
    return j_helper(row, in, NULL, in->a, 0);
  }
  s->c.re = fx_re_matches(up);
  j_settle();
  j_site(s);
  const uint8_t *to = jm_method(up, k, &how);
  if (!to) return j_generic(in);
  s->c.target = to;
  j_at(in->n);
  if (hash) {
    m_ld(M_S1, M_TMP, (in->b + argc - 1) * (int32_t)sizeof(sp_RbVal) + 8);
    m_sta(&L.kwhash, M_S1);
    m_stai(&fx_flagged_kw, 0);
  }
  m_ld2(M_S0, M_S2, M_F, OFF(FxFrame, self));
  m_lea(m_arg[1], M_TMP, in->b * (int32_t)sizeof(sp_RbVal));
  m_ld(M_FAR, M_F, OFF(FxFrame, block));
  m_calla(&s->c.target);
  j_state();
  j_unsure(0);
  j_put_value(in->a);
  return J.pc + 1;
}

/* ---- calls with a block, and yield ---- */

static const uint8_t *jm_loop(const pm_node_t *n, const FxCode *k, int kind, const char *name, int inside);
/* (fx_block_plain has looked at the block) */
static int j_block_params(const pm_node_t *n) { return fx_side(n)->want; }

static int j_loop_kind(const char *cls, const char *name, int argc) {
  for (int kind = 0; kind < JL_KINDS; kind++) {
    if (*jl_kinds[kind].cls != *cls || jl_kinds[kind].argc != argc) continue;
    for (int i = 0; i < 3 && jl_kinds[kind].names[i]; i++)
      if (!strcmp(jl_kinds[kind].names[i], name)) return kind;
  }
  return -1;
}
/* Which of its names it is: the one of the table lives as long as the code. */
static int j_loop_alias(int kind, const char *name) { return jl_kinds[kind].names[1] && !strcmp(jl_kinds[kind].names[1], name); }
/* Whether the program has no method of its own for the loop kind of the site. */
static int j_loop_free(int kind, sp_sym sym) {
  if (kind == JL_NEW) {
    FxClass *a = fx_builtin("Array");
    const FxMethod *m = fx_find_smethod(a, sym) ? NULL : fx_direct_on_class(a, fx_class_box(a), sym, 0);
    return m && ((const FxDirect *)m->cfn)->fn == fx_d_new_core;
  }
  const FxClass *c = fx_builtin(jl_kinds[kind].cls);
  return j_unmade(c, sym) && (kind < JL_INDEX || !fx_find_method(c, fx_ops.each));
}
static int jh_int_range(sp_RbVal v) {
  const sp_Range *g = (const sp_Range *)v.v.p;
  return fx_is_range(v) && !fx_bsub_tail(v) && !g->nobeg && !g->noend && (unsigned long long)g->step <= 1 && !g->fe && g->last < INT64_MAX;
}

/* Whether a call of sym with argc arguments on r is Array.new(n). */
static int j_makes_array(sp_RbVal r, sp_sym sym, int argc) {
  return r.tag == SP_TAG_CLASS && sym == fx_ops.newm && argc == 1 && fx_class_value(r) == fx_builtin("Array") && j_loop_free(JL_NEW, sym);
}
/* A loop of a builtin method over the block literal of the call, on a value of type t, as r is one. */
static int j_call_loop(const FxInsn *in, sp_RbVal r, int t) {
  const pm_call_node_t *c = (const pm_call_node_t *)in->n;
  const int argc = in->x, op = BC_TEMP(in->b);
  const sp_sym sym = fx_sym(c->name);
  const char *name = sp_sym_to_s(sym);
  const char *cls = t == J_INT ? "Integer" : t == J_ARY ? "Array" : t != J_ANY ? NULL : j_makes_array(r, sym, argc) ? "Class"
                    : jh_int_range(r) ? "Range" : NULL;
  if (!cls || !PM_NODE_TYPE_P(c->block, PM_BLOCK_NODE) || fx_side(in->n)->call.kwf) return j_generic(in);
  const int kind = j_loop_kind(cls, name, argc);
  const FxCode *k = kind >= 0 && j_loop_free(kind, sym) ? j_block_code(c->block, J.f, JK_REGS | (JL_ONE(kind) ? JK_PAIR : 0)) : NULL;
  if (!k) return j_generic(in);
  if (argc && j_type_of(BC_TEMP(in->b + 1)) != J_INT) return J.wait ? J_WAIT : j_generic(in);
  if (kind == JL_NEW) {
    m_cmpm32i(M_TMP, j_disp(op), SP_TAG_CLASS);
    j_not(CC_NE);
    m_cmpm32i(M_TMP, j_disp(op) + 4, r.cls_id);
    j_not(CC_NE);
    m_alui(M_CMP, j_g(BC_TEMP(in->b + 1)), 1 << 20);   /* (a larger or a negative size) */
    j_any(CC_A);
  } else if (argc) {
    const int e = j_g(BC_TEMP(in->b + 1));   /* (the end of the loop is one more) */
    m_imm(M_S0, INT64_MAX);
    m_alu(M_CMP, M_S0, e);
    j_any(CC_EQ);
    m_neg(M_S0);
    m_alui(M_SUB, M_S0, 1);
    m_alu(M_CMP, M_S0, e);
    j_any(CC_EQ);
  }
  JSite *s = jd_alloc(sizeof *s);
  *s = (JSite){ .c = { .kind = JS_LOOP + kind, .sym = fx_sym(c->name), .of = fx_builtin(kind == JL_NEW ? "Array" : jl_kinds[kind].cls) } };
  j_settle();
  if (kind == JL_RANGE) {
    m_ld(m_arg[0], M_TMP, j_disp(op));
    m_ld(m_arg[1], M_TMP, j_disp(op) + 8);
    m_call(jh_int_range);
    m_test32(M_S0, M_S0);
    j_any(CC_EQ);
  }
  j_site(s);
  const uint8_t *to = jm_loop(c->block, k, kind, name, 0);
  if (!to) return j_generic(in);
  uint8_t *none = NULL;
  if (kind == JL_EACH || kind == JL_INDEX) {   /* (nothing to do for an empty Array) */
    m_ld(M_S2, M_TMP, j_disp(op) + 8);
    m_ld(M_S0, M_TMP, j_disp(op));
    m_cmpmi(M_S2, OFF(sp_PolyArray, len), 0);
    none = m_jcc(CC_EQ);
  }
  j_at(in->n);
  m_lea(m_arg[1], M_TMP, j_disp(op));
  m_calls(to);
  j_state();
  if (!J.c.esc) j_escaped(in->a, 0);
  j_unsure(J_LOCALS);
  if (none) m_patch(none, mc);
  j_put_value(in->a);
  return J.pc + 1;
}

/* A call with `&expr` whose value needs no to_proc of the program, which could change the method that the call finds.
   Answers 0 when it is another value now. */
static int j_block_arg(const FxInsn *in) {
  if (!bc_block_value(((const pm_call_node_t *)in->n)->block)) return 1;
  const int op = BC_TEMP(in->b + in->x + 1), t = j_type_of(op);
  if (t == J_SYM || t == J_NIL) return 1;
  if (t != J_ANY) return 0;
  if (J.wait) return 1;
  uint8_t *ok[3];
  m_ld32(M_S0, M_TMP, j_disp(op));
  m_alui(M_CMP, M_S0, SP_TAG_NIL);
  ok[0] = m_jcc(CC_EQ);
  m_alui(M_CMP, M_S0, SP_TAG_SYM);
  ok[1] = m_jcc(CC_EQ);
  m_alui(M_CMP, M_S0, SP_TAG_OBJ);
  j_any(CC_NE);
  m_lds32(M_S0, M_TMP, j_disp(op) + 4);
  m_alui(M_CMP, M_S0, SP_BUILTIN_PROC);
  ok[2] = m_jcc(CC_EQ);
  m_alui(M_CMP, M_S0, SP_BUILTIN_METHOD);
  j_any(CC_NE);
  for (int i = 0; i < 3; i++) m_patch(ok[i], mc);
  return 1;
}

/* A send of a Symbol to an object of the program whose class has a method of that name, and none named send. Answers 0
   for any other. */
static int j_call_send(const FxInsn *in) {
  const pm_call_node_t *c = (const pm_call_node_t *)in->n;
  const FxCallCache *cc = &fx_side(in->n)->call;
  const char *name = sp_sym_to_s(fx_sym(c->name));
  const int public = !strcmp(name, "public_send"), op = BC_TEMP(in->b + 1);
  if (!cc->special || cc->kwf || !in->x || (!public && strcmp(name, "send") && strcmp(name, "__send__"))) return 0;
  if (PM_NODE_TYPE_P(c->arguments->arguments.nodes[0], PM_KEYWORD_HASH_NODE)) return 0;
  const int t = j_type_of(op);
  if (t != J_ANY && t != J_SYM) return 0;
  if (J.wait || !J.first) return J_WAIT;
  const sp_RbVal r = c->receiver ? j_now(BC_TEMP(in->b)) : J.f->self, to = j_now(op);
  JRecv w;
  int usual;
  if (to.tag != SP_TAG_SYM || r.tag != SP_TAG_OBJ || !fx_is_fx_object(r) || !j_recv(r, &w) || !fx_has_kernel(w.k)) return 0;
  const sp_sym sym = (sp_sym)to.v.i;
  const JNamed nm = { .sym = sym, .to = public ? 2 : 1, .sent = 1 };
  if (fx_call_special(sp_sym_to_s(sym)) || !j_unmade(w.k, fx_sym(c->name))) return 0;
  const FxMethod *m = j_find(sym, nm.to, &w, &usual);
  if (!m || usual || (m->kind != FX_M_DEF && m->kind != FX_M_PROC && m->kind != FX_M_READER)) return 0;
  if (m->kind == FX_M_DEF && fx_def_short(m->def)) return J_LATE;   /* (as in j_call_method) */
  if (t == J_ANY) {
    m_cmpm32i(M_TMP, j_disp(op), SP_TAG_SYM);
    j_not(CC_NE);
    m_cmpmi(M_TMP, j_disp(op) + 8, sym);
  } else {
    m_alui(M_CMP, j_g(op), sym);
  }
  j_not(CC_NE);
  j_settle();
  j_free_of(&w, fx_sym(c->name), in);
  return j_call_method(in, r, &w, m, 0, nm);
}
static int ji_call_block(const FxInsn *in) {
  const pm_call_node_t *c = (const pm_call_node_t *)in->n;
  if (J.chain == JC_ANY || fx_tp_on || L.nusing || PM_NODE_FLAG_P(in->n, PM_CALL_NODE_FLAGS_ATTRIBUTE_WRITE)) return j_generic(in);
  if (!j_block_arg(in)) return j_generic(in);
  if (J.wait) return J_WAIT;
  const int sent = j_call_send(in);
  if (sent) return sent;
  if (!c->receiver) {
    const int next = j_call_found(in, J.f->self);
    return next ? next : j_generic(in);
  }
  const int op = BC_TEMP(in->b), t = j_type_of(op);
  if (J.wait || (!J.first && (t == J_ANY || j_made(t, fx_sym(c->name))))) return J_WAIT;
  if (t != J_ANY && !j_made(t, fx_sym(c->name))) return c->block ? j_call_loop(in, sp_box_nil(), t) : j_generic(in);
  const sp_RbVal r = j_now(op);
  if (c->block && PM_NODE_TYPE_P(c->block, PM_BLOCK_NODE) && j_makes_array(r, fx_sym(c->name), in->x)) return j_call_loop(in, r, t);
  const int next = j_call_found(in, r);
  if (next) return next;
  JRecv w;
  if (c->block && PM_NODE_TYPE_P(c->block, PM_BLOCK_NODE) && in->x == 1 && jh_hash(r) && !strcmp(sp_sym_to_s(fx_sym(c->name)), "fetch") &&
      !PM_NODE_TYPE_P(c->arguments->arguments.nodes[0], PM_KEYWORD_HASH_NODE) && j_recv(r, &w) && !w.sub && !w.single && j_unmade(w.k, fx_sym(c->name))) {
    j_guard(&w, M_TMP, j_disp(op), op, t);
    j_settle();
    j_free_of(&w, fx_sym(c->name), in);
    return j_helper(jh_fetch, in, NULL, in->a, J_LOCALS);
  }
  return c->block ? j_call_loop(in, r, t) : j_generic(in);
}

static int ji_yield(const FxInsn *in) {
  const pm_arguments_node_t *a = ((const pm_yield_node_t *)in->n)->arguments;
  const int argc = in->x;
  if (J.chain == JC_ANY || fx_tp_on || L.nusing || (argc && PM_NODE_TYPE_P(a->arguments.nodes[argc - 1], PM_KEYWORD_HASH_NODE))) return j_generic(in);
  if (!J.first) return J_WAIT;
  const FxBlock *b = J.f->block;
  const FxCode *k = b && !b->cfn && !b->lambda && fx_frame_live(b) ? j_block_code(b->node, b->home, 0) : NULL;
  if (!k || (argc == 1 && j_block_params(b->node) > 1)) return j_generic(in);
  m_ld(M_S0, M_F, OFF(FxFrame, block));
  m_test(M_S0, M_S0);
  j_not(CC_EQ);
  m_imm(M_S1, (uintptr_t)b->node);
  m_alum(M_CMP, M_S1, M_S0, OFF(FxBlock, node));
  j_not(CC_NE);
  m_testm32i(M_S0, OFF(FxBlock, depth) + 4, jh_lambda);
  j_any(CC_NE);
  /* (a block whose scope has returned is that of a Proc, which has the scope on the heap) */
  m_cmpa32i(&fx_tp_on, 0);
  j_any(CC_NE);
  j_settle();
  const uint8_t *to = jm_yield(b->node, k, argc, 0, NULL, NULL);
  if (!to) return j_generic(in);
  j_at(in->n);
  m_ld(M_S0, M_F, OFF(FxFrame, block));
  m_lea(m_arg[1], M_TMP, in->b * (int32_t)sizeof(sp_RbVal));
  m_calls(to);
  j_state();
  if (!J.c.esc) j_escaped(in->a, 0);
  j_unsure(0);
  j_put_value(in->a);
  return J.pc + 1;
}

/* ---- the rest ---- */

static int ji_constant(const FxInsn *in) {
  JPc *at = &J.j->pc[J.pc];
  if (!(at->site & ~1u)) {
    JSite *s = jd_alloc(sizeof *s);
    memset(s, 0, sizeof *s);
    at->site |= JOFF(s);
  }
  JSite *s = JD(JSite, at->site & ~1u);
  if (J.chain == JC_ANY) return j_helper(jh_constant, in, s, in->a, in->op == BC_CPATH ? J_LOCALS : 0);
  m_lda(M_S0, &fx_gens);
  m_cmpa(M_S0, &s->k.gens);
  j_any(CC_NE);
  m_ld(M_S0, M_F, OFF(FxFrame, nest));
  m_cmpa(M_S0, &s->k.nest);
  j_any(CC_NE);
  m_ld(M_S0, M_F, OFF(FxFrame, cref));
  m_cmpa(M_S0, &s->k.cref);
  j_any(CC_NE);
  m_ld16a(0, &s->k.v);
  m_st16(j_base(in->a), j_disp(in->a), 0);
  if (J.c.esc && !(in->a & 3)) j_env_wb();
  const sp_RbVal *kept = jh_const_kept(J.f, in->n);
  j_stored(in->a, J_ANY, kept ? j_type(*kept) : 0);
  return J.pc + 1;
}

/* A turn of a loop: the polls of fx_poll. */
static void j_polls(uint8_t **at) {
  m_cmpa32i((const void *)&sp_safepoint_flag, 0);
  at[0] = m_jcc(CC_NE);
#ifdef SP_THREADS
  m_cmpa32i((const void *)&fx_lock_waiters, 0);
#endif
  at[1] = m_jcc(CC_NE);   /* (without threads the flags are those of the compare before: equal) */
  m_cmpa32i((const void *)&sp_fin_pending_flag, 0);
  at[2] = m_jcc(CC_NE);
  m_cmpa32i((const void *)&sp_sig_pending_flag, 0);
  at[3] = m_jcc(CC_NE);
}
static int ji_loop(const FxInsn *in) {
  uint8_t *at[4];
  if (J.chain == JC_ANY) return j_helper(jh_loop, in, NULL, -1, 0);
  j_polls(at);
  for (int i = 0; i < 4; i++) j_else(at[i], JC_ANY);
  return J.pc + 1;
}

/* The instruction for values of any type, by its helper in C. */
static int j_generic(const FxInsn *in) {
  switch (in->op) {
  case BC_ADD: case BC_SUB: case BC_MUL: case BC_DIV: case BC_MOD: case BC_LT: case BC_LE: case BC_GT: case BC_GE: case BC_EQ:
  case BC_NE: case BC_AND: case BC_OR: case BC_XOR: case BC_SHL: case BC_SHR:
    return j_helper(jh_binary, in, J.k, in->a, 0);
  case BC_AREF: return j_helper(jh_aref, in, J.k, in->a, 0);
  case BC_JLT: case BC_JLE: case BC_JGT: case BC_JGE: case BC_JEQ: case BC_JNE: return j_helper_jump(jh_compare, in, J.k);
  case BC_WHEN: return j_helper_jump(jh_when, in, J.k);
  case BC_ASET: return j_helper(jh_aset, in, J.k, -1, 0);
  case BC_ARRAY: return j_helper(jh_array, in, NULL, in->a, J_CTL_OK);
  case BC_CALL: return j_helper(jh_call, in, NULL, in->a, 0);
  case BC_CALLB: return j_helper(jh_call_block, in, NULL, in->a, J_LOCALS);
  case BC_YIELD: return j_helper(jh_yield, in, NULL, in->a, 0);
  case BC_SUPER: return j_helper(jh_super, in, NULL, in->a, 0);
  case BC_CALLV: return j_helper(jh_call_gather, in, NULL, in->a, J_LOCALS);
  case BC_HASH: return j_helper(jh_hash_lit, in, J.k, in->a, in->j || !in->x ? J_CTL_OK : 0);
  case BC_HADD: return j_helper(jh_hash_add, in, J.k, -1, 0);
  case BC_TOS: return j_helper(jh_to_s, in, NULL, in->a, 0);
  case BC_STRCAT: return j_helper(jh_strcat, in, NULL, in->a, 0);
  default: break;
  }
  switch (PM_NODE_TYPE(in->n)) {
  case PM_BEGIN_NODE: return j_helper(jh_begin, in, NULL, in->a, J_LOCALS);
  case PM_CLASS_VARIABLE_READ_NODE: return j_helper(jh_cvar, in, NULL, in->a, J_NO_ENV);
  default: return j_helper(jh_eval, in, NULL, in->a, J_LOCALS);
  }
}

/* A part of an interpolated literal: a String stays as it is. */
static int ji_to_s(const FxInsn *in) {
  const int op = in->a, s = js(op), cls = !in->x ? SP_BUILTIN_STRBUF : in->x == BC_LIST ? SP_BUILTIN_POLY_ARRAY : SP_BUILTIN_POLY_POLY_HASH;
  if (in->x == BC_LIST && s >= 0 && J.c.t[s] == J_ARY) return J.pc + 1;
  if (J.chain == JC_ANY || (s >= 0 && J.c.t[s] != J_ANY)) return j_generic(in);
  if (J.first) {
    const sp_RbVal v = j_now(op);
    if (v.tag != SP_TAG_OBJ || v.cls_id != cls) return j_generic(in);
  }
  m_cmpm32i(j_base(op), j_disp(op), SP_TAG_OBJ);
  j_any(CC_NE);
  m_cmpm32i(j_base(op), j_disp(op) + 4, cls);
  j_any(CC_NE);
  return J.pc + 1;
}

static int j_insn(const FxInsn *in) {
  if (J.chain == JC_ANY && ((in->op >= BC_ADD && in->op <= BC_ASET) || (in->op >= BC_JLT && in->op <= BC_JNE))) return j_generic(in);
  switch (in->op) {
  case BC_MOVE: return ji_move(in);
  case BC_GETUP: return ji_getup(in);
  case BC_SETUP: return ji_setup(in);
  case BC_SELF:
    j_copy(j_base(in->a), j_disp(in->a), M_F, OFF(FxFrame, self));
    if (J.c.esc && !(in->a & 3)) j_env_wb();
    j_stored(in->a, J_ANY, 0);
    return J.pc + 1;
  case BC_IVGET: return ji_ivget(in);
  case BC_DEFIV: return ji_defiv(in);
  case BC_IVSET: return ji_ivset(in);
  case BC_AREF: return ji_aref(in);
  case BC_ASET: return ji_aset(in);
  case BC_JMP: return in->j;
  case BC_LOOP: return ji_loop(in);
  case BC_JT: return ji_truth(in, 1);
  case BC_JF: return ji_truth(in, 0);
  case BC_JLT: case BC_JLE: case BC_JGT: case BC_JGE: case BC_JEQ: case BC_JNE: return ji_compare(in);
  case BC_CALL: return ji_call(in);
  case BC_JNIL: return ji_jnil(in);
  case BC_CONSTANT: case BC_CPATH: return ji_constant(in);
  case BC_AT:
    j_at(in->n);
    return J.pc + 1;
  case BC_RET: return ji_ret(in);
  case BC_CALLB: return ji_call_block(in);
  case BC_YIELD: return ji_yield(in);
  case BC_SUPER: return ji_super(in);
  case BC_STRING: {
    const pm_string_t *t = &((const pm_string_node_t *)in->n)->unescaped;
    if (in->x) {
      j_value(in->a, fx_frozen_literal(pm_string_source(t), pm_string_length(t)));   /* (fx_lits keeps it) */
      return J.pc + 1;
    }
    j_settle();
    m_imm(m_arg[0], (uintptr_t)pm_string_source(t));
    m_imm(m_arg[1], pm_string_length(t));
    m_call(fx_new_string);
    j_put_value(in->a);
    return J.pc + 1;
  }
  case BC_REGEXP:
    if (!fx_side(in->n)->re) return j_helper(jh_regexp, in, NULL, in->a, J_CTL_OK);
    j_value(in->a, fx_re_box(fx_side(in->n)->re));   /* (the node keeps it) */
    return J.pc + 1;
  case BC_WHEN: return ji_when(in);
  case BC_ARRAY: case BC_EVAL: case BC_CALLV: case BC_HASH: case BC_HADD: case BC_STRCAT: return j_generic(in);
  case BC_TOS: return ji_to_s(in);
  case BC_SPREAD: return j_helper(jh_spread, in, NULL, -1, 0);
  case BC_UNPACK: return ji_unpack(in);
  case BC_LEAVE: return ji_leave(in);
  default: return ji_binary(in);
  }
}

/* ---- a piece ---- */

/* The temporaries that an instruction reads and writes, as bits. */
static uint32_t jl_bit(int op) { return (op & 3) == 1 && op >> 2 < 32 ? 1u << (op >> 2) : 0; }
static uint32_t jl_range(int from, int n) {
  uint32_t u = 0;
  for (int i = from; i < from + n && i < 32; i++) u |= 1u << i;
  return u;
}
static void jl_uses(const FxInsn *in, uint32_t *use, uint32_t *def) {
  *use = *def = 0;
  switch (in->op) {
  case BC_MOVE: *use = jl_bit(in->b); *def = jl_bit(in->a); break;
  case BC_SETUP: case BC_IVSET: case BC_JT: case BC_JF: case BC_JNIL: case BC_RET: case BC_LEAVE:
    *use = jl_bit(in->b);
    break;
  case BC_ASET: *use = jl_bit(in->a) | jl_bit(in->b) | jl_bit(in->c); break;
  case BC_JLT: case BC_JLE: case BC_JGT: case BC_JGE: case BC_JEQ: case BC_JNE: *use = jl_bit(in->b) | jl_bit(in->c); break;
  case BC_WHEN: case BC_SPREAD: *use = jl_bit(in->a) | jl_bit(in->b); break;
  case BC_CALL: *use = jl_range(in->b, in->x + 1); *def = jl_bit(in->a); break;
  case BC_CALLB: *use = jl_range(in->b, in->x + 1 + (bc_block_value(((const pm_call_node_t *)in->n)->block) != NULL)); *def = jl_bit(in->a); break;
  case BC_UNPACK: *use = jl_bit(in->b); *def = jl_range(in->a >> 2, in->x); break;
  case BC_CALLV: *use = jl_range(in->b, 1 + in->c + in->x); *def = jl_bit(in->a); break;
  case BC_HASH: *use = jl_range(in->b, in->j ? in->x : 2 * in->x); *def = jl_bit(in->a); break;
  case BC_HADD: *use = jl_bit(in->a) | jl_bit(in->b) | jl_bit(in->c); break;
  case BC_TOS: *use = *def = jl_bit(in->a); break;
  case BC_STRCAT: *use = jl_range(in->b, in->x); *def = jl_bit(in->a); break;
  case BC_YIELD: case BC_ARRAY: *use = jl_range(in->b, in->x); *def = jl_bit(in->a); break;
  case BC_SUPER: *use = jl_range(in->b, in->c ? in->x + 1 + in->c : in->x); *def = jl_bit(in->a); break;
  case BC_JMP: case BC_LOOP: case BC_AT: break;
  case BC_GETUP: case BC_SELF: case BC_IVGET: case BC_DEFIV: case BC_CONSTANT: case BC_CPATH: case BC_EVAL: case BC_STRING:
  case BC_REGEXP:
    *def = jl_bit(in->a);
    break;
  default: *use = jl_bit(in->b) | jl_bit(in->c); *def = jl_bit(in->a);
  }
}
static int jl_jumps(int op) {
  return op == BC_JMP || op == BC_JT || op == BC_JF || (op >= BC_JLT && op <= BC_JNE) || op == BC_JNIL || op == BC_WHEN;
}
/* Which temporaries an instruction or one after it still reads. A name of the call that has no receiver is written
   by the call, so its slot counts as read: no harm. */
static void jl_live(FxJit *j, const FxCode *k) {
  for (int more = 1; more;) {
    more = 0;
    for (int i = k->n - 1; i >= 0; i--) {
      const FxInsn *in = &k->in[i];
      uint32_t use, def, out = in->op == BC_RET || in->op == BC_LEAVE || in->op == BC_JMP || i + 1 == k->n ? 0 : j->pc[i + 1].live;
      if (jl_jumps(in->op)) {
        out |= j->pc[in->j].live;
        j->pc[in->j].site |= 1;
      }
      jl_uses(in, &use, &def);
      const uint32_t live = (out & ~def) | use;
      if (live != j->pc[i].live) { j->pc[i].live = live; more = 1; }
    }
  }
}

static void j_block(int pc, int chain) {
  const int ns = jns();
  JBlk *b = jd_alloc(sizeof *b + 2 * (size_t)ns);
  b->next = J.j->pc[pc].blk;
  b->code = JOFF(mc);
  b->self_cls = J.c.self_cls;
  b->esc = J.c.esc;
  b->ups = J.c.ups;
  b->chain = (uint8_t)chain;
  memcpy(b->tr, J.c.t, (size_t)ns);
  memcpy(b->tr + ns, J.c.r, (size_t)ns);
  J.j->pc[pc].blk = JOFF(b);
  jm.blocks++;
}

/* Whether the stack has the room that a compile takes. An overflow jumps out of the frame that made it, and would leave
   half of a piece, so the interpreter goes on with what little there is. */
static int j_short(void) { return sp_stack_short(SP_STACK_MARGIN + ((size_t)32 << 10)); }   /* (at the margin an allocation raises) */

#define JM_ROOM ((size_t)16 << 10)   /* more than one instruction and its rare paths take */
static int j_room(size_t n) {
  const int data = (size_t)(jm.data_end - jm.data) > n;
  if ((size_t)(jm.hot_end - mc) > n && (size_t)(jm.cold_end - J.cold) > n && data) return 1;
  if (!data || jm.cold_end == jm.code + JM_CODE) jm.full = 1;   /* (else the next compile starts another part) */
  return 0;
}
static void jm_part(uint8_t *p) {
  jm.hot = p;
  jm.hot_end = jm.cold = p + JM_PART / 8 * 5;
  jm.cold_end = p + JM_PART;
}
/* The start of a compile: at the end of the code. */
static void j_begin(void) {
  const size_t n = 8 * JM_ROOM;
  if (jm.cold_end < jm.code + JM_CODE && ((size_t)(jm.hot_end - jm.hot) < n || (size_t)(jm.cold_end - jm.cold) < n)) jm_part(jm.cold_end);
  J.away = 0;
  J.cold = jm.cold;
  mc = jm.hot;
  fx_jit_busy = 1;
}

/* Writes the code from the instruction pc on, for the state J.c, until it ends or goes to a piece that is there. */
static void j_piece(int pc, int chain) {
  int own = -1;   /* the instruction of the last piece that starts in this one */
  J.first = 1;
  J.chain = chain;
  j_block(pc, chain);
  for (;;) {
    J.pc = pc;
    J.pin = J.xpin = 0;
    J.exit = J.again = NULL;
    J.wait = 0;
    J.spare = -1;
    J.asks = 0;
    jw(mc, JM_ROOM);
    jw(J.cold, JM_ROOM);
    if (!j_room(2 * JM_ROOM)) {
      if (!jm.full) {   /* goes on in the next part */
        if (own == pc) J.j->pc[pc].blk = JD(JBlk, J.j->pc[pc].blk)->next;
        j_goto(pc);
        return;
      }
      j_settle();
      m_imm(m_arg[1], (uintptr_t)J.k);
      m_imm(m_arg[3], (uint64_t)pc);
      m_patch(m_jmp(), jm.leave);
      return;
    }
    const int next = j_insn(&J.k->in[pc]);
    if (next == J_WAIT) {
      if (own == pc) J.j->pc[pc].blk = JD(JBlk, J.j->pc[pc].blk)->next;   /* (a piece that only goes on to itself) */
      j_goto(pc);
      return;
    }
    if (next == J_LATE) {   /* (the first instruction, so the piece is empty) */
      J.j->pc[pc].blk = JD(JBlk, J.j->pc[pc].blk)->next;
      J.late = 1;
      return;
    }
    if (next == J_STOP) return;
    pc = next;
    J.first = 0;
    J.chain = 0;
    J.pin = J.xpin = 0;
    if (!(J.j->pc[pc].site & 1)) continue;
    /* other code comes here too: a piece of its own, or one that is there */
    int n;
    j_dead(pc);
    const JBlk *b = j_pick(pc, 0, &n);
    if (!b && n >= JV_MAX) {
      j_forget();
      b = j_pick(pc, 0, &n);
    }
    if (b) {
      j_convert(b);
      m_patch(m_jmp(), jm.base + b->code);
      return;
    }
    j_site_end();
    j_block(own = pc, 0);
  }
}

/* A jump came to the stub at off: compiles what it goes to, for the values that are there now, and answers its code. */
static const uint8_t *fx_jit_stub(uint32_t off, JRegs *regs, FxFrame *f, sp_RbVal *temps) {
  JStub *s = JD(JStub, off);
  J.k = s->k;
  J.j = s->k->jit;
  J.f = f;
  J.temps = temps;
  J.regs = regs;
  j_begin();
  const int ns = jns(), pc = s->pc, chain = s->chain;
  J.c.self_cls = s->self_cls;
  J.c.esc = s->esc;
  J.c.ups = s->ups;
  memcpy(J.c.t, s->tr, (size_t)ns);
  memcpy(J.c.r, s->tr + ns, (size_t)ns);
  memset(J.gs, 0, sizeof J.gs);
  memset(J.xs, 0, sizeof J.xs);
  for (int i = 0; i < ns; i++) {
    const int r = J.c.r[i] & JR_REG;
    if (r > 16) J.xs[r - 17] = (uint8_t)(i + 1);
    else if (r) J.gs[r - 1] = (uint8_t)(i + 1);
    J.h[i] = J.c.t[i] == J_ANY ? (uint8_t)j_type(*j_slot(j_op_of(i))) : 0;
  }
  J.c0 = J.c;
  J.late = 0;
  if (jm.full || !j_room(4 * JM_ROOM) || j_short()) {
  leave:
    /* no room for more code: the interpreter goes on, with every value in its slot */
    for (int i = 0; i < ns; i++)
      if (J.c.r[i] & JR_DIRTY) *(sp_RbVal *)j_slot(j_op_of(i)) = j_now(j_op_of(i));
    regs->g[m_arg[1]] = (uintptr_t)s->k;
    regs->g[m_arg[3]] = (uint64_t)pc;
    return jm.leave;
  }
  int n;
  uint8_t *site = s->site ? jm.base + s->site : NULL;
  const JBlk *b = j_pick(pc, chain, &n);
  const uint8_t *to;
  jw(mc, JM_ROOM);
  jw(J.cold, JM_ROOM);
  j_site_end();
  uint8_t *start = mc;
  if (!b && n >= JV_MAX) {
    j_forget();
    b = j_pick(pc, chain, &n);
  }
  if (b) {
    j_convert(b);
    to = mc == start ? jm.base + b->code : start;
    if (mc != start) m_patch(m_jmp(), jm.base + b->code);
  } else {
    /* a jump at the end of the code goes to what comes next: the code takes its place */
    if (site && mc == start && m_jmp_at(site) + M_JMP_LEN == mc && !(jm.sw && jm.base + JD(JSwitch, jm.sw)->at == m_jmp_at(site))) {
      start = mc = m_jmp_at(site);
      jw(mc, JM_ROOM);
      site = NULL;
    }
    to = start;
    j_piece(pc, chain);
    if (J.late) {
      if (s->site && !site) {   /* (the jump to this stub, where the code would have been) */
        mc = start;
        m_patch(m_jmp(), jm.base + s->at);
      }
      jw_close();
      J.c = J.c0;
      goto leave;
    }
  }
  if (site && m_reach(site, to)) {
    jw(site, 4);
    m_patch(site, to);
  }
  jw(jm.base + s->at, M_JMP_LEN);
  uint8_t *end = mc;
  mc = jm.base + s->at;
  m_patch(m_jmp(), to);
  mc = end;
  m_flush(start, mc);
  if (jm.map && mc > start) fprintf(jm.map, "%lx %lx jit:%d:%d:%d\n", (unsigned long)start, (unsigned long)(mc - start), (int)(J.k->in[0].n ? fx_line(J.k->in[0].n) : 0), pc, chain);
  jm.hot = mc;
  jm.cold = J.cold;
  memcpy(s, &jm.free_stub[ns], 4);
  jm.free_stub[ns] = off;
  jw_close();
  return to;
}

/* ---- the start of a body ---- */

/* The code that starts the body of k: with the locals on the stack, or on the heap (esc). It is called, so it leaves
   the stack at a multiple of 16 for the calls of the body. */
static uint32_t j_start(const FxCode *k, int esc) {
  FxJit *j = k->jit;
  if (j->entry[esc]) return j->entry[esc];
  J.k = k;
  J.j = j;
  J.away = 0;
  J.cold = jm.cold;
  if (jm.full || !j_room(4 * JM_ROOM)) return 0;
  jw(J.cold, JM_ROOM);
  memset(&J.c, 0, sizeof J.c);
  J.c.esc = (uint8_t)esc;
  uint8_t *at = mc = J.cold;
  m_in();
  m_alui(M_SUB, M_SP, M_GAP);
  uint8_t *to = m_jmp();
  J.cold = mc;
  m_patch(to, j_stub(0, 0, to));
  m_flush(at, J.cold);
  jm.cold = J.cold;
  return j->entry[esc] = JOFF(at);
}

static FxJit *j_new(FxCode *k) {
  FxJit *j;
  const size_t nl = k->names->size;
  if (k->jit && k->jit->gen == jm.gen) return k->jit;
  J.cold = jm.cold;
  if (k->n >= 0xffff || jm.full || !j_room(4 * JM_ROOM) || (size_t)(jm.data_end - jm.data) < 4 * JM_ROOM + (size_t)k->n * sizeof(JPc)) return NULL;
  j = jd_alloc(sizeof *j + sizeof(JPc) * (size_t)k->n);
  memset(j, 0, sizeof *j + sizeof(JPc) * (size_t)k->n);
  j->gen = jm.gen;
  j->nl = nl < JS - 8 ? (int)nl : JS - 8;
  j->nt = k->ntemps < JS - j->nl ? k->ntemps : JS - j->nl;
  jl_live(j, k);
  jw(J.cold, JM_ROOM);
  uint8_t *at = mc = J.cold;
  m_imm(m_arg[1], (uintptr_t)k);
  m_patch(m_jmp(), jm.event);
  m_flush(at, mc);
  jm.cold = mc;
  j->event = JOFF(at);
  k->jit = j;
  jm.codes++;
  return j;
}

/* ---- the start of a method ---- */

#define JM_FRAME 32   /* below the slots: the count of the roots of the caller, and the header of the root frame */
#define JF_SIZE ((int32_t)((sizeof(FxFrame) + 15) & ~(size_t)15))
#define JF_RE ((int32_t)((sizeof(sp_re_frame) + 15) & ~(size_t)15))

/* The eight small fields of a frame are one word, singleton_defs first (jf_small). */
_Static_assert(sizeof(FxFrameAt) == 16, "the place of an entry of the frame stack is a shift");
static uint64_t jf_small(const FxFrame *f) {
  uint64_t w;
  memcpy(&w, &f->singleton_defs, sizeof w);
  return w;
}

/* The code that calls a body: as the method m, or the block m (a node), in the way sub. */
/* The arguments that code binds: argc ones, then the values of ka.n keywords, whose places are in map. */
typedef struct {
  FxKwArgs ka;
  int argc, gap;
  uint8_t map[FX_KW_MAX];
  FxKwMap rec;           /* of ka: that of the call can go with its node, and another call can have the same places */
} JBind;

typedef struct { const void *m, *from; uint32_t next, code, sub, bind; } JEntry;
/* The code of the body of j for the method (or the block) m, found at the entry from by a super, that is called in the
   way sub, or NULL. Two names of a method share the body. b has the keywords of the call, and named tells that the code
   knows their names. */
static const uint8_t *j_entry(const FxJit *j, const void *m, const void *from, uint32_t sub, const JBind *b, int named) {
  for (uint32_t at = j ? j->entries : 0; at; at = JD(JEntry, at)->next) {
    const JEntry *e = JD(JEntry, at);
    if (e->m != m || e->from != from || e->sub != sub) continue;
    if (b) {
      const JBind *o = JD(JBind, e->bind);
      if (memcmp(o->map, b->map, sizeof b->map) || (named && (o->ka.lit != b->ka.lit || o->ka.params != b->ka.params))) continue;
    }
    return jm.base + e->code;
  }
  return NULL;
}
static void j_entry_add(FxJit *j, const void *m, const void *from, uint32_t sub, const uint8_t *code, const JBind *b) {
  JEntry *e = jd_alloc(sizeof *e);
  *e = (JEntry){ m, from, j->entries, JOFF(code), sub, b ? JOFF(b) : 0 };
  j->entries = JOFF(e);
  jm.entries++;
}

typedef struct { __typeof__(J) j; uint8_t *hot; int open; } JSide;
static void j_side(JSide *v) {
  v->j = J;
  v->hot = mc;
  v->open = jw_n;
  jm.cold = J.cold;
}
static void j_side_end(const JSide *v) {
  J = v->j;
  J.cold = jm.cold;
  mc = v->hot;
  if (!v->open) return;   /* (no piece is under way: a loop from C) */
  jw(mc, JM_ROOM);
  jw(J.cold, JM_ROOM);
}

static sp_RbVal jh_block_left(FxFrame *f, const FxBlock *b, sp_RbVal v);
static sp_RbVal jh_proc_left(FxFrame *f, const FxMethod *m, sp_RbVal v);
static sp_RbVal jh_left(FxFrame *f, sp_RbVal v) {
  if (L.ctl == FX_CTL_RETURN && L.ctl_target == f) { v = L.ctl_val; L.ctl = FX_CTL_NONE; }
  return v;
}
static void jh_roots(FxFrame *f) {
  (void)_sp_gc_root_push((void **)((uintptr_t)((char *)f->locals - sizeof(sp_gc_frame_hdr)) | (uintptr_t)3));
}
static void jh_grow(FxFrameStack *s) { fx_fs_grow(s); }
static void jh_poll(void) { fx_poll(); }

/* A rare call in the start of a frame, whose code comes after the rest: fn with the register src in M_FAR (or -1). */
static struct { int n; struct { uint8_t *from[4], *back; int src; const uint8_t *fn; } of[4]; } jf_out;
static void jf_rare(uint8_t **from, int n, int src, const uint8_t *fn) {
  const int i = jf_out.n++;
  memset(&jf_out.of[i], 0, sizeof jf_out.of[i]);
  memcpy(jf_out.of[i].from, from, sizeof *from * (size_t)n);
  jf_out.of[i].back = mc;
  jf_out.of[i].src = src;
  jf_out.of[i].fn = fn;
}
static void jf_rest(void) {
  for (int i = 0; i < jf_out.n; i++) {
    for (int k = 0; k < 4; k++) if (jf_out.of[i].from[k]) m_patch(jf_out.of[i].from[k], mc);
    if (jf_out.of[i].src >= 0) m_mov(M_FAR, jf_out.of[i].src);
    m_calls(jf_out.of[i].fn);
    m_patch(m_jmp(), jf_out.of[i].back);
  }
  jf_out.n = 0;
}

/* Pushes the root of the frame at M_F, which is its slots with the env behind them (SP_GC_ROOT_FRAME, FX_FRAME). Uses S1 and
   RDI. */
#define J_TLS(v) ((int32_t)((intptr_t)(uintptr_t)&(v) - (intptr_t)m_thread()))
static void jf_roots(void) {
  _Static_assert(offsetof(FxFrame, env_is) == 0 && offsetof(FxFrame, env) == 8, "the env is one more slot");
  m_ldt32(M_S1, J_TLS(sp_gc_nroots));
  m_st32(M_F, OFF(FxFrame, roots), M_S1);
  m_alui(M_CMP, M_S1, SP_GC_STACK_MAX - 2);
  uint8_t *many = m_jcc(CC_AE);
  m_lea(RDI, M_LOC, -(int32_t)sizeof(sp_gc_frame_hdr) + 3);
  m_sttx(J_TLS(sp_gc_roots), M_S1, RDI);
  m_alui(M_ADD, M_S1, 1);
  m_stt32(J_TLS(sp_gc_nroots), M_S1);
  jf_rare(&many, 1, M_F, jm.roots);
}

/* The place of the frame at M_F in the frame stack (R8), as fx_frame_enter gives it. Uses M_S1, R9 and RDI. */
static void jf_enter(void) {
  enum { S1 = M_S1, T0 = R8, T1 = R9, T3 = RDI };
  uint8_t *at;
  m_lds32(S1, T0, OFF(FxFrameStack, depth));
  m_cmpm32(S1, T0, OFF(FxFrameStack, cap));
  at = m_jcc(CC_EQ);
  jf_rare(&at, 1, T0, jm.grow);
  m_lda(T1, &L.serial);
  m_alui(M_ADD, T1, 1);
  m_sta(&L.serial, T1);
  m_st(M_F, OFF(FxFrame, serial), T1);
  m_st32(M_F, OFF(FxFrame, depth), S1);
  m_lea(T3, S1, 1);
  m_st32(T0, OFF(FxFrameStack, depth), T3);
  m_shli(S1, 4);
  m_alum(M_ADD, S1, T0, OFF(FxFrameStack, fr));
  m_st2(S1, 0, M_F, T1);
}

/* The end of the frame at M_F: the roots, the frame stack and the registers of the caller are back. re: it has registers of
   $~. */
static void jf_leave(int re) {
  m_ld32(M_S1, M_F, OFF(FxFrame, roots));
  m_stt32(J_TLS(sp_gc_nroots), M_S1);
  m_ld(R8, M_F, OFF(FxFrame, fs));
  m_ld32(M_S1, M_F, OFF(FxFrame, depth));
  m_st32(R8, OFF(FxFrameStack, depth), M_S1);
  m_lea(M_SP, M_F, JF_SIZE + (re ? JF_RE : 0));
  m_pop(M_F);
  m_pop(M_TMP);
  m_pop(M_LOC);
  m_ret();
}

static void jh_bind(FxFrame *f, sp_RbVal *args, const JBind *b) {
  FxKwArgs ka = b->ka;
  ka.v = args + b->argc + b->gap;
  fx_bind_list(f, fx_def_node(f->method->def)->parameters, b->argc, args, ka.n ? &ka : NULL, 0, 0, f->block);
}
static sp_RbVal jh_rest(sp_RbVal *args, int n) { return fx_bc_array(n, args); }
/* The Hash of the keywords that only **rest takes. */
static sp_RbVal jh_kwrest(sp_RbVal *args, const JBind *b) {
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  for (int i = 0; i < b->ka.n; i++)
    if (b->map[i] == FX_KW_REST) sp_PolyPolyHash_set(h, sp_box_sym(fx_kw_name(&b->ka, i)), args[b->argc + b->gap + i]);
  return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
}
/* The value of the parameter &b, as fx_bind_list binds it. */
static sp_RbVal jh_block_param(FxFrame *f) {
  const pm_parameters_node_t *ps = fx_def_node(f->method->def)->parameters;
  if (!f->block) return sp_box_nil();
  return fx_block_stays(f, ps, (FxShape *)fx_shape_of(ps, f->names), f->block) ? sp_box_obj(fx_own_block, SP_BUILTIN_PROC) : fx_block_proc(f->block);
}

/* A body whose code counts on another state: a default, a signal or another thread changed it since the call, or a
   default left a jump. */
static sp_RbVal jh_body(FxFrame *f, const FxCode *k, sp_RbVal *temps) {
  return L.ctl == FX_CTL_NONE ? fx_bc_run(f, k, temps, 0) : sp_box_nil();
}
/* The call of it in place of that of the code of k, at the end of a routine: goes on at back. */
static void jf_changed(const FxCode *k, const uint8_t *back) {
  m_mov(m_arg[0], M_F);
  m_imm(m_arg[1], (uintptr_t)k);
  m_mov(m_arg[2], M_TMP);
  m_call(jh_body);
  m_patch(m_jmp(), back);
}


/* Most of the start and of the end of a frame is the same for all methods, so it is code that all share: a method or a
   block of its own has only a few instructions, which name the record JHead of what differs. (A page of a large program
   runs thousands of methods once: with 600 bytes for each, the processor waits for code most of the time.)

     lea head, D;  call open;  call body;  jmp close

   open is one routine for each count of slots and of arguments (jf_open), and goes on to the one for the kind of frame
   (jf_frame), which goes back with the frame made. With arguments that have more to do (late), the method does that next
   and then calls ready.

   A body that makes a good part of all calls gets a start of its own after all, with the same instructions in one row
   (jh_often). */
typedef struct {
  FxFrame f;               /* what the frame starts with: of a method the fields from cref to flips, else some of them */
  const FxCode *k;
  uint32_t temps;          /* the bytes of the slots before the temporaries */
  uint32_t left;           /* the calls until the next look of jh_often */
  uint64_t serial;         /* and L.serial at the last one */
  uint32_t code;
  uint8_t total, cnt, kind, re;
} JHead;
#define JF_OFTEN 256
#define JF_SHARE 32   /* one call of so many */
enum { JF_METHOD, JF_BLOCK, JF_LAMBDA, JF_PROC, JF_KINDS };
enum { JF_D = RBP, JF_BACK = R14 };   /* registers that a caller does not count on: the head, and where a routine goes back */

/* Runs the body unless it counts on another state: answers the jump to jf_other. */
static uint8_t *jf_ready(void) {
  m_stai(&L.kwhash, 0);
  m_stai(&fx_flagged_kw, 0);
  m_cmpai(&L.ops, (int32_t)jm.gen);
  return m_jcc(CC_NE);
}
static void jf_other(uint8_t *changed, int kind, int re) {
  m_patch(changed, mc);
  m_mov(m_arg[0], M_F);
  m_ld(m_arg[1], JF_D, OFF(JHead, k));
  m_mov(m_arg[2], M_TMP);
  m_call(jh_body);
  m_patch(m_jmp(), jm.close[kind][re]);
}
/* The end: the value of the body is in M_S0 and M_S2. */
static void jf_close(int kind, int re) {
  m_cmpa32i(&L.ctl, 0);
  uint8_t *left = m_jcc(CC_NE), *back = mc;
  if (re) {
    m_st(M_SP, 8, M_S0);
    m_st(M_SP, 16, M_S2);
    m_lea(m_arg[0], M_F, JF_SIZE);
    m_call(sp_re_frame_pop);
    m_ld(M_S0, M_SP, 8);
    m_ld(M_S2, M_SP, 16);
  }
  jf_leave(re);
  m_patch(left, mc);
  if (kind == JF_METHOD) {
    m_mov(m_arg[1], M_S0);   /* (m_arg[2] is M_S2) */
  } else {
    m_mov(m_arg[3], M_S2);
    m_mov(m_arg[2], M_S0);
    if (kind == JF_PROC) m_ld(m_arg[1], M_F, OFF(FxFrame, method));
    else m_ld(m_arg[1], M_SP, 8);
  }
  m_mov(m_arg[0], M_F);
  m_call(kind == JF_METHOD ? (const void *)jh_left : kind == JF_PROC ? (const void *)jh_proc_left : (const void *)jh_block_left);
  m_patch(m_jmp(), back);
}
/* The frame at M_F (fx_frame_init and fx_frame_enter), once jf_open has the slots: with the frame stack in R8, the block of
   a method in R10, and the others as for the code that is called. late: the arguments have more to do. */
static void jf_frame(int kind, int re, int late) {
  enum { S0 = M_S0, S1 = M_S1, S2 = M_S2, D = JF_D };
  const int A = m_arg[1], T0 = R8, H = R9, T2 = R10;
  if (kind == JF_METHOD || kind == JF_PROC) {
    m_lda32(S1, &fx_methods_gen);   /* (ahead of the polls, as in fx_invoke_at) */
    m_st32(M_F, OFF(FxFrame, gen), S1);
    m_st2(M_F, OFF(FxFrame, self), S0, S2);
  }
  m_zero16(0);
  m_st16(M_F, OFF(FxFrame, env_is), 0);   /* and env */
  m_st16(M_F, OFF(FxFrame, at), 0);       /* and call */
  _Static_assert(offsetof(FxFrame, call) == offsetof(FxFrame, at) + 8 && offsetof(FxFrame, nest) == offsetof(FxFrame, cref) + 8 &&
                 offsetof(FxFrame, names) == offsetof(FxFrame, cref) + 16 && offsetof(FxFrame, method) == offsetof(FxFrame, cref) + 32 &&
                 offsetof(FxFrame, entry) == offsetof(FxFrame, method) + 8 && offsetof(FxFrame, bt_node) == offsetof(FxFrame, bt_method) + 8 &&
                 offsetof(FxFrame, flips) == offsetof(FxFrame, singleton_defs) + 8 && offsetof(FxFrame, locals) == offsetof(FxFrame, cref) + 80,
                 "one move takes two fields");
  if (kind == JF_METHOD) {
    m_st(M_F, OFF(FxFrame, block), T2);
    for (int32_t at = OFF(FxFrame, cref); at < OFF(FxFrame, locals); at += 16) {
      m_ld16(0, D, OFF(JHead, f) + at);
      m_st16(M_F, at, 0);
    }
    m_sti(M_F, OFF(FxFrame, definee), 0);
    if (late) m_st(M_SP, 8, A);
  } else {
    if (kind == JF_PROC) {
      m_ld(H, D, OFF(JHead, f.method));
      m_ld(H, H, OFF(FxMethod, proc));
      m_ld(H, H, OFF(FxProc, b.home));
      m_ld16(0, D, OFF(JHead, f.method));
      m_st16(M_F, OFF(FxFrame, method), 0);
    } else {
      m_st(M_SP, 8, S0);
      m_ld(H, S0, OFF(FxBlock, home));
      m_ld16(0, H, OFF(FxFrame, self));
      m_st16(M_F, OFF(FxFrame, self), 0);
      m_ld32(S1, H, OFF(FxFrame, gen));
      m_st32(M_F, OFF(FxFrame, gen), S1);
      m_ld16(0, H, OFF(FxFrame, method));
      m_st16(M_F, OFF(FxFrame, method), 0);
    }
    m_ld16(0, H, OFF(FxFrame, cref));
    m_st16(M_F, OFF(FxFrame, cref), 0);
    m_ld16(0, H, OFF(FxFrame, block));
    _Static_assert(offsetof(FxFrame, definee) == offsetof(FxFrame, block) + 8, "one move takes both");
    m_st16(M_F, OFF(FxFrame, block), 0);
    m_ld(S1, D, OFF(JHead, f.names));
    m_st2(M_F, OFF(FxFrame, names), S1, H);   /* and parent */
    m_ld(S1, H, OFF(FxFrame, bt_method));
    m_ld(T2, D, OFF(JHead, f.bt_node));
    m_st2(M_F, OFF(FxFrame, bt_method), S1, T2);
    /* (one level more than the home: a program does not write 250 blocks inside of each other) */
    FxFrame of;
    memset(&of, 0, sizeof of);
    of.singleton_defs = of.bt_scope = of.bt_single = of.bt_levels = 0xff;
    m_imm(S1, jf_small(&of));
    m_alum(M_AND, S1, H, OFF(FxFrame, singleton_defs));
    m_alum(M_ADD, S1, D, OFF(JHead, f.singleton_defs));
    m_imm(T2, 0);
    m_st2(M_F, OFF(FxFrame, singleton_defs), S1, T2);   /* and flips */
  }
  m_ld32(S1, D, OFF(JHead, temps));
  m_mov(M_TMP, M_LOC);
  m_alu(M_ADD, M_TMP, S1);
  m_lea(S1, M_TMP, -3 * (int32_t)sizeof(sp_RbVal));
  _Static_assert(offsetof(FxFrame, it) == offsetof(FxFrame, locals) + 8, "one move takes both");
  m_st2(M_F, OFF(FxFrame, locals), M_LOC, S1);
  m_st(M_F, OFF(FxFrame, fs), T0);
  jf_enter();
  jf_roots();
  uint8_t *slow[4];
  j_polls(slow);
  jf_rare(slow, 4, -1, jm.polls);
  if (re) {
    m_lea(m_arg[0], M_F, JF_SIZE);
    m_call(sp_re_frame_push_fresh);
  }
}
static void jf_routines(void) {
  jm.opens = 0;
  for (int kind = 0; kind < JF_KINDS; kind++) {
    for (int re = 0; re < (kind == JF_METHOD ? 2 : 1); re++) {
      jm.close[kind][re] = mc;
      jf_close(kind, re);
      jm.ready[kind][re] = mc;
      m_from(JF_BACK);
      uint8_t *changed = jf_ready();
      m_back(JF_BACK);
      jf_other(changed, kind, re);
      for (int late = 0; late < 2; late++) {
        jm.frame[kind][re][late] = mc;
        jf_frame(kind, re, late);
        if (!late) changed = jf_ready();
        m_back(JF_BACK);
        jf_rest();
        if (!late) jf_other(changed, kind, re);
      }
    }
  }
}

/* The registers of the caller, and total slots, of which the first cnt get the arguments. often: calls are counted. */
static void jf_slots(int total, int cnt, int kind, int re, int often) {
  const int32_t frame = JM_FRAME + total * (int32_t)sizeof(sp_RbVal);
  m_push(M_LOC);
  m_push(M_TMP);
  m_push(M_F);
  if (kind == JF_METHOD) m_mov(R10, M_FAR);   /* (the look at a variable that is far away takes the register) */
  m_alui(M_SUB, M_SP, frame + JF_SIZE + (re ? JF_RE : 0));
  if (often) {
    m_decm32(JF_D, OFF(JHead, left));
    uint8_t *at = m_jcc(CC_EQ);
    jf_rare(&at, 1, JF_D, jm.often);
  }
  m_ld(R8, M_F, OFF(FxFrame, fs));
  m_lea(M_F, M_SP, frame);
  m_lea(M_LOC, M_SP, JM_FRAME);
  for (int i = 0; i < cnt; i++) j_copy(M_LOC, i * 16, m_arg[1], i * 16);
  m_imm(M_S1, SP_TAG_NIL);
  m_g2x(1, M_S1);
  for (int i = cnt; i < total; i++) m_st16(M_LOC, i * 16, 1);
  m_sti(M_LOC, -(int32_t)sizeof(sp_gc_frame_hdr), (uint64_t)total + 1);   /* nv, and np 0: the slots and the env */
}
/* The routine that does it for a start with the rest shared. */
typedef struct { uint32_t next, key, code; } JOpen;
static const uint8_t *jf_open(int total, int cnt, int kind, int re, int late) {
  const uint32_t key = (uint32_t)total | (uint32_t)cnt << 8 | (uint32_t)kind << 16 | (uint32_t)re << 20 | (uint32_t)late << 21;
  for (uint32_t o = jm.opens; o; o = JD(JOpen, o)->next) if (JD(JOpen, o)->key == key) return jm.base + JD(JOpen, o)->code;
  mc = jm.cold;
  jw(mc, JM_ROOM);
  uint8_t *code = mc;
  m_from(JF_BACK);
  jf_slots(total, cnt, kind, re, !late);
  m_patch(m_jmp(), jm.frame[kind][re][late]);
  jf_rest();
  m_flush(code, mc);
  jm.cold = mc;
  JOpen *o = jd_alloc(sizeof *o);
  *o = (JOpen){ jm.opens, key, JOFF(code) };
  jm.opens = JOFF(o);
  return code;
}
/* The start of the code of a method or a block: what is before its body. */
static uint8_t *jf_start(const JHead *head, int total, int cnt, int kind, int re, int late) {
  total = total <= 4 ? 4 : total <= 20 ? (total + 1) & ~1 : (total + 3) & ~3;   /* (a slot more is nil, and nobody reads it) */
  const uint8_t *open = jf_open(total, cnt, kind, re, late);
  mc = jm.cold;   /* (away from the piece that is written now) */
  jw(mc, JM_ROOM);
  uint8_t *code = mc;
  JHead *h = jd_alloc(sizeof *h);
  *h = *head;
  h->left = JF_OFTEN;
  h->serial = (uint64_t)L.serial;
  h->code = JOFF(code);
  h->total = (uint8_t)total;
  h->cnt = (uint8_t)cnt;
  h->kind = (uint8_t)kind;
  h->re = (uint8_t)re;
  m_in();
  m_imm(JF_D, (uintptr_t)h);
  m_calls(open);
  return code;
}
/* The body of h ran JF_OFTEN times since the last look: when that is much of what the program ran in the time, it gets
   the whole start in one row, and the code before is a jump there. */
static void jh_often(JHead *h) {
  const uint64_t ran = (uint64_t)L.serial - h->serial;
  FxJit *j = h->k->jit;
  h->left = JF_OFTEN;
  h->serial = (uint64_t)L.serial;
  if (ran > JF_OFTEN * JF_SHARE || jm.full || !j || j->gen != jm.gen || j_short()) return;
  j_begin();
  if (!j_room(4 * JM_ROOM)) return;
  jw(mc, JM_ROOM);
  j_site_end();
  uint8_t *code = mc;
  m_in();
  m_imm(JF_D, (uintptr_t)h);
  jf_slots(h->total, h->cnt, h->kind, h->re, 0);
  jf_frame(h->kind, h->re, 0);
  uint8_t *changed = jf_ready();
  m_calls(jm.base + j->entry[0]);
  jf_close(h->kind, h->re);
  jf_rest();
  jf_other(changed, h->kind, h->re);
  jm.hot = mc;
  m_flush(code, mc);
  if (jm.map) fprintf(jm.map, "%lx %lx jit:%d:start\n", (unsigned long)code, (unsigned long)(mc - code), (int)(h->k->in[0].n ? fx_line(h->k->in[0].n) : 0));
  uint8_t *old = jm.base + h->code;
  jw(old, M_JMP_LEN);
  mc = old;
  m_patch(m_jmp(), code);
  m_flush(old, mc);
  jw_close();
  for (uint32_t at = j->entries; at; at = JD(JEntry, at)->next) if (JD(JEntry, at)->code == h->code) JD(JEntry, at)->code = JOFF(code);
  h->code = JOFF(code);
}

/* The value of a call goes to a slot of the frame. */
static void jf_slot(uint32_t slot) {
  m_st2(M_LOC, (int32_t)slot * 16, M_S0, M_S2);
}

/* fx_invoke_def for the method m with the bytecode k that is called as how tells: the code is called with self in M_S0
   and M_S2, the arguments at m_arg[1] and the block (FxBlock) or 0 in M_FAR, from code whose frame is M_F, and answers
   as a C function. NULL for a frame that is large, which C makes. */
static const uint8_t *jm_method(const FxMethod *m, const FxCode *k, const JHow *how) {
  const pm_def_node_t *def = fx_def_node(m->def);
  const pm_parameters_node_t *ps = def->parameters;
  const FxShape *sh = ps && m->plain_params != 1 ? fx_shape_of(ps, &def->locals) : NULL;
  const FxEntry *entry = how->entry;
  const int nl = (int)def->locals.size + 3, total = nl + k->ntemps, re = fx_re_matches(m) == 2, argc = how->argc, single = how->single;
  const int bind = j_binds(m, how), nkw = how->ka ? how->ka->n : 0;
  const uint32_t way = (uint32_t)single | (uint32_t)argc << 1 | (uint32_t)how->hash << 9 | (uint32_t)how->block << 10 |
                       (uint32_t)(entry != NULL) << 11 | (uint32_t)nkw << 12 | (uint32_t)how->gap << 18 | (uint32_t)re << 31;
  if (total > 48) return NULL;
  /* (the singleton class of an object goes with it, and its methods and entries then stand for others) */
  if ((m->owner && fx_singleton_own(m->owner)) || (entry && fx_singleton_own(entry->holder))) return NULL;
  JBind now = { .argc = argc, .gap = how->gap }, *b = NULL;
  if (nkw) {
    now.ka = *how->ka;
    now.ka.v = NULL;
    memcpy(now.map, how->ka->map, (size_t)nkw);
  }
  JSide v;
  j_side(&v);
  FxJit *j = j_new((FxCode *)k);
  const uint8_t *code = j_entry(j, m, entry, way, nkw ? &now : NULL, sh && sh->kwrest != FX_NO_SLOT);
  if (j && !code && j_start(k, 0) && (bind != 2 || j_start(k, 1))) {
    if (nkw || bind == 2) {
      b = jd_alloc(sizeof *b);
      *b = now;
      b->ka.map = b->map;
      b->rec.of = nkw ? sh->id : 0;
      b->ka.rec = &b->rec;
    }
    /* the slots: from[i] is the place of the argument that goes to the slot i, and the rest is nil or a constant */
    int8_t from[48];
    memset(from, -1, sizeof from);
    const FxParam *p = sh ? sh->p : NULL, *kp = sh ? fx_shape_kw(sh) : NULL;
    const int npre = sh ? (int)sh->npre : argc, npost = sh ? (int)sh->npost : 0, nopt = sh ? (int)sh->nopt : 0;
    const int spare = argc - npre - npost, nfill = spare < nopt ? spare : nopt, nrest = spare - nfill;
    uint32_t given = 0;
    if (bind == 1) {
      for (int i = 0; i < npre + nfill; i++) from[sh ? (int)p[i].slot : i] = (int8_t)i;
      for (int i = 0; i < npost; i++) from[p[npre + nopt + i].slot] = (int8_t)(npre + nfill + nrest + i);
      for (int i = 0; i < nkw; i++) {
        if (now.map[i] == FX_KW_REST) continue;
        from[kp[now.map[i]].slot] = (int8_t)(argc + how->gap + i);
        given |= 1u << now.map[i];
      }
    }
    int cnt = 0, late = bind == 2;
    while (cnt < 4 && cnt < nl && from[cnt] == cnt) cnt++;
    for (int i = cnt; i < nl; i++) late |= from[i] >= 0;
    const int defaults = bind == 1 && sh ? nopt - nfill + (int)sh->nkw : 0;
    const int rest = bind == 1 && sh && sh->rest != FX_NO_SLOT && (nrest || sh->rest < def->locals.size);
    const int kwrest = bind == 1 && sh && sh->kwrest != FX_NO_SLOT && (memchr(now.map, FX_KW_REST, (size_t)nkw) || sh->kwrest < def->locals.size);
    const int blk = bind == 1 && sh && sh->block != FX_NO_SLOT && how->block;
    late |= rest || kwrest || blk;
    for (int i = 0; i < defaults; i++) late |= i < nopt - nfill || !(given >> (i - (nopt - nfill)) & 1);
    const JHead head = { .f = { .cref = m->lexical ? m->lexical : m->owner, .nest = m->nest, .names = &def->locals, .method = m, .entry = entry,
                                .bt_method = m, .bt_node = (const pm_node_t *)def, .anon_params = sh && sh->anon, .bt_scope = FX_TR_METHOD,
                                .bt_single = (uint8_t)single },
                         .k = k, .temps = (uint32_t)nl * (uint32_t)sizeof(sp_RbVal) };
    code = jf_start(&head, total, cnt, JF_METHOD, re, late);
    int moved = 0;
    for (int i = cnt; i < nl; i++) {
      if (from[i] < 0) continue;
      if (!moved++) m_ld(m_arg[1], M_SP, 8);
      j_copy(M_LOC, i * 16, m_arg[1], from[i] * 16);
    }
    /* the defaults: the constants first, and what C code answers once the slots are roots */
    struct { uint32_t slot; const pm_node_t *e; } ask[JB_ASK];
    int nask = 0;
    for (int i = 0; i < defaults; i++) {
      const int kw = i - (nopt - nfill);
      if (kw >= 0 && (given >> kw & 1)) continue;
      const FxParam *q = kw < 0 ? &p[npre + nfill + i] : &kp[kw];
      if (j_default(q->node, &def->locals, q->slot) == 2) {
        ask[nask].slot = q->slot;
        ask[nask++].e = q->node;
      } else if (!PM_NODE_TYPE_P(q->node, PM_NIL_NODE)) {
        FxFrame none = { .self = sp_box_nil() };
        const sp_RbVal c = fx_eval(&none, q->node);   /* (a literal, which needs no frame) */
        m_sti(M_LOC, (int32_t)q->slot * 16, (uint64_t)c.tag);
        m_sti(M_LOC, (int32_t)q->slot * 16 + 8, (uint64_t)c.v.i);
      }
    }
    uint8_t *esc = NULL;
    if (bind == 2) {
      if (!how->hash) {
        m_stai(&L.kwhash, 0);
        m_stai(&fx_flagged_kw, 0);
      }
      m_mov(m_arg[0], M_F);
      m_ld(m_arg[1], M_SP, 8);
      m_imm(m_arg[2], (uintptr_t)b);
      m_call(jh_bind);
      m_ld(M_LOC, M_F, OFF(FxFrame, locals));
    } else {
      if (rest) {
        m_ld(m_arg[0], M_SP, 8);
        m_alui(M_ADD, m_arg[0], (npre + nfill) * 16);
        m_imm(m_arg[1], (uint64_t)nrest);
        m_call(jh_rest);
        jf_slot(sh->rest);
      }
      for (int i = 0; i < nask; i++) {   /* (a default of a keyword can read *rest) */
        m_mov(m_arg[0], M_F);
        m_imm(m_arg[1], (uintptr_t)ask[i].e);
        m_call(fx_eval);
        jf_slot(ask[i].slot);
      }
      if (kwrest) {
        m_ld(m_arg[0], M_SP, 8);
        if (!b) {   /* (no keywords: an empty Hash) */
          b = jd_alloc(sizeof *b);
          *b = now;
        }
        m_imm(m_arg[1], (uintptr_t)b);
        m_call(jh_kwrest);
        jf_slot(sh->kwrest);
      }
      if (blk) {
        m_mov(m_arg[0], M_F);
        m_call(jh_block_param);
        jf_slot(sh->block);
      }
    }
    if (late) m_calls(jm.ready[JF_METHOD][re]);
    if (bind == 2) {
      m_cmpmi(M_F, OFF(FxFrame, env), 0);
      esc = m_jcc(CC_NE);
    }
    m_calls(jm.base + j->entry[0]);
    m_patch(m_jmp(), jm.close[JF_METHOD][re]);
    if (esc) {
      m_patch(esc, mc);
      m_calls(jm.base + j->entry[1]);
      m_patch(m_jmp(), jm.close[JF_METHOD][re]);
    }
    m_flush((uint8_t *)code, mc);
    jm.cold = mc;
    j_entry_add(j, m, entry, way, code, nkw ? b : NULL);
  }
  j_side_end(&v);
  return code;
}

/* ---- blocks ---- */

/* The bytecode of the block node n, written in the scope of the frame home, when compiled code can run it with a frame of its
   own making, made now when there is none yet, or NULL: a block with none or only plain parameters (fx_yield_plain).
   how: JK_REGS when it runs in the registers of its scope, without which a block that touches them has no code
   (fx_re_switches), and JK_PAIR when the caller knows a block |(a, b)|, which has code for one Array. */
static const FxCode *j_block_code(const pm_node_t *n, FxFrame *home, int how) {
  if (!n || PM_NODE_TYPE_P(n, PM_POST_EXECUTION_NODE) || fx_tp_on || L.nusing || !fx_bc_on) return NULL;
  const int plain = fx_side(n)->block ? fx_side(n)->block : fx_block_plain(n);
  const pm_constant_id_list_t *locals;
  const pm_node_t *params, *body;
  fx_block_parts(n, &locals, &params, &body);
  if (plain == 2 || (plain == 3 && !(how & JK_PAIR)) || !fx_is_body(body) ||
      (!(how & JK_REGS) && fx_re_block_touches(n))) return NULL;
  FxSide *s = fx_side(body);
  if (!s->bc.code && !s->bc.no) {
    FxFrame f = { .names = locals, .self = home->self, .parent = home };
    FxCode *k = fx_bc_make(&f, body, FX_BC_BLOCK);
    s = fx_side(body);
    if (!k) s->bc.no = 1;
    s->bc.code = k;
  }
  const FxCode *k = s->bc.code;
  return k && k->names == locals && k->names->size + 3 + (size_t)k->ntemps <= 40 ? k : NULL;
}

/* After a run of a block that left a jump (L.ctl): what fx_yield_plain does. */
static sp_RbVal jh_block_redo(FxFrame *f, const pm_node_t *n, sp_RbVal v) {
  const pm_constant_id_list_t *locals;
  const pm_node_t *params, *body;
  fx_block_parts(n, &locals, &params, &body);
  while (L.ctl == FX_CTL_REDO) {
    L.ctl = FX_CTL_NONE;   /* the body again, with the same arguments */
    v = fx_run_body(f, body, 1);
  }
  return v;
}
static sp_RbVal jh_block_left(FxFrame *f, const FxBlock *b, sp_RbVal v) {
  v = jh_block_redo(f, b->node, v);
  return L.ctl == FX_CTL_NONE ? v : fx_yield_left(b, f, v);
}
static sp_RbVal jh_proc_left(FxFrame *f, const FxMethod *m, sp_RbVal v) {
  FxBlock b = ((const FxProc *)m->proc)->b;
  b.lambda = 1;
  return jh_block_left(f, &b, v);
}

/* fx_yield_plain for the block node n with the bytecode k and argc arguments: called with the FxBlock in M_S0 and the
   arguments at m_arg[1], from code whose frame is M_F. lambda: the block is one, and argc is the count of its parameters.
   With m the block is the body of this method of define_method, which a super found at from, and self is in M_S0 and
   M_S2 (fx_invoke_proc). */
static const uint8_t *jm_yield(const pm_node_t *n, const FxCode *k, int argc, int lambda, const FxMethod *m, const FxEntry *from) {
  const int nl = (int)k->names->size + 3, total = nl + k->ntemps, want = j_block_params(n);
  JSide v;
  j_side(&v);
  FxJit *j = j_new((FxCode *)k);
  const uint32_t way = (uint32_t)argc | (uint32_t)lambda << 16;
  const uint8_t *code = j_entry(j, m ? (const void *)m : n, from, way, NULL, 0);
  if (j && !code && j_start(k, 0)) {
    const int got = argc < want ? argc : want, kind = m ? JF_PROC : lambda ? JF_LAMBDA : JF_BLOCK;
    const int first = fx_side(n)->first && got;   /* (`it` is after the locals) */
    const JHead head = { .f = { .names = k->names, .method = m, .entry = from, .bt_node = n, .lambda = kind != JF_BLOCK, .vis_scope = kind == JF_PROC,
                                .bt_levels = 1 }, .k = k, .temps = (uint32_t)nl * (uint32_t)sizeof(sp_RbVal) };
    code = jf_start(&head, total, first ? 0 : got, kind, 0, first);
    if (first) {
      j_copy(M_LOC, (nl - 3) * 16, m_arg[1], 0);
      m_calls(jm.ready[kind][0]);
    }
    m_calls(jm.base + j->entry[0]);
    m_patch(m_jmp(), jm.close[kind][0]);
    m_flush((uint8_t *)code, mc);
    jm.cold = mc;
    j_entry_add(j, m ? (const void *)m : n, from, way, code, NULL);
  }
  j_side_end(&v);
  return code;
}

/* ---- loops of builtin methods ---- */

typedef struct { const pm_node_t *n; const FxCode *k; const char *cls, *name; int kind, nl, total, want, inside, over_each; } JLoopOf;
/* On the machine stack, below the slots of the frame. */
typedef struct { int64_t roots; sp_int i, end; sp_RbVal *recv; sp_RbVal v; int depth; } JLoop;
#define JL_FRAME 80
_Static_assert(sizeof(JLoop) <= JL_FRAME - sizeof(sp_gc_frame_hdr), "the loop is below the header of the roots");

/* The frame of the block for a run, with new slots. */
static void jh_loop_frame(JLoop *lp, FxFrame *f, FxFrame *h, const JLoopOf *of) {
  sp_RbVal *slots = (sp_RbVal *)((char *)lp + JL_FRAME);
  for (int i = 0; i < of->total; i++) slots[i] = sp_box_nil();
  fx_frame_init(f, slots, of->k->names, h->self, h->cref, (int)lp->roots);
  f->nest = h->nest;
  f->definee = h->definee;
  f->singleton_defs = h->singleton_defs;
  f->method = h->method;
  f->entry = h->entry;
  f->gen = h->gen;
  f->parent = h;
  f->block = h->block;
  fx_frame_tag_block(f, h, of->n);
}
static void jh_loop_open(JLoop *lp, sp_RbVal *recv, FxFrame *h, const JLoopOf *of, FxFrame *f) {
  sp_RbVal *slots = (sp_RbVal *)((char *)lp + JL_FRAME);
  lp->recv = recv;
  lp->i = 0;
  switch (of->kind) {
  case JL_TIMES: lp->end = recv->v.i; break;
  case JL_NEW: lp->end = recv[1].v.i; break;
  case JL_UPTO: lp->i = recv->v.i; lp->end = recv[1].v.i + 1; break;
  case JL_DOWNTO: lp->i = recv->v.i; lp->end = recv[1].v.i - 1; break;
  case JL_RANGE: {
    const sp_Range *g = (const sp_Range *)recv->v.p;
    lp->i = g->first;
    lp->end = g->excl ? g->last : g->last + 1;
    break;
  }
  }
  /* two slots more: the Array that the loop makes, and the element of the run */
  slots[of->total] = slots[of->total + 1] = sp_box_nil();
  sp_gc_frame_hdr *hdr = (sp_gc_frame_hdr *)((char *)slots - sizeof(sp_gc_frame_hdr));
  hdr->nv = of->total + 3;   /* (and the env of the frame, which comes next) */
  hdr->np = 0;
  f->env_is = 0;
  f->env = NULL;
  for (int i = 0; i < of->total; i++) slots[i] = sp_box_nil();
  lp->roots = sp_gc_nroots;
  (void)_sp_gc_root_push((void **)((uintptr_t)hdr | (uintptr_t)3));
  L.kwhash = NULL;
  fx_flagged_kw = NULL;
  lp->depth = of->inside || of->kind == JL_NEW ? fx_fs()->depth : fx_bt_builtin_enter(of->cls, of->name, 0);
  if (of->over_each && !of->inside && of->kind != JL_NEW) fx_bt_builtin_enter(of->cls, "each", 0);
  switch (of->kind) {
  case JL_MAP: slots[of->total] = sp_box_poly_array(sp_PolyArray_new_fit(((const sp_PolyArray *)recv->v.p)->len)); break;
  case JL_NEW: slots[of->total] = sp_box_poly_array(sp_PolyArray_new_fit(lp->end)); break;
  case JL_SELECT: case JL_REJECT: slots[of->total] = sp_box_poly_array(sp_PolyArray_new()); break;
  case JL_COUNT: case JL_SUM: slots[of->total] = sp_box_int(0); break;
  }
  jh_loop_frame(lp, f, h, of);
}
/* A Proc has the frame of the last run: the next one gets another. */
static void jh_loop_again(JLoop *lp, FxFrame *f, const JLoopOf *of) {
  FxFrame *h = f->parent;
  fx_frame_exit(f);
  jh_loop_frame(lp, f, h, of);
}
/* After a run that left a jump, or changed the state: 0 when the loop goes on with the value lp->v of the run, or 1
   when it ends with lp->v. */
static int jh_loop_left(JLoop *lp, FxFrame *f, sp_RbVal v, const JLoopOf *of) {
  v = jh_block_redo(f, of->n, v);
  if (!L.ops) fx_jit_look();
  lp->v = v;
  switch (L.ctl) {
  case FX_CTL_NONE: return 0;
  case FX_CTL_NEXT:
    L.ctl = FX_CTL_NONE;
    lp->v = L.ctl_val;
    return 0;
  case FX_CTL_BREAK:
    if (of->inside) break;   /* (fx_jit_loop knows the call that it ends) */
    L.ctl = FX_CTL_NONE;
    lp->v = L.ctl_val;
    return 1;
  default: break;
  }
  {
    lp->v = sp_box_nil();
    return 1;
  }
}
/* The elements of an Array go to the parameters. */
static void jh_loop_spread(FxFrame *f, const sp_RbVal *v, int want, const JLoopOf *of) {
  if (fx_plain_array(*v)) {
    const sp_PolyArray *a = (const sp_PolyArray *)v->v.p;
    for (int i = 0; i < want; i++) f->locals[i] = i < a->len ? a->data[i] : sp_box_nil();
  } else {
    sp_RbVal arg = *v;
    SP_GC_ROOT_RBVAL(arg);
    for (int i = 0; i < want; i++) f->locals[i] = sp_box_nil();
    fx_bind_block(f, ((const pm_block_node_t *)of->n)->parameters, 1, &arg, 0, 0, 0, NULL);
  }
}
static void jh_loop_keep(sp_PolyArray *a, sp_RbVal v) { sp_PolyArray_push(a, v); }
/* sum: the Integers before any other value are added at once. From there the values wait in an Array, after that sum. */
static void jh_loop_sum(JLoop *lp, sp_RbVal v, const JLoopOf *of) {
  sp_RbVal *acc = (sp_RbVal *)((char *)lp + JL_FRAME) + of->total;
  SP_GC_ROOT_RBVAL(v);
  if (acc->tag == SP_TAG_INT) {
    sp_PolyArray *a = sp_PolyArray_new();
    if (lp->i) sp_PolyArray_push(a, *acc);
    *acc = sp_box_poly_array(a);
  }
  sp_PolyArray_push((sp_PolyArray *)acc->v.p, v);
}
static sp_RbVal jh_loop_summed(JLoop *lp, FxFrame *f, const JLoopOf *of) {
  const sp_RbVal *acc = (const sp_RbVal *)((char *)lp + JL_FRAME) + of->total;
  fx_frame_exit(f);
  return fx_sum_of((sp_PolyArray *)acc->v.p, NULL);
}

/* The loop kind over the block node n with the bytecode k: called with the address of the receiver (and of the
   arguments after it) in m_arg[1], from code whose frame is M_F, the home of the block. inside: for the C code of the
   method, which has its entry in the frame stack (fx_jit_loop). */
static const uint8_t *jm_loop(const pm_node_t *n, const FxCode *k, int kind, const char *name, int inside) {
  const int nl = (int)k->names->size + 3, total = nl + k->ntemps, want = j_block_params(n), alias = j_loop_alias(kind, name);
  const uint32_t way = 0x100u + (uint32_t)(kind * 4 + alias * 2 + inside);
  name = jl_kinds[kind].names[alias];
  JSide v;
  j_side(&v);
  FxJit *j = j_new((FxCode *)k);
  const uint8_t *code = j_entry(j, n, NULL, way, NULL, 0);
  if (j && !code && j_start(k, 0)) {
    enum { S0 = M_S0, S1 = M_S1, S2 = M_S2 };
    const int32_t frame = JL_FRAME + (total + 2) * (int32_t)sizeof(sp_RbVal), acc = total * 16, item = acc + 16;
    const int32_t size = frame + (int32_t)((sizeof(FxFrame) + 15) & ~(size_t)15);
    const int ints = JL_INTS(kind);
    JLoopOf *of = jd_alloc(sizeof *of);
    *of = (JLoopOf){ n, k, jl_kinds[kind].cls, name, kind, nl, total, want, inside, !strcmp(fx_rs_owner(jl_kinds[kind].cls, name), "Enumerable") };
    mc = jm.cold;
    jw(mc, JM_ROOM);
    code = mc;
    m_in();
    m_push(M_LOC);
    m_push(M_TMP);
    m_push(M_F);
    m_alui(M_SUB, M_SP, size);
    m_mov(m_arg[2], M_F);
    m_mov(m_arg[0], M_SP);
    m_lea(M_F, M_SP, frame);
    m_lea(M_LOC, M_SP, JL_FRAME);
    m_lea(M_TMP, M_LOC, nl * (int32_t)sizeof(sp_RbVal));
    m_imm(m_arg[3], (uintptr_t)of);
    m_mov(m_arg[4], M_F);
    m_call(jh_loop_open);
    uint8_t *top = mc, *slow[4], *at, *done, *out = NULL, *stop[2] = { NULL, NULL };
    j_polls(slow);
    at = m_jmp();
    for (int i = 0; i < 4; i++) m_patch(slow[i], mc);
    m_calls(jm.polls);
    m_patch(at, mc);
    m_ld(S1, M_SP, OFF(JLoop, i));
    if (ints) {
      m_alum(M_CMP, S1, M_SP, OFF(JLoop, end));
    } else {
      m_ld(S2, M_SP, OFF(JLoop, recv));
      m_ld(S2, S2, 8);
      m_alum(M_CMP, S1, S2, OFF(sp_PolyArray, len));
    }
    done = m_jcc(kind == JL_DOWNTO ? CC_LE : CC_GE);
    const int first = fx_side(n)->first ? nl - 3 : 0;   /* (`it` is after the locals) */
    int got = want < 1 ? 0 : 1;
    if (ints) {
      if (got) {
        m_sti(M_LOC, first * 16, SP_TAG_INT);
        m_st(M_LOC, first * 16 + 8, S1);
      }
    } else {
      m_ld(S0, S2, OFF(sp_PolyArray, data));
      m_mov(S2, S1);
      m_shli(S2, 4);
      m_alu(M_ADD, S0, S2);
      m_ld16(0, S0, 0);
      if (kind == JL_SELECT || kind == JL_REJECT || kind == JL_FIND || (want > 1 && kind != JL_INDEX)) m_st16(M_LOC, item, 0);
      if (kind == JL_INDEX) {
        if (want > 0) m_st16(M_LOC, first * 16, 0);
        if (want > 1) {
          m_sti(M_LOC, 16, SP_TAG_INT);
          m_st(M_LOC, 24, S1);
        }
        got = want < 2 ? want : 2;
      } else if (want > 1) {
        got = want;
      } else if (want) {
        m_st16(M_LOC, first * 16, 0);
      }
    }
    if (first) got = 0;
    if (got < nl - 3) {
      m_imm(S0, SP_TAG_NIL);
      m_g2x(1, S0);
      for (int i = got; i < nl - 3; i++) m_st16(M_LOC, i * 16, 1);
    }
    if (want > 1 && !ints && kind != JL_INDEX) {
      m_mov(m_arg[0], M_F);
      m_lea(m_arg[1], M_LOC, item);
      m_imm(m_arg[2], (uint64_t)want);
      m_imm(m_arg[3], (uintptr_t)of);
      m_call(jh_loop_spread);
    }
    m_lda(S0, &L.serial);
    m_alui(M_ADD, S0, 1);
    m_sta(&L.serial, S0);
    m_st(M_F, OFF(FxFrame, serial), S0);
    m_ld(S2, M_F, OFF(FxFrame, fs));
    m_lds32(S1, M_F, OFF(FxFrame, depth));
    m_shli(S1, 4);
    m_alum(M_ADD, S1, S2, OFF(FxFrameStack, fr));
    m_st(S1, OFF(FxFrameAt, serial), S0);
    m_cmpai(&L.ops, (int32_t)jm.gen);
    uint8_t *changed = m_jcc(CC_NE);
    m_calls(jm.base + j->entry[0]);
    uint8_t *back = mc;
    m_lea(M_LOC, M_SP, JL_FRAME);   /* (a Proc took the slots with it) */
    m_cmpai(&L.ops, (int32_t)jm.gen);
    at = m_jcc(CC_EQ);
    m_mov(m_arg[3], S2);
    m_mov(m_arg[2], S0);
    m_mov(m_arg[1], M_F);
    m_mov(m_arg[0], M_SP);
    m_imm(m_arg[4], (uintptr_t)of);
    m_call(jh_loop_left);
    m_test32(S0, S0);
    m_ld(S0, M_SP, OFF(JLoop, v));
    m_ld(S2, M_SP, OFF(JLoop, v) + 8);
    out = m_jcc(CC_NE);
    m_patch(at, mc);
    /* the value of the run */
    if (kind == JL_MAP || kind == JL_NEW) {
      m_mov(m_arg[1], S0);
      m_ld(m_arg[0], M_LOC, acc + 8);
      m_call(jh_loop_keep);   /* (the value is in two registers: m_arg[1] and S2) */
    } else if (kind == JL_SUM) {
      m_alui(M_CMP, S0, SP_TAG_INT);
      slow[0] = m_jcc(CC_NE);
      m_cmpm32i(M_LOC, acc, SP_TAG_INT);
      slow[1] = m_jcc(CC_NE);
      m_ld(S1, M_LOC, acc + 8);
      m_alu(M_ADD, S1, S2);
      slow[2] = m_jcc(CC_O);
      m_st(M_LOC, acc + 8, S1);
      at = m_jmp();
      for (int i = 0; i < 3; i++) m_patch(slow[i], mc);
      m_mov(m_arg[1], S0);
      m_mov(m_arg[0], M_SP);
      m_imm(m_arg[3], (uintptr_t)of);
      m_call(jh_loop_sum);
      m_patch(at, mc);
    } else if (kind >= JL_SELECT) {
      /* its truth: nil has the tag 4, false the tag 3 and 0 */
      m_alui(M_CMP, S0, SP_TAG_NIL);
      uint8_t *no = m_jcc(CC_EQ);
      m_alui(M_CMP, S0, SP_TAG_BOOL);
      uint8_t *yes = m_jcc(CC_NE);
      m_test32(S2, S2);
      uint8_t *no2 = m_jcc(CC_EQ);
      m_patch(yes, mc);
      const int on = kind == JL_SELECT || kind == JL_ANY || kind == JL_NONE || kind == JL_FIND || kind == JL_COUNT;   /* a value that is true has work to do */
      uint8_t *skip = NULL;
      if (!on) {
        skip = m_jmp();
        m_patch(no, mc);
        m_patch(no2, mc);
      }
      if (kind == JL_SELECT || kind == JL_REJECT) {
        m_ld(m_arg[1], M_LOC, item);
        m_ld(m_arg[2], M_LOC, item + 8);
        m_ld(m_arg[0], M_LOC, acc + 8);
        m_call(jh_loop_keep);
      } else if (kind == JL_COUNT) {
        m_ld(S1, M_LOC, acc + 8);
        m_alui(M_ADD, S1, 1);
        m_st(M_LOC, acc + 8, S1);
      } else if (kind == JL_FIND) {
        m_ld(S0, M_LOC, item);
        m_ld(S2, M_LOC, item + 8);
        stop[0] = m_jmp();
      } else {
        m_imm(S0, SP_TAG_BOOL);
        m_imm(S2, kind == JL_ANY);
        stop[0] = m_jmp();
      }
      if (on) {
        m_patch(no, mc);
        m_patch(no2, mc);
      } else {
        m_patch(skip, mc);
      }
    }
    m_cmpmi(M_F, OFF(FxFrame, env), 0);
    at = m_jcc(CC_EQ);
    m_mov(m_arg[0], M_SP);
    m_mov(m_arg[1], M_F);
    m_imm(m_arg[2], (uintptr_t)of);
    m_call(jh_loop_again);
    m_patch(at, mc);
    m_ld(S1, M_SP, OFF(JLoop, i));
    m_alui(kind == JL_DOWNTO ? M_SUB : M_ADD, S1, 1);
    m_st(M_SP, OFF(JLoop, i), S1);
    m_patch(m_jmp(), top);
    m_patch(done, mc);
    if (kind == JL_MAP || kind == JL_NEW || kind == JL_SELECT || kind == JL_REJECT || kind == JL_COUNT || kind == JL_SUM) {
      m_ld(S0, M_LOC, acc);
      m_ld(S2, M_LOC, acc + 8);
      if (kind == JL_SUM) {
        m_cmpm32i(M_LOC, acc, SP_TAG_INT);
        at = m_jcc(CC_EQ);
        m_mov(m_arg[0], M_SP);
        m_mov(m_arg[1], M_F);
        m_imm(m_arg[2], (uintptr_t)of);
        m_call(jh_loop_summed);
        m_patch(at, mc);
      }
    } else if (kind == JL_ANY || kind == JL_ALL || kind == JL_NONE) {
      m_imm(S0, SP_TAG_BOOL);
      m_imm(S2, kind != JL_ANY);
    } else if (kind == JL_FIND) {
      m_imm(S0, SP_TAG_NIL);
      m_imm(S2, 0);
    } else {
      m_ld(S1, M_SP, OFF(JLoop, recv));
      m_ld(S0, S1, 0);
      m_ld(S2, S1, 8);
    }
    m_patch(out, mc);
    if (stop[0]) m_patch(stop[0], mc);
    /* (the entry of the builtin method is the one below the frame of the block) */
    m_ld32(S1, M_SP, 0);
    m_stt32(J_TLS(sp_gc_nroots), S1);
    m_ld(R8, M_F, OFF(FxFrame, fs));
    m_ld32(S1, M_SP, OFF(JLoop, depth));
    m_st32(R8, OFF(FxFrameStack, depth), S1);
    m_alui(M_ADD, M_SP, size);
    m_pop(M_F);
    m_pop(M_TMP);
    m_pop(M_LOC);
    m_ret();
    m_patch(changed, mc);
    jf_changed(k, back);
    m_flush((uint8_t *)code, mc);
    jm.cold = mc;
    j_entry_add(j, n, NULL, way, code, NULL);
  }
  j_side_end(&v);
  return code;
}

/* ---- the routines that all code shares ---- */

/* Calls fn(M_FAR) with every other register kept, and answers in M_FAR. */
static const uint8_t *jm_saver(const void *fn) {
  const uint8_t *at = mc;
  const int32_t room = sizeof(JRegs) + M_GAP;
  m_in();
  m_alui(M_SUB, M_SP, room);
  for (int r = 0; r < 16; r++) if (r != M_SP && r != M_FAR) m_st(M_SP, r * 8, r);
  for (int x = 0; x < 16; x++) m_fst(M_SP, 128 + x * 8, x);
  m_mov(m_arg[0], M_FAR);
  m_call(fn);
  m_mov(M_FAR, M_S0);
  for (int r = 0; r < 16; r++) if (r != M_SP && r != M_FAR) m_ld(r, M_SP, r * 8);
  for (int x = 0; x < 16; x++) m_fld(x, M_SP, 128 + x * 8);
  m_alui(M_ADD, M_SP, room);
  m_ret();
  return at;
}

static const uint8_t m_kept[] = { RBX, RBP, R12, R13, R14, R15 };   /* the registers that a C function keeps */

static void jm_routines(void) {
  uint8_t *start = mc = jm.cold;
  jw(mc, JM_ROOM);
  /* sp_RbVal enter(f, temps, code), and the same for the code of a piece, which leaves by itself */
  for (int piece = 0; piece < 2; piece++) {
    *(piece ? &jm.enter_piece : &jm.enter) = mc;
    m_in();
    m_open();
    for (size_t i = 0; i < sizeof m_kept; i++) m_push(m_kept[i]);
    m_alui(M_SUB, M_SP, M_GAP);
    m_mov(M_F, m_arg[0]);
    m_mov(M_TMP, m_arg[1]);
    m_mov(M_FAR, m_arg[2]);
    m_ld(M_LOC, M_F, OFF(FxFrame, locals));
    uint8_t *to = NULL, *over = NULL;
    if (piece) {
      over = m_jmp();
      to = mc;
      m_in();
      m_alui(M_SUB, M_SP, M_GAP);
      m_jmpr(M_FAR);
      m_patch(over, mc);
      m_calls(to);
    } else {
      m_callr(M_FAR);
    }
    m_alui(M_ADD, M_SP, M_GAP);
    for (size_t i = sizeof m_kept; i--;) m_pop(m_kept[i]);
    m_shut();
    m_retc();
  }
  /* sp_RbVal out(f, args, code, block, self): the call of a method or a block (jm_method, jm_yield) from C. f has the
     frame stack */
  jm.out = mc;
  m_in();
  m_open();
  for (size_t i = 0; i < sizeof m_kept; i++) m_push(m_kept[i]);
  m_alui(M_SUB, M_SP, M_GAP);
  m_mov(M_F, m_arg[0]);
  m_mov(M_FAR, m_arg[3]);   /* (the order is that of the registers: each is read before it is written) */
  m_mov(M_S1, m_arg[2]);
  m_mov(M_S0, m_arg[4]);
  m_mov(M_S2, m_arg[5]);
  m_callr(M_S1);
  m_alui(M_ADD, M_SP, M_GAP);
  for (size_t i = sizeof m_kept; i--;) m_pop(m_kept[i]);
  m_shut();
  m_retc();
  /* a stub jumps here with the offset of its record in M_S0 */
  jm.stub = mc;
  m_alui(M_SUB, M_SP, sizeof(JRegs));
  for (int r = 0; r < 16; r++) if (r != M_SP) m_st(M_SP, r * 8, r);
  for (int x = 0; x < 16; x++) m_fst(M_SP, 128 + x * 8, x);
  m_mov(m_arg[0], M_S0);
  m_mov(m_arg[1], M_SP);
  m_mov(m_arg[2], M_F);
  m_mov(m_arg[3], M_TMP);
  m_call(fx_jit_stub);
  m_mov(M_FAR, M_S0);
  for (int r = 0; r < 16; r++) if (r != M_SP && r != M_FAR) m_ld(r, M_SP, r * 8);
  for (int x = 0; x < 16; x++) m_fld(x, M_SP, 128 + x * 8);
  m_alui(M_ADD, M_SP, sizeof(JRegs));
  m_jmpr(M_FAR);
  /* the interpreter takes over: with the code in m_arg[1] and the instruction in m_arg[3] */
  jm.leave = mc;
  m_mov(m_arg[0], M_F);
  m_mov(m_arg[2], M_TMP);
  m_call(fx_jit_leave);
  m_alui(M_ADD, M_SP, M_GAP);
  m_ret();
  /* the state is not the usual one after a call: the code in m_arg[1], the instruction in M_S1, the value of the
     call in M_S0 and M_S2, which are kept when the code can go on */
  jm.event = mc;
  m_in();
  m_alui(M_SUB, M_SP, 32 + M_GAP);
  m_st(M_SP, 0, M_S0);
  m_st(M_SP, 8, M_S2);
  m_st(M_SP, 16, M_S1);
  m_st(M_SP, 24, m_arg[1]);
  m_imm(m_arg[0], jm.gen);
  m_call(fx_jit_event);
  m_test32(M_S0, M_S0);
  uint8_t *out = m_jcc(CC_NE);
  m_ld(M_S0, M_SP, 0);
  m_ld(M_S2, M_SP, 8);
  m_alui(M_ADD, M_SP, 32 + M_GAP);
  m_ret();
  m_patch(out, mc);
  m_alui(M_CMP, M_S0, 1);
  out = m_jcc(CC_NE);
  m_alui(M_ADD, M_SP, 32 + M_GAP + M_WAY + M_GAP);   /* (and the way back) */
  m_imm(M_S0, SP_TAG_NIL);
  m_imm(M_S2, 0);
  m_ret();
  m_patch(out, mc);
  m_mov(m_arg[0], M_F);
  m_ld(m_arg[1], M_SP, 24);
  m_ld(m_arg[3], M_SP, 16);
  m_ld(m_arg[4], M_SP, 0);
  m_ld(m_arg[5], M_SP, 8);
  m_mov(m_arg[2], M_TMP);
  m_alui(M_ADD, M_SP, 32 + M_GAP + M_WAY);
  m_call(fx_jit_finish);
  m_alui(M_ADD, M_SP, M_GAP);
  m_ret();
  /* the call of the target of the site in M_FAR with the block of its node, with the rest as for the target. M_FAR is 1
     after it when a break in the block ended the call, or else 0. */
  _Static_assert(sizeof(FxBlock) % 16 == 8, "the stack is at a multiple of 16");
  jm.callb = mc;
  const int32_t room = sizeof(FxBlock) + 40 + M_GAP;
  m_in();
  m_alui(M_SUB, M_SP, room);
  m_st(M_SP, sizeof(FxBlock) + 8, M_S0);
  m_st(M_SP, sizeof(FxBlock) + 16, M_S2);
  m_st(M_SP, sizeof(FxBlock) + 24, m_arg[1]);
  m_st(M_SP, sizeof(FxBlock) + 32, M_FAR);
  m_mov(m_arg[2], M_FAR);
  m_mov(m_arg[0], M_SP);
  m_mov(m_arg[1], M_F);
  m_mov(m_arg[3], M_TMP);
  m_lea(m_arg[4], M_SP, sizeof(FxBlock));   /* (the call that ran in the frame before) */
  m_call(jh_block);
  m_cmpa32i(&L.ctl, FX_CTL_NONE);   /* (a to_proc of the program can leave) */
  uint8_t *none = m_jcc(CC_NE);
  m_mov(M_FAR, M_S0);
  m_ld(M_S0, M_SP, sizeof(FxBlock) + 8);
  m_ld(M_S2, M_SP, sizeof(FxBlock) + 16);
  m_ld(m_arg[1], M_SP, sizeof(FxBlock) + 24);
  m_ld(M_S1, M_SP, sizeof(FxBlock) + 32);
  m_callm(M_S1, OFF(JSite, c.target));
  m_patch(none, mc);
  m_ld(M_FAR, M_SP, sizeof(FxBlock));
  m_st(M_F, OFF(FxFrame, call), M_FAR);
  m_cmpa32i(&L.ctl, FX_CTL_BREAK_BLOCK);
  uint8_t *end = m_jcc(CC_NE);
  m_lda(M_FAR, &L.ctl_target);
  m_alu(M_CMP, M_FAR, M_SP);
  uint8_t *other = m_jcc(CC_NE);
  m_lda(M_S0, &L.ctl_val);
  m_lda(M_S2, (const char *)&L.ctl_val + 8);
  m_stai32(&L.ctl, FX_CTL_NONE);
  m_imm(M_FAR, 1);
  uint8_t *broke = m_jmp();
  m_patch(end, mc);
  m_patch(other, mc);
  m_imm(M_FAR, 0);
  m_patch(broke, mc);
  m_alui(M_ADD, M_SP, room);
  m_ret();
  jm.save = jm_saver(sp_gc_wb_slow);
  jm.polls = jm_saver(jh_poll);
  jm.grow = jm_saver(jh_grow);
  jm.roots = jm_saver(jh_roots);
  jm.often = jm_saver(jh_often);
  jf_routines();
  m_flush(start, mc);
  jm.cold = mc;
}

/* ---- the way in ---- */

static int jm_open(void) {
  const size_t code = JM_CODE;
  jm.page = (size_t)sysconf(_SC_PAGESIZE);
  /* Near the program, so that code reaches its variables and functions in one step, and before it: the heap of malloc
     begins behind the program, up to 1 GB away, and grows up. A map in its way ends that growth, and the malloc of glibc
     that meets one can answer NULL with all memory free. A program at a low address has no room before it, and the code
     goes as far behind it as one step reaches. */
#ifdef FX_JIT_FAR   /* (a test of the way without that) */
  uintptr_t want = (uintptr_t)1 << 44;
#else
  const uintptr_t at = (uintptr_t)&L & ~(uintptr_t)0xfffff;
  uintptr_t want = at > (uintptr_t)1 << 30 ? at - ((uintptr_t)(M_CODE_FIRST ? 256 : 128) << 20) : at + ((uintptr_t)3 << 29);
#endif
  uint8_t *p = MAP_FAILED;
  for (int i = 0; i < 6; i++, want -= (uintptr_t)1 << 27) {
    p = mmap((void *)want, code + JM_DATA, PROT_READ | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (p == MAP_FAILED) break;
    if ((uintptr_t)p == want) break;
    if (i < 5) munmap(p, code + JM_DATA);
  }
  /* (a process can be one that never runs what it wrote: MemoryDenyWriteExecute of systemd) */
  if (p == MAP_FAILED || mprotect(p, jm.page, PROT_READ | PROT_WRITE) || mprotect(p, jm.page, PROT_READ | PROT_EXEC) ||
      mprotect(p + (M_CODE_FIRST ? code : 0), JM_DATA, PROT_READ | PROT_WRITE)) {
    if (p != MAP_FAILED) munmap(p, code + JM_DATA);
    jm.on = 0;
    return 0;
  }
  jm.base = p;
  jm.data = p + (M_CODE_FIRST ? code : 0);
  jm.data_end = jm.data + JM_DATA;
  jm.code = p + (M_CODE_FIRST ? 0 : JM_DATA);
  jm_part(jm.code);
  jm.data += 16;   /* (no record has the offset 0) */
  jh_init();
  const char *e = getenv("FX_JIT_MAP");
  if (e && *e == '1') {
    char name[64];
    snprintf(name, sizeof name, "/tmp/perf-%d.map", (int)getpid());
    jm.map = fopen(name, "w");
  }
  return 1;
}

/* Brings the kinds of values up to date that compiled code computes with. */
static void fx_jit_look(void) {
  if (fx_fast_dirty) fx_fast_recheck();
  const int off = fx_fast_off & (FX_FAST_INT | FX_FAST_FLT | FX_FAST_SYM | FX_FAST_ARY);
  if (!jm.gen || off != jm.off || fx_array_singletons != jm.single || fx_re_loud != jm.loud) {
    if (sp_stack_short((size_t)32 << 10)) sp_stack_too_deep();   /* (before the change, which the next look makes) */
    jm.off = off;
    jm.single = fx_array_singletons;
    jm.loud = fx_re_loud;
    if (!jm.gen || jm.codes) {
      /* the code that is there stays for the frames that run in it, and leaves at its next look (j_state) */
      jm.gen++;
      jm.codes = 0;
      memset(jm.free_stub, 0, sizeof jm.free_stub);
      memset(jm.names, 0, sizeof jm.names);
      jm.sw = 0;
      if (jm.gen > 16) jm.on = 0;
      (void)fx_ivar_word();   /* (a compile makes no object) */
      if (jm.on && (jm.base || jm_open())) jm_routines();
      jw_close();
    }
  }
  if (fx_jit_changes.all || fx_jit_changes.n) js_look();
  L.ops = jm.gen;
}

/* Runs the bytecode k from the instruction pc in machine code, when it has some or gets some: answers whether it did. */
static int fx_jit_run(FxFrame *f, FxCode *k, sp_RbVal *temps, int pc, sp_RbVal *out) {
  if (!L.ops) fx_jit_look();
  if (!jm.on) { k->hot = -30000; return 0; }
  const int esc = f->heap || f->env;
  FxJit *j = k->jit;
  if ((!j || j->gen != jm.gen || pc || !j->entry[esc]) && j_short()) return 0;
  if (!j || j->gen != jm.gen) {
    j_begin();
    j = j_new(k);
    if (!j) { jw_close(); k->hot = -30000; return 0; }
  }
  uint32_t at = j->entry[esc];
  if (pc) {
    /* a loop that runs now: a piece for any type starts at it */
    J.k = k;
    J.j = j;
    j_begin();
    if (jm.full || !j_room(4 * JM_ROOM)) { jw_close(); k->hot = -30000; return 0; }
    memset(&J.c, 0, sizeof J.c);
    J.c.esc = (uint8_t)esc;
    jw(J.cold, JM_ROOM);
    at = JOFF(j_stub(pc, 0, NULL));
    jm.cold = J.cold;
  } else if (!at) {
    at = j_start(k, esc);
  }
  jw_close();
  if (!at) { k->hot = -30000; return 0; }
  *out = ((sp_RbVal (*)(FxFrame *, sp_RbVal *, const void *))(pc ? jm.enter_piece : jm.enter))(f, temps, jm.base + at);
  return 1;
}

/* ---- calls from C ---- */

/* Whether the entry o is that of the call, or gets to be it now, and has code. */
static SP_NOINLINE int jm_out_look(const FxCode *k, const FxMethod *m, const FxBlock *b, const FxEntry *at, uint32_t way) {
  const void *key = m ? (const void *)m : b->node;
  JOut *o = &k->jit->out;
  if (j_short() || jm.full) return 0;
  JOut now = { .m = key, .from = at, .way = way, .epoch = fx_jit_epoch };
  j_begin();
  const uint8_t *to = NULL;
  const int argc = (int)(way & 0xff);
  if (m && m->kind == FX_M_DEF) {
    const JHow how = { .entry = at, .argc = (uint8_t)argc, .single = way >> 8 & 1, .hash = way >> 9 & 1, .block = way >> 10 & 1 };
    if (j_code_of(m, &how) == k) to = jm_method(m, k, &how);
  } else if (m) {
    if (j_code_of_proc(m, at, argc) == k) to = jm_yield(((const FxProc *)m->proc)->b.node, k, argc, 1, m, at);
  } else if (j_block_code(b->node, b->home, JK_REGS | JK_PAIR) == k) {
    to = jm_yield(b->node, k, argc, b->lambda, NULL, NULL);
  }
  jw_close();
  now.code = to ? JOFF(to) : 0;
  *o = now;
  return to != NULL;
}
static SP_INLINE int jm_out_run(const FxCode *k, const FxMethod *m, const FxBlock *b, const FxEntry *at, uint32_t way, sp_RbVal self,
                                sp_RbVal *argv, sp_RbVal *out) {
  const FxJit *j = k->jit;
  if (!j || j->gen != jm.gen || L.ops != jm.gen || !jm.gen || fx_tp_on || L.nusing) return 0;
  const JOut *o = &j->out;
  if (SP_UNLIKELY(o->m != (m ? (const void *)m : b->node) || o->from != at || o->way != way || o->epoch != fx_jit_epoch) &&
      !jm_out_look(k, m, b, at, way)) return 0;
  if (!o->code) return 0;
  FxFrame f;
  f.fs = fx_fs();
  *out = ((sp_RbVal (*)(FxFrame *, sp_RbVal *, const void *, const FxBlock *, sp_RbVal))jm.out)(&f, argv, jm.base + o->code, b, self);
  return 1;
}

/* fx_invoke_def and fx_invoke_proc in machine code, for a body with the hot bytecode k: answers whether it ran. self and
   argv are rooted by the caller. */
static int fx_jit_invoke(const FxCode *k, const FxMethod *m, const FxEntry *at, sp_RbVal self, int argc, sp_RbVal *argv,
                         const FxBlock *blk, sp_RbVal *out) {
  const int hash = L.kwhash != NULL;
  if (argc > 255 || fx_flagged_kw || L.ctl != FX_CTL_NONE || (hash && (!argc || argv[argc - 1].tag != SP_TAG_OBJ || argv[argc - 1].v.p != L.kwhash)))
    return 0;
  const uint32_t way = m->kind == FX_M_PROC ? (uint32_t)argc
                     : (uint32_t)argc | (uint32_t)(self.tag == SP_TAG_CLASS) << 8 | (uint32_t)hash << 9 | (uint32_t)(blk != NULL) << 10;
  return jm_out_run(k, m, blk, at, way, self, argv, out);
}
/* The same for fx_yield of the block b, whose home lives and which takes argc plain arguments. */
static int fx_jit_yield(const FxCode *k, const FxBlock *b, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (argc > 255 || L.ctl != FX_CTL_NONE) return 0;
  sp_RbVal at;   /* (the FxBlock goes where a method has its self) */
  memset(&at, 0, sizeof at);
  memcpy(&at, &b, sizeof b);
  return jm_out_run(k, NULL, b, NULL, (uint32_t)argc | (uint32_t)b->lambda << 16, at, argv, out);
}

/* The loop of the builtin method name of r over a block, in machine code when it has many turns or the block is hot:
   answers whether it ran, and its value or a pending jump. */
static int fx_jit_loop(sp_RbVal r, const char *name, int argc, const sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (!jm.on || !blk || blk->cfn || blk->lambda || !blk->node || argc > 1 || fx_tp_on || L.nusing || L.ctl != FX_CTL_NONE) return 0;
  const char *cls = r.tag == SP_TAG_INT ? "Integer" : fx_plain_array(r) ? "Array" : jh_int_range(r) ? "Range" : NULL;
  if (!cls || (argc && (argv[0].tag != SP_TAG_INT || argv[0].v.i == INT64_MAX || argv[0].v.i == INT64_MIN))) return 0;
  const sp_Range *g = r.v.p;
  const sp_int turns = *cls == 'A' ? ((const sp_PolyArray *)r.v.p)->len : *cls == 'R' ? g->last / 2 - g->first / 2
                       : argc ? 100 : r.v.i;
  const pm_node_t *body = PM_NODE_TYPE_P(blk->node, PM_BLOCK_NODE) ? ((const pm_block_node_t *)blk->node)->body : NULL;
  const FxCode *k = fx_is_body(body) ? fx_side(body)->bc.code : NULL;
  if (turns < (k && k->hot >= fx_jit_after ? 2 : fx_jit_after)) return 0;
  if (!L.ops) fx_jit_look();
  if (!jm.on || !fx_frame_live(blk)) return 0;
  const uint8_t *to;
  const JLoopIn *was = k && k->jit && k->jit->gen == jm.gen && k->jit->loop.code && fx_bc_on ? &k->jit->loop : NULL;
  if (was && *jl_kinds[was->kind].cls == *cls && jl_kinds[was->kind].argc == argc && !strcmp(jl_kinds[was->kind].names[was->alias], name)) {
    to = jm.base + was->code;
  } else {
    const int kind = j_loop_kind(cls, name, argc);
    if (kind < 0 || !(k = j_block_code(blk->node, blk->home, JK_REGS | (JL_ONE(kind) ? JK_PAIR : 0)))) return 0;
    if (!jm.base || jm.full || j_short()) return 0;
    j_begin();
    to = jm_loop(blk->node, k, kind, name, 1);
    jw_close();
    if (!to) return 0;
    k->jit->loop = (JLoopIn){ JOFF(to), (uint8_t)kind, (uint8_t)j_loop_alias(kind, name) };
  }
  sp_RbVal s[2] = { r, argc ? argv[0] : sp_box_nil() };
  SP_GC_ROOT_RBVAL(s[0]);
  sp_re_frame lf;
  const int lex = fx_re_switches(blk);
  if (lex) sp_re_lex_enter(&lf, blk->re_home);
  *out = ((sp_RbVal (*)(FxFrame *, sp_RbVal *, const void *))jm.enter)(blk->home, s, to);
  if (lex) sp_re_frame_pop(&lf);
  if (L.ctl == FX_CTL_BREAK) {
    if (!fx_break_open(blk)) {
      L.ctl = FX_CTL_NONE;
      sp_raise_cls("LocalJumpError", "break from proc-closure");
    }
    L.ctl = FX_CTL_BREAK_BLOCK;
    L.ctl_target = blk->site;
  }
  return 1;
}

static void __attribute__((constructor)) fx_jit_env(void) {
  const char *e = getenv("FX_JIT");
  if (e && *e == '0') jm.on = 0;
  jm.stat = getenv("FX_JIT_STAT") != NULL;
  e = getenv("FX_JIT_AFTER");
  if (e && *e) fx_jit_after = atoi(e) < 10000 ? atoi(e) : 10000;
}
static void __attribute__((destructor)) fx_jit_report(void) {
  if (!jm.stat || !jm.base) return;
  fprintf(stderr, "jit: %zu bodies, %zu methods, %zu pieces, %zu stubs, %zu bytes of code, %zu of rare paths, %zu of data, state %u%s\n",
          jm.codes, jm.entries, jm.blocks, jm.stubs, (size_t)(jm.hot - jm.cold_end) + (size_t)(jm.cold_end - jm.code), (size_t)(jm.cold - jm.hot_end),
          (size_t)(jm.data - (jm.data_end - JM_DATA)), jm.gen, jm.full ? ", full" : "");
}

#else

static int fx_jit_run(FxFrame *f, FxCode *k, sp_RbVal *temps, int pc, sp_RbVal *out) {
  (void)f, (void)k, (void)temps, (void)pc, (void)out;
  return 0;
}
static int fx_jit_invoke(const FxCode *k, const FxMethod *m, const FxEntry *at, sp_RbVal self, int argc, sp_RbVal *argv,
                         const FxBlock *blk, sp_RbVal *out) {
  (void)k, (void)m, (void)at, (void)self, (void)argc, (void)argv, (void)blk, (void)out;
  return 0;
}
static int fx_jit_yield(const FxCode *k, const FxBlock *b, int argc, sp_RbVal *argv, sp_RbVal *out) {
  (void)k, (void)b, (void)argc, (void)argv, (void)out;
  return 0;
}
static int fx_jit_loop(sp_RbVal r, const char *name, int argc, const sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  (void)r, (void)name, (void)argc, (void)argv, (void)blk, (void)out;
  return 0;
}

#endif
