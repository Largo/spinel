#include <ruby.h>
#include <string.h>

/* The receiver a method runs on, when the block it yields to drops the last
 * reference to it (a connection that lets its parser go on "quit"). */
typedef struct { char *text; size_t length, at; long lines; } parser_t;
static void parser_free(void *data) {
    parser_t *parser = data;
    if (parser->text) { memset(parser->text, '#', parser->length); xfree(parser->text); }
    memset(parser, 0x5a, sizeof(*parser));
    xfree(parser);
}
static const rb_data_type_t parser_type = {
    "receivers_parser", { NULL, parser_free, NULL, }, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY,
};
static VALUE parser_alloc(VALUE klass) {
    parser_t *parser;
    return TypedData_Make_Struct(klass, parser_t, &parser_type, parser);
}
static VALUE parser_initialize(VALUE self, VALUE text) {
    parser_t *parser;
    TypedData_Get_Struct(self, parser_t, &parser_type, parser);
    parser->length = (size_t)RSTRING_LEN(text);
    parser->text = xmalloc(parser->length + 1);
    memcpy(parser->text, RSTRING_PTR(text), parser->length);
    parser->text[parser->length] = 0;
    return self;
}
static VALUE parser_each_line(VALUE self) {
    parser_t *parser;
    TypedData_Get_Struct(self, parser_t, &parser_type, parser);
    while (parser->at < parser->length) {
        size_t n = 0;
        while (parser->at + n < parser->length && parser->text[parser->at + n] != '\n') n++;
        rb_yield(rb_str_new(parser->text + parser->at, (long)n));
        parser->at += n + 1; parser->lines++;
    }
    return LONG2FIX(parser->lines);
}
/* a builtin receiver: its text after the block */
static VALUE text_after(VALUE self) {
    rb_yield(Qnil);
    return rb_funcall(self, rb_intern("inspect"), 0);
}
void Init_receivers(void) {
    VALUE parser = rb_define_class("ReceiverParser", rb_cObject);
    rb_define_alloc_func(parser, parser_alloc);
    rb_define_method(parser, "initialize", parser_initialize, 1);
    rb_define_method(parser, "each_line", parser_each_line, 0);
    rb_define_method(rb_define_class("Range", rb_cObject), "text_after", text_after, 0);
}
