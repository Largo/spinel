# A subclass's class method that calls super into a method its base class
# gets from an extended module: the module's bare `new` builds the class the
# call came in on, as CRuby's does. It built the base class (chunky_png's
# Image.from_datastream through ChunkyPNG::Canvas::PNGDecoding).
module Decoding
  def from_data = new
  def from_pair(a, b) = new(a + b)
end
class Canvas
  extend Decoding
  attr_reader :v
  def initialize(v = 0) = @v = v
end
class Image < Canvas
  def self.from_data = super
  def self.from_pair(a, b) = super
end
class Plain < Canvas; end
p Image.from_data.class, Canvas.from_data.class, Plain.from_data.class
p Image.from_pair(1, 2).class, Image.from_pair(1, 2).v, Canvas.from_pair(3, 4).v
