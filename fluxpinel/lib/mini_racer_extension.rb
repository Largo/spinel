# mini_racer_extension.rb -- `require "mini_racer_extension"` on Fluxpinel.
#
# lib/mini_racer.rb of the gem requires the extension by this name, past
# its loader, where LD_PRELOAD names a malloc library. The library of
# `xpin ext mini_racer` is loaded here the same way as through the loader
# (lib/mini_racer_loader.rb), so that V8 gets its stack size on this path
# too.

require "mini_racer_loader"

MiniRacer::Loader.load(File.join(MiniRacer::Loader.extension_dir, "mini_racer_extension.so"))
