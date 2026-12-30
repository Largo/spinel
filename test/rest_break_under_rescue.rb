# A block argument that breaks, beside a splat, in a call whose answer is read
# under a rescue: the argument is built in its place, once in the C as well.
class K
  attr_reader :v
  attr_accessor :w
  def initialize(*r) = @v = r
end
class T
  def yl(*r) = yield(*r)
  def z(x) = (yl(*K.new(x, [1, 2, 3].each { |v| break [v] if v == 2 }).v) { |*r| r } rescue 1)
  def y(x) = ((K.new(x, *[2], [1, 2, 3].each { |v| break [v] if v == 2 }).w = x + 1) rescue 1)
  def w(x) = (K.new(x, *[2], [1, 2, 3].each { |v| break [v] if v == 2 }).v << 1 rescue 1)
  def u(x) = ((K.new(x, *[2], [1, 2, 3].each { |v| break [v] if v == 2 }).w += 1) rescue 2)
end
p T.new.z(3), T.new.y(3), T.new.w(3), T.new.u(3)
