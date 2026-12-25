# spinel: defer-refusals
# A builder whose initialize runs its block on itself, or hands itself to it,
# by the block's arity: the block without parameters runs on the builder, and
# a tag in it is answered by the builder's method_missing.

class Tags
  def initialize(&block)
    @out = []
    return unless block
    if block.arity <= 0
      instance_eval(&block)
    else
      yield self
    end
  end
  attr_reader :out

  def method_missing(name, *args) = @out << [name, args]
  def respond_to_missing?(*) = true
end

p Tags.new { root; child(1) }.out
p Tags.new { |x| x.root; x.child(1) }.out
p Tags.new.out

# the block with a parameter keeps its own self: its bare names and @ivars
def label = :main

class Lines
  def initialize(&block)
    @out = []
    if block.arity <= 0
      instance_eval(&block)
    else
      block.call(self)
    end
  end
  attr_reader :out

  def label = :lines
  def add(x) = @out << x
end

p Lines.new { add(label) }.out
p Lines.new { |x| x.add(label) }.out

class Caller
  def initialize = @q = 9
  def label = :caller
  def go = Lines.new { |x| x.add(label); x.add(@q) }.out
end
p Caller.new.go

# two classes of one last name, one of them the other's superclass: the block
# of `new` still runs on the builder, and what a tag answers is known
module Xml
  class Builder
    def initialize(&block) = instance_eval(&block)
    def method_missing(name, *args, &block) = Attributes.new(name)
    def respond_to_missing?(*) = true

    class Attributes
      def initialize(tag) = @tag = tag
      def method_missing(name, *args, &block)
        puts "#{@tag}: #{name}"
        self
      end
      def respond_to_missing?(*) = true
    end
  end
end

module Html
  class Builder < Xml::Builder
  end
end

Xml::Builder.new { other.klass.id! }
Html::Builder.new { x = body; x.wide }

# a constant that holds the class
Alias = Xml::Builder
Alias.new { third.big }
