# respond_to? on a Proc or String slot that holds nil answers nil's surface:
# a block ivar never given a block answered respond_to?(:call) true, and the
# guarded call raised NoMethodError on nil (slop's Option#call).
class Opt
  def initialize(&block) = @block = block
  def fire(v) = (@block.call(v) if @block.respond_to?(:call); :done)
  def has = @block.respond_to?(:call)
end
p Opt.new { |v| v }.fire(1)
p Opt.new.fire(2)
p Opt.new.has, Opt.new { }.has
s = ARGV.empty? ? nil : "x"
p s.respond_to?(:upcase), s.respond_to?(:to_a)
t = ARGV.empty? ? "y" : nil
p t.respond_to?(:upcase)
