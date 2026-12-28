/* Standalone definition recorder, never part of the program runtime. */
#include "ruby.h"
#include "ruby/encoding.h"
#include "ruby/thread.h"
#include "ruby/util.h"
#include "recorder.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>
#ifndef _WIN32
#include <sys/time.h>
#include <sys/wait.h>
#endif

typedef struct Node {
    char *name, *bytes;
    size_t length;
    int module, frozen, exported, opaque, structure;
    int number; /* an opaque value that is an Integer, `value`: 1, a long long; 2, above those */
    unsigned long long value;
    int exposed; /* Init has a pointer to its bytes */
    char *superclass;
    unsigned index;
    struct Node *next;
    struct Binding *constants;
    int builtin;
    struct Node *attached; /* of a singleton class */
} Node;
typedef struct Binding {
    char *name;
    VALUE value;
    struct Binding *next;
} Binding;
static const char *extension;
static FILE *events;
static Node *nodes;
static unsigned node_index;
static unsigned function_index;
static char **symbols;
static size_t symbol_count;
static unsigned anonymous_index;
/* the singleton methods Init defines, whose own definitions may be asked for (sp_cext_record_late) */
typedef struct Method { VALUE owner; char *name; VALUE (*function)(ANYARGS); int arity; struct Method *next; } Method;
static Method *methods;
static int probing;   /* in one of them */
static int late_count;
static char **late_names;
static int answered; /* Init asked what may differ where the program runs */
VALUE rb_mKernel;
VALUE rb_cObject, rb_cBasicObject, rb_cClass, rb_cModule;
VALUE rb_cString, rb_cArray, rb_cHash, rb_cInteger, rb_cFloat, rb_cIO;
VALUE rb_eException, rb_eStandardError, rb_eRuntimeError, rb_eTypeError;
VALUE rb_eArgError, rb_eRangeError, rb_eNoMemError, rb_eSystemCallError;
VALUE rb_eNotImpError;
VALUE rb_cSymbol, rb_cNumeric, rb_eEOFError, rb_eFrozenError;
#define CLASS(variable, name, module) VALUE variable;
SP_CEXT_CLASSES(CLASS)
#undef CLASS

static void refuse(const char *api, const char *why) SP_CEXT_NORETURN;
static void refuse(const char *api, const char *why) {
    if (probing) _exit(3);
    fprintf(stderr, "spinel cext: %s: %s: %s\n", extension, api, why);
    exit(2);
}
void sp_cext_record_external(const char *name) { refuse(name,"native library calls are not allowed during Init"); }
static void *alloc(size_t n) {
    void *p = calloc(1, n);
    if (!p) refuse("recorder", "out of memory");
    return p;
}
static char *copy(const char *s) {
    if (!s) refuse("recorder", "null name");
    char *p = alloc(strlen(s) + 1);
    strcpy(p, s);
    return p;
}
/* Encode bytes explicitly, including NUL and non-ASCII, for a locale- and
 * pointer-independent JSON format. String constants carry hex separately. */
static void quoted(FILE *f, const char *s) {
    if (!s) refuse("recorder", "null metadata string");
    fputc('"', f);
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p >= 127) refuse("recorder", "only ASCII metadata names are supported");
        if (*p == '"' || *p == '\\') fprintf(f, "\\%c", *p);
        else if (*p < 32 || *p >= 127) fprintf(f, "\\u%04x", *p);
        else fputc(*p, f);
    }
    fputc('"', f);
}
static Node *node(VALUE v, const char *api) {
    if (SPECIAL_CONST_P(v) || !v) refuse(api, "expected a recorded class, module or string");
    for (Node *n = nodes; n; n = n->next) if ((VALUE)n == v) return n;
    refuse(api, "unknown recorder VALUE");
}
static Node *owner(VALUE v, const char *api) {
    Node *n = node(v, api);
    if (!n->name) refuse(api, "expected a recorded class or module");
    return n;
}
static Binding *binding(VALUE o, const char *name) {
    for (Binding *b = owner(o,"definition")->constants; b; b=b->next)
        if (!strcmp(b->name,name)) return b;
    return NULL;
}
static void bind(VALUE o, const char *name, VALUE value) {
    Node *n = owner(o,"definition");
    Binding *b = binding(o,name);
    if (!b) {
        b=alloc(sizeof(*b)); b->name=copy(name);
        b->next=n->constants; n->constants=b;
    }
    b->value=value;
}
static void constant_name(const char *name) {
    if (!name || !*name || *name < 'A' || *name > 'Z')
        refuse("definition", "only ASCII constant names are supported");
    for (const unsigned char *p=(const unsigned char *)name; *p; p++)
        if (!((*p>='A' && *p<='Z') || (*p>='a' && *p<='z') || (*p>='0' && *p<='9') || *p=='_'))
            refuse("definition", "only ASCII constant names are supported");
}
static Node *new_node(void) {
    Node *n = alloc(sizeof(*n));
    n->next = nodes; nodes = n; n->index = node_index++;
    return n;
}
static VALUE named(const char *name, int module) {
    for (Node *n = nodes; n; n = n->next) if (n->name && !strcmp(n->name, name)) {
        if(n->module==-1)n->module=module;
        if (n->module != module) refuse("rb_define_class/module", "class/module kind mismatch");
        return (VALUE)n;
    }
    Node *n = new_node();
    n->name = copy(name); n->module = module;
    return (VALUE)n;
}
/* a definition in a singleton class: the event of the object's own class, "singleton_" before its kind */
static int singleton(VALUE *v) {
    if (SPECIAL_CONST_P(*v) || !*v || !((Node *)*v)->attached) return 0;
    *v = (VALUE)((Node *)*v)->attached; return 1;
}
/* The declarations make a class from rb_struct_define as `Struct.new(...)` in the place of the first constant that holds
 * it (structure 2): what Init defines before that on it, under it or from it would not land. */
