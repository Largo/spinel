# mkmf.rb -- the mkmf of Fluxpinel: what the extconf.rb of a gem requires
# when `xpin ext` builds the C extension of the gem (xpin/ext.rb).
#
# The mkmf of CRuby writes a Makefile for the headers and the library of
# CRuby. This one compiles the extension itself, against the C API of
# spinel (include/ruby.h), and links a library that Fluxpinel loads
# (src/cext.c). A check of a function of the C API (have_func) reads the
# headers of spinel and the symbols of the interpreter, so an extension
# takes the path that it has for a Ruby with no such function.
#
# `xpin ext` gives, in the environment:
#
#   FLUXPINEL_CEXT_INCLUDE  the directories of the headers, with ":" between
#   FLUXPINEL_CEXT_OUT      the directory of the libraries of the gem
#   FLUXPINEL_CEXT_SYMBOLS  a file with the symbols of the interpreter, one
#                           per line; with no file, a declaration is enough

require "rbconfig"
require "fileutils"
require "shellwords"

# (a gem of the build asks for the platform of the machine: libv8-node)
module Gem
  unless const_defined?(:Platform, false)
    class Platform
      attr_reader :cpu, :os, :version

      def initialize(cpu, os, version = nil)
        @cpu = cpu
        @os = os
        @version = version
      end

      def self.local
        cpu, os, version = RUBY_PLATFORM.split("-", 3)
        new(cpu, os, version)
      end

      def to_s = [cpu, os, version].compact.join("-")
    end
  end
end

