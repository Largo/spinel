# Popular gems' C extensions in compiled programs: each test/cext/gems/*.rb
# prints with bin/spinel what it prints under CRuby, plain and in the
# collector's stress modes. The gems come from rubygems.org, so no CI job runs
# this.
#
#   GATE_RUBY=/path/to/ruby4 make cext-gems-test GEMS="msgpack oj"
#   ruby test/cext/gems-test.rb [PROGRAM...]     # a name in gems/, or a path
#
# A program names its gems in comments, `# gem: msgpack 1.8.8`, the first the
# one it tests; those after it are what that one requires. `# options: ...`
# are options of bin/spinel that the program needs, as `--int-overflow=promote`
# for one whose gem counts past 64 bits.
#
#   CEXT_GEMS     where the gems are kept (build/cext/gems)
#   CEXT_MODES    "plain stress2 stress1 slab0 minor" (all)
#   CEXT_BUILDER  what builds an extension (bin/spinel-cext-build), or
#                 "ruby" for tools/cext-build.rb under this Ruby, which needs no make
#   CEXT_LINES    how many lines of a difference to show (40)
require "fileutils"
require "open3"
require "rbconfig"
require "rubygems/package"

ROOT = File.expand_path("../..", __dir__)
STORE = File.expand_path(ENV.fetch("CEXT_GEMS", File.join(ROOT, "build/cext/gems")))
WORK = File.join(ROOT, "build/cext/gems-out")
Encoding.default_external = Encoding::UTF_8
LINES = ENV.fetch("CEXT_LINES", "40").to_i
UTF8 = {"LANG" => "C.UTF-8", "LC_ALL" => "C.UTF-8"}
MODES = {"plain" => {}, "stress2" => {"SPINEL_GC_STRESS" => "2", "SPINEL_GC_VERIFY_GEN" => "1"}, "stress1" => {"SPINEL_GC_STRESS" => "1"},
         "slab0" => {"SPINEL_GC_SLAB" => "0"}, "minor" => {"SPINEL_GC_MINOR" => "1"}}
abort "gems-test.rb needs CRuby 4.0 or later, this is #{RUBY_DESCRIPTION}" unless RUBY_ENGINE == "ruby" && RUBY_VERSION.to_i >= 4

class Failed < StandardError; end
def run!(what, *command, env: {}, chdir: ROOT)
  out, err, status = Open3.capture3(UTF8.merge(env), *command, chdir: chdir)
  raise Failed, "#{what}\n#{(err + out).lines.reject { |l| l.strip.empty? }.first(LINES).join}" unless status.success?
  out
end
def extconfs(dir) = Dir.glob(File.join(dir, "ext/**/extconf.rb")).sort

# the unpacked gem, twice: SRC as published for Spinel, CRUBY with its extension built
def gem_source(name, version)
  src = File.join(STORE, "src", "#{name}-#{version}")
  unless File.directory?(src)
    FileUtils.mkdir_p(File.join(STORE, "src"))
    run!("gem fetch #{name} #{version}", RbConfig.ruby, "-S", "gem", "fetch", name, "-v", version, "--platform", "ruby", chdir: STORE)
    run!("gem unpack #{name}", RbConfig.ruby, "-S", "gem", "unpack", "#{name}-#{version}.gem", "--target", "src", chdir: STORE)
  end
  src
end
# what the gem asks RubyGems to put into the load path; its extensions are installed into lib here
def load_path(name, version, dir)
  paths = Gem::Package.new(File.join(STORE, "#{name}-#{version}.gem")).spec.require_paths
  (["lib"] | paths).select { |path| File.directory?(File.join(dir, path)) }.flat_map { |path| ["-I", File.join(dir, path)] }