static void plain(VALUE v, const char *api) {
    (void)singleton(&v);
    if (owner(v, api)->structure == 1) refuse(api, "a class from rb_struct_define takes no definitions, constants or subclasses before a constant holds it");
}
static void allocates(VALUE v, const char *api) {
    if (owner(v, api)->structure) refuse(api, "a class from rb_struct_define takes no allocator");
}
static void event(const char *kind, VALUE v) {
    fputs("{\"kind\":", events); quoted(events, kind);
    fputs(",\"owner\":", events); quoted(events, owner(v, kind)->name);
}
static void field(const char *key, const char *value) {
    fprintf(events, ",\"%s\":", key); quoted(events, value);
}
static void end(void) { fputs("}\n", events); }
void sp_cext_record_begin(const char *name) {
    extension = name;
    events = tmpfile();
    if (!events) refuse("recorder", "cannot create event spool");
#define BUILTIN(var, name, module) var = named(name, module)
    BUILTIN(rb_mKernel, "Kernel", 1);
    BUILTIN(rb_cBasicObject, "BasicObject", 0); BUILTIN(rb_cObject, "Object", 0);
    BUILTIN(rb_cClass, "Class", 0); BUILTIN(rb_cModule, "Module", 0);
    BUILTIN(rb_cString, "String", 0); BUILTIN(rb_cArray, "Array", 0);
    BUILTIN(rb_cHash, "Hash", 0); BUILTIN(rb_cInteger, "Integer", 0);
    BUILTIN(rb_cFloat, "Float", 0); BUILTIN(rb_cIO, "IO", 0);
    BUILTIN(rb_eException, "Exception", 0); BUILTIN(rb_eStandardError, "StandardError", 0);
    BUILTIN(rb_eRuntimeError, "RuntimeError", 0); BUILTIN(rb_eTypeError, "TypeError", 0);
    BUILTIN(rb_eArgError, "ArgumentError", 0); BUILTIN(rb_eRangeError, "RangeError", 0);
    BUILTIN(rb_eNoMemError, "NoMemoryError", 0); BUILTIN(rb_eSystemCallError, "SystemCallError", 0);
    BUILTIN(rb_eNotImpError, "NotImplementedError", 0);
    BUILTIN(rb_cSymbol, "Symbol", 0); BUILTIN(rb_cNumeric, "Numeric", 0);
    BUILTIN(rb_eEOFError, "EOFError", 0); BUILTIN(rb_eFrozenError, "FrozenError", 0);
#define CLASS(variable, name, module) BUILTIN(variable, name, module);
    Node *core = nodes;
    SP_CEXT_CLASSES(CLASS)
#undef CLASS
#undef BUILTIN
    int open = 1;   /* rb_define_class("Range", rb_cObject) reopens one of the list */
    for (Node *n=nodes; n; n=n->next) {
        if (n == core) open = 0;
        n->builtin = 1 + open;
        bind(rb_cObject,n->name,(VALUE)n);
    }
}
static void write_events(void) {
    if (fflush(events) || fseek(events, 0, SEEK_SET)) refuse("recorder", "event spool failed");
    int c;
    while ((c = fgetc(events)) != EOF) fputc(c, stdout);
    if (ferror(events) || fflush(stdout)) refuse("recorder", "output failed");
    fclose(events);
}
/* What a method of the extension defines when the program calls it (Oj.mimic_JSON): it runs here without arguments
 * and in a process of its own, whose events follow a line that names it. One that needs more than its own C and the
 * definitions so far says nothing, and what it defines is refused where the program calls it. */
