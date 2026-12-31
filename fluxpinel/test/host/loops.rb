# A loop of the kernel around a block of the script: a raise in the block jumps
# over the frames above the loop, and the frames below it go on.

def lines = caller_locations(1).map { |l| [l.lineno, l.base_label] }.first(3)

class Steps
  def initialize(c) = @c = c

  def run(upto)
    [upto, upto + 1].each do |x|
      r = @c.loop_on do |n|
        raise StopIteration if n > x
        [n].each { |v| p [x, v] }
      end
      p r, lines
      begin
        @c.loop_on { |n| raise IndexError, "at #{n}" if n > x + 2 }
      rescue IndexError => e
        p e.message, lines
      end
    end
  end

  def items
    %w[a b].each do |s|
      p @c.loop_next { |v| p [s, v] }, lines
      p @c.loop_next { |v| raise StopIteration if v == 2 }
      p catch(:out) { @c.loop_next { |v| throw :out, [s, v] if v == 3 } }
      p [3, 4].each { |z| @c.loop_next { |v| break if v == z } }
    end
  end
end

s = Steps.new(FxKernel.make("loop"))
s.run(2)
s.items
p lines
