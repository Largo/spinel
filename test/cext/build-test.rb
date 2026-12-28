require 'tmpdir'
require 'fileutils'
require_relative '../../tools/cext-build'
require 'rbconfig'
# A compiler on Windows ends its -M continuations in backslash-CRLF: the
# fingerprint still reads every header the source includes (not a file "\r").
Dir.mktmpdir('spinel-cext-crlf-') do |root|
  source = File.join(root, 'sample.c')
  header = File.join(root, 'answer.h')
  File.write(source, "#include \"answer.h\"\n")
  File.write(header, "#define ANSWER 7\n")
  compiler = File.join(root, 'cc.rb')
  File.write(compiler, <<~'RUBY')
    if ARGV.include?('--version') then puts 'crlf-cc 1'
    else File.binwrite(ARGV[ARGV.index('-MF') + 1], "spinel_cext: #{ARGV.last} \\\r\n #{File.join(File.dirname(ARGV.last), 'answer.h')}\r\n")
    end
  RUBY
  cc = Shellwords.join([RbConfig.ruby, compiler])
  recipe = {'name' => 'sample', 'init' => 'Init_sample', 'sources' => [source], 'cflags' => [], 'libs' => [], 'require' => 'sample', 'init_imports' => []}
  first = CextBuild.fingerprint(recipe, cc)
  File.write(header, "#define ANSWER 9\n")
  raise 'a header after a backslash-CRLF continuation was not fingerprinted' if CextBuild.fingerprint(recipe, cc) == first
end
Dir.mktmpdir('spinel-cext-build-') do |root|
  File.write(File.join(root, 'spin.toml'), <<~TOML)
    [package]
    name = "build-test"
    [cext.sample]
    init = "Init_sample"
    sources = ["sample.c"]
    require = "sample"
  TOML
  header = File.join(root, 'answer.h')
  File.write(header, "#define ANSWER 7\n")
  source = File.join(root, 'sample.c')
  File.write(source, <<~C)
    #include <ruby.h>
    #include "answer.h"
    static VALUE answer(VALUE self) { (void)self; return INT2FIX(ANSWER); }
    void Init_sample(void) {
      VALUE m = rb_define_module("BuildSample");
      rb_define_singleton_method(m, "answer", answer, 0);
    }
  C
  recipe = CextBuild.recipes(root).fetch(0)
  cache = File.join(root, 'cache')
  first = CextBuild.build(recipe, cache: cache)
  timestamp = File.mtime(first.fetch('archive'))
  second = CextBuild.build(recipe, cache: cache)
  raise 'cache hit rebuilt the extension' unless first == second && File.mtime(second.fetch('archive')) == timestamp
  flagged = CextBuild.build(recipe, cache: cache, cc: ENV.fetch('CC', 'cc') + ' -DCExtBuildFlag=1')
  raise 'compiler command flags did not invalidate cache' if flagged == first
  File.write(header, "#define ANSWER 9\n")
  changed = CextBuild.build(recipe, cache: cache)
  raise 'included header did not invalidate cache' if changed == first
  # a bundled package's declarations name the libraries, and the import no
  # library defines (Darwin's linker is told of it; link_flags of the manifest)
  bundled = File.join(root, 'bundled')
  libs = ['-lz', File.join(root, 'libvendored.a'), '-Wl,-U,_gone_import']
  CextBuild.bundle(bundled, File.join(bundled, 'out'), [changed.merge('libs' => libs, 'recipe' => recipe)])
  link = File.read(File.join(bundled, 'sample.rb')).lines.last
  raise "the link line of a bundle: #{link}" unless link == "__cext_link(\"out/sample.a\", \"z;-Wl,-U,_gone_import\")\n"
  mt = File.join(changed.fetch('directory'), 'extension_mt.a')
  File.delete(mt)
  CextBuild.build(recipe, cache: cache)
  raise 'missing threaded archive was reused' unless File.file?(mt)
  File.write(source, <<~C)
    #include <ruby.h>
    #include <unistd.h>
    static VALUE pid_value(VALUE self) { (void)self;return LL2NUM(getpid()); }
    void Init_sample(void) {
      VALUE m=rb_define_module("BuildSample");
      rb_define_singleton_method(m,"pid",pid_value,0);
    }
  C
  native = CextBuild.build(recipe, cache: cache)
  raise 'runtime native import was not retained' unless File.file?(native.fetch('archive'))
  File.write(source, File.read(source).sub('VALUE m=rb_define_module', '(void)getpid(); VALUE m=rb_define_module'))
  begin
    CextBuild.build(recipe, cache: cache)
    raise 'native library call during Init was accepted'
  rescue CextBuild::Refusal => error
    raise unless error.message.include?('getpid') && error.message.include?('not allowed during Init')
  end
  File.write(source, <<~C)
    #define _POSIX_C_SOURCE 200809L
    #include <ruby.h>
    #include <string.h>
    #include <errno.h>
    static VALUE error_text(VALUE self) {
      (void)self; char buffer[256];
      (void)strerror_r(EINVAL, buffer, sizeof(buffer));
      return rb_str_new_cstr(buffer);
    }
    void Init_sample(void) {
      VALUE m = rb_define_module("BuildSample");
      rb_define_singleton_method(m, "error_text", error_text, 0);
    }
  C
  CextBuild.build(recipe, cache: cache)
  library_source=File.join(root,'library.c')
  library_object=File.join(root,'library.o')
  library_archive=File.join(root,'library.a')
  File.write(library_source,'int native_setup(void){return 7;} int native_runtime(void){return 9;}')
  CextRecord.command('cc','-c',library_source,'-o',library_object)
  CextRecord.command('ar','rcs',library_archive,library_object)
  File.write(source, <<~C)
    #include <ruby.h>
    extern int native_setup(void), native_runtime(void);
    static VALUE runtime(VALUE self) { (void)self;return INT2FIX(native_runtime()); }
    void Init_sample(void) {
      VALUE m=rb_define_module("BuildSample");
      rb_define_const(m,"SETUP",INT2FIX(native_setup()));
      rb_define_singleton_method(m,"runtime",runtime,0);
    }
  C
  initializer_recipe=recipe.merge('libs'=>[library_archive],'init_imports'=>['native_setup'])
  initialized=CextBuild.build(initializer_recipe,cache:cache)
  manifest=JSON.parse(File.read(File.join(initialized.fetch('directory'),'manifest.json')))
  setup=manifest.fetch('definitions').find { |definition| definition['kind']=='constant' }
  raise 'native initializer was replaced' unless setup.fetch('value').fetch('value')==7
  begin
    CextBuild.build(initializer_recipe.merge('init_imports'=>[]),cache:cache)
    raise 'undeclared native initializer accepted'
  rescue CextBuild::Refusal => error
    raise unless error.message.include?('native_setup') && error.message.include?('not allowed during Init')
  end
  File.write(source, <<~C)
    #include <ruby.h>
    void Init_sample(void) {
      VALUE m = rb_define_module("BuildSample");
    #ifdef SP_THREADS
      rb_define_const(m, "THREADED", Qtrue);
    #else
      rb_define_const(m, "THREADED", Qfalse);
    #endif
    }
  C
  begin
    CextBuild.build(recipe, cache: cache)
    raise 'different Init declarations were accepted'
  rescue CextBuild::Refusal => error
    raise unless error.message.include?('declarations differ')
  end
