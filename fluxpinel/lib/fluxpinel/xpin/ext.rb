# ext.rb -- xpin ext: build the C extension of a gem for Fluxpinel.
#
#   xpin ext GEM... [-- ARG...]
#
# A gem with a C part has an extconf.rb, which CRuby runs with its mkmf to
# write a Makefile. `xpin ext` runs the same extconf.rb in this Fluxpinel
# with the mkmf of Fluxpinel (lib/fluxpinel/cext/mkmf.rb), which compiles
# the C files against the C API of spinel and links the library
#
#   ROOT/extensions/fluxpinel-1/GEM-VERSION/FEATURE.so
#
# beside the libraries that RubyGems builds for each CRuby. A require of
# the feature loads it (src/cext.c). GEM is a name (the newest version) or
# NAME-VERSION. ARG... are the arguments of the extconf.rb
# (--with-NAME-dir=...).

require "rbconfig"
require "fileutils"

module Fluxpinel
  module Xpin
    class Ext
      ABI = "fluxpinel-1"

      def initialize(prog, kit, dir)
        @prog = prog
        @kit = kit
        @dir = dir
      end

      def run(args)
        split = args.index("--")
        conf_args = split ? args[(split + 1)..] : []
        gems = split ? args[0...split] : args
        raise Failure, "usage: #{@prog} ext GEM... [-- ARG...]" if gems.empty? || gems.any? { |g| g.start_with?("-") }
        unless cext?
          raise Failure, "this Fluxpinel loads no C extension (it was built with CEXT=0)"
        end
        gems.each { |g| build(g, conf_args) }
        0
      end

      private

      # whether the interpreter has the C API in its symbols
      def cext?
        !symbols.empty? ? symbols.include?("rb_define_method") : true
      end

      def symbols
        @symbols ||= begin
          out = `nm -D --defined-only #{RbConfig.ruby} 2>/dev/null`
          $?.success? ? out.lines.map { |l| l.split.last }.compact : []
        end
      end

      def spinel_root
        File.dirname(File.dirname(@kit.spinel))
      end

      def roots
        list = [ENV["GEM_HOME"], *ENV["GEM_PATH"].to_s.split(":")].compact.reject(&:empty?)
        list = Gem.path if list.empty?
        list.uniq
      end

      def version_key(name)
        name[/-(\d[^-]*)\z/, 1].to_s.split(".").map { |p| p =~ /\A\d+\z/ ? [1, p.to_i, ""] : [0, 0, p] }
      end

      # [ROOT, NAME-VERSION] of the gem
      def find(gem)
        found = []
        roots.each do |root|
          Dir.glob(File.join(root, "gems", "*")).each do |d|
            base = File.basename(d)
            found << [root, base] if base == gem || base =~ /\A#{Regexp.escape(gem)}-\d[^-]*(-[a-z0-9_]+)*\z/
          end
        end
        raise Failure, "no gem #{gem} in #{roots.join(', ')}" if found.empty?
        found.max_by { |_, base| version_key(base) }
      end

      def extconfs(root, full)
        spec = File.join(root, "specifications", "#{full}.gemspec")
        list = []
        if File.file?(spec) && File.read(spec) =~ /\.extensions\s*=\s*\[(.*?)\]/m
          list = $1.scan(/"([^"]+)"/).flatten
        end
        gem_dir = File.join(root, "gems", full)
        list = Dir.glob("ext/**/extconf.rb", base: gem_dir).sort if list.empty?
        list.select { |e| File.basename(e) == "extconf.rb" && File.file?(File.join(gem_dir, e)) }
      end

      def build(gem, conf_args)
        root, full = find(gem)
        gem_dir = File.join(root, "gems", full)
        confs = extconfs(root, full)
        raise Failure, "the gem #{full} has no extconf.rb" if confs.empty?
        out = File.join(root, "extensions", ABI, full)
        FileUtils.mkdir_p(out)
        syms = File.join(out, "symbols.txt")
        File.write(syms, symbols.join("\n") + "\n") unless symbols.empty?
        env = { "FLUXPINEL_CEXT_INCLUDE" => [File.join(spinel_root, "include"), File.join(spinel_root, "lib")].join(":"),
                "FLUXPINEL_CEXT_OUT" => out,
                "FLUXPINEL_CEXT_SYMBOLS" => symbols.empty? ? "" : syms }
        confs.each do |conf|
          work = File.join(out, "build", File.dirname(conf).tr("/", "-"))
          FileUtils.rm_rf(work)
          FileUtils.mkdir_p(work)
          puts "#{@prog}: #{full}: #{conf}"
          ok = system(env, RbConfig.ruby, "-I", File.join(@kit.lib, "fluxpinel", "cext"),
                      File.join(gem_dir, conf), *conf_args, chdir: work)
          raise Failure, "the build of #{full} failed (#{File.join(work, 'mkmf.log')})" unless ok
          target = File.join(work, "fluxpinel-cext-target")
          raise Failure, "#{conf} of #{full} made no library" unless File.file?(target)
          lib = File.read(target).strip
          check(lib, full)
          puts "#{@prog}: built #{lib}"
        end
      end

      # A library that names a function the interpreter does not have
      # fails at its require: tell the names now.
      def check(lib, full)
        return if symbols.empty?
        out = `nm -D --undefined-only #{lib} 2>/dev/null`
        return unless $?.success?
        missing = out.lines.map { |l| l.split.last }.compact.select { |s| s =~ /\A(rb_|ruby_|sp_cext_|st_|onig)/ } - symbols
        return if missing.empty?
        File.delete(lib)
        raise Failure, "#{full} calls functions of the C API that Fluxpinel does not have: #{missing.sort.join(', ')}"
      end
    end
  end
end
