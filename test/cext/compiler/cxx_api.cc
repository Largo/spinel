// An extension in C++: the C library's containers and exceptions, and the API's macros and callbacks.
#include <ruby.h>
#include <ruby/encoding.h>
#include <ruby/thread.h>

#include <algorithm>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

constexpr int GROUPED = 1'000'000;
const char *const RAW = R"x(raw "text" (rb_intern("not_sent")))x";

class Counter {
  public:
    explicit Counter(long start) : count_(start) { live++; }
    ~Counter() { live--; }
    long next() { return ++count_; }
    void add(const std::string &word) { words_[word]++; }
    const std::map<std::string, long> &words() const { return words_; }
    static int live;

  private:
    long count_;
    std::map<std::string, long> words_;
};
int Counter::live = 0;

void counter_free(void *p) { delete static_cast<Counter *>(p); }
size_t counter_size(const void *) { return sizeof(Counter); }
const rb_data_type_t counter_type = {"Counter", {nullptr, counter_free, counter_size, nullptr, {nullptr}}, nullptr, nullptr, RUBY_TYPED_FREE_IMMEDIATELY};

struct Cell { Counter *counter; };
void cell_free(void *p) { delete static_cast<Cell *>(p)->counter; xfree(p); }
const rb_data_type_t cell_type = {"Cell", {nullptr, cell_free, nullptr, nullptr, {nullptr}}, nullptr, nullptr, 0};

Counter *counter_of(VALUE self) {
    Counter *c;
    TypedData_Get_Struct(self, Counter, &counter_type, c);
    return c;
}
VALUE counter_new(VALUE klass, VALUE start) { return TypedData_Wrap_Struct(klass, &counter_type, new Counter(NUM2LONG(start))); }
VALUE counter_next(VALUE self) { return LONG2NUM(counter_of(self)->next()); }
VALUE counter_add(int argc, VALUE *argv, VALUE self) {
    for (int i = 0; i < argc; i++) counter_of(self)->add(std::string(StringValuePtr(argv[i]), RSTRING_LEN(argv[i])));
    return self;
}
VALUE counter_words(VALUE self) {
    VALUE hash = rb_hash_new();
    for (const auto &word : counter_of(self)->words()) rb_hash_aset(hash, rb_utf8_str_new(word.first.data(), (long)word.first.size()), LONG2NUM(word.second));
    return hash;
}
VALUE cell_alloc(VALUE klass) {
    Cell *cell;
    VALUE self = TypedData_Make_Struct(klass, Cell, &cell_type, cell);
    cell->counter = new Counter(40);
    return self;
}
VALUE cell_next(VALUE self) {
    Cell *cell;
    TypedData_Get_Struct(self, Cell, &cell_type, cell);
    return LONG2NUM(cell->counter->next());
}

// RARRAY_PTR is no const pointer: one that only reads, and one that hands the elements on by reference
VALUE joined(VALUE, VALUE array) {
    VALUE *p = RARRAY_PTR(array);
    return rb_str_plus(p[0], p[1]);
}
VALUE exchanged(VALUE, VALUE array) {
    VALUE *p = RARRAY_PTR(array);
    std::swap(p[0], p[1]);
    return array;
}

template <typename T> VALUE sorted(VALUE, VALUE array) {
    Check_Type(array, T_ARRAY);
    std::vector<T> all;
    for (long i = 0; i < RARRAY_LEN(array); i++) all.push_back(static_cast<T>(NUM2DBL(rb_ary_entry(array, i))));
    std::sort(all.begin(), all.end(), [](T a, T b) { return a > b; });
    VALUE out = rb_ary_new_capa((long)all.size());
    for (T each : all) rb_ary_push(out, DBL2NUM((double)each));
    return out;
}

VALUE caught(VALUE, VALUE kind) {
    static const VALUE none = Qnil;
    std::string message;
    try {
        if (NIL_P(kind)) throw 7;
        if (RSTRING_LEN(kind) > 3) throw std::length_error("too long: " + std::string(RSTRING_PTR(kind), RSTRING_LEN(kind)));
        std::vector<int> few(2);
        few.at((size_t)RSTRING_LEN(kind)) = 1;
        return none;
    } catch (const std::length_error &e) {
        message = e.what();
    } catch (const std::exception &e) {
        message = "std::exception";
    } catch (int n) {
        message = "int " + std::to_string(n);
    }
    rb_raise(rb_eArgError, "%s", message.c_str());
}