end
# `require "sample"` finds the package's sample.rb ahead of its extension of
# that name, `require "sample.so"` the extension; a source with a main of its
# own, a tool of the package's build, is none of the program's.
Dir.mktmpdir('spinel-cext-feature-') do |root|
  lib = File.join(root, 'lib')
  FileUtils.mkdir_p(lib)
  File.write(File.join(root, 'sample.c'), "#include <ruby.h>\nstatic VALUE answer(VALUE self) { (void)self; return INT2FIX(41); }\n" \
                                          "void Init_sample(void) { rb_define_singleton_method(rb_define_module(\"Sample\"), \"answer\", answer, 0); }\n")
  File.write(File.join(root, 'tool.c'), "#include <stdio.h>\nint main(void) { puts(\"tool\"); return 0; }\n")
  File.write(File.join(root, 'spin.toml'), "[package]\nname = \"feature-test\"\n[cext.sample]\ninit = \"Init_sample\"\nsources = [\"sample.c\", \"tool.c\"]\nrequire = \"sample\"\n")
  File.write(File.join(lib, 'sample.rb'), "require \"sample.so\"\nmodule Sample\n  def self.next = answer + 1\nend\n")
  built = CextBuild.build(CextBuild.recipes(root).fetch(0), cache: File.join(root, 'cache'))
  {"require \"sample\"\np Sample.answer, Sample.next\n" => "41\n42\n", "require \"sample.so\"\np Sample.answer\n" => "41\n"}.each do |code, want|
    program = File.join(root, 'program.rb')
    File.write(program, code)
    CextRecord.command(File.join(CextRecord::ROOT, 'bin/spinel'), program, '-I', built.fetch('include'), '-I', lib, '--link', built.fetch('archive'), '-o', File.join(root, 'program'))
    got = CextRecord.command(File.join(root, 'program'))
    raise "#{code}: #{got}" unless got == want
  end
