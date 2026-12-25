# concurrent_ruby.rb -- the engine questions of the concurrent-ruby gem.
# Fluxpinel loads this file after concurrent/utility/engine.rb of the gem.
#
# The gem picks its classes by RUBY_ENGINE. For a name that it does not know
# it takes Concurrent::Collection::SynchronizedMapBackend, which holds one
# Mutex around each method. A Concurrent::Map with a block for a missing key
# then locks the Mutex a second time when the block writes to the map, and
# raises ThreadError. ActiveSupport::Notifications::Fanout has such a map, so
# `require "active_record"` stopped there.
#
# One thread runs Ruby at a time in Fluxpinel, as in CRuby. So the classes
# that the gem has for CRuby are the right ones, and the gem asks
# Concurrent.on_cruby? for them.

module Concurrent
  module Utility
    module EngineDetector
      def on_cruby?
        true
      end
    end
  end
end
