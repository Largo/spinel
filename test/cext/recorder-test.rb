require "json"
require "open3"
require "stringio"
require "tmpdir"
require_relative "../../tools/cext-record"

ROOT = File.expand_path("../..", __dir__)
def check(ok, message)
  raise message unless ok
end
# The bridge scan runs over preprocessed extension tokens, including helper
# functions that Init does not execute.
ids, arities, bridge = CextRecord.scan(<<~C)
  rb_intern("strip"); rb_intern2("split_extra", 5);
  rb_funcallv(obj, id, 2, argv);
  rb_block_call(obj, id, 1, argv, callback, data);
  rb_iv_get(obj, "@flags"); rb_iv_set(obj, "@paths", value);
  rb_ivar_get(obj, rb_intern("@other"));
  rb_const_get(klass, rb_intern("Error"));
  rb_eval_string("ENV['FLAG']");
C
check(ids == %w[@other Error split strip], "bridge literal IDs")
check(CextRecord.scan("rb_class_new_instance_kw(2, args, klass, 1);")[2]["constructors"] == [2], "keyword constructor arity")
check(arities == [1, 2], "vector/block-call arities")
check(bridge == {"ivars" => %w[@flags @other @paths], "evals" => ["ENV['FLAG']"], "constant_reads" => true, "computed_ids" => false, "ivar_ids" => false, "ivar_defined" => false, "spread_sends" => false, "constant_names" => ["\"Error\""],
                 "paths" => ["Error"], "host_open" => []}, "bridge scan operations")
# What the C may hand back (host_facts): closed only where every API function is on the closed list, a
# constant read by a literal name alone, rb_obj_class only where nothing allocates
check(CextRecord.scan('rb_path2class("A::B"); rb_const_get(rb_cObject, rb_intern_const("Racc"));')[2]["paths"] == %w[A::B Racc],
      "literal constant paths")
check(CextRecord.scan("rb_path2class(name); rb_const_get(k, id);")[2]["host_open"] ==
      ["rb_const_get of a computed name", "rb_path2class of a computed path"], "computed constant reads open the host")
host = ->(api, paths: [], open: [], computed: false, ctors: []) { CextRecord.host_facts(api, paths, open, computed, ctors) }
check(host.(%w[rb_ary_new rb_funcall rb_cObject rb_eArgError rb_path2class sqlite3_step]) == {"closed" => true},
      "closed host: builtin makers, a literal call, class objects, a library")
check(host.(%w[rb_ary_new rb_gv_get]) == {"closed" => false, "open" => ["rb_gv_get"]}, "an unlisted function opens the host")
check(host.(%w[rb_eval_string rb_catch]) == {"closed" => false, "open" => %w[rb_catch rb_eval_string]}, "listed open functions")
check(host.(%w[rb_obj_class rb_class2name]) == {"closed" => true}, "rb_obj_class without an allocation")
check(host.(%w[rb_obj_class rb_obj_alloc]) == {"closed" => false, "open" => ["rb_obj_class beside an allocation"]},
      "rb_obj_class beside an allocation")
check(host.(%w[rb_errinfo], paths: %w[A]) == {"closed" => true, "paths" => %w[A], "errinfo" => true}, "rb_errinfo's rule")
check(host.(%w[rb_funcall], computed: true) == {"closed" => false, "open" => ["a method ID the extension computed"]},
      "a computed ID opens the host")
check(CextRecord.scan("rb_funcall(obj, sp_cext_scanned_sym2id(name), 0);")[2]["computed_ids"], "SYM2ID marks computed IDs")
check(CextRecord.scan("rb_funcallv(obj, id, argc, argv);")[2]["spread_sends"], "a computed rb_funcallv count marks spread sends")
check(CextRecord.scan("rb_apply(obj, rb_intern(\"call\"), params);")[2]["spread_sends"], "rb_apply marks spread sends")
check(!CextRecord.scan("rb_funcallv(obj, id, 2, argv);")[2]["spread_sends"], "a literal rb_funcallv count is no spread send")
# names that C computes while it runs
["rb_intern(name)", "rb_intern2(name, 2)", 'rb_intern2("abc", size)', "rb_to_id(value)", "rb_check_id(&value)",
 "rb_sym2id(value)", "rb_iv_get(obj, name)"].each do |source|
  check(CextRecord.scan(source)[2]["computed_ids"], "#{source} marks computed IDs")
end
check(CextRecord.scan("rb_ivar_get(obj, id); rb_iv_get(obj, name);")[2]["ivar_ids"], "computed instance variables")
check(CextRecord.scan('rb_ivar_defined(obj, rb_intern("@x"));')[2]["ivar_defined"], "rb_ivar_defined")
check(!CextRecord.scan('rb_ivar_defined(obj, rb_intern("-x"));')[2]["ivar_defined"], "a hidden instance variable needs no stub")
check(CextRecord.scan("rb_funcall(obj, id, argc);")[2]["spread_sends"], "a computed rb_funcall count marks spread sends")

