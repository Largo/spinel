# A String handed to `Outer::K.new` and kept in an ivar the program appends to
# is the caller's String, as through `K.new`: a constructor call through a
# constant path counted as a `new` on a receiver of unknown class, which kept
# every class that takes as many arguments from sharing the String (kramdown's
# Element, built through Kramdown::Element.new), and the append was lost.
# spinel: share
module K
  class Element
    attr_accessor :type, :value, :children
    def initialize(type, value = nil, attr = nil)
      @type = type
      @value = value
      @attr = attr
      @children = []
    end
  end
  class P
    def initialize = @tree = Element.new(:root)
    attr_reader :tree
    def add_text(text, tree = @tree)
      last = tree.children.last
      if last && last.type == :text
        last.value << text
      elsif !text.empty?
        tree.children << Element.new(:text, text, nil)
      end
    end
  end
end
pa = K::P.new
pa.add_text(+"ab")
pa.add_text("cd")
pa.tree.children << K::Element.new(:sym, :x)
p pa.tree.children.map(&:value)
