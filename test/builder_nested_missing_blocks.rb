# A tag builder whose nested blocks go through method_missing, and through a method that picks between instance_eval and a
# yield by an arity it noted earlier (`@arity ||= block.arity`): which self a block runs on is known at run time alone.
class Builder
  attr_reader :out

  def initialize(&block)
    @out = []
    @depth = 0
    @arity = nil
    return unless block
    @arity = block.arity
    @arity <= 0 ? instance_eval(&block) : yield(self)
  end

  def method_missing(name, *args, &block)
    insert("#{name}#{args.join}", &block)
  end

  def respond_to_missing?(name, all = false) = true

  def insert(name, &block)
    @out << ("." * @depth + name)
    if block
      begin
        @depth += 1
        @arity ||= block.arity
        if @arity <= 0
          instance_eval(&block)
        else
          yield(self)
        end
      ensure
        @depth -= 1
      end
    end
    Decorator.new(self)
  end
end

class Decorator
  def initialize(builder)
    @builder = builder
  end

  def method_missing(name, *args, &block)
    @builder.out[-1] += ".#{name}#{args.join}"
    return @builder.insert("in", &block) if block
    self
  end

  def respond_to_missing?(name, all = false) = true
end

class Page
  def title = "Title"

  def by_self
    n = 2
    b = Builder.new do
      body do
        span.left("a")
        span.middle do
          div.icon("b")
          n.times { |i| item(i) }
          div.deep.deeper do
            leaf { point }
          end
        end
        span.right("c")
      end
    end
    puts b.out
  end

  def by_param
    b = Builder.new do |x|
      x.body do
        x.span.middle do
          x.div(title)
          x.div.icon { x.i(self.class.name) }
        end
      end
    end
    puts b.out
  end

  def later
    b = Builder.new do
      top { mid.low { @out << "ivar #{@depth}" } }
    end
    puts b.out
  end
end

Page.new.by_self
Page.new.by_param
Page.new.later

# a method_missing that yields leaves the block on the self around it, a proc's bound one too
class Sink
  def method_missing(name, &block) = yield

  def respond_to_missing?(name, all = false) = true
end

class Picks
  def initialize(arity)
    @arity = arity
    @value = :picks
  end

  def method_missing(name, &block) = run(&block)

  def respond_to_missing?(name, all = false) = true

  def run(&block)
    @arity ||= block.arity
    if @arity <= 0
      instance_eval(&block)
    else
      yield(self)
    end
  end
end

class Target
  def initialize = @value = :target
end

class Maker
  def initialize = @value = :maker

  def make(s) = proc { s.first_unlisted { @value } }
end

m = Maker.new
p Target.new.instance_exec(&m.make(Sink.new))
p Target.new.instance_exec(&m.make(Picks.new(1)))
p Target.new.instance_exec(&m.make(Picks.new(nil)))
p m.make(Picks.new(1)).call
