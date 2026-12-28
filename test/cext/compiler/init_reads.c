/* An Init that reads constants of the program: the text of a String, and an
 * object that it only keeps. */
#include <ruby.h>

static VALUE marker;
static unsigned long digest;
static char name[32];

static VALUE digest_get(VALUE self) { return ULONG2NUM(digest); }
static VALUE name_get(VALUE self) { return rb_str_new_cstr(name); }
static VALUE kept(VALUE self, VALUE other) { return other == marker ? Qtrue : Qfalse; }

void Init_init_reads(void) {
    VALUE module = rb_define_module("InitReads");
    VALUE text = rb_const_get(module, rb_intern("VERSION"));

    Check_Type(text, T_STRING);
    for (long i = 0; i < RSTRING_LEN(text); i++) digest = digest * 31 + (unsigned char)RSTRING_PTR(text)[i];
    marker = rb_const_get(module, rb_intern("MARKER"));
    rb_global_variable(&marker);
    text = rb_const_get(module, rb_intern("NAME"));
    memcpy(name, StringValueCStr(text), (size_t)RSTRING_LEN(text) + 1);

    rb_define_singleton_method(module, "digest", digest_get, 0);
    rb_define_singleton_method(module, strlen(name) > 5 ? "named" : "short", name_get, 0);
    rb_define_singleton_method(module, "kept?", kept, 1);
}