# the methods whose function defines methods in its turn, itself or by a function it calls
late = CextRecord.scan(<<~C)[2]
  static VALUE one(VALUE self) { rb_define_method(rb_cObject, "x", two, 0); return self; }
  static void more(VALUE k) { rb_define_module_function(k, "y", two, 0); }
  static VALUE two(VALUE self) { more(self); return self; }
  static VALUE three(VALUE self) { return rb_funcall(self, rb_intern("one"), 0); }
  void Init_x(void) {
    rb_define_method(k, "one", one, 0); rb_define_module_function(k, "two", RUBY_METHOD_FUNC(two), 0);
    rb_define_method(k, "three", three, 0); rb_define_method(k, name, one, 0);
  }
C
check(late["registered"] == [%w[x two], %w[y two], %w[one one], %w[two two], %w[three three]], "registered functions: #{late["registered"]}")
check(CextRecord.late_names(late["functions"], late["registered"]) == %w[one two x y], "methods that define methods")

# A pointer of RARRAY_PTR that is only read through, and one that may not be
def writes?(body, cxx = false)
  body = body.gsub("PTR", "sp_cext_array_ptr((VALUE)(a), 0 * 12)")
  lines = CextRecord.array_writes("static VALUE f(VALUE a, VALUE x, long n) { #{body} }", cxx)
  check([[], [12]].include?(lines), "the lines of #{body}: #{lines}")
  !lines.empty?
end
[
  "return PTR[n - 1];", "rb_funcallv(a, id, (int)n, PTR);", "return rb_ary_new_from_values(n - 1, PTR + 1);", "memcpy(to, (PTR), n);",
  "VALUE *p = PTR, *e = p + n; while (p < e) g(*p++);",
  "VALUE *p; for (p = PTR; n-- > 0; ++p) if (*p == x || (p[1]) <= 2) g(((VALUE)(*p)));",
  "register VALUE *p; const VALUE *q = PTR; p = PTR; if (!p) return x; p += 2; return p ? *(p + 1) : q[0];",
  "VALUE *p; if (n) p = PTR; else p = PTR; if (n) p++; return *p;",
  "const VALUE *p = PTR; g(((char *)(((VALUE)(sp_cext_string_of(&(*(VALUE *)p))) + 8))));"
].each { |body| check(!writes?(body), "only read: #{body}") }
[
  "PTR[0] = x;", "PTR[n] |= x;", "swap(&PTR[0], x);", "g(PTR);", "return PTR;", "memcpy(PTR, from, n);", "s->list = PTR;",
  "list = PTR;", "x = (VALUE)PTR;", "VALUE *p = PTR; p[0] = x;", "VALUE *p = PTR; *p++ = x;", "VALUE *p = PTR; *(p + 1) = x;",
  "VALUE *p = PTR; p[1] <<= 2;", "VALUE *p = PTR; (*p)++;", "VALUE *p = PTR; VALUE *q = p; q[1] = x;",
  "VALUE *p, *q = PTR; p = q + n; *--p = x;", "VALUE *p = PTR; g(&p);", "const VALUE *p = PTR; *(VALUE *)p = x;",
  "static VALUE *p; p = PTR;", "VALUE *p; if ((p = PTR)) *p = x;", "VALUE *p = PTR; for (; n--; *p++ = x) ;"
].each { |body| check(writes?(body), "written: #{body}") }
lines = CextRecord.array_writes(<<~C, false)
  static VALUE one(VALUE a) { return sp_cext_array_ptr((VALUE)(a), 0 * 3)[0]; }
  static void two(VALUE a) { VALUE *p = sp_cext_array_ptr((VALUE)(a), 0 * 4); *p = Qnil; p = sp_cext_array_ptr((VALUE)(a), 0 * 5); }
  static VALUE three(VALUE a) { VALUE *p = sp_cext_array_ptr((VALUE)(a), 0 * 6), *q; for (q = p; *q; p = q) q++; return *p; }
C
check(lines == [4, 5], "the lines that write: #{lines}")
check(!writes?("VALUE *p = PTR; return rb_str_plus(p[0], p[1]);", true) && !writes?("g(PTR[0]);"), "an element by value")
check(writes?("g(PTR[0]);", true) && writes?("VALUE &first = PTR[0]; first = x;", true), "an element by reference")
check(writes?("const_cast<VALUE *>(PTR)[0] = x;", true), "a cast of C++")
# A thread that C makes needs a threaded program, which naming Thread makes; the one that runs does not.
check(CextRecord.api_sends(["rb_thread_create"])[2] == ["rb_cThread"], "rb_thread_create names Thread")
%w[rb_thread_current rb_thread_schedule rb_thread_local_aref rb_thread_fd_select].each do |name|
  check(!CextRecord.api_sends([name])[2].include?("rb_cThread"), "#{name} makes a program threaded")
end

# Which names go with which calls: [sends, open names, open forms]
def table(source)
  sends = CextRecord::Sends.new
  CextRecord.scan(source, sends)
  sends.table
