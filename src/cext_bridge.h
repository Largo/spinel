#ifndef SPINEL_CEXT_BRIDGE_H
#define SPINEL_CEXT_BRIDGE_H
#include "compiler.h"
#include "../lib/sp_cext_kinds.h"
void desugar_cext_decls(Compiler *c);
void inherit_cext_layouts(Compiler *c);
void register_cext_layouts(Compiler *c);
int *cext_container_stores(Compiler *c, const char *name, Scope *scope, int *count);
int *cext_ivar_container_stores(Compiler *c, const char *name, int cls, int *count);
int cext_scope(const Compiler *c, int mi);
int cext_stub_call(Compiler *c, int id);
int cext_const_call(Compiler *c, int id);
int cext_late_count(int extension);
int cext_late_slot(int extension, int slot);
int cext_names_constant(const char *name);
int cext_declares_class(const Compiler *c, const char *name);
int cext_class_values(const char *const **names);
void cext_place_operator_symbols(Compiler *c);
int cext_fixed_call(const Compiler *c, int mi);
/* 1 where the program has C extensions and the recorder found each one's host closed (cext-record.rb host_facts):
   a value its C hands back is one it was handed, made, or looked up by a literal name */
int cext_host_closed(const Compiler *c);
#endif
