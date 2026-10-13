# dup and clone in a base-class method copy the object the receiver is: the
# copy was the base class's struct, so a subclass's ivars read nil (or past
# the end of the copy) -- chunky_png's Image#crop through Canvas#dup.
class Canvas
  attr_reader :w
  def initialize(w = 1) = @w = w
  def shrink! = self
  def shrink = dup.shrink!
  def twin = clone
end
class Image < Canvas
  attr_reader :meta
  def initialize = (super(2); @meta = "meta")
end
class Deep < Image
  def initialize = (super; @extra = [1, 2])
  def extra = @extra
end
img = Image.new
p img.shrink.meta, img.shrink.w, img.shrink.class
p img.dup.meta
p img.twin.meta
d = Deep.new
p d.shrink.extra, d.shrink.meta, d.shrink.class
p Canvas.new.shrink.w, Canvas.new.shrink.class
k = [Canvas.new, nil][0]
p k.dup.class
def s = Image.new.shrink
p s.meta
