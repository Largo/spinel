#include <ruby.h>

/* Constants by names the extension keeps in a table and interns when it needs them, as a program may lack them. */
static struct { const char *name; VALUE klass; } table[] = {
    {"Range", Qundef}, {"Rational", Qundef}, {"Complex", Qundef}, {"Regexp", Qundef}, {"Struct", Qundef}, {"Comparable", Qundef},
    {"KeyError", Qundef}, {"ConstNamesOwn", Qundef}, {"ConstNamesNever", Qundef}, {NULL, Qundef},
};
static VALUE found(VALUE self) {
    (void)self;
    VALUE list = rb_ary_new();
    for (int i = 0; table[i].name; i++) {
        ID id = rb_intern(table[i].name);
        if (rb_const_defined_at(rb_cObject, id)) table[i].klass = rb_const_get_at(rb_cObject, id);
        rb_ary_push(list, table[i].klass == Qundef ? Qnil : table[i].klass);
    }
    rb_ary_push(list, table[0].klass == rb_cRange ? Qtrue : Qfalse);
    return list;
}
static VALUE inner(VALUE self, VALUE outer, VALUE name) {
    (void)self;
    ID id = rb_intern(StringValueCStr(name));
    return rb_const_defined_at(outer, id) ? rb_const_get_at(outer, id) : Qnil;
}
void Init_const_names(void) {
    VALUE mod = rb_define_module("ConstNames");
    rb_define_module_function(mod, "found", found, 0);
    rb_define_module_function(mod, "inner", inner, 2);
}