static void probe(const Method *m) {
#ifndef _WIN32
    const pid_t pid = fork();
    if (pid < 0) refuse("recorder", "cannot start a process");
    if (pid) { waitpid(pid, NULL, 0); return; }
    probing = 1;
    /* a second of its own time; one that waits is left after five */
    const struct itimerval second = {{0, 0}, {1, 0}};
    setitimer(ITIMER_PROF, &second, NULL);
    alarm(5);
    if (!freopen("/dev/null", "w", stderr) || !(events = tmpfile())) _exit(3);
    event("late", m->owner); field("name", m->name); end();
    if (m->arity) m->function(0, NULL, m->owner); else m->function(m->owner);
    write_events();
    _exit(0);
#else
    (void)m;
#endif
}
void sp_cext_record_late(int count, char **names) { late_count = count; late_names = names; }
void sp_cext_record_finish(void) {
    write_events();
    for (Method *m = methods; m; m = m->next)
        for (int i = 0; i < late_count; i++) if (!strcmp(m->name, late_names[i])) { probe(m); break; }
    while (methods) { Method *next = methods->next; free(methods->name); free(methods); methods = next; }
    while (nodes) {
        Node *next = nodes->next;
        while (nodes->constants) {
            Binding *b=nodes->constants; nodes->constants=b->next; free(b->name); free(b);
        }
        free(nodes->name); free(nodes->bytes); free(nodes->superclass); free(nodes); nodes=next;
    }
    for (size_t i=0; i<symbol_count; i++) free(symbols[i]);
    free(symbols);
}
static VALUE define(VALUE outer, const char *name, VALUE super, int module) {
    constant_name(name);
    plain(outer,"rb_define_class/module");
    if (!module) plain(super,"rb_define_class/module");
    const char *prefix = owner(outer, "rb_define_class/module")->name;
    size_t size = strlen(prefix) + strlen(name) + 3;
    char *full = alloc(size);
    if (outer == rb_cObject) strcpy(full, name);
    else snprintf(full, size, "%s::%s", prefix, name);
    Binding *existing = binding(outer,name);
    if (existing) {
        Node *n=owner(existing->value,"rb_define_class/module");
        if (n->builtin == 1) refuse("rb_define_class/module","reopening builtin definitions is outside the recorder subset");
        if (strcmp(n->name,full)) refuse("rb_define_class/module","definitions through constant aliases are outside the recorder subset");
    }
    VALUE v = named(full, module); free(full);
    bind(outer,name,v);
    event(module ? "module" : "class", outer); field("name", name);
    field("path", owner(v, "definition")->name);
    if (!module) {
        Node *s = owner(super, "rb_define_class");
        if (s->module == 1) refuse("rb_define_class", "superclass must be a class");
        Node *klass = owner(v,"rb_define_class");
        if (klass->superclass && strcmp(klass->superclass,s->name)) refuse("rb_define_class","superclass mismatch when reopening class");
        if (!klass->superclass) klass->superclass=copy(s->name);
        field("superclass", s->name);
    }
    end(); return v;
}
VALUE rb_define_class(const char *n, VALUE s) { return define(rb_cObject, n, s, 0); }
VALUE rb_define_class_under(VALUE o, const char *n, VALUE s) { return define(o, n, s, 0); }
VALUE rb_define_module(const char *n) { return define(rb_cObject, n, Qnil, 1); }
VALUE rb_define_module_under(VALUE o, const char *n) { return define(o, n, Qnil, 1); }
static void method(VALUE o, const char *n, VALUE (*f)(ANYARGS), int a, const char *scope, const char *visibility) {
    if (singleton(&o)) scope = "singleton";
    if (!f || a < -2) refuse("rb_define_method", "unsupported function or arity");
    if (!strcmp(scope, "singleton") && !probing && (a == 0 || a == -1)) {
        Method *m = alloc(sizeof(*m)), **last = &methods;
        *m = (Method){o, copy(n), f, a, NULL};
        while (*last) last = &(*last)->next;
        *last = m;
    }
    event("method", o); field("name", n); field("scope", scope); field("visibility", visibility);
    fprintf(events, ",\"arity\":%d,\"function\":%u", a, function_index++); end();
}
void rb_define_method(VALUE o, const char *n, VALUE (*f)(ANYARGS), int a) { plain(o,"rb_define_method"); method(o,n,f,a,"instance","public"); }
void rb_define_private_method(VALUE o, const char *n, VALUE (*f)(ANYARGS), int a) { plain(o,"rb_define_private_method"); method(o,n,f,a,"instance","private"); }
void rb_define_protected_method(VALUE o, const char *n, VALUE (*f)(ANYARGS), int a) {
    plain(o,"rb_define_protected_method");
    VALUE to = o;
    if (singleton(&to)) refuse("rb_define_protected_method", "a singleton method is outside the recorder subset");
    method(o,n,f,a,"instance","protected");
}
void rb_define_singleton_method(VALUE o, const char *n, VALUE (*f)(ANYARGS), int a) { plain(o,"rb_define_singleton_method"); method(o,n,f,a,"singleton","public"); }
void rb_define_module_function(VALUE o, const char *n, VALUE (*f)(ANYARGS), int a) {
    plain(o,"rb_define_module_function");
    method(o,n,f,a,"instance","private"); method(o,n,f,a,"singleton","public");
}
void rb_define_alloc_func(VALUE o, VALUE (*f)(VALUE)) {
    allocates(o,"rb_define_alloc_func");
    if (!f) refuse("rb_define_alloc_func", "null allocator");
    event("allocator",o); fprintf(events, ",\"function\":%u", function_index++); end();
}
void rb_extend_object(VALUE o, VALUE m) { plain(o,"rb_extend_object"); event("extend",o); field("module",owner(m,"rb_extend_object")->name); end(); }
void rb_define_alias(VALUE o, const char *n, const char *old) {
    const char *kind = singleton(&o) ? "singleton_alias" : "alias";
    plain(o,"rb_define_alias"); event(kind,o); field("name",n); field("original",old); end();
}
void rb_define_attr(VALUE o, const char *n, int r, int w) {
    const char *kind = singleton(&o) ? "singleton_attribute" : "attribute";
    plain(o,"rb_define_attr"); event(kind,o); field("name",n); fprintf(events, ",\"read\":%s,\"write\":%s",r?"true":"false",w?"true":"false"); end();
}
void rb_include_module(VALUE o, VALUE m) {
    const char *kind = singleton(&o) ? "extend" : "include";
    plain(o,"rb_include_module"); event(kind,o); field("module",owner(m,"rb_include_module")->name); end();
}
void sp_cext_prepend_module(VALUE o, VALUE m) {
    plain(o,"rb_prepend_module"); event("prepend",o); field("module",owner(m,"rb_prepend_module")->name); end();
}
void rb_undef_method(VALUE o, const char *n) {
    const char *kind = singleton(&o) ? "singleton_undef_method" : "undef_method";
    plain(o,"rb_undef_method"); event(kind,o); field("name",n); end();
}
void rb_undef_alloc_func(VALUE o) {
    allocates(o,"rb_undef_alloc_func");
    if (owner(o,"rb_undef_alloc_func")->module == 1) refuse("rb_undef_alloc_func","expected a class");
    event("undef_allocator",o); end();
}
ID rb_intern(const char *s) {
    for (size_t i=0;i<symbol_count;i++) if (!strcmp(s,symbols[i])) return i+1;
    char **next = realloc(symbols,(symbol_count+1)*sizeof(*next));
    if (!next) refuse("rb_intern","out of memory");
    symbols=next; symbols[symbol_count++]=copy(s); return symbol_count;
}
const char *rb_id2name(ID id) { if (!id || id>symbol_count) refuse("rb_id2name","unknown ID"); return symbols[id-1]; }
VALUE rb_str_new(const char *s, long len) {
    if (len < 0) refuse("rb_str_new","invalid string");
    Node *n=new_node(); n->length=(size_t)len; n->bytes=alloc((size_t)len+1);
    if (len && s) memcpy(n->bytes,s,(size_t)len); return (VALUE)n;
}
VALUE rb_str_new_cstr(const char *s) { return rb_str_new(s,(long)strlen(s)); }
/* Not refused as runtime state: the bridge's own Init makes the value (UTF-8 there); this records the bytes. */
VALUE rb_utf8_str_new(const char *s, long len) { return rb_str_new(s,len); }
VALUE rb_utf8_str_new_cstr(const char *s) { return rb_str_new_cstr(s); }
VALUE rb_str_freeze(VALUE v) { Node *n = node(v,"rb_str_freeze"); if (n->name || n->opaque) refuse("rb_str_freeze","expected string"); if (n->exported && !n->frozen) refuse("rb_str_freeze","freeze string constants before defining them"); n->frozen=1; return v; }
void rb_define_const(VALUE o, const char *n, VALUE v) {
    plain(o,"rb_define_const");
    constant_name(n);
    bind(o,n,v);
    event("constant",o); field("name",n); fputs(",\"value\":{\"type\":",events);
    if (answered && (SPECIAL_CONST_P(v) || !node(v,"rb_define_const")->name)) quoted(events,"object");
    else if (FIXNUM_P(v)) { quoted(events,"integer"); fprintf(events,",\"value\":%lld",(long long)FIX2LONG(v)); }
    else if (v==Qnil) quoted(events,"nil");
    else if (v==Qtrue || v==Qfalse) { quoted(events,"boolean"); fprintf(events,",\"value\":%s",v==Qtrue?"true":"false"); }
    else if (SYMBOL_P(v)) { quoted(events,"symbol"); field("value",rb_id2name(SYM2ID(v))); }
    else {
        Node *x=node(v,"rb_define_const"); x->exported=1;
        if (x->opaque || x->exposed) quoted(events,"object");
        else if (x->name) { quoted(events,"reference"); field("value",x->name); }
        else { quoted(events,"string"); fputs(",\"hex\":\"",events); for(size_t i=0;i<x->length;i++) fprintf(events,"%02x",(unsigned char)x->bytes[i]); fputc('"',events); fprintf(events, ",\"object\":%u,\"frozen\":%s", x->index, x->frozen ? "true" : "false"); }
    }
    fputc('}',events); end();
    if (!SPECIAL_CONST_P(v) && ((Node *)v)->structure == 1) {   /* the name it has from here on */
        Node *x = (Node *)v; const char *outer = owner(o,"rb_define_const")->name; size_t size = strlen(outer) + strlen(n) + 3;
        free(x->name); x->name = alloc(size); x->structure = 2;
        if (o == rb_cObject) strcpy(x->name, n);
        else snprintf(x->name, size, "%s::%s", outer, n);
    }
}
/* The clock stands still here, and a constant that may come from one of these answers is declared without its value. */
time_t sp_cext_record_time(time_t *t) { answered=1; if (t) *t=0; return 0; }
int sp_cext_record_clock_gettime(clockid_t c, struct timespec *t) { (void)c; answered=1; t->tv_sec=0; t->tv_nsec=0; return 0; }
int sp_cext_record_gettimeofday(struct timeval *t, void *z) { (void)z; answered=1; if (t) t->tv_sec=0, t->tv_usec=0; return 0; }
long sp_cext_record_sysconf(int name) { answered=1; return sysconf(name); }
int sp_cext_record_getpagesize(void) { answered=1; return (int)sysconf(_SC_PAGESIZE); }
void rb_gc_register_address(VALUE *v) { (void)v; }
void rb_gc_unregister_address(VALUE *v) { (void)v; }
void rb_global_variable(VALUE *v) { (void)v; }
void rb_gc_register_mark_object(VALUE v) { (void)v; }
void rb_ext_ractor_safe(bool safe) { (void)safe; }
/* Class.new during Init (sqlite3's aggregator wrappers): a class the
 * program's declarations name after the extension and the order of the call,
 * which the bridge names the same way (lib/sp_cext_bridge.c rb_class_new) */
