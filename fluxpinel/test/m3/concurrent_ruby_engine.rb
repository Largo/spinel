# concurrent-ruby asks Concurrent.on_cruby? for its classes. Fluxpinel
# answers true after the gem's concurrent/utility/engine.rb loads
# (lib/fluxpinel/patches/concurrent/utility/engine.rb), so the gem takes the
# Map that a block for a missing key can write to. The file here has the
# lines of the gem, at the place of an installed gem.
require "tmpdir"
require "fileutils"

root = Dir.mktmpdir("fx-concurrent")
dir = File.join(root, "gems", "concurrent-ruby-9.9.9", "lib", "concurrent-ruby")
FileUtils.mkdir_p(File.join(dir, "concurrent", "utility"))
File.write(File.join(dir, "concurrent", "utility", "engine.rb"), <<~RUBY)
  module Concurrent
    module Utility
      module EngineDetector
        def on_cruby?
          RUBY_ENGINE == 'ruby'
        end

        def on_jruby?
          RUBY_ENGINE == 'jruby'
        end
      end
    end
    extend Utility::EngineDetector
  end
RUBY
$LOAD_PATH.unshift(dir)
p require("concurrent/utility/engine")
p Concurrent.on_cruby?, Concurrent.on_jruby?
p require("concurrent/utility/engine")
FileUtils.rm_rf(root)
