/* A table's initializer, run when the program is compiled.
 *
 * A program often computes a table of numbers once, as it loads:
 *
 *   TILE_LUT = [0x0, 0x4, 0x8, 0xc].map do |attr|
 *     (0..7).map do |j|
 *       (0...0x10000).map do |i|
 *         clr = i[15 - j] * 2 + i[7 - j]
 *         clr != 0 ? attr | clr : 0
 *       end
 *     end.transpose
 *   end
 *
 * Nothing in it comes from outside the expression, so its value is known
 * when the program is compiled. This evaluator runs such an expression and
 * answers the Arrays it makes: which Array holds which, each Array once
 * however many places hold it. The caller (analyze_bake.c) decides whether
 * the program may be given that value in place of the code (the core
 * methods the run took are listed for it to ask about), and the code
 * generator writes the numbers into the program as data.
 *
 * It is not the class-body evaluator (ct_eval.h), which follows what a body
 * does to the program's classes and constants over a handful of values.
 * This one does one thing over millions: Integer and Float arithmetic,
 * locals, conditionals, and the Array and Range methods a table is built
 * with, on values of its own. It first turns the expression into a small
 * tree of its own operations (tb_lower: a name looked up once, a local a
 * slot), which is also where an expression it does not follow is turned
 * down before anything runs, and then runs that tree.
 *
 * What it does not follow, it does not guess: any node, method, operand
 * kind or result outside the list answers 0, and the expression stays as
 * written. That covers every case where the program's run could differ:
 *   - an Integer result past 64 bits (a Bignum, a RangeError or a wrapped
 *     value, by the program's overflow mode), a division by zero, an index
 *     that raises, a comparison that raises;
 *   - a Float operation whose result the C library computes (`**`, `%`,
 *     Math), which two libraries may round differently;
 *   - a store into an Array a block is walking, or a frozen one;
 *   - more work than the limits allow.
 */
#ifndef SPINEL_CT_TABLE_H
#define SPINEL_CT_TABLE_H

#include "node_table.h"

typedef enum { TB_NIL = 0, TB_FALSE, TB_TRUE, TB_INT, TB_FLT, TB_ARR,
               TB_VOID /* a value the run cannot hold (a Range `each` answers): only dropped */ } TbKind;
typedef struct { unsigned char k; union { long long i; double f; int a; } u; } TbVal;

/* The form the program holds an Array in: the type the analysis gave the
   expression that made it says which (TbLimits.rep_of), and every other
   expression the Array is the value of must agree. An Array is TB_REP_ANY
   where the run cannot tell: no expression of an Array type made it (a pair
   of `zip`), or two expressions of different types held it, which in the
   program is a conversion to another Array. */
typedef enum { TB_REP_NONE = 0,  /* not the value of any expression yet */
               TB_REP_INT,       /* Integers alone, held unboxed */
               TB_REP_FLT,       /* Floats alone, held unboxed */
               TB_REP_POLY,      /* any values, boxed */
               TB_REP_ROWS,      /* Arrays of one unboxed kind, held by pointer */
               TB_REP_ANY } TbRep;

/* An Array of the run. While every element is an Integer they are in `iv`
   alone (most of a table is such Arrays, and a boxed element is twice the
   size); the first other element moves them to `v`. */
typedef struct {
  long long *iv; TbVal *v;
  int len, cap;
  unsigned char frozen;   /* `freeze` ran on it */
  unsigned char rep;      /* TbRep: the form the program's own code builds it in */
  int walks;              /* the blocks walking it now: a store then is not followed */
  /* for the caller's walk of the result (tb_result_*): */
  int refs;               /* how many elements of reached Arrays, and the root, hold it */
  int id;                 /* the caller's number for it, -1 until given */
} TbArr;

/* a core method the run took: `cls` an instance's class ("Integer",
   "Float", "Array", "Range", "NilClass", "TrueClass", "FalseClass") or,
   with `meta`, the class itself (Array.new) */
typedef struct { const char *cls; const char *meth; int meta; } TbRan;

typedef struct {
  long long steps;   /* operations run at most */
  long long cells;   /* elements allocated at most, over all Arrays the run makes */
  /* The Integer or Float literal node a read of a constant stands for (the
     constant's only write, which every read comes after), or -1: the
     expression is not followed then. NULL: no constant is read. */
  int (*lit_of)(void *ctx, int node);
  /* The form (TbRep) an Array that is the value of expression `node` has in
     the program, TB_REP_NONE for an expression of no one Array type. NULL:
     the forms are not asked for (every Array stays TB_REP_NONE). */
  int (*rep_of)(void *ctx, int node);
  void *ctx;
} TbLimits;

typedef struct {
  TbVal root;
  TbArr *arr; int narr, carr;
  TbRan *ran; int nran, cran;
  int names_array;        /* 1 + a node of the expression that reads the constant Array (Array.new), or 0 */
  long long steps, cells; /* what the run used */
  const char *why;        /* on 0: what stopped it (a literal), for the trace */
  int why_node;           /* ...and the node, or -1 */
} TbResult;

/* The value of expression `node`: 1 when the run followed all of it, with
   the value in out->root and its Arrays in out->arr. 0 where it did not,
   with out->why saying what stopped it. Free `out` with tb_result_free
   either way. */
int tb_eval(const NodeTable *nt, int node, const TbLimits *lim, TbResult *out);
void tb_result_free(TbResult *r);

/* element i of Array a of the result, whichever form holds it */
static inline TbVal tb_arr_at(const TbArr *a, int i) {
  if (a->iv) { TbVal v; v.k = TB_INT; v.u.i = a->iv[i]; return v; }
  return a->v[i];
}

#endif
