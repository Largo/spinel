/* Baked tables: which constants' values the program gets as data.
 *
 * A constant written once, as the program loads, by an expression nothing
 * outside it feeds (ct_table.h runs such an expression) has a value known
 * when the program is compiled. The pass here decides, constant write by
 * constant write, whether the program is given that value: the elements of
 * its Integer and Float arrays as initialized data, and a short list of the
 * arrays to build around them. The emitter (codegen_bake.c) prints what is
 * decided here, and lib/sp_array.h says what the program does with it.
 *
 * A table is baked only in the form the program's own code would have built
 * it in, array by array. A reader of the constant is compiled against that
 * form (an Integer array read through a pointer cast, without a test), so
 * another form that holds the same values would be a wrong program:
 *   - where the constant's slot is a typed array (Integer array, Float
 *     array, or an array of such rows), the slot's type is the form;
 *   - where it is a general Array, each array inside it takes the form of
 *     the expression that made it (TbLimits.rep_of), and a table with an
 *     array whose form the run cannot tell is left as written.
 */
#ifndef SPINEL_ANALYZE_BAKE_H
#define SPINEL_ANALYZE_BAKE_H

#include "compiler.h"

/* --bake=N: the most bytes of table data a program is given; 0 for none */
extern long long g_opt_bake_bytes;

/* One baked constant write: the arguments of sp_static_tab_make. */
typedef struct {
  int node;                       /* the ConstantWriteNode */
  int index;                      /* its number among the program's tables, from 0 */
  int again;                      /* its file's top level may run a second time, which needs the code as written */
  long long *iv; long long niv;   /* the Integers of its Integer arrays, array after array */
  double *fv; long long nfv;      /* the Floats of its Float arrays, then those its general Arrays hold */
  int *iruns; int niruns;         /* triples (count, length, frozen) over the Integer arrays */
  int *fruns; int nfruns;         /* ...and over the Float arrays */
  long long nir, nfr;             /* how many of each */
  long long *prog; long long nprog;   /* the arrays to build (lib/sp_array.c), NULL when the value is one record */
  int root_kind; long long root;
} BakedTable;

/* Decide every constant write of the program. `skip` answers 1 for a write
   the emitter does not print (a pruned constant's). */
void an_bake_tables(Compiler *c, int (*skip)(int node));
/* The table of constant write `node`, or NULL: its value is built as written. */
const BakedTable *an_baked_table(int node);
/* The tables decided, by number: an_baked_count of them. */
int an_baked_count(void);
const BakedTable *an_baked_at(int index);
void an_bake_free(void);

#endif