module MakeMakefile
  CONFIG = RbConfig::CONFIG.dup
  { "CC" => ENV["CC"] || "cc", "CXX" => ENV["CXX"] || "c++", "CFLAGS" => "-O2 -fPIC", "CXXFLAGS" => "-O2 -fPIC",
    "CPPFLAGS" => "", "LDFLAGS" => "", "DLDFLAGS" => "", "LIBS" => "", "warnflags" => "", "debugflags" => "-g",
    "optflags" => "-O2", "DLEXT" => "so", "OBJEXT" => "o", "EXEEXT" => "", "LDSHARED" => "cc -shared",
    "LDSHAREDXX" => "c++ -shared", "CCDLFLAGS" => "-fPIC", "arch" => RUBY_PLATFORM, "ARCH_FLAG" => "",
    "cppflags" => "", "cflags" => "-O2 -fPIC", "cxxflags" => "-O2 -fPIC", "LIBRUBYARG" => "", "LIBRUBYARG_SHARED" => "",
    "LIBRUBY" => "", "libdir" => "", "target_os" => RbConfig::CONFIG["host_os"] || "linux",
    "target_cpu" => RUBY_PLATFORM[/\A[^-]+/], "MAKE" => "make", "RUBY_SO_NAME" => "fluxpinel",
    "sitearchdir" => "", "sitelibdir" => "", "rubyhdrdir" => "", "rubyarchhdrdir" => "", "AR" => "ar",
    "CPP" => "#{ENV['CC'] || 'cc'} -E", "PKG_CONFIG" => "pkg-config", "LIBEXT" => "a" }.each do |k, v|
    CONFIG[k] = v.dup unless CONFIG[k]   # (extconf.rb files change them in place)
  end
  # (a gem of the build reads the settings of the compiler from RbConfig)
  RbConfig.const_set(:MAKEFILE_CONFIG, CONFIG) unless RbConfig.const_defined?(:MAKEFILE_CONFIG, false)

  INCLUDE_DIRS = ENV.fetch("FLUXPINEL_CEXT_INCLUDE", "").split(":")
  OUT_DIR = ENV["FLUXPINEL_CEXT_OUT"] || Dir.pwd
  ABI_FLAGS = "-DSP_CEXT -DSP_CEXT_DYNAMIC"
  # In C23, the default of gcc 15, `VALUE (*)()` takes no arguments, and the
  # functions that an extension gives to rb_define_method do not fit it. A
  # -std in the flags of the gem comes later and wins.
  C_STD = "-std=gnu17"
  LOG = "mkmf.log"
  C_EXT = %w[c m]
  CXX_EXT = %w[cc mm cxx cpp C]
  SRC_EXT = C_EXT + CXX_EXT

  $CFLAGS = CONFIG["CFLAGS"].dup
  $CXXFLAGS = CONFIG["CXXFLAGS"].dup
  $CPPFLAGS = +""
  $INCFLAGS = +""
  $LDFLAGS = +""
  $DLDFLAGS = +""
  $ARCH_FLAG = +""
  $LOCAL_LIBS = +""
  $libs = +""
  $LIBS = +""
  $LIBPATH = []
  $defs = []
  $warnflags = +""
  $srcs = nil
  $objs = nil
  $VPATH = []
  $extmk = false
  $static = nil
  $configure_args = {}
  $arg_config = []
  $hdrdir = $arch_hdrdir = $top_srcdir = $topdir = INCLUDE_DIRS.first.to_s
  $srcdir = File.dirname(File.expand_path($0))
  $extconf_h = nil
  $distcleanfiles = []
  $cleanfiles = []
  $headers = []
  $nmake = nil

  ARGV.each do |arg|
    next unless arg.start_with?("--")
    name, value = arg.split("=", 2)
    $configure_args[name] = value.nil? ? true : value
  end

  # The sources of the extension alone read Fixnums, Strings and Arrays in
  # place (ruby/spinel_direct.h). Such an object names the symbol of the layout
  # that it reads: the interpreter has it, a program of a check has not.
  def self.inline_flag
    symbols.any? { |s, _| s.start_with?("sp_cext_direct_abi_") } ? "-DSP_CEXT_INLINE" : ""
  end

  def self.symbols
    @symbols ||= begin
      file = ENV["FLUXPINEL_CEXT_SYMBOLS"]
      file && File.file?(file) ? File.readlines(file, chomp: true).to_h { |l| [l, true] } : {}
    end
  end

  def log(text)
    File.open(LOG, "a") { |f| f.puts(text) }
  end

  def message(*args)
    $stdout.print(args.size > 1 ? format(*args) : args.first.to_s)
    $stdout.flush
  end

  def checking_for(what, fmt = nil)
    message "checking for #{what}... "
    r = yield
    # (fmt can be an object with a % of its own, which takes nil too: nokogiri)
    message "#{fmt && (r || !fmt.is_a?(String)) ? fmt % r : r ? 'yes' : 'no'}\n"
    r
  end

  def checking_message(target, place = nil, opt = nil)
    [target, place && "in #{[place].flatten.join(',')}", opt && !opt.to_s.empty? && "with #{opt}"].select { |x| x }.join(" ")
  end

  def cc_command(cxx = false)
    cxx ? CONFIG["CXX"] : CONFIG["CC"]
  end

  def inc_flags
    INCLUDE_DIRS.map { |d| "-I#{d.shellescape}" }.join(" ")
  end

  # the flags of the compile of one file of the extension
  def compile_flags(cxx = false)
    "#{ABI_FLAGS} #{C_STD unless cxx} -I. -I#{$srcdir.shellescape} #{inc_flags} #{$INCFLAGS} #{$defs.join(' ')} #{$CPPFLAGS} " \
      "#{cxx ? $CXXFLAGS : $CFLAGS} #{$ARCH_FLAG} #{$warnflags}"
  end

  def link_flags
    "#{$LIBPATH.map { |d| "-L#{d.shellescape}" }.join(' ')} #{$LDFLAGS} #{$DLDFLAGS} #{$LOCAL_LIBS} #{$libs} #{$LIBS}"
  end

  def run_logged(cmd)
    log(cmd)
    out = `#{cmd} 2>&1`
    log(out) unless out.empty?
    $?.success?
  end

  def cpp_include(headers)
    [headers].flatten.compact.map { |h| h.to_s.include?("\n") || h.to_s.start_with?("#") ? h.to_s : "#include <#{h}>" }.join("\n")
  end

  @@conftest = 0
  def conftest(src, ext = "c")
    @@conftest += 1
    file = "conftest#{@@conftest}.#{ext}"
    File.write(file, src.end_with?("\n") ? src : src + "\n")
    log("--- #{file}\n#{src}\n---")
    file
  end

  def try_do(src, opt, link)
    file = conftest(src)
    out = file.sub(/\.c\z/, link ? "" : ".o")
    cmd = if link
            "#{cc_command} #{compile_flags} -o #{out} #{file} #{opt} #{link_flags} -lm"
          else
            "#{cc_command} #{compile_flags} #{opt} -c -o #{out} #{file}"
          end
    ok = run_logged(cmd)
    [ok, out]
  ensure
    File.delete(file) if file && File.exist?(file)
  end

  def try_compile(src, opt = "", **)
    ok, out = try_do(src, opt, false)
    File.delete(out) if File.exist?(out)
    ok
  end

  def try_link(src, opt = "", **)
    # a function of the C API is in the interpreter, which no link names
    ok, out = try_do(src, "#{opt} -Wl,--unresolved-symbols=ignore-all", true)
    File.delete(out) if File.exist?(out)
    ok
  end

  def try_link_strict(src, opt = "")
    ok, out = try_do(src, opt, true)
    File.delete(out) if File.exist?(out)
    ok
  end

  def try_run(src, opt = "", **)
    ok, out = try_do(src, opt, true)
    return nil unless ok
    system("./#{out}")
  ensure
    File.delete(out) if out && File.exist?(out)
  end

  def try_cpp(src, opt = "", **)
    try_compile(src, opt)
  end

  def try_static_assert(expr, headers = nil, opt = "")
    try_compile("#include <ruby.h>\n#{cpp_include(headers)}\nint conftest_const[(#{expr}) ? 1 : -1];", opt)
  end

  def try_constant(const, headers = nil, opt = "")
    file = conftest("#include <ruby.h>\n#{cpp_include(headers)}\n#include <stdio.h>\n" \
                    "int main(void) { printf(\"%lld\", (long long)(#{const})); return 0; }")
    exe = file.sub(/\.c\z/, "")
    return nil unless run_logged("#{cc_command} #{compile_flags} #{opt} -o #{exe} #{file}")
    Integer(`./#{exe}`)
  rescue ArgumentError
    nil
  ensure
    [file, exe].each { |f| File.delete(f) if f && File.exist?(f) }
  end

  def try_cflags(flag, **)
    try_compile("int main(void) { return 0; }", "#{flag} -Werror")
  end
  alias try_cppflags try_cflags

  def try_ldflags(flag, **)
    try_link_strict("int main(void) { return 0; }", flag)
  end

  def append_cflags(flags, **)
    [flags].flatten.each { |f| $CFLAGS << " " << f if !$CFLAGS.split.include?(f) && try_cflags(f) }
  end

  def append_cppflags(flags, **)
    [flags].flatten.each { |f| $CPPFLAGS << " " << f if !$CPPFLAGS.split.include?(f) && try_cflags(f) }
  end

  def append_ldflags(flags, **)
    [flags].flatten.each { |f| $LDFLAGS << " " << f if !$LDFLAGS.split.include?(f) && try_ldflags(f) }
  end

  def with_cflags(flags)
    saved = $CFLAGS
    $CFLAGS = flags.dup
    r = yield
  ensure
    $CFLAGS = saved unless r
  end

  def with_cppflags(flags)
    saved = $CPPFLAGS
    $CPPFLAGS = flags.dup
    r = yield
  ensure
    $CPPFLAGS = saved unless r
  end

  def with_ldflags(flags)
    saved = $LDFLAGS
    $LDFLAGS = flags.dup
    r = yield
  ensure
    $LDFLAGS = saved unless r
  end

  def define_name(name)
    name.to_s.upcase.gsub(/[^A-Z0-9_]/) { |c| c == "*" ? "P" : "_" }
  end

  def define(name, value = nil)
    $defs << (value ? "-D#{name}=#{value}" : "-D#{name}")
    true
  end

  # A function of the C API: the headers declare it (a function, or a
  # macro), and the interpreter has it.
  def api_func?(func, headers)
    inc = "#include <ruby.h>\n#{cpp_include(headers)}"
    addr = "#{inc}\nint main(void) { void *volatile p = (void *)&#{func}; return !p; }"
    if try_compile(addr, "-Werror=implicit-function-declaration")
      syms = MakeMakefile.symbols
      return true if syms.empty? || syms[func]
      # (a static inline function of the headers is in no symbol table)
      return try_link_strict(addr)
    end
    try_compile("#{inc}\n#ifndef #{func}\n#error no macro\n#endif\nint main(void) { return 0; }")
  end

  def have_func(func, headers = nil, opt = "", &b)
    checking_for(checking_message("#{func}()", headers, opt)) do
      ok = if func.to_s =~ /\A(rb|ruby|onig|st|RB|RUBY)_/ || func.to_s =~ /\A[A-Z]/
             api_func?(func.to_s, headers)
           else
             inc = cpp_include(headers)
             try_link_strict("#{inc}\nint main(void) { void *volatile p = (void *)&#{func}; return !p; }", opt) ||
               try_link_strict("#{inc}\nextern void #{func}();\nint main(void) { #{func}(); return 0; }", opt)
           end
      define("HAVE_#{define_name(func)}") if ok
      ok
    end
  end

  def have_var(var, headers = nil, opt = "", &b)
    checking_for(checking_message(var, headers, opt)) do
      syms = MakeMakefile.symbols
      ok = try_compile("#include <ruby.h>\n#{cpp_include(headers)}\nint main(void) { void *volatile p = (void *)&#{var}; return !p; }") &&
           (var !~ /\Arb_/ || syms.empty? || syms[var])
      define("HAVE_#{define_name(var)}") if ok
      ok
    end
  end

  # (as with CRuby's mkmf, the header may use what ruby.h declares)
  def have_header(header, preheaders = nil, opt = "", &b)
    checking_for(header) do
      ok = try_compile("#include <ruby.h>\n#{cpp_include(preheaders)}\n#include <#{header}>\nint main(void) { return 0; }", opt)
      define("HAVE_#{define_name(header)}") if ok
      ok
    end
  end

  def find_header(header, *paths)
    checking_for(header) do
      if try_compile("#include <ruby.h>\n#include <#{header}>\nint main(void) { return 0; }")
        true
      else
        found = paths.flatten.find do |dir|
          try_compile("#include <ruby.h>\n#include <#{header}>\nint main(void) { return 0; }", "-I#{dir.shellescape}")
        end
        $INCFLAGS << " -I#{found.shellescape}" if found
        define("HAVE_#{define_name(header)}") if found
        !!found
      end.tap { |ok| define("HAVE_#{define_name(header)}") if ok == true }
    end
  end

  def have_macro(macro, headers = nil, opt = "", &b)
    checking_for(checking_message(macro, headers, opt)) do
      try_compile("#include <ruby.h>\n#{cpp_include(headers)}\n#ifndef #{macro}\n#error\n#endif\nint main(void) { return 0; }", opt)
    end
  end

  def have_type(type, headers = nil, opt = "", &b)
    checking_for(checking_message(type, headers, opt)) do
      ok = try_compile("#include <ruby.h>\n#{cpp_include(headers)}\ntypedef #{type} conftest_type;\n" \
                       "int conftestval[sizeof(conftest_type) ? 1 : -1];", opt)
      define("HAVE_TYPE_#{define_name(type)}") if ok
      ok
    end
  end

  def have_const(const, headers = nil, opt = "", &b)
    checking_for(checking_message([const].flatten.join(" "), headers, opt)) do
      [const].flatten.all? do |c|
        ok = try_compile("#include <ruby.h>\n#{cpp_include(headers)}\ntypedef int conftest_type;\n" \
                         "conftest_type conftestval = (int)#{c};", opt)
        define("HAVE_CONST_#{define_name(c)}") if ok
        ok
      end
    end
  end

  def have_struct_member(type, member, headers = nil, opt = "", &b)
    checking_for(checking_message("#{type}.#{member}", headers)) do
      ok = try_compile("#include <ruby.h>\n#{cpp_include(headers)}\n" \
                       "int main(void) { #{type} *s = 0; return !sizeof(s->#{member}); }", opt)
      if ok
        define("HAVE_#{define_name(type)}_#{define_name(member)}")
        define("HAVE_ST_#{define_name(member)}")
      end
      ok
    end
  end

  def check_sizeof(type, headers = nil, opt = "", &b)
    checking_for(checking_message("size of #{type}", headers), "%d") do
      size = try_constant("sizeof(#{type})", headers, opt)
      define("SIZEOF_#{define_name(type)}", size) if size
      size
    end
  end

  def check_signedness(type, headers = nil, opt = "", &b)
    try_static_assert("(#{type})-1 < 0", headers, opt) ? -1 : 1
  end

  def convertible_int(type, headers = nil, opts = nil, &b)
    nil
  end

  def have_library(lib, func = nil, headers = nil, opt = "", &b)
    lib = lib.to_s
    checking_for(checking_message(func ? "#{func}()" : "main()", "-l#{lib}", opt)) do
      src = if func && func != "main"
              "#{cpp_include(headers)}\nextern void #{func}();\nint main(void) { void *volatile p = (void *)&#{func}; return !p; }"
            else
              "int main(void) { return 0; }"
            end
      ok = try_link_strict(src, "#{opt} -l#{lib}") ||
           (headers && try_link_strict("#{cpp_include(headers)}\nint main(void) { void *volatile p = (void *)&#{func}; return !p; }", "#{opt} -l#{lib}"))
      $libs = "-l#{lib} #{$libs}" if ok
      ok
    end
  end
  alias have_framework have_library

  def find_library(lib, func, *paths, &b)
    return true if have_library(lib, func)
    paths.flatten.any? do |dir|
      $LIBPATH.unshift(dir)
      have_library(lib, func) || ($LIBPATH.shift && false)
    end
  end

  def find_executable(bin, path = nil)
    checking_for(bin, "%s") do
      (path || ENV["PATH"]).split(File::PATH_SEPARATOR).map { |d| File.join(d, bin) }.find { |f| File.executable?(f) && !File.directory?(f) }
    end
  end

  def find_type(type, opt, *headers, &b)
    headers.flatten.find { |h| have_type(type, h, opt) }
  end

  def arg_config(config, default = nil, &block)
    $arg_config << [config, default]
    v = $configure_args[config]
    v.nil? ? (block ? block.call(config, default) : default) : v
  end

  def with_config(config, default = nil)
    config = config.to_s.sub(/\A--with[-_]/, "")
    with = arg_config("--with-" + config) { arg_config("--without-" + config) ? false : default }
    case with
    when /\A(?:yes|true)\z/i then with = true
    when /\A(?:no|false)\z/i then with = false
    end
    block_given? ? yield(config, with) : with
  end

  def enable_config(config, default = nil)
    if arg_config("--enable-" + config)
      true
    elsif arg_config("--disable-" + config)
      false
    elsif block_given?
      yield(config, default)
    else
      default
    end
  end

  def dir_config(target, idefault = nil, ldefault = nil)
    dir = with_config(target + "-dir", nil)
    idir = with_config(target + "-include", dir.is_a?(String) ? File.join(dir, "include") : idefault)
    ldir = with_config(target + "-lib", dir.is_a?(String) ? File.join(dir, "lib") : ldefault)
    if idir.is_a?(String)
      idir.split(File::PATH_SEPARATOR).each { |d| $CPPFLAGS << " -I#{d.shellescape}" unless $CPPFLAGS.include?("-I#{d}") }
    else
      idir = nil
    end
    if ldir.is_a?(String)
      ldir.split(File::PATH_SEPARATOR).each { |d| $LIBPATH << d unless $LIBPATH.include?(d) }
    else
      ldir = nil
    end
    [idir, ldir]
  end

  def pkg_config(pkg, *options)
    pkgconfig = with_config("#{pkg}-config") || with_config("pkg-config") || CONFIG["PKG_CONFIG"]
    return nil unless pkgconfig.is_a?(String) && system("#{pkgconfig} --exists #{pkg.shellescape} 2>/dev/null")
    get = ->(*opts) { `#{pkgconfig} #{opts.map { |o| "--#{o}" }.join(' ')} #{pkg.shellescape} 2>/dev/null`.strip }
    return get.call(*options) unless options.empty?
    cflags = get.call("cflags")
    ldflags = get.call("libs-only-L", "libs-only-other")
    libs = get.call("libs-only-l")
    $CFLAGS << " " << cflags.split.reject { |f| f.start_with?("-I") }.join(" ")
    $INCFLAGS << " " << cflags.split.select { |f| f.start_with?("-I") }.join(" ")
    $LDFLAGS << " " << ldflags
    $libs = "#{libs} #{$libs}"
    [cflags, ldflags, libs]
  end

  # `gem "name"` in an extconf.rb, for a gem that the build needs
  # (libv8-node): the require paths of its newest version go on $LOAD_PATH.
  def gem(name, *requirements)
    roots = [ENV["GEM_HOME"], *ENV["GEM_PATH"].to_s.split(":")].compact.reject(&:empty?)
    roots = Gem.path if roots.empty?
    found = roots.flat_map { |r| Dir.glob(File.join(r, "gems", "#{name}-[0-9]*")).map { |d| [r, d] } }
    wanted = requirements.flatten.grep(String)
    unless wanted.empty?
      req = Gem::Requirement.new(*wanted)
      found = found.select do |_, d|
        v = File.basename(d)[name.size + 1..][/\A\d[\w.]*/]
        v && Gem::Version.correct?(v) && req.satisfied_by?(Gem::Version.new(v))
      end
    end
    raise LoadError, "mkmf: no gem #{name} #{requirements.join(', ')}" if found.empty?
    root, dir = found.max_by { |_, d| File.basename(d)[name.size + 1..].split(/[.-]/).map { |x| x =~ /\A\d+\z/ ? [1, x.to_i, ""] : [0, 0, x] } }
    spec = File.join(root, "specifications", "#{File.basename(dir)}.gemspec")
    paths = File.file?(spec) && File.read(spec)[/\.require_paths\s*=\s*\[(.*?)\]/m, 1]
    paths = paths ? paths.scan(/"([^"]+)"/).flatten : ["lib"]
    paths.each { |q| d = File.join(dir, q); $LOAD_PATH.unshift(d) unless $LOAD_PATH.include?(d) }
    true
  end
  private :gem

  def have_devel?
    true
  end

  def depend_rules(*) = []

  def create_header(header = "extconf.h")
    sym = header.upcase.gsub(/[^A-Z0-9]/, "_")
    lines = ["#ifndef #{sym}", "#define #{sym}"]
    $defs.each do |d|
      case d
      when /\A-D([^=]+)=(.*)\z/ then lines << "#define #{$1} #{$2.gsub(/\A"|"\z/, '')}"
      when /\A-D(.+)\z/ then lines << "#define #{$1} 1"
      end
    end
    lines << "#endif"
    File.write(header, lines.join("\n") + "\n")
    $extconf_h = header
  end

  def source_of(name, dirs)
    base = name.sub(/\.o(bj)?\z/, "")
    return name if File.file?(name)
    dirs.each do |d|
      ([""] + SRC_EXT.map { |e| ".#{e}" }).each do |e|
        f = File.join(d, base + e)
        return f if File.file?(f) && SRC_EXT.include?(File.extname(f).delete("."))
      end
    end
    nil
  end

  # Compiles the extension and links its library: OUT_DIR/target.so.
  def create_makefile(target, srcprefix = nil)
    srcdir = srcprefix ? File.expand_path(srcprefix, $srcdir) : $srcdir
    dirs = [srcdir, "."] + $VPATH.map { |d| d.to_s.gsub("$(srcdir)", srcdir).gsub("$(topdir)", ".").gsub("$(hdrdir)", $hdrdir) }
    srcs = if $objs
             $objs.map { |o| source_of(o, dirs) or abort("mkmf: no source for #{o}") }
           elsif $srcs
             $srcs.map { |s| source_of(s, dirs) or abort("mkmf: no source #{s}") }
           else
             Dir.glob(File.join(srcdir, "*.{#{SRC_EXT.join(',')}}")).sort
           end
    abort "mkmf: the extension #{target} has no source" if srcs.empty?
    $defs << "-DRUBY_EXTCONF_H=\\\"#{$extconf_h}\\\"" if $extconf_h
    cxx = srcs.any? { |s| CXX_EXT.include?(File.extname(s).delete(".")) }
    jobs = [(ENV["FLUXPINEL_CEXT_JOBS"] || 4).to_i, 1].max
    objs = []
    failed = false
    srcs.each_slice(jobs) do |group|
      pids = group.map do |src|
        obj = File.basename(src).sub(/\.[^.]+\z/, "") + ".o"
        # two sources of one name in two directories keep an object each
        stem = obj
        n = 1
        obj = "#{n += 1}-#{stem}" while objs.include?(obj)
        objs << obj
        is_cxx = CXX_EXT.include?(File.extname(src).delete("."))
        cmd = "#{cc_command(is_cxx)} #{MakeMakefile.inline_flag} #{compile_flags(is_cxx)} -I#{File.dirname(src).shellescape} -c -o #{obj.shellescape} #{src.shellescape}"
        log(cmd)
        puts "compiling #{File.basename(src)}"
        spawn("#{cmd} >> #{obj.shellescape}.log 2>&1")
      end
      pids.each_with_index do |pid, i|
        Process.wait(pid)
        next if $?.success?
        failed = true
        $stderr.puts File.read("#{objs[objs.size - group.size + i]}.log")
      end
    end
    abort "mkmf: the compile of #{target} failed" if failed
    out = File.join(OUT_DIR, "#{target}.so")
    FileUtils.mkdir_p(File.dirname(out))
    puts "linking #{target}.so"
    cmd = "#{cc_command(cxx)} -shared -o #{out.shellescape} #{objs.map(&:shellescape).join(' ')} #{link_flags} -lm"
    unless run_logged(cmd)
      $stderr.puts File.read(LOG).lines.last(30).join
      abort "mkmf: the link of #{target} failed"
    end
    # the Makefile of CRuby's mkmf: an extconf.rb may run make after it
    File.write("Makefile", "all install clean distclean static:\n\t@:\n")
    File.write("fluxpinel-cext-target", out + "\n")
    true
  end

  # The lines of a Makefile that does nothing: an extconf.rb writes them out
  # itself where it has nothing to build.
  def dummy_makefile(*)
    ["all install clean distclean static:\n", "\t@:\n"]
  end
end

include MakeMakefile
CONFIG = MakeMakefile::CONFIG unless defined?(CONFIG)
