# Delegator has no hash of its own in CRuby, so a hash that takes
# arguments reaches the object (message_bus calls one through a WeakRef)
require "delegate"
require "weakref"

class Store
  def hash(site = nil) = site ? [:site, site] : 42
end
s = Store.new
p WeakRef.new(s).hash(3), SimpleDelegator.new(s).hash("x"), SimpleDelegator.new(s).hash
d = SimpleDelegator.new("abc")
p d.hash == "abc".hash, { d => 1 }[d]