VALUE rb_class_new(VALUE super) {
    char name[256];
    snprintf(name, sizeof name, "SpinelCextAnonymous_%s_%u", extension, anonymous_index++);
    return define(rb_cObject, name, super, 0);
}
#define DENIED(api) refuse(api,"Ruby execution or runtime state is not allowed during Init")
/* What Init makes for itself, a table of names or a prototype object, it makes
 * again where the program runs it. Here such a value only has to be one that
 * Init can hand on: no function answers what is in it. */
static VALUE opaque(void) { Node *n=new_node(); n->opaque=1; return (VALUE)n; }
static VALUE number(unsigned long long value,int kind) { VALUE v=opaque(); ((Node *)v)->number=kind; ((Node *)v)->value=value; return v; }
VALUE rb_obj_alloc(VALUE klass) { (void)klass; return opaque(); }
VALUE rb_ary_new(void) { return opaque(); }
VALUE rb_ary_new_capa(long n) { (void)n; return opaque(); }
VALUE rb_ary_new_from_args(long n,...) { (void)n; return opaque(); }
VALUE rb_ary_new_from_values(long n,const VALUE *v) { (void)n;(void)v; return opaque(); }
VALUE rb_ary_push(VALUE v,VALUE i) { (void)i; return v; }
void rb_ary_store(VALUE v,long i,VALUE item) { (void)v;(void)i;(void)item; }
VALUE rb_ary_freeze(VALUE v) { return v; }
VALUE rb_hash_new(void) { return opaque(); }
VALUE rb_hash_new_capa(long n) { (void)n; return opaque(); }
VALUE rb_hash_aset(VALUE h,VALUE k,VALUE v) { (void)h;(void)k; return v; }
VALUE rb_hash_freeze(VALUE h) { return h; }
VALUE rb_ll2inum(long long n) { return n>=RUBY_FIXNUM_MIN && n<=RUBY_FIXNUM_MAX ? INT2FIX(n) : number((unsigned long long)n,1); }
VALUE rb_ull2inum(unsigned long long n) { return n<=(unsigned long long)RUBY_FIXNUM_MAX ? INT2FIX((SIGNED_VALUE)n) : number(n,n>LLONG_MAX ? 2 : 1); }
static int number_p(VALUE v) { return FIXNUM_P(v) || (!SPECIAL_CONST_P(v) && v && node(v,"Integer")->number); }
static unsigned long long number_of(VALUE v,const char *api) {
    if (!number_p(v)) DENIED(api);
    return FIXNUM_P(v) ? (unsigned long long)FIX2LONG(v) : ((Node *)v)->value;
}
static long long signed_of(VALUE v,const char *api) {
    if (!FIXNUM_P(v) && number_p(v) && ((Node *)v)->number==2) DENIED(api);
    return (long long)number_of(v,api);
}
static int natural_p(VALUE v) { return number_p(v) && ((!FIXNUM_P(v) && ((Node *)v)->number==2) || (long long)number_of(v,"Integer")>=0); }
VALUE rb_float_new(double n) { (void)n; return opaque(); }
VALUE rb_data_typed_object_wrap(VALUE k,void *p,const rb_data_type_t *t) { (void)k;(void)p;(void)t; return opaque(); }
void *rb_data_typed_object_zalloc(VALUE k,size_t n,const rb_data_type_t *t,VALUE *v) { (void)k;(void)t; *v=opaque(); return alloc(n ? n : 1); }
VALUE rb_data_object_wrap(VALUE k,void *p,RUBY_DATA_FUNC m,RUBY_DATA_FUNC f) { (void)k;(void)p;(void)m;(void)f; return opaque(); }
VALUE rb_mutex_new(void) { return opaque(); }
VALUE rb_iv_set(VALUE v,const char *s,VALUE a) { (void)v;(void)s; return a; }
VALUE rb_ivar_set(VALUE v,ID id,VALUE a) { (void)v;(void)id; return a; }
VALUE rb_gv_set(const char *s,VALUE v) { (void)s; return v; }
VALUE rb_gv_get(const char *s) { (void)s; if (!probing) refuse("rb_gv_get","Ruby execution or runtime state is not allowed during Init"); return opaque(); }
VALUE rb_class_new_instance(int n,const VALUE *a,VALUE k) { (void)n;(void)a;(void)k; return opaque(); }
VALUE rb_class_new_instance_kw(int n,const VALUE *a,VALUE k,int kw) { (void)kw; return rb_class_new_instance(n,a,k); }
/* a String keeps its bytes here, which a constant's declaration names; a
 * number or a Symbol is frozen already */
