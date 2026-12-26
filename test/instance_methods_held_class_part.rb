# spinel: defer-refusals
# A class held in a value whose own methods its one body does not make in one go: the list is CRuby's, or the call
# raises NotImplementedError, and never a list the class had not (yet, or any more)
$k = nil
def ask = $k ? $k.instance_methods(false).sort : []
def told?(want)
  ask == want
rescue NotImplementedError
  true
end
p told?([])

class Halfway
  def one = 1
  $k = self
  p told?([:one])
  def two = 2
end
p told?([:one, :two])

class Base
  def self.inherited(k)
    $k = k
    p told?([])
  end
end
class Heir < Base
  def one = 1
end
p told?([:one])

begin
  class Broken
    def one = 1
    private :nope
    def two = 2
  end
rescue NameError
  $k = Broken
end
p told?([:one])

class Reopened
  def one = 1
  def two = 2
end
$k = Reopened
p told?([:one, :two])
class Reopened
  private :two
end
p told?([:one])

class Grown
  def one = 1
end
$k = Grown
p told?([:one])
Grown.class_eval { def three = 3 }
p told?([:one, :three])

class Undone
  def one = 1
  undef one
  def two = 2
  alias three two
end
$k = Undone
p told?([:three, :two])
