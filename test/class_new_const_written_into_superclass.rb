# Class.new(Lib::Node) where Lib is also written into another namespace: the superclass's comes first, another module's is no matter.
module Replacement
  module Node; end
end
module Lib
  class Node; def x = "lib"; end
end
module Other; end
class Base; end
Base::Lib = Replacement
class Child < Base
  begin
    Built = Class.new(Lib::Node)
  rescue TypeError => e
    puts e.class
  end
end
module Third; end
Third::Kit = Replacement
module Kit
  class Node; def x = "kit"; end
end
class Child
  p Class.new(Kit::Node).new.x
end