VALUE rb_obj_freeze(VALUE v) {
    if (SPECIAL_CONST_P(v) || node(v,"rb_obj_freeze")->opaque) return v;
    if (((Node *)v)->name) refuse("rb_obj_freeze","a class or module cannot be frozen during Init");
    return rb_str_freeze(v);
}
VALUE rb_str_dup(VALUE v) {
    Node *n=node(v,"rb_str_dup");
    if (n->name) refuse("rb_str_dup","expected string");
    return n->opaque ? opaque() : rb_str_new(n->bytes,(long)n->length);
}
VALUE rb_str_new_frozen(VALUE v) { return rb_str_freeze(rb_str_dup(v)); }
VALUE rb_sym2str(VALUE v) { return rb_str_freeze(rb_str_new_cstr(rb_id2name(SYM2ID(v)))); }
/* the encodings by their numbers, as the bridge's */
static struct { char index; } encodings[4];
int rb_enc_find_index(const char *n) {
    return !strcasecmp(n,"UTF-8") ? 1 : !strcasecmp(n,"US-ASCII") || !strcasecmp(n,"ASCII") ? 2
         : !strcasecmp(n,"ASCII-8BIT") || !strcasecmp(n,"BINARY") ? 0 : 3;
}
rb_encoding *rb_enc_from_index(int i) { return (rb_encoding *)&encodings[i >= 0 && i < 3 ? i : 3]; }
int rb_enc_to_index(rb_encoding *e) { return e ? (int)((char *)e-(char *)encodings) : 0; }
rb_encoding *rb_enc_find(const char *n) { return rb_enc_from_index(rb_enc_find_index(n)); }
rb_encoding *rb_utf8_encoding(void) { return rb_enc_from_index(1); }
rb_encoding *rb_usascii_encoding(void) { return rb_enc_from_index(2); }
rb_encoding *rb_ascii8bit_encoding(void) { return rb_enc_from_index(0); }
rb_encoding *rb_default_external_encoding(void) { return rb_utf8_encoding(); }
rb_encoding *rb_default_internal_encoding(void) { return NULL; }
VALUE rb_enc_from_encoding(rb_encoding *e) { return e ? opaque() : Qnil; }
VALUE rb_enc_associate_index(VALUE v,int i) { (void)i; return v; }
VALUE rb_enc_associate(VALUE v,rb_encoding *e) { (void)e; return v; }
VALUE rb_enc_str_new(const char *s,long n,rb_encoding *e) { (void)e; return rb_str_new(s,n); }
VALUE rb_enc_interned_str(const char *s,long n,rb_encoding *e) { (void)e; return rb_str_freeze(rb_str_new(s,n)); }
VALUE rb_enc_interned_str_cstr(const char *s,rb_encoding *e) { return rb_enc_interned_str(s,(long)strlen(s),e); }
VALUE rb_interned_str(const char *s,long n) { return rb_str_freeze(rb_str_new(s,n)); }
VALUE rb_interned_str_cstr(const char *s) { return rb_interned_str(s,(long)strlen(s)); }
/* nothing here raises, so what is guarded just runs */
VALUE rb_protect(VALUE (*f)(VALUE),VALUE a,int *s) { VALUE v=f(a); if (s) *s=0; return v; }
VALUE rb_ensure(VALUE (*f)(VALUE),VALUE a,VALUE (*g)(VALUE),VALUE b) { VALUE v=f(a); g(b); return v; }
VALUE rb_rescue(VALUE (*f)(VALUE),VALUE a,VALUE (*g)(VALUE,VALUE),VALUE b) { (void)g;(void)b; return f(a); }
VALUE rb_rescue2(VALUE (*f)(VALUE),VALUE a,VALUE (*g)(VALUE,VALUE),VALUE b,...) { (void)g;(void)b; return f(a); }
VALUE rb_errinfo(void) { return Qnil; }
void rb_set_errinfo(VALUE v) { (void)v; }
void rb_warn(const char *s,...) { (void)s; }
void rb_warning(const char *s,...) { (void)s; }
void rb_gc_start(void) {}
void rb_gc(void) {}
VALUE rb_gc_enable(void) { return Qfalse; }
VALUE rb_gc_disable(void) { return Qfalse; }
void rb_gc_mark(VALUE v) { (void)v; }
void rb_set_end_proc(void (*f)(VALUE),VALUE v) { (void)f;(void)v; }
/* A send in Init runs where the program does. One that defines something
 * would leave the declarations without it. */
static VALUE sent(VALUE v,ID id,int argc,const VALUE *argv) {
    static const char *const defines[]={"alias_method","append_features","attr","attr_accessor","attr_reader","attr_writer","autoload",
        "class_eval","class_exec","const_missing","const_set","define_method","define_singleton_method","eval","extend","include","instance_eval",
        "instance_exec","load","module_eval","module_exec","module_function","prepend","private","private_class_method","private_constant",
        "protected","public","public_class_method","refine","remove_const","remove_method","require","require_relative","undef_method",NULL};
    const char *name=rb_id2name(id);
    /* A seed for a hash is another number in each run; this is one of them. */
    if (v==rb_cRandom && !strcmp(name,"new_seed")) return number(0x9e3779b97f4a7c15ull,2);
    if (argc==1 && natural_p(v) && natural_p(argv[0])) {
        const unsigned long long a=number_of(v,name), b=number_of(argv[0],name);
        if (!strcmp(name,"&")) return rb_ull2inum(a&b);
        if (!strcmp(name,"|")) return rb_ull2inum(a|b);
        if (!strcmp(name,"^")) return rb_ull2inum(a^b);
        if (!strcmp(name,">>")) return rb_ull2inum(b<64 ? a>>b : 0);
    }
    for (int i=0;defines[i];i++) if (!strcmp(name,defines[i])) refuse(name,"a send that defines something is not supported during Init");
    return opaque();
}
/* A String constant of the program: its text is known only where the program
 * runs, and Init reads an empty String here. What Init defines may not depend
 * on the text; the bridge compares every name it binds with the recorded one. */
static int program_constant(VALUE v) { return !SPECIAL_CONST_P(v) && node(v,"rb_const_get")->module==-1; }
static Node *string_node(VALUE v,const char *api) {
    Node *n=SPECIAL_CONST_P(v) ? NULL : node(v,api);
    if (!n || (!program_constant(v) && (n->name || n->opaque || !n->bytes))) DENIED(api);
    return n;
}
/* (of a String that Init made, before it is a constant: the declaration has the text of that moment) */
char *sp_cext_string_ptr(VALUE v) {
    Node *n=string_node(v,"RSTRING_PTR");
    if (program_constant(v)) return n->bytes ? n->bytes : (n->bytes=alloc(1));
    if (n->exported) DENIED("RSTRING_PTR");
    n->exposed=1; return n->bytes;
}
long sp_cext_string_len(VALUE v) { return (long)string_node(v,"RSTRING_LEN")->length; }
VALUE sp_cext_string_value(volatile VALUE *v) { string_node(*v,"StringValue"); return *v; }
char *sp_cext_string_value_cstr(volatile VALUE *v) { string_node(*v,"StringValueCStr"); return sp_cext_string_ptr(*v); }
char *sp_cext_string_cstr(VALUE v) { return sp_cext_string_value_cstr(&v); }
/* A class or module Init names; one it only found by its name (a library's Ruby class) counts as a class, until Init reads
 * it as a String. */
