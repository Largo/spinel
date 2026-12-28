# gem: bootsnap 1.27.1
# gem: msgpack 1.8.8
# "bootsnap/setup", as config/boot.rb requires it, then the functions of the
# extension. The caches of what a program loads are CRuby's alone: supported?
# is false in a compiled program, which has loaded everything already.
require "tmpdir"
require "fileutils"
DIR = File.realpath(Dir.mktmpdir)
at_exit { FileUtils.rm_rf(DIR) }
ENV["BOOTSNAP_APP_ROOT"] = File.join(DIR, "app")
ENV["BOOTSNAP_CACHE_DIR"] = File.join(DIR, "boot")
# (store.rb activates the msgpack gem, which is on the load path here but not
# installed)
module Bootsnap
  module ExplicitRequire
    def self.gem(*) = nil
  end
end
require "bootsnap/setup"
require "json"
require "yaml"
EVENTS = []
Bootsnap.instrumentation = ->(event, path) { EVENTS << [event, File.basename(path)] }

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message.gsub(DIR, "DIR")}"
end

try("version") { Bootsnap::VERSION }
try("setup") { [Bootsnap.app_root.delete_prefix(DIR), Bootsnap.cache_dir.delete_prefix(DIR), Bootsnap.normalize_path(File.join(DIR, "app/a.rb")), Bootsnap.normalize_path("/a.rb"), Bootsnap.absolute_path?("a")] }
try("after setup") { [JSON.parse('{"a": [1]}'), YAML.load("a: [1, b]"), Bootsnap::CompileCache::UNCOMPILABLE, Bootsnap::LoadPathCache::CACHED_EXTENSIONS] }
class Named
  def to_path = "named/path"
end
try("rb_get_path") { [Bootsnap.rb_get_path("a/b"), Bootsnap.rb_get_path(Named.new)] }
try("rb_get_path type") { Bootsnap.rb_get_path(1) }
try("rb_get_path null") { Bootsnap.rb_get_path("a\0b") }

Scan = Bootsnap::LoadPathCache::Native
try("scan_dir") do
  d = File.join(DIR, "scan")
  FileUtils.mkdir_p([File.join(d, "sub"), File.join(d, "other.rb"), File.join(d, ".hidden")])
  %w[a.rb b.txt c.so .d.rb rb e.rbx].each { |n| File.write(File.join(d, n), "") }
  File.symlink("a.rb", File.join(d, "link.rb")); File.symlink("sub", File.join(d, "linked")); File.symlink("nowhere", File.join(d, "broken.rb"))
  Scan.scan_dir(d).map(&:sort)
end
try("scan_dir names") { Scan.scan_dir(File.join(DIR, "scan")).flatten.map(&:encoding).uniq }
try("scan_dir nowhere") { Scan.scan_dir(File.join(DIR, "none")) }
try("scan_dir of a file") { Scan.scan_dir(File.join(DIR, "scan", "a.rb")) }
try("scan_dir type") { Scan.scan_dir(nil) }

Native = Bootsnap::CompileCache::Native
# (counts what the cache asks of it)
class Handler
  attr_reader :log
  attr_accessor :refuse
  def initialize = (@log = []; @refuse = nil)
  def input_to_storage(contents, path)
    @log << [:store, contents, File.basename(path)]
    return Bootsnap::CompileCache::UNCOMPILABLE if @refuse == :uncompilable
    return 5 if @refuse == :type
    raise ArgumentError, "not stored" if @refuse == :raise
    contents.upcase
  end
  def storage_to_output(data, args)
    @log << [:load, data, args]
    raise IOError, "not loaded" if @refuse == :load
    return nil if @refuse == :nil
    [data, args]
  end
  def input_to_output(data, path, args)
    @log << [:direct, data, File.basename(path), args]
    "direct #{data}"
  end
  def drain = @log.dup.tap { @log.clear }
end
CACHE = File.join(DIR, "cache")
SOURCE = File.join(DIR, "source.txt")
handler = Handler.new
fetch = ->(path = SOURCE, args = {k: 1}, space = nil) { Native.fetch(CACHE, space, path, File.basename(path), handler, args) }
events = EVENTS
step = ->(name, &work) { try(name, &work); try("#{name} asked") { [handler.drain, events.dup.tap { events.clear }] } }

File.write(SOURCE, "one two")
File.utime(1_600_000_000, 1_600_000_000, SOURCE)
step.("miss") { fetch.() }
step.("hit") { fetch.(SOURCE, nil) }
try("files") { Dir.glob("**/*", base: CACHE).select { |f| File.file?(File.join(CACHE, f)) } }
try("file") { f = Dir.glob("#{CACHE}/*/*").first; [File.size(f), File.binread(f)[32..], File.stat(f).mode.to_s(8)] }
step.("namespace") { fetch.(SOURCE, nil, "-other") }
File.write(SOURCE, "three"); File.utime(1_600_000_100, 1_600_000_100, SOURCE)
step.("stale") { fetch.() }
Native.revalidation = true
File.utime(1_600_000_200, 1_600_000_200, SOURCE)
step.("revalidated") { fetch.() }
step.("hit after that") { fetch.() }
Native.revalidation = false
Native.readonly = true
File.write(SOURCE, "four"); File.utime(1_600_000_300, 1_600_000_300, SOURCE)
step.("readonly") { fetch.() }
step.("readonly precompile") { Native.precompile(CACHE, nil, SOURCE, "source.txt", handler) }
Native.readonly = false
step.("precompile") { [Native.precompile(CACHE, nil, SOURCE, "source.txt", handler), Native.precompile(CACHE, nil, SOURCE, "source.txt", handler)] }
step.("precompiled") { fetch.() }
[:uncompilable, :type, :raise, :nil, :load].each do |refuse|
  path = File.join(DIR, "#{refuse}.txt")
  File.write(path, "text")
  handler.refuse = refuse
  step.("refused #{refuse}") { fetch.(path) }
  step.("refused #{refuse} precompile") { Native.precompile(CACHE, nil, path, "p#{refuse}", handler) }
end
handler.refuse = nil
step.("no file") { fetch.(File.join(DIR, "none")) }
step.("no file precompile") { Native.precompile(CACHE, nil, File.join(DIR, "none"), "none", handler) }
step.("directory") { d = File.join(DIR, "directory"); Dir.mkdir(d); fetch.(d) }
try("cache dir type") { Native.fetch(nil, nil, SOURCE, "x", handler, nil) }
try("cache dir length") { Native.fetch("x" * 1000, nil, SOURCE, "x", handler, nil) }
try("path type") { Native.fetch(CACHE, nil, 1, "x", handler, nil) }
try("namespace type") { Native.fetch(CACHE, 5, SOURCE, "x", handler, nil) }
try("fetch_iseq type") { Native.fetch_iseq(CACHE, nil, SOURCE, "x", handler, 1) }
try("crc") { [Native.send(:compile_option_crc32=, 0xffffffff), Native.release_iseq_buffer] }
step.("another crc") { fetch.() }
try("crc type") { Native.compile_option_crc32 = "x" }
Bootsnap.instrumentation = nil
step.("no events") { fetch.() }
