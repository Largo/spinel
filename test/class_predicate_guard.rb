# A gem asks once whether it can do something on this Ruby, in a class method,
# and guards its code with the answer. A branch the answer rules out may hold
# what is not supported here, as it may under the question itself.
module Store
  module Compiled
    def self.supported?
      %w[jruby rubinius].include?(RUBY_ENGINE) && RUBY_PLATFORM.match?(/darwin|linux|bsd/)
    end

    module Seq
      class << self
        def supported?
          Compiled.supported? && defined?(JRuby::Compiler)
        end

        def go(object)
          return :no unless supported?

          object.singleton_class.include?(Comparable)
        end
      end

      if supported?
        require_relative "class_predicate_guard_lib/native"
      else
        def self.install!(*) = :noop
      end
    end

    def self.setup(name)
      if name
        if supported?
          name.singleton_class.include?(Comparable)
        else
          "no cache for #{name}"
        end
      end
    end
  end

  class << self
    def paths?
      case RUBY_ENGINE
      when "jruby", "rubinius" then true
      when "topaz"
        RUBY_ENGINE_VERSION >= "23.1.0"
      else false
      end
    end
  end
end

if Store.paths?
  require_relative "class_predicate_guard_lib/native"
end

p Store::Compiled.setup("a"), Store::Compiled.setup(nil), Store::Compiled::Seq.go(1), Store::Compiled::Seq.install!
p Store.paths?, Store::Compiled.supported?, Store::Compiled::Seq.supported?

# The answer is not fixed where another method may be the one called.
module Reopened
  def self.old? = RUBY_ENGINE == "jruby"
end
module Reopened
  class << self
    def old? = true
  end
end
p(Reopened.old? ? :new : :old)

class Base
  def self.old? = RUBY_ENGINE == "jruby"
  def self.go = old? ? :new : :old
end
class Derived < Base
  def self.old? = true
end
p Base.go, Derived.go, (Derived.old? ? 1 : 2), (Base.old? ? 1 : 2)

module Defined
  def self.late? = RUBY_ENGINE == "jruby"
  define_singleton_method(:late?) { true }
end
p(Defined.late? ? :new : :old)

module Aliased
  def self.yes? = true
  def self.known? = RUBY_ENGINE == "jruby"
  class << self
    alias known? yes?
  end
end
p(Aliased.known? ? :new : :old)

module Named
  def self.here? = RUBY_ENGINE == "jruby"
  module Inner
    module Named
      def self.here? = 5
    end
    def self.ask = Named.here? ? :inner : :outer
  end
  def self.ask = Named.here? ? :inner : :outer
end
p Named::Inner.ask, Named.ask, (Named::Inner::Named.here? ? :inner : :outer)

module Counted
  @asked = 0
  def self.asked? = (@asked += 1; RUBY_ENGINE == "jruby")
  def self.asked = @asked
end
p(Counted.asked? ? :new : :old)
p Counted.asked

Engine = Struct.new(:name) do
  def old? = name == "old"
end
p(Engine.new("old").old? ? 1 : 2)