int rb_type(VALUE v) {
    if (FIXNUM_P(v)) return T_FIXNUM;
    if (SPECIAL_CONST_P(v) || !v) DENIED("rb_type");
    const Node *n=node(v,"rb_type");
    if (probing && n->opaque) return T_NONE;
    if (!n->opaque && n->bytes) return T_STRING;
    if (!n->name) DENIED("rb_type");
    return n->module==1 ? T_MODULE : T_CLASS;
}
void rb_check_type(VALUE v,int t) { if (t!=T_STRING) DENIED("Check_Type"); string_node(v,"Check_Type"); }
/* require: a line of the declarations, so the program has the library before Init runs in it */
VALUE rb_require(const char *name) { if (probing) return Qtrue; event("require",rb_cObject); field("name",name); end(); return Qtrue; }
VALUE rb_singleton_class(VALUE v) {
    Node *n=node(v,"rb_singleton_class");
    if (!n->name) refuse("rb_singleton_class","only a class's or module's own is supported during Init");
    for (Node *s=nodes; s; s=s->next) if (s->attached==n) return (VALUE)s;
    Node *s=new_node(); s->attached=n; s->opaque=1; return (VALUE)s;
}
/* (CLASS_OF, by which an extension reaches a class's singleton class) */
VALUE rb_obj_class(VALUE v) {
    if (FIXNUM_P(v)) return rb_cInteger;
    if (SPECIAL_CONST_P(v)) DENIED("rb_obj_class");
    return node(v,"rb_obj_class")->name ? rb_singleton_class(v) : opaque();
}
VALUE sp_cext_class_of(VALUE v) { return rb_obj_class(v); }
VALUE rb_path2class(const char *path) {
    VALUE v=rb_cObject;
    char *names=copy(path);
    for (char *at=names; at; ) {
        char *next=strstr(at,"::");
        if (next) *next=0;
        v=rb_const_get(v,rb_intern(at));
        at=next ? next+2 : NULL;
    }
    free(names);
    return v;
}
/* the functions of the API without an answer here (tools/cext-record.rb) */
void sp_cext_record_denied(const char *api) { DENIED(api); }
/* rb_struct_define(NULL, members..., NULL): a class under a generated name, as Class.new's, and its members */
VALUE rb_struct_define(const char *name, ...) {
    if (name) refuse("rb_struct_define","a named Struct under Struct:: is not supported");
    char anonymous[256];
    snprintf(anonymous, sizeof anonymous, "SpinelCextAnonymous_%s_%u", extension, anonymous_index++);
    VALUE v = named(anonymous, 0);
    bind(rb_cObject, anonymous, v);
    owner(v, "rb_struct_define")->structure = 1;
    event("struct", rb_cObject); field("path", anonymous); fputs(",\"members\":[", events);
    va_list ap; va_start(ap, name);
    const char *member;
    for (int i = 0; (member = va_arg(ap, const char *)); i++) { if (i) fputc(',', events); quoted(events, member); }
    va_end(ap);
    fputc(']', events); end();
    return v;
}
VALUE rb_struct_new(VALUE klass, ...) { (void)klass;DENIED("rb_struct_new"); }
VALUE sp_cext_struct_get(VALUE v, int i) { (void)v;(void)i;DENIED("RSTRUCT_GET"); }
VALUE rb_funcall(VALUE v, ID id, int argc, ...) {
    /* the one send Init may make: Class.new, with or without a superclass */
    if (v == rb_cClass && argc <= 1 && !strcmp(rb_id2name(id), "new")) {
        VALUE super = rb_cObject;
        if (argc == 1) { va_list ap; va_start(ap, argc); super = va_arg(ap, VALUE); va_end(ap); }
        return rb_class_new(super);
    }
    VALUE first = Qnil;
    if (argc > 0) { va_list ap; va_start(ap, argc); first = va_arg(ap, VALUE); va_end(ap); }
    return sent(v,id,argc,&first);
}
VALUE rb_apply(VALUE v, ID id, VALUE args) { (void)v;(void)id;(void)args;DENIED("rb_apply"); }
static VALUE constant_in(VALUE value,ID id) {
    const char *name=rb_id2name(id);constant_name(name);
    Binding *existing=binding(value,name);
    if(existing)return existing->value;
    Node *parent=owner(value,"rb_const_get");
    size_t length=strlen(parent->name)+strlen(name)+3;
    char *full=alloc(length);
    if(value==rb_cObject)strcpy(full,name);
    else snprintf(full,length,"%s::%s",parent->name,name);
    Node *reference=new_node();reference->name=full;reference->module=-1;
    bind(value,name,(VALUE)reference);
    if(!probing) { event("reference",value);field("path",full);end(); }
    return (VALUE)reference;
}
/* a module's lookup goes on in Object, and Kernel has no constant of its own */
VALUE rb_const_get(VALUE value,ID id) { return constant_in(value==rb_mKernel ? rb_cObject : value,id); }
VALUE rb_const_get_at(VALUE value,ID id) { return constant_in(value,id); }
/* From the extension's own definitions and the builtins it knows, never from
 * the program's Ruby: the run-time bridge answers from the same facts, so
 * both runs of Init take the same path and define the same things. */
int rb_const_defined(VALUE value,ID id) {
    const char *name=rb_id2name(id);constant_name(name);
    if(binding(value,name))return 1;
    Binding *b=binding(rb_cObject,name);
    return b && owner(b->value,"rb_const_defined")->builtin;
}
int rb_const_defined_at(VALUE value,ID id) {
    const char *name=rb_id2name(id);constant_name(name);
    return binding(value,name)!=NULL || (value==rb_cObject && rb_const_defined(value,id));
}
VALUE rb_eval_string(const char *s) { (void)s;DENIED("rb_eval_string"); }
VALUE rb_sprintf(const char *fmt, ...) { (void)fmt; DENIED("rb_sprintf"); }
void rb_raise(VALUE v,const char *s,...) { (void)v;(void)s;DENIED("rb_raise"); }
void rb_exc_raise(VALUE v) { (void)v;DENIED("rb_exc_raise"); }

