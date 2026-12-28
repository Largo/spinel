# A method that runs its block by instance_eval or by yield keeps one body, which runs every call's block: the value of
# the instance_eval is of no one block's type, not even where it is thrown away.
class Tags
  attr_reader :out

  def initialize
    @out = []
  end

  def tag(name, &block)
    @out << name
    if block.arity <= 0
      instance_eval(&block)
    else
      yield(self)
    end
    Handle.new(self)
  end
end

class Handle
  def initialize(tags)
    @tags = tags
  end

  def sub(name, &block)
    @tags.tag(name, &block)
  end
end

t = Tags.new
t.tag(:a) { tag(:b) { @out << :c } }
t.tag(:d) { |x| x.out << 1 }.sub(:e) { @out << :f }
t.tag(:g) { tag(:h) { "text" }.sub(:i) { nil } }
p t.out

# ...the same where the value is kept
class Values
  def run(&block)
    v = block.arity <= 0 ? instance_eval(&block) : yield(self)
    [v]
  end

  def one = 1
end

p Values.new.run { run { one } }
p Values.new.run { "s" }
p Values.new.run { |v| v.one }