VALUE body(VALUE arg) { return rb_funcall(arg, rb_intern("fetch"), 1, INT2FIX(0)); }
VALUE handler(VALUE arg, VALUE error) { return rb_ary_new_from_args(2, arg, rb_class_name(CLASS_OF(error))); }
VALUE after(VALUE arg) { return rb_ary_push(arg, ID2SYM(rb_intern("after"))); }
VALUE rescued(VALUE, VALUE list) {
    VALUE log = rb_ary_new();
    VALUE one = rb_rescue(body, list, handler, INT2FIX(1));
    VALUE two = rb_rescue2(body, list, handler, INT2FIX(2), rb_eIndexError, rb_eTypeError, (VALUE)0);
    VALUE any = rb_rescue2(RUBY_METHOD_FUNC(body), list, RUBY_METHOD_FUNC(handler), INT2FIX(3), rb_eIndexError, (VALUE)0);
    VALUE three = rb_ensure(RUBY_METHOD_FUNC(after), log, RUBY_METHOD_FUNC(after), log);
    int state = 0;
    rb_protect(body, list, &state);
    if (state) rb_set_errinfo(Qnil);
    return rb_ary_new_from_args(5, one, two, any, three, state ? Qtrue : Qfalse);
}
int sum_pair(VALUE key, VALUE value, VALUE out) {
    rb_ary_push(out, rb_ary_new_from_args(2, key, value));
    return ST_CONTINUE;
}
VALUE each_block(RB_BLOCK_CALL_FUNC_ARGLIST(item, data)) {
    rb_ary_push(data, rb_ary_new_from_args(2, INT2FIX(argc), item));
    return Qnil;
}
VALUE walked(VALUE, VALUE hash, VALUE array) {
    VALUE out = rb_ary_new();
    rb_hash_foreach(hash, sum_pair, out);
    rb_block_call(array, rb_intern("each"), 0, nullptr, each_block, out);
    return out;
}
void *work(void *p) { auto *n = static_cast<long *>(p); *n *= 2; return nullptr; }
VALUE unlocked(VALUE, VALUE n) {
    long value = NUM2LONG(n);
    rb_thread_call_without_gvl(work, &value, RUBY_UBF_IO, nullptr);
    return LONG2NUM(value);
}
VALUE texts(VALUE, VALUE v) {
    VALUE string = rb_obj_as_string(v);
    VALUE tried = rb_check_string_type(v);
    VALUE same = rb_equal(v, string);
    std::unique_ptr<char[]> copy(new char[(size_t)RSTRING_LEN(string) + 1]());
    std::copy_n(RSTRING_PTR(string), RSTRING_LEN(string), copy.get());
    return rb_ary_new_from_args(5, string, tried, same, rb_eql(v, string) ? Qtrue : Qfalse, rb_enc_str_new_cstr(copy.get(), rb_utf8_encoding()));
}
VALUE raw(VALUE) { return rb_ary_new_from_args(2, rb_str_new_cstr(RAW), INT2NUM(GROUPED)); }
VALUE live(VALUE) { return INT2NUM(Counter::live >= 0); }

}  // namespace

extern "C" void Init_cxx_api(void) {
    std::string name("Cxx");
    VALUE mod = rb_define_module(name.c_str());
    VALUE counter = rb_define_class_under(mod, "Counter", rb_cObject);
    rb_undef_alloc_func(counter);
    rb_define_singleton_method(counter, "new", counter_new, 1);
    rb_define_method(counter, "next", RUBY_METHOD_FUNC(counter_next), 0);
    rb_define_method(counter, "add", counter_add, -1);
    rb_define_method(counter, "words", counter_words, 0);
    VALUE cell = rb_define_class_under(mod, "Cell", rb_cObject);
    rb_define_alloc_func(cell, cell_alloc);
    rb_define_method(cell, "next", cell_next, 0);
    rb_define_private_method(cell, "hidden", cell_next, 0);
    rb_define_protected_method(cell, "kept", cell_next, 0);
    rb_define_module_function(mod, "joined", joined, 1);
    rb_define_module_function(mod, "exchanged", exchanged, 1);
    rb_define_module_function(mod, "sorted", sorted<double>, 1);
    rb_define_module_function(mod, "whole", sorted<long>, 1);
    rb_define_module_function(mod, "caught", caught, 1);
    rb_define_module_function(mod, "rescued", rescued, 1);
    rb_define_module_function(mod, "walked", walked, 2);
    rb_define_module_function(mod, "unlocked", unlocked, 1);
    rb_define_module_function(mod, "texts", texts, 1);
    rb_define_module_function(mod, "raw", raw, 0);
    rb_define_module_function(mod, "live", live, 0);
    std::vector<std::string> words = {"alpha", "beta"};
    for (const auto &word : words) rb_define_const(mod, (word + "_WORD").replace(0, 1, 1, (char)(word[0] - 32)).c_str(), rb_str_new(word.data(), (long)word.size()));
}
