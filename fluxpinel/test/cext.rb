# cext.rb -- check `xpin ext` and the C extension that it builds.
#
# Usage: ruby test/cext.rb BIN
#
# BIN is the directory of the commands xpin and ruby (the build directory).
# test/cext is a directory of gems (GEM_HOME) with the gem hello, which has
# a C extension. The test copies it, builds the extension with `xpin ext
# hello`, and runs test/cext/main.rb: once as it is and once under the GC
# stress and verify modes of spinel. The output is that of
# test/cext/main.expected. A binary with no C extension (CEXT=0) passes
# with no check.

require "fileutils"
require "open3"
require "tmpdir"

bin = File.expand_path(ARGV.fetch(0) { abort "usage: ruby test/cext.rb BIN" })
XPIN = File.join(bin, "xpin")
RUBY = File.join(bin, "ruby")
HERE = File.join(__dir__, "cext")

syms, = Open3.capture2("nm", "-D", "--defined-only", File.join(bin, "fluxpinel"))
unless syms.include?(" rb_define_method")
  puts "cext: this Fluxpinel loads no C extension; no check"
  exit 0
end

failures = 0
Dir.mktmpdir do |home|
  FileUtils.cp_r(Dir.glob(File.join(HERE, "{gems,specifications}")), home)
  env = { "GEM_HOME" => home, "GEM_PATH" => nil, "RUBYLIB" => nil, "RUBYOPT" => nil }
  out, st = Open3.capture2e(env, XPIN, "ext", "hello")
  lib = File.join(home, "extensions", "fluxpinel-1", "hello-1.0.0", "hello", "hello.so")
  unless st.success? && File.file?(lib)
    puts "NG xpin ext hello", out.lines.map { |l| "   #{l}" }
    exit 1
  end
  puts "ok xpin ext hello"
  { "main.rb" => {}, "main.rb under GC stress" => { "SPINEL_GC_STRESS" => "2", "SPINEL_GC_VERIFY" => "1" } }.each do |name, more|
    out, err, st = Open3.capture3(env.merge(more), RUBY, File.join(HERE, "main.rb"))
    if st.success? && out == File.read(File.join(HERE, "main.expected"))
      puts "ok #{name}"
    else
      failures += 1
      puts "NG #{name}: status #{st.exitstatus}"
      File.write(File.join(home, "got"), out)
      diff, = Open3.capture2("diff", File.join(HERE, "main.expected"), File.join(home, "got"))
      puts (diff + err).lines.last(30).map { |l| "   #{l}" }
    end
  end
  # a library for CRuby in the place of ours is a LoadError that names the command
  File.write(lib, "not a library of Fluxpinel")
  _out, err, st = Open3.capture3(env, RUBY, "-e", 'require "hello"')
  if !st.success? && err.include?("xpin ext")
    puts "ok a library with no mark of Fluxpinel"
  else
    failures += 1
    puts "NG a library with no mark of Fluxpinel", err.lines.map { |l| "   #{l}" }
  end
  # a feature that Fluxpinel has a stand-in for (lib/fast_blank.rb): the
  # stand-in as long as nobody built the extension, then the extension (its
  # directory is in $LOAD_PATH, as Bundler puts it there)
  gem = File.join(home, "gems", "fast_blank-1.0.0")
  FileUtils.mkdir_p([File.join(gem, "lib"), File.join(gem, "ext", "fast_blank")])
  File.write(File.join(gem, "ext", "fast_blank", "extconf.rb"), %(require "mkmf"\ncreate_makefile "fast_blank"\n))
  File.write(File.join(gem, "ext", "fast_blank", "fast_blank.c"), <<~C)
    #include <ruby.h>
    void Init_fast_blank(void) { rb_define_global_const("BUILT_BLANK", Qtrue); }
  C
  File.write(File.join(home, "specifications", "fast_blank-1.0.0.gemspec"),
             File.read(File.join(HERE, "specifications", "hello-1.0.0.gemspec")).gsub("hello", "fast_blank"))
  ask = 'p require("fast_blank"), require("fast_blank"), defined?(BUILT_BLANK)'
  before, = Open3.capture2e(env, RUBY, "-I", File.join(gem, "lib"), "-e", ask)
  built, = Open3.capture2e(env, XPIN, "ext", "fast_blank")
  after, = Open3.capture2e(env, RUBY, "-I", File.join(gem, "lib"), "-e", ask)
  if before == "true\nfalse\nnil\n" && after == "true\nfalse\n\"constant\"\n"
    puts "ok a built extension comes before the stand-in"
  else
    failures += 1
    puts "NG a built extension comes before the stand-in", (before + built + after).lines.map { |l| "   #{l}" }
  end
  # a gem with no extconf.rb, and a gem that is not there
  _out, err, st = Open3.capture3(env, XPIN, "ext", "no_such_gem")
  if st.exitstatus == 1 && err.include?("no gem no_such_gem")
    puts "ok xpin ext of a gem that is not there"
  else
    failures += 1
    puts "NG xpin ext of a gem that is not there", err.lines.map { |l| "   #{l}" }
  end
end
exit failures.zero? ? 0 : 1