VALUE rb_exc_new(VALUE v,const char *s,long n) { (void)v;(void)s;(void)n;DENIED("rb_exc_new"); }
VALUE rb_exc_new_cstr(VALUE v,const char *s) { (void)v;(void)s;DENIED("rb_exc_new_cstr"); }
void rb_jump_tag(int n) { (void)n;DENIED("rb_jump_tag"); }
void rb_sys_fail(const char *s) { (void)s;DENIED("rb_sys_fail"); }
void rb_bug(const char *s,...) { (void)s;DENIED("rb_bug"); }
void rb_fatal(const char *s,...) { (void)s;DENIED("rb_fatal"); }
void rb_gc_mark_locations(const VALUE *a,const VALUE *b) { (void)a;(void)b;DENIED("rb_gc_mark_locations"); }
VALUE rb_obj_frozen_p(VALUE v) { (void)v;DENIED("rb_obj_frozen_p"); }
const char *rb_obj_classname(VALUE v) { (void)v;DENIED("rb_obj_classname"); }
VALUE rb_obj_is_kind_of(VALUE v,VALUE k) { (void)v;(void)k;DENIED("rb_obj_is_kind_of"); }
VALUE rb_class_inherited_p(VALUE a,VALUE b) { (void)a;(void)b;DENIED("rb_class_inherited_p"); }
void rb_gc_mark_movable(VALUE v) { (void)v;DENIED("rb_gc_mark_movable"); }
VALUE rb_gc_location(VALUE v) { (void)v;DENIED("rb_gc_location"); }

/* Body-only APIs: definitions may reference these, but Init cannot execute
 * them. The runtime archive supplies their real implementations. */
void *rb_check_typeddata(VALUE v,const rb_data_type_t *t) { (void)v;(void)t;DENIED("TypedData_Get_Struct"); }
void *sp_cext_data_ptr(VALUE v) { (void)v;DENIED("DATA_PTR"); }
const rb_data_type_t *sp_cext_data_type(VALUE v) { (void)v;DENIED("RTYPEDDATA_TYPE"); }
VALUE rb_str_cat(VALUE v,const char *s,long n) { (void)v;(void)s;(void)n;DENIED("rb_str_cat"); }
VALUE rb_str_cat_cstr(VALUE v,const char *s) { (void)v;(void)s;DENIED("rb_str_cat_cstr"); }
VALUE rb_str_resize(VALUE v,long n) { (void)v;(void)n;DENIED("rb_str_resize"); }
void rb_str_modify(VALUE v) { (void)v;DENIED("rb_str_modify"); }
void rb_str_modify_expand(VALUE v,long n) { (void)v;(void)n;DENIED("rb_str_modify_expand"); }
void rb_str_set_len(VALUE v,long n) { (void)v;(void)n;DENIED("rb_str_set_len"); }
VALUE rb_str_buf_new(long n) { (void)n;DENIED("rb_str_buf_new"); }
VALUE rb_str_substr(VALUE v,long b,long n) { (void)v;(void)b;(void)n;DENIED("rb_str_substr"); }
VALUE rb_str_replace(VALUE v,VALUE f) { (void)v;(void)f;DENIED("rb_str_replace"); }
int sp_cext_enc_coderange(VALUE v) { (void)v;DENIED("ENC_CODERANGE"); }
const char *rb_enc_name(rb_encoding *e) { (void)e;DENIED("rb_enc_name"); }
int rb_enc_mbmaxlen(rb_encoding *e) { (void)e;DENIED("rb_enc_mbmaxlen"); }
unsigned int rb_enc_codepoint_len(const char *p,const char *e,int *n,rb_encoding *enc) { (void)p;(void)e;(void)n;(void)enc;DENIED("rb_enc_codepoint_len"); }
VALUE sp_cext_check_convert(VALUE v,int t,const char *n,const char *m,VALUE c) { (void)v;(void)t;(void)n;(void)m;(void)c;DENIED("rb_check_convert_type"); }
VALUE sp_cext_obj_as_string(VALUE v,VALUE c) { (void)v;(void)c;DENIED("rb_obj_as_string"); }
void rb_error_arity(int a,int mn,int mx) { (void)a;(void)mn;(void)mx;DENIED("rb_error_arity"); }
void ruby_xfree(void *p) { free(p); }
void rb_fd_init(rb_fdset_t *s) { (void)s;DENIED("rb_fd_init"); }
void rb_fd_term(rb_fdset_t *s) { (void)s;DENIED("rb_fd_term"); }
void rb_fd_set(int fd,rb_fdset_t *s) { (void)fd;(void)s;DENIED("rb_fd_set"); }
int rb_fd_isset(int fd,const rb_fdset_t *s) { (void)fd;(void)s;DENIED("rb_fd_isset"); }
int rb_thread_fd_select(int n,rb_fdset_t *r,rb_fdset_t *w,rb_fdset_t *e,struct timeval *t) { (void)n;(void)r;(void)w;(void)e;(void)t;DENIED("rb_thread_fd_select"); }
void *sp_cext_allocv(VALUE *v,size_t s,size_t n) { (void)v;(void)s;(void)n;DENIED("RB_ALLOCV_N"); }
int rb_enc_str_coderange(VALUE v) { (void)v;DENIED("rb_enc_str_coderange"); }
int rb_num2int(VALUE v) { if (!FIXNUM_P(v)) DENIED("NUM2INT"); return (int)FIX2LONG(v); }
long rb_num2long(VALUE v) { return (long)signed_of(v,"NUM2LONG"); }
const char *rb_class2name(VALUE v) { (void)v;DENIED("rb_class2name"); }
st_index_t rb_memhash(const void *p,long len) {
    st_index_t h=5381;
    for (long i=0;i<len;i++) h=h*33^((const unsigned char *)p)[i];
    return h;
}
VALUE rb_ary_pop(VALUE v) { (void)v;DENIED("rb_ary_pop"); }
VALUE rb_ary_entry(VALUE v,long i) { (void)v;(void)i;DENIED("rb_ary_entry"); }
long sp_cext_array_len(VALUE v) { (void)v;DENIED("RARRAY_LEN"); }
VALUE rb_ary_subseq(VALUE v,long b,long n) { (void)v;(void)b;(void)n;DENIED("rb_ary_subseq"); }
VALUE rb_hash_aref(VALUE h,VALUE k) { (void)h;(void)k;DENIED("rb_hash_aref"); }
VALUE rb_hash_lookup(VALUE h,VALUE k) { (void)h;(void)k;DENIED("rb_hash_lookup"); }
VALUE rb_hash_lookup2(VALUE h,VALUE k,VALUE d) { (void)h;(void)k;(void)d;DENIED("rb_hash_lookup2"); }
VALUE rb_hash_dup(VALUE h) { (void)h;DENIED("rb_hash_dup"); }
VALUE rb_hash_clear(VALUE h) { (void)h;DENIED("rb_hash_clear"); }
void rb_hash_foreach(VALUE h,int (*f)(VALUE,VALUE,VALUE),VALUE a) { (void)h;(void)f;(void)a;DENIED("rb_hash_foreach"); }
size_t sp_cext_hash_size(VALUE h) { (void)h;DENIED("RHASH_SIZE"); }

