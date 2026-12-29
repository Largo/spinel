require 'fileutils'
require 'tmpdir'
require 'open3'
require 'rbconfig'
require 'shellwords'
require_relative '../../tools/cext-record'
ROOT = File.expand_path('../..', __dir__)
# backtrace(3) is libexecinfo's on the BSDs
PLATFORM_LIBS = RbConfig::CONFIG['host_os'].match?(/freebsd|netbsd|openbsd/) ? ['-lexecinfo'] : []
def command(*args, env: {}, chdir: ROOT)
  out, err, status = Open3.capture3(env, *args, chdir: chdir)
  raise "#{args.join(' ')}\n#{out}#{err}" unless status.success?
  out
end
# (a program whose types did not settle is compiled with a warning)
def compile(*args)
  out, err, status = Open3.capture3(File.join(ROOT, 'bin/spinel'), *args, chdir: ROOT)
  raise "spinel #{args.join(' ')}\n#{out}#{err}" if !status.success? || err.include?('did not converge')
end
Dir.mktmpdir('spinel-cext-compiler-') do |tmp|
  CextRecord.record(name: 'sample', init: 'Init_sample',
    sources: [File.join(ROOT, 'test/cext/compiler/sample.c')],
    output: File.join(tmp, 'sample.json'), declarations: File.join(tmp, 'sample.rb'),
    object_archive: File.join(tmp, 'sample.a'))
  FileUtils.cp(File.join(ROOT, 'test/cext/compiler/program.rb'), File.join(tmp, 'program.rb'))
  exe = File.join(tmp, 'program')
  command(File.join(ROOT, 'bin/spinel'), File.join(tmp, 'program.rb'), '--link', File.join(tmp, 'sample.a'), '-o', exe)
  c_file = File.join(tmp, 'program.c')
  command(File.join(ROOT, 'bin/spinel'), '-c', '--no-line-map', File.join(tmp, 'program.rb'), '-o', c_file)
  c_text = File.read(c_file)
  raise 'an unrelated Array lost its typed representation' unless c_text.match?(/sp_IntArray\s*\*\s*(?:const\s+)?lv_untouched/)
  raise 'a fresh map widened its unrelated source' unless c_text.match?(/sp_IntArray\s*\*\s*(?:const\s+)?lv_source/ )
  build_recipe = command(File.join(ROOT, 'bin/spinel'), File.join(tmp, 'program.rb'), '--print-build', '--link', File.join(tmp, 'sample.a'), '-o', exe)
  raise 'print-build omitted the extension headers' unless build_recipe.lines.any? { |line| line.start_with?('include ') && File.expand_path(line.delete_prefix('include ').strip) == File.join(ROOT, 'include') }
  refusal_source = File.join(tmp, 'runtime-refusal.rb')
  File.write(refusal_source, "class CextRubyOwner; class Failure < StandardError; end; end; require_relative 'sample'; CextBox.new; Thread.new { 1 }.join\n")
  scratch = File.join(tmp, 'driver-tmp'); FileUtils.mkdir_p(scratch)
  sdk = File.join(tmp, 'wasi-sdk'); FileUtils.mkdir_p(File.join(sdk, 'bin'))
  File.write(File.join(sdk, 'bin', 'clang'), '')
  out, err, status = Open3.capture3({'TMPDIR' => scratch, 'WASI_SDK' => sdk}, File.join(ROOT, 'bin/spinel'), refusal_source, '--target=wasm32-wasi', '-o', exe + '-refused')
  raise "missing runtime refusal: #{out}#{err}" if status.success? || !err.include?('native exception runtime')
  raise 'runtime refusal leaked generated C' unless Dir[File.join(scratch, 'spinel_out_*')].empty?
  missing_reference = File.join(tmp, 'missing-reference.rb')
  File.write(missing_reference, "require_relative 'sample'; CextBox.new\n")
  out, err, status = Open3.capture3(File.join(ROOT, 'bin/spinel'), '-c', missing_reference, '-o', File.join(tmp, 'missing-reference.c'))
  raise "missing external class reference accepted: #{out}#{err}" if status.success? || !err.include?('C extension class was not registered')
  # A fresh Array a builtin call makes, handed to C, is held in a slot pinned
  # to the general Array; the typed Array assigned to it must not read as a
  # change of that slot every round
  producer = File.join(tmp, 'producer.rb')
  File.write(producer, "class CextRubyOwner; class Failure < StandardError; end; end\nrequire_relative 'sample'\n" \
                       "def nums(s)\n  w = [s.to_i, 2]\n  w + Array.new(2, 0)\nend\n" \
                       "box = CextBox.new\nbox.store(nums('1'))\np box.get\n")
  out, err, status = Open3.capture3(File.join(ROOT, 'bin/spinel'), producer, '--link', File.join(tmp, 'sample.a'), '-o', exe + '-producer')
  raise "array producer: #{out}#{err}" unless status.success?
  raise "array producer: the fixpoint ran to its cap\n#{err}" if err.include?('did not converge')
  raise 'array producer: wrong value' unless command(exe + '-producer') == "[1, 2, 0, 0]\n"
  actual = command(exe)
  ['SPINEL_GC_STRESS', 'SPINEL_GC_MINOR', 'SPINEL_GC_SLAB'].each do |mode|
    value = mode == 'SPINEL_GC_SLAB' ? '0' : '1'
    stressed = command(exe, env: {mode => value, 'SPINEL_GC_VERIFY_GEN' => '1'})
    raise "#{mode} changed the output" unless stressed == actual
  end
  {
    '__cext_extension("bad", "Init_bad", 2)' => 'manifest version',
    '__cext_extension("bad", "Init_bad", 1); __cext_class("Bad", "Object"); __cext_method("Bad", "m", "instance", "public", 16, 0)' => 'arity',
    '__cext_extension("bad", "Init_bad", 1); __cext_allocator("Missing", 0)' => 'manifest class',
    '__cext_extension("bad", "Init_bad", 1); __cext_unknown(0)' => 'unknown C extension declaration',
    '__cext_extension("bad", "Init_bad", 1); __cext_class("Bad", "Object"); __cext_constant("Bad", "Foo::BAR", "nil", nil, nil, nil)' => 'constant key must be a single name'
  }.each_with_index do |(source, reason), i|
    file = File.join(tmp, "refusal#{i}.rb")
    File.write(file, source)
    out, err, status = Open3.capture3(File.join(ROOT, 'bin/spinel'), '-c', file, '-o', File.join(tmp, "refusal#{i}.c"))
    raise "missing refusal #{reason}: #{out}#{err}" if status.success? || !err.include?(reason)
  end
  cc = Shellwords.split(ENV.fetch('CC', RbConfig::CONFIG['CC']))
  checked_bridge = File.join(tmp, 'checked-bridge.o')
  command(*cc, '-O2', '-DSP_CEXT', '-Dcalloc=counted_calloc', "-I#{ROOT}/lib", "-I#{ROOT}/include", '-c', File.join(ROOT, 'lib/sp_cext_bridge.c'), '-o', checked_bridge)
  bridge_source = File.join(tmp, 'bridge-check.c')
  FileUtils.cp(File.join(ROOT, 'test/cext/compiler/bridge-check.c'), bridge_source)
  bridge_exe = File.join(tmp, 'bridge-check')
  command(*cc, '-O2', "-I#{ROOT}/lib", "-I#{ROOT}/include", bridge_source, checked_bridge, File.join(tmp, 'sample.a'), File.join(ROOT, 'lib/libspinel_cext_rt.a'), *PLATFORM_LIBS, '-lm', '-o', bridge_exe)
  command(bridge_exe)
  command(bridge_exe, env: {'SPINEL_GC_STRESS' => '1'})
  native = File.join(tmp, 'cruby')
  FileUtils.mkdir_p(native)
  FileUtils.cp(File.join(ROOT, 'test/cext/compiler/sample.c'), File.join(native, 'sample.c'))
  FileUtils.cp(File.join(ROOT, 'test/cext/compiler/program.rb'), File.join(native, 'program.rb'))
  command(RbConfig.ruby, '-rmkmf', '-e', 'create_makefile("sample")', chdir: native)
  command('make', "CC=#{ENV.fetch('CC', RbConfig::CONFIG['CC'])}", env: CextRecord::MAKE_ENV, chdir: native)
  expected = command(RbConfig.ruby, '-EUTF-8', File.join(native, 'program.rb'))
  raise "CRuby differs\nexpected:\n#{expected}\nactual:\n#{actual}" unless actual == expected
