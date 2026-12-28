require "json"

# A #to_json of the program's that answers no String, a module's own or an object's: a call on a boxed value answers what
# that method does, and json's String for a builtin value.
VALUES = [1, "s", nil]
module Own
  def self.to_json(*a) = VALUES[a.size]
end
class Held
  def initialize(value) = @value = value
  def to_json(*a) = @value
end
class Object
  def to_json(*a) = "obj#{a.size}"
end
class Plain; end

def dump(o) = o.to_json

p dump(Own), dump(Plain), dump(Plain.new)
p dump(Held.new(1)), dump(Held.new(nil)), dump(Held.new("held")), dump(Held.new([2]))
p dump([1, nil]), dump("text"), dump({"a" => 1})

# with a state or an argument, for an instance and a builtin value
def dump_with(o, a) = o.to_json(a)

p dump_with(Plain.new, nil), dump_with(Held.new("held"), nil), dump_with([1], nil), dump_with(1..2, nil)
p JSON.generate([1, "s", Plain.new, 1..2])