int rb_block_given_p(void) { DENIED("rb_block_given_p"); }
VALUE rb_block_proc(void) { DENIED("rb_block_proc"); }
VALUE rb_yield(VALUE v) { (void)v;DENIED("rb_yield"); }
VALUE rb_yield_values(int n,...) { (void)n;DENIED("rb_yield_values"); }
VALUE rb_yield_values2(int n,const VALUE *v) { (void)n;(void)v;DENIED("rb_yield_values2"); }

ID rb_intern2(const char *s, long len) {
    if (len < 0 || memchr(s, 0, (size_t)len)) refuse("rb_intern2", "invalid literal length");
    char *name = malloc((size_t)len + 1);
    if (!name) refuse("rb_intern2", "out of memory");
    memcpy(name, s, (size_t)len); name[len] = 0;
    ID id = rb_intern(name); free(name); return id;
}
VALUE rb_funcallv(VALUE v, ID id, int argc, const VALUE *args) {
    if (v == rb_cClass && argc <= 1 && !strcmp(rb_id2name(id), "new")) return rb_class_new(argc ? args[0] : rb_cObject);
    return sent(v,id,argc,args);
}

VALUE rb_block_call(VALUE v, ID id, int n, const VALUE *a, rb_block_call_func_t f, VALUE d) { (void)v;(void)id;(void)n;(void)a;(void)f;(void)d;DENIED("rb_block_call"); }
VALUE rb_catch(const char *t,rb_block_call_func_t f,VALUE d) { (void)t;(void)f;(void)d;DENIED("rb_catch"); }
void rb_throw(const char *t,VALUE v) { (void)t;(void)v;DENIED("rb_throw"); }
void rb_iter_break(void) { DENIED("rb_iter_break"); }
void rb_iter_break_value(VALUE v) { (void)v;DENIED("rb_iter_break_value"); }

ID sp_cext_scanned_sym2id(VALUE v) { return (ID)(v >> RUBY_SPECIAL_SHIFT); }
VALUE rb_str_intern(VALUE v) { (void)v;DENIED("rb_str_intern"); }
long long rb_num2ll(VALUE v) { return signed_of(v,"NUM2LL"); }
unsigned long rb_num2ulong(VALUE v) { return (unsigned long)number_of(v,"NUM2ULONG"); }
unsigned int rb_num2uint(VALUE v) { if (!FIXNUM_P(v)) DENIED("NUM2UINT"); return (unsigned int)FIX2LONG(v); }
short rb_num2short(VALUE v) { (void)v;DENIED("NUM2SHORT"); }
unsigned short rb_num2ushort(VALUE v) { (void)v;DENIED("NUM2USHORT"); }
char rb_num2chr(VALUE v) { (void)v;DENIED("NUM2CHR"); }
unsigned long long rb_num2ull(VALUE v) { return number_of(v,"NUM2ULL"); }
int sp_cext_integer_sign(VALUE v) { (void)v;DENIED("RBIGNUM_POSITIVE_P"); }
size_t rb_absint_size(VALUE v,int *z) { (void)v;(void)z;DENIED("rb_absint_size"); }
long long rb_big2ll(VALUE v) { (void)v;DENIED("rb_big2ll"); }
unsigned long long rb_big2ull(VALUE v) { (void)v;DENIED("rb_big2ull"); }
double rb_num2dbl(VALUE v) { (void)v;DENIED("NUM2DBL"); }
const char ruby_hexdigits[]=SP_CEXT_HEXDIGITS;
const signed char ruby_digit36_to_number_table[]=SP_CEXT_DIGITS;
int rb_integer_pack(VALUE v,void *w,size_t n,size_t s,size_t nails,int flags) { (void)v;(void)w;(void)n;(void)s;(void)nails;(void)flags;DENIED("rb_integer_pack"); }
VALUE rb_ary_delete(VALUE v,VALUE i) { (void)v;(void)i;DENIED("rb_ary_delete"); }
VALUE sp_cext_obj_write(VALUE o,VALUE *s,VALUE v) { (void)o;(void)s;(void)v;DENIED("RB_OBJ_WRITE"); }
void sp_cext_obj_written(VALUE o,VALUE v) { (void)o;(void)v;DENIED("RB_OBJ_WRITTEN"); }
VALUE rb_str_plus(VALUE a,VALUE b) { (void)a;(void)b;DENIED("rb_str_plus"); }
int rb_proc_arity(VALUE v) { (void)v;DENIED("rb_proc_arity"); }
VALUE sp_cext_to_str(VALUE v,VALUE c) { (void)v;(void)c;DENIED("StringValue"); }
int rb_scan_args(int argc,const VALUE *argv,const char *fmt,...) { (void)argc;(void)argv;(void)fmt;DENIED("rb_scan_args"); }
void *ruby_xmalloc(size_t n) { return alloc(n); }
void *ruby_xmalloc2(size_t c,size_t n) { return alloc(c*n); }
char *ruby_strdup(const char *s) { size_t n=strlen(s)+1; char *copy=alloc(n); memcpy(copy,s,n); return copy; }
void *ruby_xcalloc(size_t c,size_t n) { return alloc(c*n); }
void *ruby_xrealloc(void *p,size_t n) { void *q=realloc(p,n); if(!q)refuse("xrealloc","out of memory"); return q; }
void *ruby_xrealloc2(void *p,size_t c,size_t n) { return ruby_xrealloc(p,c*n); }
int rb_enc_get_index(VALUE v) { (void)v;DENIED("rb_enc_get_index"); }
/* a constant of the build, as the bridge answers it */
int rb_utf8_encindex(void) { return 1; }
int rb_usascii_encindex(void) { return 2; }
rb_encoding *rb_enc_get(VALUE v) { (void)v;DENIED("rb_enc_get"); }
VALUE rb_str_export_to_enc(VALUE v,rb_encoding *e) { (void)v;(void)e;DENIED("rb_str_export_to_enc"); }
VALUE rb_str_encode(VALUE v,VALUE to,int f,VALUE o) { (void)v;(void)to;(void)f;(void)o;DENIED("rb_str_encode"); }
/* a constant of the build, as the bridge answers it */
int rb_ascii8bit_encindex(void) { return 0; }

void *rb_thread_call_without_gvl(void *(*fn)(void *), void *data,
                               void (*ubf)(void *), void *ubf_data) {
    (void)fn; (void)data; (void)ubf; (void)ubf_data;
    DENIED("rb_thread_call_without_gvl");
}
