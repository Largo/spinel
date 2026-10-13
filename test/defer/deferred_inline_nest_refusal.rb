# Compiled with --defer-refusals: a splice nest that cannot end (here the
# `new` an alias inside `class << self` names) is refused at the statement
# the nest began at, and the build ends. Raised in place inside the nest,
# each level spliced the next one again and the compiler never ended.
# spinel: defer-refusals: 2:before NotImplementedError after
class Builder
  def run(app) = @run = app
end
class Base
  class << self
    alias :_new :new
    def new(*args, &block)
      stack.run _new(*args, &block)
      stack
    end
    def stack = (@stack ||= Builder.new)
  end
end
class App < Base; end
puts "before"
begin
  p App.new.class
rescue NotImplementedError => e
  puts e.class
end
puts "after"
"a".unicode_normalize(:nfd)
puts "not reached"
