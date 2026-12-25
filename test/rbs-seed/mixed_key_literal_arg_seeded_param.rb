# A Hash literal passed to a parameter that a signature declares Hash[Symbol,
# untyped] keeps its Symbol keys, also when a method of another class has the
# name that the parameter is passed on to and stores a String key in it. The
# analysis follows that name with no receiver type, and took the literal as a
# Hash of mixed keys: the parameter lost its signature, and the other callers'
# Hashes went to it as copies.
class Bag
  def merge(other)
    copy = other
    copy["seen"] = 1 if copy.size > 9
    copy
  end
end

class Params
  def initialize(body) = @body = body

  def to_attrs
    attrs = {}
    attrs[:body] = @body
    attrs
  end
end

class Msg
  def self.make(attributes, scope)
    attributes[:made] = true
    scope.merge(attributes)
  end
end

p Bag.new.merge({ "a" => 1 })
attrs = Params.new("hi").to_attrs
p Msg.make(attrs, { room_id: 3 })
p attrs
def reply(attachment) = Msg.make({ attachment: attachment, creator: "x" }, { room_id: 3 })
p reply(4.5)