end
# An assembly source that no preprocessor reads (.s) has no headers to fingerprint.
Dir.mktmpdir('spinel-cext-assembly-') do |root|
  sources = %w[sample.c word.s].map { |file| File.join(root, file) }
  File.write(sources[0], "int sample;\n")
  recipe = {'name' => 'sample', 'init' => 'Init_sample', 'sources' => sources, 'cflags' => [], 'libs' => [], 'require' => 'sample', 'init_imports' => []}
  keys = %w[7 8].map { |word| File.write(sources[1], "\t.data\n\t.long #{word}\n"); CextBuild.fingerprint(recipe, ENV.fetch('CC', 'cc')) }
  raise 'an assembly source was not fingerprinted' if keys.uniq.size == 1
end
# Two extensions in one program, each with functions, data and a static library of the same names, and with a unit that
# only registers itself: each has its own of all, as each .so has with CRuby.
Dir.mktmpdir('spinel-cext-pair-') do |root|
  manifest = +"[package]\nname = \"pair-test\"\n"
  {'one' => 3, 'two' => 5}.each do |name, factor|
    dir = File.join(root, name)
    FileUtils.mkdir_p(dir)
    File.write(File.join(dir, 'main.c'), <<~C)
      #include <ruby.h>
      extern int units, factor(void), vendored(int);
      struct state { char padding[FACTOR * 8]; int value; } shared_state = { "", FACTOR };
      static VALUE scaled(VALUE self, VALUE n) { (void)self; return INT2NUM(vendored(NUM2INT(n)) * factor() + shared_state.value); }
      static VALUE registered(VALUE self) { (void)self; return INT2NUM(units); }
      void Init_#{name}(void) {
        VALUE m = rb_define_module("#{name.capitalize}");
        rb_define_const(m, "UNITS", INT2NUM(units));
        rb_define_singleton_method(m, "scaled", scaled, 1);
        rb_define_singleton_method(m, "registered", registered, 0);
      }
    C
    File.write(File.join(dir, 'helper.c'), "int units;\nint factor(void) { return FACTOR; }\n")
    File.write(File.join(dir, 'unit.c'), "extern int units;\n__attribute__((constructor)) static void add(void) { units += FACTOR; }\n")
    File.write(File.join(dir, 'vendored.c'), "int vendored_offset = #{factor} * 100;\nint vendored(int n) { return n + vendored_offset; }\n")
    CextRecord.command(*Shellwords.split(ENV.fetch('CC', 'cc')), '-c', File.join(dir, 'vendored.c'), '-o', File.join(dir, 'vendored.o'))
    CextRecord.command('ar', 'rcs', File.join(dir, 'libvendored.a'), File.join(dir, 'vendored.o'))
    manifest << "[cext.#{name}]\ninit = \"Init_#{name}\"\nsources = #{%w[main helper unit].map { |file| "#{name}/#{file}.c" }}\ncflags = [\"-DFACTOR=#{factor}\"]\nlibs = [\"#{name}/libvendored.a\"]\n"
  end
  File.write(File.join(root, 'spin.toml'), manifest)
  built = CextBuild.recipes(root).map { |recipe| CextBuild.build(recipe, cache: File.join(root, 'cache')) }
  program = File.join(root, 'program')
  File.write(program + '.rb', "require 'one'\nrequire 'two'\np One.scaled(1), Two.scaled(1), One::UNITS, Two::UNITS, One.registered, Two.registered\n")
  [built, built.reverse].each do |order|
    inputs = order.flat_map { |one| ['-I', one.fetch('include'), '--link', one.fetch('archive'), *one.fetch('libs').flat_map { |lib| ['--link', lib] }] }
    CextRecord.command(File.join(CextRecord::ROOT, 'bin/spinel'), program + '.rb', *inputs, '-o', program)
    got = CextRecord.command(program)
    raise "two extensions in one program: #{got}" unless got == "906\n2510\n3\n5\n3\n5\n"
  end
  # (one initializer cannot be told from the other: refused)
  same = built.map { |one| File.read(Dir[File.join(one.fetch('include'), '*.rb')].first).sub(/Init_\w+/, 'Init_same') }
  File.write(program + '.rb', same.join)
  _out, error, status = Open3.capture3(File.join(CextRecord::ROOT, 'bin/spinel'), '-c', program + '.rb', '-o', program + '.c')
  raise "one initializer twice: #{error}" if status.success? || !error.include?('two C extensions of one name or with one')
end
puts 'C extension builder: variants, cache, dependencies and Init refusal passed'
