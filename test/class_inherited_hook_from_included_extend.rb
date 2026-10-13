# An inherited hook a class gets from `def self.included(base) =
# base.extend(ClassMethods)` (thor's and ActiveSupport::Concern's shape)
# fires for a subclass defined after the include. The extend is spliced into
# the including class as a new node, numbered after the whole program, and
# every subclass was taken as defined before the hook existed.
module Base
  def self.included(base) = base.extend(ClassMethods)
  module ClassMethods
    def inherited(klass)
      super
      puts "inherited #{klass}"
    end
  end
end
module Plugin
  def self.included(base)
    base.extend(Hooks)
  end
  module Hooks
    def inherited(klass)
      super
      puts "plugin #{klass}"
    end
  end
end
class Early; end
class Cli
  include Base
end
class App < Cli; end
class Sub < App; end
class Host
  include Plugin
end
class Guest < Host; end
class Tool; end
class Before < Tool; end
class Tool
  include Base
end
class After < Tool; end