end
none = "((VALUE)0x08)"
{
  'rb_funcall(o, rb_intern("a"), 1, x); rb_apply(o, rb_intern("b"), list);' => [[%w[a 1], %w[b *]], [], []],
  'static ID a, b; void f(void) { a = rb_intern("a"); b = rb_intern("b"); rb_funcall(o, a, 0); rb_funcallv(o, b, 2, v); }' => [[%w[a 0], %w[b 2]], [], []],
  'ID a = rb_intern("a"); rb_funcall(o, a, 0); rb_ivar_get(o, a); rb_obj_method_arity(o, a); rb_const_get(o, rb_intern("B"));' => [[%w[a 0], %w[a a]], [], []],
  'ID a = rb_intern("a"); rb_funcall(o, a, 0); g(a);' => [[%w[a 0]], %w[a], []],
  'ID a = rb_intern("a"); rb_funcall(o, a, 0); g(&a);' => [[], %w[a], %w[0]],
  'static ID ids[2]; ids[0] = rb_intern("a"); rb_funcall(o, ids[0], 1, x);' => [[], %w[a], %w[1]],
  'ID a = rb_intern2("abc", 2); rb_funcall(o, a, 0);' => [[%w[ab 0]], [], []],
  'void f(ID a) { rb_funcall(o, a, 1, x); } void g(void) { f(rb_intern("b")); }' => [[], %w[b], %w[1]],
  'rb_block_call(o, rb_intern("a"), 0, 0, f, d); rb_funcall_passing_block(o, rb_intern("b"), 1, v);' => [[%w[a 0&], %w[b 1], %w[b 1&]], [], []],
  "rb_proc_call_with_block(p, 1, v, #{none}); rb_proc_call_with_block(p, n, v, b);" => [[%w[call *], %w[call *&], %w[call 1]], [], []],
  'rb_funcallv_kw(o, rb_intern("a"), 2, v, 1); rb_funcallv_kw(o, rb_intern("b"), 1, v, 0);' => [[%w[a 2], %w[a 2k], %w[b 1]], [], []],
  'rb_class_new_instance_kw(n, v, k, 1); VALUE rb_class_new_instance_kw(int, const VALUE *, VALUE, int);' => [[%w[new *], %w[new *k]], [], []],
  # an assignment whose value goes on opens the name, one that is a statement does not
  'static ID a, b; void f(void) { a = b = rb_intern("x"); rb_funcall(o, a, 0); }' => [[], %w[x], %w[0]],
  'ID a; g(o, a = rb_intern("x"));' => [[], %w[x], []],
  'ID a; rb_funcall(o, (a = rb_intern("x")), 0);' => [[], %w[x], %w[0]],
  'ID f(void) { ID a; return a = rb_intern("x"); }' => [[], %w[x], []],
  'void f(void) { if (n) a = rb_intern("x"); else a = rb_intern("y"), m(1); rb_funcall(o, a, 0); } static ID a;' => [[%w[x 0], %w[y 0]], [], []],
  # parameters under a qualifier, and of a definition in the old style; the variables of a file are none
  'VALUE f(const ID a, VALUE o) { return rb_funcall(o, a, 0); } void g(void) { ID a = rb_intern("x"); f(rb_intern("y"), o); }' => [[], %w[x y], %w[0]],
  'VALUE f(__attribute__((unused)) register ID a, VALUE o) { return rb_funcall(o, a, 0); } void g(void) { ID a = rb_intern("x"); }' => [[], %w[x], %w[0]],
  'static VALUE f(o, a) VALUE o; ID a; { return rb_funcall(o, a, 0); } void g(void) { ID a = rb_intern("x"); }' => [[], %w[x], %w[0]],
  'VALUE f(VALUE o) __attribute__((pure)); ID a; static ID b; void g(void) { a = rb_intern("x"); b = rb_intern("y"); rb_funcall(o, a, 0); rb_funcall(o, b, 0); }' => [[%w[x 0], %w[y 0]], [], []],
  # a Symbol kept in a VALUE, which an Enumerator is made of
  'ID a = rb_intern("y"); s = (((VALUE)(rb_intern("x")) << 8) | 12); t = (((VALUE)(a) << 8) | 12); rb_enumeratorize(o, s, 0, 0);' => [[%w[x 0&], %w[y 0&]], [], %w[0&]]
}.each { |source, expected| check(table(source) == expected, "sends of #{source}: #{table(source)}") }
check(CextRecord.stubs_of("a", "*k") == [[8, "a", 1], [8, "a", 2], [8, "a", 3], [8, "a", 4], [8, "a", 0]], "keyword sends of a computed count")

# What a function of the API sends by way of those it calls, in whichever file of the runtime it stands
{"rb_integer_pack" => %w[to_int 0], "rb_io_wait" => %w[divmod 1], "rb_io_maybe_wait" => %w[divmod 1], "rb_io_taint_check" => %w[inspect 0]}.each do |name, send|
  check(CextRecord.api_sends([name])[0].include?(send), "what #{name} sends")
end
sending = CextRecord.api_functions.keys.reject { |name| CextRecord.api_sends([name]).all?(&:empty?) }
(Dir.children(File.join(ROOT, "lib")).grep(/\Asp_cext.*\.c\z/).map { |file| "lib/#{file}" } - ["lib/sp_cext_api.c", *CextRecord::API_CALLERS]).each do |file|
  CextRecord.runtime_functions(file).each { |name, body| check((body & sending).empty?, "#{file}: #{name} calls #{(body & sending).first}, which sends: API_CALLERS lacks the file") }
