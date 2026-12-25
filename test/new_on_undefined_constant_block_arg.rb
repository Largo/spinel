# `new(*args)` on a constant nothing defines passes no initialize anything:
# `&@block` of a value that is a Proc or nil gets no arm for a Symbol made at
# run time, and the read raises where it runs.
class Sink
  def initialize(block)
    @block = block
  end

  def <<(s)
    each_one(s, &@block) if @block
  end

  private

  def each_one(s)
    yield s
  end
end

class Other
  def initialize(b)
    @b = b
  end

  def <<(s)
    "#{@b} #{s}"
  end
end

def make(k, b)
  k.new(b)
end

def missing(*a)
  Gone::Alternative.new(*a)
rescue NameError => e
  e.message
end

def run(k, &blk)
  make(k, blk) << "abc"
end

p run(Sink) { |s| s.size }
p run(Other).size
p make(Sink, nil) << "x"
puts missing(1, 2)
