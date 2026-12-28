# A bare call in an instance_eval block that reaches Object's own method is
# worth what the method answers, also where the method's only other calls are
# sends of a run-time name.
module Kernel
  private

  def conv(x, opts = nil)
    "kernel #{x} #{opts.inspect}"
  end
end

class Object
  def twice(x, by = 2) = x * by
end

class Plain
end

def ask(obj, name) = puts(obj.__send__(name, 1, 5))
ask(Plain.new, "conv")
ask(Plain.new, "twice")
p Plain.new.instance_eval { conv(1) }
p Plain.new.instance_eval { twice(4) + 1 }
x = Plain.new.instance_eval { conv(2, 3) }
puts x.size