end
{
  'rb_intern2("abc", 4)' => "exceeds",
  'rb_funcall(obj, id)' => "argument count",
  'rb_apply(obj, id)' => "argument count",
  'rb_block_call(obj, id, 1, argv)' => "argument count",
  'rb_iv_set(obj, "@@bad", value)' => "instance variable",
  'rb_eval_string(code)' => "literal"
}.each do |source, diagnostic|
  begin
    CextRecord.scan(source)
    raise "scanner unexpectedly accepted #{source}"
  rescue CextRecord::Refusal => e
    check(e.message.include?(diagnostic), "scanner wrong diagnostic: #{e.message}")
  end
end

Dir.mktmpdir("cext-recorder-test-") do |dir|
  manifest = File.join(dir, "manifest.json")
  ruby = File.join(dir, "declarations.rb")
  archive = File.join(dir, "extension.a")
  options = {name: "sample", init: "Init_sample", output: manifest, declarations: ruby, object_archive: archive,
             sources: [File.join(ROOT, "test/cext/recorder/definitions.c")]}
  m = CextRecord.record(**options)
  first = File.binread(manifest); first_ruby = File.binread(ruby)
  CextRecord.record(**options)
  check(first == File.binread(manifest), "manifest contains nondeterministic data")
  check(first_ruby == File.binread(ruby), "declarations contain nondeterministic data")
  check(CextRecord.command("ar", "t", archive).lines.map(&:strip).select { |n| n.end_with?(".o") }.size == 1, "retained extension object archive")
  first_archive = File.binread(archive)
  check(m["literal_ids"] == %w[sample strip], "macro/adjacent string ID scan")
  check(m["funcall_arities"] == [0], "funcall arity scan")
  defs = m["definitions"]
  check(defs.count { |d| d["kind"] == "method" } == 7, "method definitions")
  check(defs.select { |d| d.key?("function") }.map { |d| d["function"] } == (0..7).to_a, "function binding order")
  constants = defs.select { |d| d["kind"] == "constant" }.to_h { |d| [d["name"], d["value"]] }
  check(constants["ANSWER"] == {"type"=>"integer", "value"=>42}, "macro-defined constant")
  check(constants["SAME"]["value"] == true, "reopened module identity")
  check(constants["BYTES"]["hex"] == "7800ff", "binary/NUL string data")
  check(constants["BYTES"] == constants["SAME_BYTES"] && constants["BYTES"]["frozen"], "constant string identity/frozen state")
  syntax, status = Open3.capture2(RbConfig.ruby, "-c", ruby)
  check(status.success? && syntax.include?("Syntax OK"), "invalid declaration Ruby")

  refusals = {
    "class of nil during Init" => ['rb_obj_class(Qnil);', "rb_obj_class"],
    "class name during Init" => ['rb_class2name(rb_cObject);', "rb_class2name"],
    "number conversion during Init" => ['NUM2LONG(rb_funcall(rb_cObject, rb_intern("name"), 0));', "NUM2LONG"],
    "value type during Init" => ['TYPE(rb_ary_new());', "rb_type"],
    "hash read during Init" => ['rb_hash_aref(rb_cObject, Qnil);', "rb_hash_aref"],
    "a send that defines" => ['rb_funcall(rb_cObject, rb_intern("define_method"), 0);', "define_method"],
    "invalid constant lookup" => ['rb_const_get(rb_cObject, rb_intern("lower"));', "ASCII constant names"],
    "eval" => ['rb_eval_string("ENV[\\\"HOME\\\"]");', "rb_eval_string"],
    "environment" => ['getenv("HOME");', "getenv"],
    "clock" => ['time(0);', "time"],
    "file" => ['fopen("forbidden", "r");', "fopen"],
    "computed string ID during Init" => ['rb_check_id(0);', "rb_check_id"],
    "dynamic eval" => ['const char *code = "1"; rb_eval_string(code);', "literal"],
    "ivar during Init" => ['const char *name = "@x"; rb_iv_get(rb_cObject, name);', "rb_iv_get"],
    "Ruby ivar defined?" => ['rb_ivar_defined(rb_cObject, rb_intern("@x"));', "rb_ivar_defined"],
    "bad hidden ivar" => ['rb_iv_get(rb_cObject, "-");', "invalid literal instance variable"],
    "catch during Init" => ['rb_catch("tag", 0, Qnil);', "rb_catch"],
    "a vector send that defines" => ['rb_funcallv(rb_cObject, rb_intern("include"), 0, 0);', "include"],
    "API address" => ['ID (*intern)(const char *) = rb_intern; intern("strip");', "rb_intern"],
    "global variable of a computed name" => ['const char *name = "$x"; rb_gv_get(name);', "rb_gv_get"],
    "layout" => ['ROBJECT(rb_cObject);', "object layout"],
    "flags during Init" => ['VALUE flags = RBASIC(rb_cObject)->flags; (void)flags;', "sp_cext_basic"],
    "late freeze" => ['VALUE m=rb_define_module("M"); VALUE s=rb_str_new_cstr("x"); rb_define_const(m,"S",s); rb_str_freeze(s);', "rb_str_freeze"],
    "wrong superclass" => ['rb_define_class("C",rb_cObject); rb_define_class("C",rb_cString);', "superclass mismatch"],
    "wrong kind" => ['rb_define_class("C",rb_cObject); rb_define_module("C");', "kind mismatch"],
    "unknown VALUE" => ['rb_define_const(rb_cObject,"X",(VALUE)0x1000);', "unknown recorder VALUE"],
    "constant alias definition" => ['VALUE c=rb_define_class("C",rb_cObject); rb_define_const(rb_cObject,"Alias",c); rb_define_class("Alias",rb_cObject);', "constant aliases"],
    "nonclass constant definition" => ['rb_define_const(rb_cObject,"C",Qtrue); rb_define_class("C",rb_cObject);', "expected a recorded class"],
    "bad constant name" => ['rb_define_const(rb_cObject,"lower",Qnil);', "ASCII constant names"],
    "hung Init" => ['for (;;) {}', "exceeded 10 seconds"],
    "unknown API" => ['extern void unavailable(void); unavailable();', "unavailable"]
  }
  # what Init defines on a class from rb_struct_define would be lost: each way is refused by its function's name
  struct = 'VALUE s=rb_struct_define(NULL,"a",NULL); VALUE m=rb_define_module("M"); VALUE (*f)(ANYARGS)=(VALUE (*)(ANYARGS))Init_sample; '
  {
    "rb_define_method" => 'rb_define_method(s,"x",f,0);',
    "rb_define_private_method" => 'rb_define_private_method(s,"x",f,0);',
    "rb_define_singleton_method" => 'rb_define_singleton_method(s,"x",f,0);',
    "rb_define_module_function" => 'rb_define_module_function(s,"x",f,0);',
    "rb_define_alloc_func" => 'rb_define_alloc_func(s,(VALUE (*)(VALUE))Init_sample);',
    "rb_define_alias" => 'rb_define_alias(s,"x","to_s");',
    "rb_define_attr" => 'rb_define_attr(s,"x",1,0);',
    "rb_include_module" => 'rb_include_module(s,m);',
    "rb_extend_object" => 'rb_extend_object(s,m);',
    "rb_undef_method" => 'rb_undef_method(s,"a");',
    "rb_undef_alloc_func" => 'rb_undef_alloc_func(s);',
    "rb_define_const" => 'rb_define_const(s,"X",Qnil);',
    "rb_define_class_under" => 'rb_define_class_under(s,"C",rb_cObject);',
    "rb_define_module_under" => 'rb_define_module_under(s,"C");',
    "rb_define_class" => 'rb_define_class("C",s);',
    "rb_class_new" => 'rb_class_new(s);',
  }.each do |api, body|
    api_named = %w[rb_define_class_under rb_define_module_under rb_define_class rb_class_new].include?(api) ? "rb_define_class/module" : api
    refusals["#{api} on a Struct"] = [struct + body, "#{api_named}: a class from rb_struct_define takes no"]
  end
  refusals.each do |label, (body, expected)|
    source = File.join(dir, "refused.c")
    File.write(source, "#include \"ruby.h\"\n#include <stdlib.h>\n#include <stdio.h>\n#include <time.h>\nvoid Init_sample(void) { #{body} }\n")
    begin
      CextRecord.record(**options.merge(sources: [source]))
      raise "#{label} unexpectedly accepted"
    rescue CextRecord::Refusal => e
      check(e.message.include?(expected), "#{label}: wrong diagnostic #{e.message}")
    end
    check(File.binread(manifest) == first && File.binread(ruby) == first_ruby && File.binread(archive) == first_archive, "#{label}: failed build replaced artifacts")
  end

  # Calls hidden in local macros and cross-TU helpers must be checked too.
  a = File.join(dir, "a.c"); b = File.join(dir, "b.c")
  File.write(a, '#include "ruby.h"' + "\nextern void helper(void); void Init_sample(void) { helper(); }\n")
  File.write(b, "#include <stdlib.h>\nvoid helper(void) { getenv(\"HOME\"); }\n")
  begin
    CextRecord.record(**options.merge(sources: [a,b]))
    raise "cross-TU environment access accepted"
  rescue CextRecord::Refusal => e
    check(e.message.include?("getenv"), "cross-TU diagnostic")
  end
  File.write(b, '#include "ruby.h"' + "\nvoid helper(void) { rb_define_module(\"Helper\"); }\n")
  check(CextRecord.record(**options.merge(sources: [a,b]))["definitions"].first["path"] == "Helper", "cross-TU definition")

  # A frame larger than a page: Apple's clang probes it with __chkstk_darwin, which the compiler inserts as it does __stack_chk_fail (blurhash, bcrypt_pbkdf).
  File.write(a, '#include "ruby.h"' + "\nextern void helper(char *); void Init_sample(void) { char big[65536]; helper(big); }\n")
  File.write(b, '#include "ruby.h"' + "\nvoid helper(char *buf) { buf[0] = 0; rb_define_module(\"Helper\"); }\n")
  check(CextRecord.record(**options.merge(sources: [a,b]))["definitions"].first["path"] == "Helper", "a page-sized frame's stack probe")

  # An extension's names are its own, as those of a .so are: all but Init get its name in front, in one object, or in
  # several where the linker joins none.
  File.write(b, '#include "ruby.h"' + "\nint counted; __attribute__((weak)) int helped(void) { return 1; } int main(void) { return helped(); }\n" \
                "void rb_own_name(void) { } void helper(char *buf) { buf[0] = 0; counted++; rb_define_module(\"Helper\"); }\n")
  CextRecord.record(**options.merge(sources: [a,b]))
  own = %w[Init_sample sample_own_counted sample_own_helped sample_own_helper sample_own_main sample_own_rb_own_name]
  check(CextRecord.defined_symbols([archive]).sort == own, "names of an archive: #{CextRecord.defined_symbols([archive])}")
  parts = [a, b].map { |source| source.sub(/c\z/, "o") }
  [a, b].zip(parts) { |source, part| CextRecord.command(*Shellwords.split(ENV.fetch("CC", "cc")), "-I#{ROOT}/include", "-DSP_CEXT_RECORDER", "-c", source, "-o", part) }
  begin
    stderr, $stderr = $stderr, StringIO.new
    apart = CextRecord.own_objects(["false"], parts, [], "sample", "Init_sample", File.join(dir, "joined.o"))
    said = $stderr.string
  ensure
    $stderr = stderr
  end
  check(apart.size == 2 && said.include?("sample: units that no other one calls are left out"), "objects a linker does not join: #{said}")
  check(CextRecord.defined_symbols(apart).sort == own, "names of separate objects")

  # A symbol table is written in the target's words: 32 or 64 bits, either end first, ELF, COFF or Mach-O.
  File.write(a, "int far_call(int); int near_name(int n) { return far_call(n) + 1; } int other(int n) { return near_name(n); }\n")
  %w[i686-linux-gnu x86_64-linux-gnu powerpc-linux-gnu s390x-linux-gnu x86_64-w64-mingw32 arm64-apple-macos].each do |target|
    object = File.join(dir, "target.o"); renamed = File.join(dir, "renamed.o")
    next unless system("clang", "-target", target, "-c", a, "-o", object, err: File::NULL)
    CextRecord.rename_symbols(object, renamed, {"far_call" => "far_call_of_another_name", "near_name" => "n"})
    listed = %w[nm llvm-nm].map { |tool| Open3.capture2(tool, "-P", renamed, err: File::NULL)[0].lines.map { |line| line.split.first.delete_prefix("_") }.sort rescue [] }
    listed = listed.find { |names| !names.empty? } or next
    check((%w[far_call_of_another_name n other] - listed).empty? && (listed & %w[far_call near_name]).empty?, "names of #{target}: #{listed}")
  end

  # The archive is optimized, and an optimizer names libc helpers the source does not: clang's bcmp for a memcmp tested against zero.
  File.write(a, '#include "ruby.h"' + "\n#include <string.h>\nextern int same(const char *, const char *, size_t); void Init_sample(void) { if (same(\"ab\", \"ab\", 2)) rb_define_module(\"Helper\"); }\n")
  File.write(b, "#include <string.h>\nint same(const char *x, const char *y, size_t n) { return memcmp(x, y, n) == 0; }\n")
  [ENV.fetch("CC", "cc"), *%w[gcc clang].select { |cc| system("command -v #{cc} >/dev/null 2>&1") }].uniq.each do |cc|
    check(CextRecord.record(**options.merge(sources: [a,b], cc: cc))["definitions"].first["path"] == "Helper", "an optimizer's libc substitute (#{cc})")
  end

  # A name only another platform's libc has is an import when a library given with `libs:` supplies it.
  unless RUBY_PLATFORM.include?("darwin")
    compat = File.join(dir, "compat.c")
    File.write(compat, "#include <string.h>\nvoid memset_pattern4(void *to, const void *from, size_t n) { for (size_t i = 0; i < n; i++) ((char *)to)[i] = ((const char *)from)[i & 3]; }\n")
    library = File.join(dir, "libcompat.a")
    check(system(*Shellwords.split(ENV.fetch("CC", "cc")), "-c", compat, "-o", File.join(dir, "compat.o")) && system("ar", "rcs", library, File.join(dir, "compat.o")), "building a compatibility library")
    File.write(a, '#include "ruby.h"' + "\nvoid memset_pattern4(void *, const void *, size_t); static VALUE fill(VALUE self) { char b[8]; memset_pattern4(b, \"abcd\", 8); return rb_str_new(b, 8); } void Init_sample(void) { rb_define_method(rb_cString, \"fill\", fill, 0); }\n")
    check(CextRecord.record(**options.merge(sources: [a], libs: [library]))["definitions"].any? { |d| d["name"] == "fill" }, "a compatibility library's helper")

    # Init may ask a library which version it is (puma's Init calls OpenSSL_version) and start it, not run its other functions.
    File.write(compat, "const char *compat_version(int w) { (void)w; return \"1.2\"; }\nvoid compat_start(void) { }\nint compatInitTables(void) { return 7; }\n")
    check(system(*Shellwords.split(ENV.fetch("CC", "cc")), "-c", compat, "-o", File.join(dir, "compat.o")) && system("ar", "rcs", library, File.join(dir, "compat.o")), "building a versioned library")
    File.write(a, '#include "ruby.h"' + "\nconst char *compat_version(int); int compatInitTables(void); void Init_sample(void) { if (compatInitTables() == 7) rb_define_const(rb_define_module(\"Compat\"), \"VERSION\", rb_str_new2(compat_version(0))); }\n")
    check(CextRecord.record(**options.merge(sources: [a], libs: [library]))["definitions"].any? { |d| d["name"] == "VERSION" }, "a library's version in Init")
    File.write(a, '#include "ruby.h"' + "\nvoid compat_start(void); void Init_sample(void) { compat_start(); rb_define_module(\"Compat\"); }\n")
    begin
      CextRecord.record(**options.merge(sources: [a], libs: [library]))
      raise "a library call in Init accepted"
    rescue CextRecord::Refusal => e
      check(e.message.include?("compat_start"), "a library call in Init: wrong diagnostic #{e.message}")
    end

    # What Init asks of the clock and the machine leaves no value of the build in the declarations (unicorn, raindrops),
    # and a String it fills through its pointer none either.
    File.write(a, <<~C)
      #include "ruby.h"
      #include <stdio.h>
      static VALUE date;
      void Init_sample(void) {
          VALUE m = rb_define_module("Answers");
          time_t now;
          struct tm tm;
          rb_define_const(m, "BEFORE", INT2FIX(7));
          date = rb_str_new(NULL, 19);
          rb_define_const(m, "SIZE", INT2FIX((int)RSTRING_LEN(date)));
          now = time(&now);
          gmtime_r(&now, &tm);
          snprintf(RSTRING_PTR(date), 20, "%04d-%02d-%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
          rb_define_const(m, "DATE", date);
          rb_define_const(m, "PAGE", LONG2NUM(sysconf(_SC_PAGESIZE)));
          rb_define_const(m, "SAME", m);
      }
    C
    values = CextRecord.record(**options.merge(sources: [a], libs: ["m"]))["definitions"].select { |d| d["kind"] == "constant" }.to_h { |d| [d["name"], d["value"]] }
    check(values == {"BEFORE" => {"type" => "integer", "value" => 7}, "SIZE" => {"type" => "integer", "value" => 19}, "DATE" => {"type" => "object"},
                     "PAGE" => {"type" => "object"}, "SAME" => {"type" => "reference", "value" => "Answers"}}, "answers of the machine in Init: #{values}")
  end

  # The two compiles of a source may name different functions of a library: gcc makes a sincos of a sin and a cos where it
  # sees one number, which an inline accessor can hide or show. The recipe's libraries answer for both.
  head = '#include "ruby.h"' + "\n#include <math.h>\n"
  tail = " void Init_sample(void) { rb_define_method(rb_cInteger, \"both\", both, 0); }\n"
  { "one double" => "static VALUE both(VALUE x) { double d = NUM2DBL(x); return rb_ary_new_from_args(2, DBL2NUM(sin(d)), DBL2NUM(cos(d))); }",
    "two conversions" => "static VALUE both(VALUE x) { if (!FLONUM_P(x)) return Qnil; double r = sin(NUM2DBL(x)); return DBL2NUM(r + cos(NUM2DBL(x))); }" }.each do |form, source|
    File.write(a, head + source + tail)
    check(CextRecord.record(**options.merge(sources: [a], libs: ["m"]))["definitions"].any? { |d| d["name"] == "both" }, "sin and cos of #{form}")
  end

  # A seed that Init takes for a hash of the C.
  File.write(a, '#include "ruby.h"' + "\n#include <pthread.h>\nstatic uint64_t seed; static pthread_mutex_t lock;\n" \
                "void Init_sample(void) { pthread_mutex_init(&lock, NULL); seed = NUM2ULL(rb_funcall(rb_cRandom, rb_intern(\"new_seed\"), 0)); rb_define_module(\"Seeded\"); }\n")
  seeded = CextRecord.record(**options.merge(sources: [a]))
  check(seeded["definitions"].map { |d| d["path"] } == ["Seeded"] && seeded["class_values"] == ["Random"], "a seed taken in Init")

  # What Init requires first is there before it runs; what it requires last may replace a method the C defined.
  File.write(a, '#include "ruby.h"' + "\nvoid Init_sample(void) { rb_require(\"sample/base\"); rb_define_module(\"Sample\"); rb_require(\"sample/more\"); }\n")
  lines = CextRecord.render(CextRecord.record(**options.merge(sources: [a]))).lines(chomp: true)
  at = ['require "sample/base"', '__cext_extension("sample", "Init_sample", 1', '__cext_module("Sample")', 'require "sample/more"'].map { |line| lines.index { |have| have.start_with?(line) } }
  check(at.all? && at == at.sort, "the order of required files")

  # An assembly source is built and linked, not scanned; one that calls Ruby's C API is refused.
  asm = File.join(dir, "machine.S")
  prologue = "#if defined(__APPLE__)\n#define SYMBOL(name) _##name\n#else\n#define SYMBOL(name) name\n#endif\n"
  File.write(a, '#include "ruby.h"' + "\nextern int machine_word; void Init_sample(void) { if (machine_word == 7) rb_define_module(\"Machine\"); }\n")
  File.write(asm, prologue + "\t.data\n\t.globl SYMBOL(machine_word)\nSYMBOL(machine_word):\n\t.long 7\n")
  check(CextRecord.record(**options.merge(sources: [a,asm]))["definitions"].first["path"] == "Machine", "an assembly source's data")
  File.write(asm, prologue + "\t.data\n\t.globl SYMBOL(machine_word)\nSYMBOL(machine_word):\n\t.long 7\n\t.quad SYMBOL(rb_str_new)\n")
  begin
    CextRecord.record(**options.merge(sources: [a,asm]))
    raise "assembly calling Ruby's C API accepted"
  rescue CextRecord::Refusal => e
    check(e.message.include?("rb_str_new") && e.message.include?("assembly"), "assembly calling Ruby's C API")
  end

  # A weak import that nothing defines (zstd's trace hooks) is address 0 in the program, and in the recorder.
  File.write(a, '#include "ruby.h"' + "\n__attribute__((weak)) void hook(void); static VALUE hooked(VALUE self) { if (hook) hook(); return hook ? Qtrue : Qfalse; } void Init_sample(void) { if (hook) hook(); rb_define_method(rb_cString, \"hooked\", hooked, 0); }\n")
  check(CextRecord.record(**options.merge(sources: [a], libs: []))["definitions"].any? { |d| d["name"] == "hooked" }, "an undefined weak import")

  # C++: its runtime works while Init runs, but for what reads the world; the library an extension links with stays out.
  wide = File.join(dir, "wide.cc")
  libs = CextRecord.link_libs([wide], [])
  cxx = ->(source, more = []) { File.write(wide, "#include <ruby.h>\n" + source); CextRecord.record(**options.merge(sources: [a, wide], libs: more + libs)) }
  refused = lambda do |what, message, source, more = []|
    cxx.call(source, more)
    raise "#{what} accepted"
  rescue CextRecord::Refusal => e
    check(e.message.include?(message), "#{what}: #{e.message}")
  end
  File.write(a, "int plain_c(void) { return 1; }\n")
  init = "extern \"C\" void Init_sample() "
  made = cxx.call("#include <string>\n#include <vector>\n#include <stdexcept>\nstatic std::vector<std::string> names = {\"Wide\", std::string(40, 'x')};\n" +
                  init + "{ try { throw std::runtime_error(names.at(0)); } catch (const std::exception &e) { rb_define_module(e.what()); } }\n")
  check(made["definitions"].first["path"] == "Wide", "an Init in C++")
  refused.call("a random source in Init", "random_device", "#include <random>\n" + init + "{ std::random_device r; if (r()) rb_define_module(\"Odd\"); }\n")
  refused.call("a file in Init", "native library calls", "#include <fstream>\n" + init + "{ std::ifstream f(\"/etc/hostname\"); if (f.good()) rb_define_module(\"Named\"); }\n")
  library = File.join(dir, "libdeep.a")
  File.write(File.join(dir, "deep.cc"), "namespace deep { int level = 3; int twice(int n) { return 2 * n; } }\n")
  driver = CextRecord.cxx_compiler(Shellwords.split(ENV.fetch("CC", "cc")))
  check(system(*driver, "-c", File.join(dir, "deep.cc"), "-o", File.join(dir, "deep.o")) && system("ar", "rcs", library, File.join(dir, "deep.o")), "building a C++ library")
  twice = "namespace deep { extern int level; int twice(int); } static VALUE doubled(VALUE self, VALUE n) { return INT2NUM(deep::twice(NUM2INT(n))); }\n"
  define = "rb_define_method(rb_cObject, \"doubled\", doubled, 1);"
  check(cxx.call(twice + init + "{ #{define} }\n", [library])["definitions"].any? { |d| d["name"] == "doubled" }, "a C++ library's function in a method")
  refused.call("a C++ library's function in Init", "twice", twice + init + "{ if (deep::twice(2) == 4) #{define} }\n", [library])
  refused.call("a C++ library's data", "native data", twice + init + "{ if (deep::level == 3) #{define} }\n", [library])
  read = CextRecord.scan(CextRecord.plain_strings("int n = 1'000; char c = 'a'; const char *s = R\"x(\"quoted\" rb_intern(\"not\"))x\"; rb_intern(\"after\"); rb_intern(R\"(raw)\");"))
  check(read[0] == %w[after raw], "C++'s numbers and raw strings: #{read[0]}")
  check(%w[_ZN4deep5levelE _ZTV4Base _ZTIN1a1bE _ZGVZ1fvE1x].all? { |name| CextRecord.mangled_data?(name) } &&
        %w[_ZN4deep5twiceEi _Z1fv _ZNSt6vectorIiSaIiEE4dataEv _ZTh8_N1A1fEv].all? { |name| CextRecord.mangled_function?(name) }, "mangled names of data")

  # A macro-produced literal survives preprocessing; comments do not create IDs.
  text = "# 1 \"fixture.c\"\nrb_intern(\"str\" \"ip\"); rb_funcall(v, id, 1, (a,b));"
  check(CextRecord.scan(text).first(2) == [["strip"], [1]], "nested argument tokenization")
  puts "cext-recorder-test: pass"
end