end
# An extension and its program, compiled plain, with shared Strings and under GC
# stress, each printing what CRuby prints with the same C built by mkmf.
def cruby_oracle(name, assembly: [], cc: nil, options: [], program: name, libs: nil)
  Dir.mktmpdir("spinel-cext-#{name}-") do |tmp|
    source = File.join(ROOT, "test/cext/compiler/#{name}.c")
    source += 'c' unless File.file?(source)
    cxx = CextRecord.cxx?(source)
    recorded = File.join(ROOT, "test/cext/compiler/#{program}.rb.expected")
    program = File.join(ROOT, "test/cext/compiler/#{program}.rb")
    archive = File.join(tmp, "#{name}.a")
    machine = assembly.map { |file| File.join(ROOT, "test/cext/compiler", file) }
    CextRecord.record(name: name, init: "Init_#{name}", sources: [source, *machine],
      output: File.join(tmp, "#{name}.json"), declarations: File.join(tmp, "#{name}.rb"),
      object_archive: archive, libs: libs || (CextRecord.link_libs([source], []) if cxx))
    FileUtils.cp(program, File.join(tmp, 'program.rb'))
    exe = File.join(tmp, 'program')
    libs = cxx ? CextRecord.link_libs([source], []).flat_map { |lib| ['--link', lib] } : []
    compile(File.join(tmp, 'program.rb'), '--link', archive, *libs, *("--cc=#{cc}" if cc), *options, '-o', exe)
    actual = command(exe)
    [{'SPINEL_GC_STRESS' => '1', 'SPINEL_GC_VERIFY_GEN' => '1'}, {'SPINEL_GC_STRESS' => '2'}].each do |env|
      raise "#{env} changed the #{name} output" unless command(exe, env: env) == actual
    end
    native = File.join(tmp, 'cruby')
    FileUtils.mkdir_p(native)
    FileUtils.cp(source, native)
    machine.each { |file| FileUtils.cp(file, native) }
    FileUtils.cp(program, File.join(native, 'program.rb'))
    # Not mkmf's own source list: it takes no .S, so the objects are named as bcrypt's extconf names them.
    objects = ["#{name}.o", *assembly.map { |file| File.basename(file, '.*') + '.o' }]
    # (mkmf links with the C++ driver where it finds the C++ source itself)
    command(RbConfig.ruby, '-rmkmf', '-e', "#{"$objs = #{objects.inspect}; " unless cxx}create_makefile(#{name.dump})", chdir: native)
    command('make', "CC=#{ENV.fetch('CC', RbConfig::CONFIG['CC'])}", env: CextRecord::MAKE_ENV, chdir: native)
    expected = command(RbConfig.ruby, '-EUTF-8', File.join(native, 'program.rb'))
    raise "stale #{name} CRuby expectation" if File.file?(recorded) && File.read(recorded) != expected
    raise "CRuby differs on #{name}\nexpected:\n#{expected}\nactual:\n#{actual}" unless actual == expected
    yield tmp, archive if block_given?
  end
end
cruby_oracle('display')
cruby_oracle('dispatch')
cruby_oracle('object_class')
cruby_oracle('numbers')
cruby_oracle('types')
cruby_oracle('arrays')
# (Base.cast is no method, and its call never runs: the program is about how its types settle)
cruby_oracle('joined_arrays', options: ['--defer-refusals'])
cruby_oracle('catch_throw')
cruby_oracle('block_exits')
cruby_oracle('yielders')
cruby_oracle('receivers')
cruby_oracle('held_values')
cruby_oracle('own_pointers')
cruby_oracle('builtin_classes')
# An Encoding is keyed by its name too, and a debug build does not merge the runtime's literals with the program's
cruby_oracle('builtin_classes', options: ['--debug'])
cruby_oracle('sealed')
cruby_oracle('struct_values')
cruby_oracle('made')
cruby_oracle('object_data')
cruby_oracle('library_values')
cruby_oracle('integer_receivers')
cruby_oracle('integer_packs')
cruby_oracle('tag_objects')
cruby_oracle('builtin_named_consts')
cruby_oracle('text_numbers')
cruby_oracle('computed_consts')
cruby_oracle('read_consts')
cruby_oracle('own_const_get')
cruby_oracle('const_defined')
cruby_oracle('symbol_ids')
cruby_oracle('encoding_indexes')
cruby_oracle('symbol_names')
cruby_oracle('feed')
cruby_oracle('kept_arrays')
cruby_oracle('block_self')
cruby_oracle('formats')
cruby_oracle('hidden_ivars')
cruby_oracle('named_ivars')
cruby_oracle('raise_program_class')
cruby_oracle('conversions')
# A builtin class is keyed by its name's characters, so a program built by the other compiler family than the runtime keeps CLASS_OF(v) == rb_cString
def compiler_family(cc)
  `#{cc} --version 2>&1`.include?('clang') ? :clang : :gcc
end
runtime_cc = ENV.fetch('CC', 'cc')
other_cc = %w[gcc clang].find { |cc| system("command -v #{cc} >/dev/null 2>&1") && compiler_family(cc) != compiler_family(runtime_cc) }
cruby_oracle('conversions', cc: other_cc) if other_cc
cruby_oracle('spread_sends')
cruby_oracle('callback_versions')
cruby_oracle('string_returns')
cruby_oracle('yield_next_result')
cruby_oracle('string_buffers')
cruby_oracle('string_copies')
cruby_oracle('cxx_api')
cruby_oracle('fd_sets')
cruby_oracle('object_flags')
cruby_oracle('names')
cruby_oracle('abstract_base')
cruby_oracle('written')
cruby_oracle('object_queries')
cruby_oracle('text_scan')
cruby_oracle('private_sends')
cruby_oracle('st_hashes')
cruby_oracle('hash_queries')
cruby_oracle('unsigned_longs')
cruby_oracle('assembly_sources', assembly: ['assembly_answer.S'])
cruby_oracle('util_strdup')
cruby_oracle('integer_queries')
cruby_oracle('integer_conversions')
# A to_int of the program's own; one changed in a form the compiler does not follow is refused where a conversion runs
cruby_oracle('integer_conversions', program: 'numeric_to_int') do |tmp, archive|
  ['def forty = 40; alias to_int forty', 'def to_i = 40', 'prepend(Module.new { def to_int = 40 })'].each do |body|
    file = File.join(tmp, 'refused.rb')
    File.write(file, "require_relative 'integer_conversions'\nclass Rational; #{body}; end\np IntConv.long(Complex(3, 0))\n" \
                     "begin; IntConv.long(7r/2); rescue NotImplementedError => e; puts e.message; end\n")
    command(File.join(ROOT, 'bin/spinel'), file, '--link', archive, '-o', File.join(tmp, 'refused'))
    want = "3\nconverting a Rational is supported only where the program's to_int is a def in the class's body\n"
    raise "to_int by #{body}: #{want}" unless command(File.join(tmp, 'refused')) == want
  end
end
# A subclass of Numeric, or an undef of to_int, beside them
cruby_oracle('integer_conversions', program: 'numeric_subclass_to_int')
cruby_oracle('integer_conversions', program: 'numeric_undef_to_int')
cruby_oracle('string_constants')
cruby_oracle('opened_consts')
cruby_oracle('inline_accessors')
cruby_oracle('argument_lifetime')
cruby_oracle('stub_roots')
cruby_oracle('stub_roots', program: 'stub_finalizers')
cruby_oracle('unwinds')
cruby_oracle('sends')
cruby_oracle('copied')
cruby_oracle('copied', program: 'missing_methods')
cruby_oracle('typed_containers')
cruby_oracle('typed_errors')
cruby_oracle('io_api', libs: [])
cruby_oracle('given_allocator')
cruby_oracle('hidden_data')
# An extension's class below IO has no instances: making one raises
cruby_oracle('init_machine', libs: []) do |tmp, archive|
  file = File.join(tmp, 'instances.rb')
  File.write(file, "require_relative 'init_machine'\n[:new, :open, :over].each do |name|\n" \
                   "  InitMachine::Waiter.public_send(name, 1)\nrescue NotImplementedError => e\n  puts e.message\nend\n" \
                   "begin\n  InitMachine::Raw.new\nrescue NotImplementedError => e\n  puts e.message\nend\n")
  command(File.join(ROOT, 'bin/spinel'), file, '--link', archive, '-o', File.join(tmp, 'instances'))
  want = %w[new open for_fd].map { |name| "InitMachine::Waiter.#{name}: a C extension's subclass of IO has no instances yet\n" }.join
  want << "rb_call_super is not supported in a compiled program\n"
  got = command(File.join(tmp, 'instances'))
  raise "instances of an extension's IO: #{got}" unless got == want
end
cruby_oracle('block_values')
cruby_oracle('symbol_blocks')
cruby_oracle('method_objects')
cruby_oracle('method_names')
cruby_oracle('string_cat')
# Methods are bound to C functions by the order of registration: an Init that registers another number of them in the
# program than it did for the recorder raises, and calls no wrong function
Dir.mktmpdir do |tmp|
  source = File.join(tmp, 'shifted.c')
  File.write(source, <<~'C')
    #include <ruby.h>
    static VALUE one(VALUE self) { return INT2FIX(1); }
    static VALUE two(VALUE self) { return INT2FIX(2); }
    void Init_shifted(void) {
      VALUE m = rb_define_module("Shifted");
      rb_define_singleton_method(m, "one", one, 0);
    #ifndef SP_CEXT_INLINE
      rb_define_singleton_method(m, "two", two, 0);
    #endif
    }
  C
  archive = File.join(tmp, 'shifted.a')
  CextRecord.record(name: 'shifted', init: 'Init_shifted', sources: [source], output: File.join(tmp, 'shifted.json'),
    declarations: File.join(tmp, 'shifted.rb'), object_archive: archive)
  File.write(File.join(tmp, 'program.rb'), "require_relative 'shifted'\np Shifted.one\n")
  command(File.join(ROOT, 'bin/spinel'), File.join(tmp, 'program.rb'), '--link', archive, '-o', File.join(tmp, 'program'))
  out, err, status = Open3.capture3(File.join(tmp, 'program'))
  inline = CextRecord.ship_defines(CextRecord.runtime_symbols(false)).include?('-DSP_CEXT_INLINE')
  refused = !status.success? && out.empty? && err.include?('C extension Init defined 1 methods and 0 constants, its recorder saw 2 and 0')
  raise "an Init that registers less than its recorder saw: #{out}#{err}" unless inline ? refused : out == "1\n"
end
puts 'C extension compiler bridge: CRuby oracle and GC modes passed'
cruby_oracle('warnings') do |tmp, archive|
  # A gem's choice between its extension and a stand-in: RUBY_ENGINE is "ruby" where the extension is one of the
  # program's, and a `rescue LoadError` around it takes the stand-in's methods in neither where nothing raises.
  File.write(File.join(tmp, 'stand_in.rb'), "module CextWarnings\n  TABLE = Hash.new { |h, k| h[k] = Hash.new(&h.default_proc) }\n" \
                                            "  def self.verbose = :stand_in\nend\n")
  extension = "begin\n  require 'warnings'\nrescue LoadError\n  require 'stand_in'\nend\n"
  {
    "if RUBY_ENGINE == 'ruby'\n#{extension}else\n  require 'stand_in'\nend\n" => "true",
    "case RUBY_ENGINE\nwhen 'ruby' then require 'warnings'\nwhen 'truffleruby' then require 'other'\nelse raise NotImplementedError\nend\n" => "true",
    "unless RUBY_ENGINE == 'ruby'\n  require 'stand_in'\nelse\n#{extension}end\n" => "true",
    extension => "true",
    "if RUBY_ENGINE == 'spinel'\n  require 'stand_in'\nelsif RUBY_ENGINE == 'ruby'\n#{extension}end\n" => ":stand_in",
    "if RUBY_ENGINE == 'ruby'\n  require 'no_such_extension'\nelse\n  require 'stand_in'\nend\n" => ":stand_in"
  }.each_with_index do |(text, answer), i|
    File.write(File.join(tmp, "choice#{i}.rb"), text)
    File.write(File.join(tmp, "chooses#{i}.rb"), "require 'choice#{i}'\np CextWarnings.verbose\n")
    exe = File.join(tmp, "chooses#{i}")
    command(File.join(ROOT, 'bin/spinel'), exe + '.rb', '-I', tmp, '--link', archive, '-o', exe)
    got = command(exe).chomp
    raise "a gem's choice #{i} of its extension: #{got}, not #{answer}\n#{text}" unless got == answer
  end
end
cruby_oracle('init_values')
cruby_oracle('class_sends')
cruby_oracle('const_names')
cruby_oracle('late_definitions')
cruby_oracle('late_nested')
cruby_oracle('open_ids')
cruby_oracle('late_beside_library')
cruby_oracle('late_unused')
cruby_oracle('late_beside_missing')
cruby_oracle('object_functions')
cruby_oracle('data_functions')
cruby_oracle('encodings')
cruby_oracle('operator_ids')
cruby_oracle('kernel_sends')
cruby_oracle('marshal_hooks')
# A name that Init takes from the program's own String is none the recorder saw
cruby_oracle('init_reads') do |tmp, archive|
  program = File.join(tmp, 'renamed')
  File.write(program + '.rb', File.read(File.join(tmp, 'program.rb')).sub('NAME = "init"', 'NAME = "renamed"'))
  command(File.join(ROOT, 'bin/spinel'), program + '.rb', '--link', archive, '-o', program)
  _, err, status = Open3.capture3(program)
  message = 'C extension Init defined the method named where its recorder saw short'
  raise "a method the recorder did not see: #{err}" if status.success? || !err.include?(message)
end
cruby_oracle('program_modules')
# The API's functions, called from C one by one: the ones no other extension here names.
cruby_oracle('api_strings')
cruby_oracle('api_lists')
cruby_oracle('array_pointer')
cruby_oracle('api_numbers', options: ['--int-overflow=promote'])
cruby_oracle('api_objects')
cruby_oracle('api_errors', libs: [])
cruby_oracle('api_system', libs: [])
cruby_oracle('st_tables')
cruby_oracle('own_api_function', libs: [])
# Waits in C: signals in a program with one thread; in a threaded one more waiters than workers, and what ends a wait.
cruby_oracle('waits', libs: [])
cruby_oracle('waits', program: 'waits_threads', libs: []) do |tmp, _|
  %w[1 2].each do |workers|
    env = {'SPINEL_WORKERS' => workers}
    want = command(RbConfig.ruby, File.join(tmp, 'cruby', 'program.rb'), env: env)
    got = command(File.join(tmp, 'program'), env: env)
    raise "waits with #{workers} workers\nexpected:\n#{want}\nactual:\n#{got}" unless got == want
  end
end
cruby_oracle('made_thread')
