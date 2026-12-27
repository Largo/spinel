# `K = Other` in a file a method loads, where the program names K as a superclass and in a pattern after it: those name
# one class in the text, so K is that class for every reader.
module M
  class K
    NAME = "slow"
    def go = "slow"
  end
  class Other
    NAME = "other"
    EXTRA = 1
    def go = "other"
  end
  def self.make = K.new
end
def quick = require_relative("const_later_alias_as_superclass_lib/late")
quick
class Sub < M::K
  def go = "sub of #{super}"
end
p Sub.new.go, Sub.superclass, M.make.go, M::K::NAME, Class.new(M::K).new.go
p M.const_get(:K).new.go, defined?(M::K::EXTRA), M::K.name
case { made: M.make }
in { made: M::K } then puts "made"
end
