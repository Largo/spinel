# A class that defines its own `self.===` answers `Klass === v` with it, as
# case/when does; the call was folded to v.is_a?(Klass) (kramdown's
# Options::Boolean === true was false).
class Boolean
  def self.===(other) = other == true || other == false
end
class Sub < Boolean; end
class Plain; end
p Boolean === true, Boolean === 1, Sub === false
p Plain === Plain.new, Plain === 1
case false
when Boolean then p :bool
else p :other
end
v = [true, 2][0]
p Boolean === v
