# A private Kernel function's name called on a builder, in a program that reopens Kernel: the call was split into an
# arm for the module Kernel itself and the call as written, which had lost the classes its receiver may hold, so the
# builder's method_missing was not among its answers and it raised NoMethodError.
module Kernel
  def zork
    :zork
  end
end

class Builder
  attr_reader :log

  def initialize(&block)
    @log = []
    @arity = block.arity
    @arity <= 0 ? instance_eval(&block) : yield(self)
  end

  def method_missing(name, *args, &block)
    @log << [name, args]
    block.call(self) if block
    self
  end

  def respond_to_missing?(_name, _all = false)
    true
  end
end

p Builder.new { |d| d.p }.log
p Builder.new { |d| d.p("a", 1).puts("b") }.log
p Builder.new { |d| d.div { |e| e.p("in") } }.log
p Builder.new { |d| d.format(1); d.zork }.log
p Builder.new { div(2) }.log

# the module Kernel in the same slot runs its own function
[Kernel, Builder.new { |d| d.b }].each { |k| k.p(:sent) }
