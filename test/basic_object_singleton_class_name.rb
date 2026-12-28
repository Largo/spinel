# An object BasicObject.new makes that has methods of its own is still a BasicObject: its class and the text of its
# NoMethodError name no class of the compiler's.
def try
  yield
rescue NoMethodError => e
  puts e.message.sub(/0x\h+/, "XX")
end
NONE = BasicObject.new
def NONE.inspect = "none"
def NONE.nil? = true
puts NONE.inspect
try { NONE.foo }
p Kernel.instance_method(:class).bind_call(NONE)
b = BasicObject.new
def b.hi = 1
try { b.foo(1) }
class Blank < BasicObject; end
z = Blank.new
def z.hi = 1
try { z.foo }
o = Object.new
def o.hi = 1
try { o.foo }
try { Blank.new.foo }
[b, z, o, NONE].each { |x| p Kernel.instance_method(:class).bind_call(x) }
k = Kernel.instance_method(:class).bind_call(b)
p k == BasicObject, k.name, k.superclass, Kernel.instance_method(:is_a?).bind_call(b, BasicObject)
puts Kernel.instance_method(:inspect).bind_call(b).sub(/0x\h+/, "XX")
p BasicObject === b, Object === b, b == b, b.equal?(NONE)
