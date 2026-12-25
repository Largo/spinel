# concurrent-ruby picks its Map, Array, Hash and Set by the name of the
# engine, and for a name it does not know it takes a Map under one plain
# Mutex, which deadlocks when a default block reads the Map again (as
# ActiveSupport::Notifications::Fanout does). The Ruby threads of
# Fluxpinel are green threads that switch only at a call that parks, as
# the threads of CRuby under its lock, so the choice for CRuby holds.
module Concurrent
  module Utility
    module EngineDetector
      def on_cruby?
        RUBY_ENGINE == "ruby" || RUBY_ENGINE == "spinel"
      end
    end
  end
end