end
def cruby_dir(name, version, src)
  return src if extconfs(src).empty?
  built = File.join(STORE, "cruby-#{RUBY_VERSION}", "#{name}-#{version}")
  unless File.file?(File.join(built, "complete"))
    FileUtils.rm_rf(built)
    FileUtils.mkdir_p(File.dirname(built))
    FileUtils.cp_r(src, built)
    lib = File.join(built, "lib")
    extconfs(built).each do |script|
      dir = File.dirname(script)
      run!("#{name}: extconf.rb under CRuby", RbConfig.ruby, "extconf.rb", chdir: dir)
      run!("#{name}: make under CRuby", "make", "-j4", chdir: dir)
      run!("#{name}: make install under CRuby", "make", "install", "sitearchdir=#{lib}", "sitelibdir=#{lib}", chdir: dir)
    end
    File.write(File.join(built, "complete"), "")
  end
  built
end
def spinel_flags(name, version, src)
  flags = []
  unless extconfs(src).empty?
    builder = case ENV["CEXT_BUILDER"]
              when nil then [File.join(ROOT, "bin/spinel-cext-build")]
              when "ruby" then [RbConfig.ruby, File.join(ROOT, "tools/cext-build.rb")]
              else [ENV["CEXT_BUILDER"]]
              end
    out = run!("#{name}: spinel-cext-build", *builder, "--flags", src, File.join(WORK, "cache", "#{name}-#{version}"), ENV.fetch("CC", "cc"),
               env: {"SPIN_CEXT_RUBY" => RbConfig.ruby})
    out.each_line(chomp: true) do |line|
      kind, value = line.split("\t", 2)
      flags.push(kind == "include" ? "-I" : "--link", value)
    end
  end
  flags.concat(load_path(name, version, src))
end

def difference(dir, expected, actual)
  File.write(File.join(dir, "expected"), expected)
  File.write(File.join(dir, "actual"), actual)
  Open3.capture2e("diff", File.join(dir, "actual"), File.join(dir, "expected")).first.lines.first(LINES).join
end
def answer(*command, env: {}, chdir:)
  out, status = Open3.capture2e(UTF8.merge(env), "timeout", "600", *command, chdir: chdir)
  out.b + "exit #{status.exitstatus || status}\n"
end

programs = ARGV.map { |arg| File.file?(arg) ? File.expand_path(arg) : File.join(__dir__, "gems", arg.delete_suffix(".rb") + ".rb") }
programs = Dir.glob(File.join(__dir__, "gems", "*.rb")).sort if programs.empty?
modes = ENV.fetch("CEXT_MODES", MODES.keys.join(" ")).split
failures = 0
programs.each do |program|
  name = File.basename(program, ".rb")
  lines = File.readlines(program, encoding: "UTF-8")
  gems = lines.filter_map { |line| line[/\A# gem: (\S+ \S+)/, 1]&.split }
  options = lines.filter_map { |line| line[/\A# options: (.+)/, 1]&.split }.flatten
  dir = File.join(WORK, name)
  FileUtils.mkdir_p(dir)
  libs = []; flags = options
  gems.each do |gem, version|
    src = gem_source(gem, version)
    libs.concat(load_path(gem, version, cruby_dir(gem, version, src)))
    flags.concat(spinel_flags(gem, version, src))
  end
  FileUtils.cp(program, File.join(dir, "program.rb"))
  expected = answer(RbConfig.ruby, "-EUTF-8", *libs, "program.rb", chdir: dir)
  exe = File.join(dir, "program")
  FileUtils.rm_f(exe)
  run!("#{name}: spinel", File.join(ROOT, "bin/spinel"), "program.rb", *flags, *options, "-o", exe, chdir: dir)
  modes.each do |mode|
    actual = answer(exe, env: MODES.fetch(mode), chdir: dir)
    raise Failed, "#{name} (#{mode}) differs from CRuby (< Spinel, > CRuby)\n#{difference(dir, expected, actual)}" unless actual == expected
  end
  puts "#{name}: ok (#{modes.join(', ')})"
rescue Failed => error
  failures += 1
  puts "#{name}: FAILED: #{error.message}"
end
exit 1 if failures > 0
