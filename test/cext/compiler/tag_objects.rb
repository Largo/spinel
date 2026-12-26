module TagObjects
  module Plain
    def greet(text) = "plain #{text}"
    def other = "other"
  end
end
require_relative "tag_objects"

class TagStepper
  def initialize(mode) = @mode = mode
  def step(tag)
    throw tag, [:thrown, @mode] if @mode == :ruby
    TagObjects.jump(tag, [:jumped, @mode]) if @mode == :c
    raise ArgumentError, "raised" if @mode == :raise
    [:returned, tag.class]
  end
end

tag = Object.new
p TagObjects.run(tag, TagStepper.new(:plain)), TagObjects.run(tag, TagStepper.new(:ruby)), TagObjects.run(tag, TagStepper.new(:c))
p catch("text") { |t| TagObjects.jump(t, 5) }
begin
  TagObjects.run(tag, TagStepper.new(:raise))
rescue ArgumentError => e
  p e.message
end
begin
  TagObjects.jump(:nobody, 1)
rescue UncaughtThrowError => e
  p e.message
end

p TagObjects.options(1), TagObjects.options(1, a: 2), TagObjects.options(1, {"b" => 3})
begin
  TagObjects.options(1, 2, a: 3)
rescue ArgumentError => e
  p e.message
end
p TagObjects.filled(120, 5), TagObjects.filled(0, 0)
p [0x24, 0xe9, 0x20ac, 0x1f600].map { |c| TagObjects.put(c) }
p TagObjects.count("h\u00e9llo \u{1f600}"), TagObjects.count(""), TagObjects.count("a\xffb\xe2\x82")
p TagObjects.clean("abc"), TagObjects.clean("\u00e9"), TagObjects.clean("\xff")
p TagObjects.deep_enough

class TagGreeter
  include TagObjects::Plain
end
p TagGreeter.new.greet("you"), TagGreeter.new.other
