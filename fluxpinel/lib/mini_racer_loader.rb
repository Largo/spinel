# mini_racer_loader.rb -- the loader of the mini_racer gem, for Fluxpinel.
#
# The gem's own mini_racer_loader is a C extension that opens
# lib/mini_racer_extension.so of the gem, the library for CRuby, in a
# namespace of its own. Fluxpinel loads the library that `xpin ext
# mini_racer` built for it. lib/mini_racer.rb of the gem asks
# Gem.loaded_specs for the directories to search, so the entry of the gem
# names the directory of that library.

module MiniRacer
  module Loader
    Spec = Struct.new(:require_paths)

    def self.extension_dir
      lib = $LOAD_PATH.find { |d| d =~ %r{/gems/mini_racer-[^/]+/lib/?\z} && File.file?(File.join(d, "mini_racer.rb")) }
      return nil unless lib
      gem_dir = File.dirname(lib.chomp("/"))
      File.join(File.dirname(File.dirname(gem_dir)), "extensions", "fluxpinel-1", File.basename(gem_dir))
    end

    # V8 counts the stack of its thread from the top, where the thread-local
    # variables of the runtime of spinel are (about 1.1 MiB): with its
    # default of 984 KiB, no JavaScript would run. Fluxpinel adds the size
    # of those variables to the stack of the thread (src/cext.c), and V8
    # is told to count as much more.
    STACK_KB = 984 + 1216

    def self.load(path)
      require path
      MiniRacer::Platform.set_flags!(stack_size: STACK_KB)
    end
  end
end

dir = MiniRacer::Loader.extension_dir
if dir.nil? || !File.file?(File.join(dir, "mini_racer_extension.so"))
  raise LoadError, "cannot load such file -- mini_racer_extension (`xpin ext mini_racer` builds it for Fluxpinel)"
end
if defined?(Gem) && Gem.respond_to?(:loaded_specs)
  specs = Gem.loaded_specs
  # (the Gem of spinel answers a new Hash at each call)
  Gem.define_singleton_method(:loaded_specs) { specs } unless specs.equal?(Gem.loaded_specs)
  specs["mini_racer"] ||= MiniRacer::Loader::Spec.new([dir])
end
